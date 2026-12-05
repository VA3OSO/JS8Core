#pragma once

// Decoding one candidate: the steps of an attempt, the passes (belief
// propagation and the last try), the tone-noise and list readings, the
// callsign-hint tries, and the checks every result must pass.
// Part of the legacy decoder, included once by legacy_decoder.cpp; see
// channel_decoder.hpp for the class.

#include "channel_decoder.hpp"

namespace js8core {
namespace {

template <typename Mode>
typename ChannelDecoder<Mode>::Result ChannelDecoder<Mode>::attempt_decode(
    Period const& p, Try const& how, float frequency, float offset, int& rescue_budget) {
  Attempt a(how, p, frequency, offset, rescue_budget);
  std::optional<Frame> frame = run_steps(a);
  return Result{std::move(frame), a.frequency,    a.offset,       a.hard_errors,
                a.snr,            a.payload,      a.fitted,       a.best_time,
                a.best_delta,     a.sync_matches, a.dead_low,     a.dead_alive,
                a.tone_noise_tried};
}

template <typename Mode>
std::optional<Frame> ChannelDecoder<Mode>::run_steps(Attempt& a) {
  constexpr float frequency_resolution = 12000.0f / Mode::fft_span;
  constexpr bool smooth_speed = Mode::nsps >= kWideMinSymbolSamples;

  int const bin = static_cast<int>(std::round(a.frequency / frequency_resolution));
  a.linear_base =
      std::pow(10.0f, 0.1f * (average_spectrum_[static_cast<std::size_t>(bin)] -
                              Mode::baseline_offset));

  extract_channel(a.frequency);
  if (!fit_candidate(a)) return std::nullopt;
  a.fitted = true;
  read_tones(a);

  // 6 or fewer: dropped, except at Normal and Slow speeds, where the spread
  // reading decides just before the decode passes (see kWeakSyncMinSpread).
  bool const weak_sync = a.sync_matches <= 6;
  if (weak_sync && !smooth_speed) return std::nullopt;
  if (a.sync_stats && !weak_sync) emit_candidate(a);

  read_bits(a);

  if (weak_sync) {
    build_spread(a);
    if (!a.spread_ready || a.spread_sync < kWeakSyncMinSpread) return std::nullopt;
    if (a.sync_stats) emit_candidate(a);
  }

  Round const round = a.how.round;
  if (round == Round::list) return decode_list(a);
  if (round == Round::tone_noise) return decode_tone_noise(a);
  // The hint rounds run their hints only.
  if (!hint_round(round)) {
    if (auto frame = decode_passes(a)) return frame;
  }
  return decode_hints(a);
}

template <typename Mode>
void ChannelDecoder<Mode>::emit_candidate(Attempt const& a) const {
  events::SyncState event;
  event.kind = events::SyncState::Kind::Candidate;
  event.mode = Mode::event_mode;
  event.frequency = a.frequency;
  event.dt = a.offset;
  event.sync.candidate = a.sync_matches;
  a.emit(event);
}

template <typename Mode>
std::optional<Frame> ChannelDecoder<Mode>::finish(Attempt& a) {
  auto const& payload = a.payload;
  auto const& tone_power = a.tone_power;
  float const frequency = a.frequency;
  float& snr = a.snr;

  if (a.sync_stats) {
    events::SyncState event;
    event.kind = events::SyncState::Kind::Decoded;
    event.mode = Mode::event_mode;
    event.frequency = frequency;
    event.dt = a.refined_offset;
    event.sync.decoded = a.sync;
    a.emit(event);
  }

  std::string const text = decoder::decode_message(payload);
  int const type = frame_type(payload);

  std::array<int, kChannelSymbols> tones{};
  legacy_encode(type, kCostas, text.data(), tones.data());

  if (a.how.subtract) {
    auto const reference = make_reference(tones, frequency);
    float const sub_offset = refine_start(reference, a.refined_offset);
    Subtracted done{frequency, sub_offset, tones, 0, {}};
    subtract_reference(reference, sub_offset, subtract_filter_,
                       &done.amount);
    int const start = static_cast<int>(sub_offset * 12000.0f);
    done.start = start > 0 ? static_cast<std::size_t>(start) : 0;
    subtracted_.push_back(std::move(done));
  }

  float signal_power = 0.0f;
  for (std::size_t i = 0; i < tones.size(); ++i) {
    float const value =
        tone_power[static_cast<std::size_t>(tones[i])][i];
    signal_power += value * value;
  }

  snr = std::max(10.0f * std::log10(std::max(signal_power / a.linear_base - 1.0f,
                                             1.259e-10f)) - 32.0f,
                 -60.0f);
  if (a.how.subtract) {
    // Only a frame strong enough for the re-subtraction keeps its amounts.
    subtracted_.back().snr = snr;
    if (snr < kResubtractMinSnr) subtracted_.back().amount = {};
  }

  return Frame{type, text};
}

// Passes 1-5: belief propagation on the standard metrics. Pass 6: retired
// (see below). Pass 7: belief propagation on the 3-tone block metrics, then
// on the spread reading with iterative demapping. Passes 8-10:
// ordered statistics decoding on the standard, 2-tone and 3-tone metrics,
// as a last resort. Pass 9 runs only with deep decoding: on 400 noise-only
// files (2026-11-19) it added 32 results reaching the CRC check to the 66 of
// passes 8 and 10, about 1.5 times the chance of a wrong message. Belief
// propagation (passes 1-7) brought no noise result to the CRC check.
template <typename Mode>
std::optional<Frame> ChannelDecoder<Mode>::decode_passes(Attempt& a) {
  auto const& payload = a.payload;
  auto const& codeword = a.codeword;
  int& hard_errors = a.hard_errors;

  bool const dead_start = a.how.retry == Retry::dead_start;
  for (int pass = 1; pass <= 11; ++pass) {
    if (pass == 9 && !deep_) continue;
    // The dead-start retry runs passes 1 to 5 and 8 only.
    if (dead_start && (pass == 7 || pass >= 9)) continue;
    // No last try in the leftover pass (see kLeftoverSyncShare).
    if (pass >= 8 && a.how.round == Round::leftover) continue;
    // Retired 2026-11-20: belief propagation on the 2-tone reading added 4
    // of 3,132 messages once pass 7's iterative demapping was in. The 2-tone
    // reading is still built for pass 9.
    if (pass == 6) continue;
    if (!(pass >= 8 ? last_try(a, pass) : belief_pass(a, pass))) continue;
    a.snr = -99.0f;

    if (std::all_of(codeword.begin(), codeword.end(),
                    [](std::int8_t bit) { return bit == 0; })) {
      continue;
    }

    // Ordered statistics results were judged by their own limits above.
    bool const acceptable = pass >= 8 ? hard_errors >= 0 :
        hard_errors >= 0 && hard_errors < 60 &&
        !(a.sync < 2.0f && hard_errors > 35) &&
        !(pass > 2 && hard_errors > 39) &&
        !(pass == 4 && hard_errors > 30);

    if (!acceptable) {
      hard_errors = -1;
      continue;
    }

    if (!decoder::crc_ok(payload)) continue;
    if (!frame_readable(payload)) continue;

    return finish(a);
  }
  return std::nullopt;
}

// Passes 1 to 5 and 7: belief propagation. Pass 1 on the amplitude reading,
// pass 2 on the logarithmic one, passes 3 and 4 on the amplitude reading
// with its first 24 bits erased and then also the next 24, pass 5 on the
// untouched amplitude reading made 1.5 times bolder, pass 7 on the 3-tone
// block reading and then the spread reading. False when the pass does not
// run.
template <typename Mode>
bool ChannelDecoder<Mode>::belief_pass(Attempt& a, int pass) {
  auto& payload = a.payload;
  auto& codeword = a.codeword;
  int& hard_errors = a.hard_errors;

  if (pass == 7) {
    build_block_llr(a, 3, a.block_llr);
    hard_errors = decoder::belief_propagation(a.block_llr, payload, codeword);
    if (hard_errors < 0) {
      // Iterative demapping on the spread reading, for every candidate:
      // with no spread its neighbour weight is near zero and it reads each
      // tone on its own.
      build_spread(a);
      if (a.spread_ready) {
        hard_errors = decoder::belief_propagation(a.spread_llr, payload, codeword, 60, true,
                                                  &a.spread_scores);
      }
    }
    return true;
  }
  if (pass == 5) {
    // Rare weak candidates may need more iterations after the early-stall
    // heuristic fires. Bound that work per receive frame and require solid
    // fine Costas synchronization rather than lowering sync thresholds.
    if (a.sync_matches < 9 || a.rescue_budget <= 0) return false;
    --a.rescue_budget;
    std::array<float, 3 * kDataSymbols> rescue_llr = a.pristine_amplitude_llr;
    for (auto& value : rescue_llr) value *= 1.5f;
    hard_errors = decoder::belief_propagation(rescue_llr, payload, codeword, 150, false);
    return true;
  }
  if (pass == 3) std::fill(a.amplitude_llr.begin(), a.amplitude_llr.begin() + 24, 0.0f);
  if (pass == 4) std::fill(a.amplitude_llr.begin() + 24, a.amplitude_llr.begin() + 48, 0.0f);
  hard_errors = decoder::belief_propagation(pass == 2 ? a.logarithmic_llr : a.amplitude_llr,
                                            payload, codeword);
  return true;
}

// Passes 8 to 11, the last try: ordered statistics decoding on the one-tone
// (8), 2-tone (9), 3-tone (10) and spread (11) readings. Ordered statistics
// decoding always returns its closest codeword, so accept it only with good
// Costas sync and a small discrepancy relative to the total evidence; the
// CRC check still applies. On noise-only audio these two limits pass about
// 3% of attempts before the CRC. Pass 11 uses the spread reading's own sync
// count. False when the pass does not run or its result fails these limits.
template <typename Mode>
bool ChannelDecoder<Mode>::last_try(Attempt& a, int pass) {
  int const sync_matches = a.sync_matches;
  if (pass <= 10 && sync_matches < kOsdMinSyncMatches) return false;
  if (pass == 10 && !deep_ && sync_matches < kBlockOsdMinSyncMatches) return false;
  if (pass == 11) {
    build_spread(a);
    if (a.spread_share < kSpreadMinShare || a.spread_sync < kSpreadMinSync) return false;
  }
  if (pass == 9) build_block_llr(a, 2, a.block2_llr);
  auto const& evidence_llr = pass == 8 ? a.pristine_amplitude_llr
                           : pass == 9 ? a.block2_llr
                           : pass == 10 ? a.block_llr : a.spread_llr;
  float discrepancy = 0.0f;
  float runner_up = 0.0f;
  float evidence = 0.0f;
  for (float value : evidence_llr) evidence += std::abs(value);
  std::array<float, 3 * kDataSymbols> refined{};
  if (kRefineRounds > 0) {
    // Deep, pass 11, tones 10 Hz apart or closer (not Turbo): the
    // ordering rounds also redo the tone reading (iterative demapping).
    // Candidates are still scored against the plain spread reading.
    bool const demap = deep_ && pass == 11 && Mode::nsps >= kSpreadDemapMinSymbolSamples;
    decoder::refine_reliabilities(evidence_llr, kRefineRounds, kRefineFeedback, refined,
                                  demap ? &a.spread_scores : nullptr);
  }
  a.hard_errors = decoder::ordered_statistics_decode(
      evidence_llr, a.payload, a.codeword, kOsdOrder, &discrepancy, true, &runner_up,
      kRefineRounds > 0 ? &refined : nullptr);
  if (a.hard_errors < 0 || evidence <= 0.0f || discrepancy > kOsdMaxDiscrepancy * evidence) {
    return false;
  }
  return runner_up - discrepancy >= kOsdMinRunnerUpGap * evidence;
}

// Tone-noise retry (see kToneNoiseSpread): this reading and belief
// propagation only.
template <typename Mode>
std::optional<Frame> ChannelDecoder<Mode>::decode_tone_noise(Attempt& a) {
  auto& payload = a.payload;
  auto& codeword = a.codeword;
  int& hard_errors = a.hard_errors;

  std::array<float, 3 * kDataSymbols> tone_llr{};
  if (!tone_noise_reading(a, tone_llr)) return std::nullopt;

  a.tone_noise_tried = true;
  hard_errors = decoder::belief_propagation(tone_llr, payload, codeword);
  a.snr = -99.0f;
  bool const acceptable = hard_errors >= 0 && hard_errors < 60 &&
                          !(a.sync < 2.0f && hard_errors > 35) &&
                          !std::all_of(codeword.begin(), codeword.end(),
                                       [](std::int8_t bit) { return bit == 0; }) &&
                          decoder::crc_ok(payload) && frame_readable(payload);
  if (!acceptable) {
    hard_errors = -1;
    return std::nullopt;
  }
  return finish(a);
}

// List round (see kListMaxShare): score against every listed frame.
template <typename Mode>
std::optional<Frame> ChannelDecoder<Mode>::decode_list(Attempt& a) {
  auto const& pristine_amplitude_llr = a.pristine_amplitude_llr;
  auto& block_llr = a.block_llr;
  auto& payload = a.payload;
  auto& codeword = a.codeword;
  int& hard_errors = a.hard_errors;

  if (a.sync_matches < kListMinSync || list_frames_.empty()) return std::nullopt;
  build_block_llr(a, 3, block_llr);
  float evidence_one = 0.0f;
  float evidence_three = 0.0f;
  for (float value : pristine_amplitude_llr) evidence_one += std::abs(value);
  for (float value : block_llr) evidence_three += std::abs(value);
  if (!(evidence_one > 0.0f) || !(evidence_three > 0.0f)) return std::nullopt;
  float best = 3.0f;
  float runner_up = 3.0f;
  std::size_t which = 0;
  for (std::size_t entry = 0; entry < list_frames_.size(); ++entry) {
    auto const& sign = list_frames_[entry];
    float dot_one = 0.0f;
    float dot_three = 0.0f;
    for (std::size_t i = 0; i < static_cast<std::size_t>(kCodeLength); ++i) {
      dot_one += pristine_amplitude_llr[i] * sign[i];
      dot_three += block_llr[i] * sign[i];
    }
    float const share = std::min(0.5f * (evidence_one - dot_one) / evidence_one,
                                 0.5f * (evidence_three - dot_three) / evidence_three);
    if (share < best) {
      runner_up = best;
      best = share;
      which = entry;
    } else if (share < runner_up) {
      runner_up = share;
    }
  }
  if (best > kListMaxShare || runner_up < kListMinRunnerUp * best) return std::nullopt;
  auto const& sign = list_frames_[which];
  hard_errors = 0;
  for (std::size_t i = 0; i < static_cast<std::size_t>(kCodeLength); ++i) {
    codeword[i] = sign[i] > 0.0f ? 1 : 0;
    if ((pristine_amplitude_llr[i] > 0.0f) != (codeword[i] != 0)) ++hard_errors;
  }
  for (std::size_t i = 0; i < kPayloadBits; ++i) payload[i] = codeword[kPayloadBits + i];
  a.snr = -99.0f;
  if (!decoder::crc_ok(payload) || !frame_readable(payload) ||
      !sender_time_ok(payload, a.offset)) {
    hard_errors = -1;
    return std::nullopt;
  }
  return finish(a);
}

// Callsign hints: retry a weak signal that failed every pass above as a
// directed frame whose callsigns are known (see DecodeState). Each hint
// fixes its bits as certain, then belief propagation and ordered
// statistics decoding solve the remaining bits. A result must keep the
// hinted bits, pass the CRC and stay within the discrepancy limit measured
// against the received evidence.
//
// In the hint rounds the hints are the answered-station hints or the reply
// hints instead; see kHeartbeatSnrCommand for what runs in each mode.
template <typename Mode>
std::optional<Frame> ChannelDecoder<Mode>::decode_hints(Attempt& a) {
  auto const& pristine_amplitude_llr = a.pristine_amplitude_llr;
  auto& block_llr = a.block_llr;
  auto& payload = a.payload;
  auto& codeword = a.codeword;
  int& hard_errors = a.hard_errors;

  // No callsign hints in the dead-start retry: on its weighted reading too
  // little is left to check a hint's guess. Tested with hints on 1,420 saved
  // live periods: 2 of the 25 frames gained named a callsign heard in no
  // other live frame, and a made-up heard list gave 1 wrong frame.
  if (a.how.retry == Retry::dead_start) return std::nullopt;
  Round const round = a.how.round;
  auto const& active_hints = round == Round::answered_hints ? answered_hints_
                           : round == Round::reply_hints    ? reply_hints_
                                                            : hints_;
  if (active_hints.empty() || a.sync_matches < kOsdMinSyncMatches) return std::nullopt;
  // The passes above built the 3-tone reading; the hint rounds skipped them.
  if (hint_round(round)) build_block_llr(a, 3, block_llr);

  using Evidence = std::array<float, 3 * kDataSymbols>;
  for (Evidence const* evidence_llr :
       {static_cast<Evidence const*>(&pristine_amplitude_llr),
        static_cast<Evidence const*>(&block_llr)}) {
    float evidence = 0.0f;
    float strongest = 0.0f;
    for (float value : *evidence_llr) {
      evidence += std::abs(value);
      strongest = std::max(strongest, std::abs(value));
    }
    if (evidence <= 0.0f) continue;
    float const certain = 4.0f * strongest + 10.0f;

    for (auto const& hint : active_hints) {
      auto hinted_llr = *evidence_llr;
      for (std::size_t bit = 0; bit < kPayloadBits; ++bit) {
        if (hint[bit] < 0) continue;
        hinted_llr[kPayloadBits + bit] = hint[bit] ? certain : -certain;
      }

      // The hinted bits must survive, and a directed frame must be well
      // formed: its 6-bit number field (payload 66-71) is 0 unless the 5-bit
      // command (payload 59-63) is SNR (25) or HEARTBEAT SNR (29).
      auto keeps_hint = [&] {
        for (std::size_t bit = 0; bit < kPayloadBits; ++bit) {
          if (hint[bit] >= 0 && payload[bit] != hint[bit]) return false;
        }
        if (!is_directed(payload)) return true;
        auto const command = field(payload, 59, 5);
        return field(payload, 66, 6) == 0 || command == 25 || command == 29;
      };
      auto within_limit = [&] {
        float discrepancy = 0.0f;
        hard_errors = 0;
        for (std::size_t i = 0; i < kCodeLength; ++i) {
          if (((*evidence_llr)[i] > 0.0f) != (codeword[i] != 0)) {
            discrepancy += std::abs((*evidence_llr)[i]);
            ++hard_errors;
          }
        }
        return discrepancy <= kHintMaxDiscrepancy * evidence;
      };

      // Belief propagation is tried on the standard metrics only; on the
      // block-detection metrics it found nothing that ordered statistics
      // decoding missed.
      // Hint round, Normal mode: belief propagation on both readings and no
      // ordered statistics decoding. Hint round, Deep: as the callsign hints.
      bool const block = evidence_llr == &block_llr;
      bool const safe_round = hint_round(round) && !deep_;
      for (int method = (block && !safe_round) ? 1 : 0; method < 2; ++method) {
        if (safe_round && method == 1) continue;
        float unused = 0.0f;
        int const result = method == 0
            ? decoder::belief_propagation(hinted_llr, payload, codeword)
            : decoder::ordered_statistics_decode(hinted_llr, payload, codeword,
                                                 kOsdOrder, &unused);
        if (result < 0 || !keeps_hint() || !decoder::crc_ok(payload) ||
            !frame_readable(payload) || !within_limit() ||
            !sender_time_ok(payload, a.offset)) {
          continue;
        }
        return finish(a);
      }
    }
  }

  hard_errors = -1;
  return std::nullopt;
}

}  // namespace
}  // namespace js8core
