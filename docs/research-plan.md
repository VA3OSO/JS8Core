# js8core-plus research plan

Written 2026-12-14. Every decoder change in js8core-plus, sorted into 11 piles by the job it does. For each change: what it does, its gain and processor cost, its status, the research done, and what was tried around it. Each pile ends with the ideas tried and not built, the ideas left to try, and the open doubts.

The research note `docs/decoder-research-2026-11-18.md` holds the full method and every measurement. This plan points to it by section, line ("L") and source number ([Sxx]) and does not copy it.

## Terms used

- **Gain:** the change in frames decoded on the **89.7 h recording**, against the commit before, in Normal mode and Deep. Frames gained and lost are in brackets. These are the README's "Measured" figures.
- **89.7 h recording:** live JS8 traffic on 7.078 MHz (40 m), recorded on the VPS between 18:43 UTC 2 December and 02:33 UTC 7 December 2026. It covers 115,981 periods, and every build decoded all of it.
- **Processor:** extra processor time from the test that chose the change. The figure is labelled with what it was measured on. The 89.7 h run gives no processor figures, because they were taken on two machines with outside load and cannot be compared.
- **Saved live periods:** live periods (1,040 to 1,441 of them) saved around live misses. They are hard periods, not a fair sample of the band.
- **Lab sets:** computer-made test audio from js8core-plus's own encoder (`scorecard\synth_gen.cpp`, `scorecard\real_gen.cpp`).
- **Normal mode / Deep:** the two decoding settings. **Normal / Fast / Turbo / Slow speed:** the four JS8 speeds.
- **Last try:** ordered statistics decoding. It runs after belief propagation fails.
- **Wrong-frame chances:** last-try results that reach the CRC check. Each one has a 1 in 4,096 chance of being a wrong frame.
- **Status:** unless an entry says otherwise, every change is committed on js8core-plus main and is in the live VPS test. The live test runs `5f7d09f` with callsign hints on, since 15:29:43 UTC 10 Dec. Every change is also in JS8Call Plus 1.0.8, whose decoder is `5f7d09f`.

---

## 1. Working out the message (belief propagation and last try)

### `6a85ca0` Last try (ordered statistics decoding, order 2)
- **What it does:** when belief propagation fails on a signal with 9 or more of its 21 sync tones right, the most reliable bits are fixed and the rest is searched. A result is kept only within an evidence limit and with a passing CRC.
- **Gain:** Normal +3.81% (805 gained, 0 lost). Deep did not exist yet.
- **Processor:** decode time +9% (192 synthetic Normal-speed frames).
- **Research done:** Franke, Somerville and Taylor, QEX 2020 [S1]; Lin and Costello, as cited there.
- **Tried around it:** wider acceptance limits. A ratio limit of 0.08 doubles the wrong-frame chances (69 → 132) for +6 of 800 fading frames. Sync 6-8 gives about 11 times the chances. Not built. (L172-182)
- **Open doubt:** two `KC3TZA/AG HEARTBEAT SNR` frames (-03 and -17) sit in one period 5 Hz apart. Both came from this last try and every later build keeps them, so one cannot be real. Not checked. (S198, L4067)

### `02d757d` Deeper last try (orders 3 and 4, Wu-Hadjicostis preprocessing)
- **What it does:** passes 7 and 8 also try 3 and 4 flipped bits.
- **Gain:** Normal +0.40% (104 gained, 15 lost).
- **Processor:** unchanged (lab: 0.112 → 0.110 s per file).
- **Research done:** [S5] [S10], L136-170. The acceptance limits, not the search depth, hold back most of what it finds.

### `f173817` Last try ordered by 3 damped belief-propagation rounds
- **What it does:** orders the last-try search by 3 rounds of belief propagation (check messages × 0.6) instead of by the raw readings. The order-4 search is skipped then.
- **Gain:** Normal +0.10% (44 gained, 22 lost); Deep +0.11% (44 gained, 20 lost).
- **Processor:** crowded time unchanged (lab).
- **Research done:** Zhang, Yue, Li, Vucetic 2023 [S33]; Fossorier 2001 [S34]. L404-442.
- **Tried around it:** 2-4 rounds at feedback 0.5-1.0 gave 285-288 against 282, which barely matters. Keeping the order-4 search scored 18 times the candidates for about 9 more messages, at +26% Normal and +53% Deep time, so it was skipped. (L424-426)

### `2428ff6` Damping 0.1 in belief propagation
- **What it does:** every decoding message, in both directions, keeps 0.1 of its value from the round before.
- **Gain:** Normal +0.08% (20 gained, 1 lost); Deep +0.07% (18 gained, 3 lost).
- **Processor:** crowded time unchanged in Normal mode; Deep −5% (lab).
- **Research done:** [S23] [S65]-[S71], L1111-1172.
- **Tried around it:** γ 0.3 about even; γ 0.5 loses (L1126). On upstream code `621d6de` it gained +0.00% on the lab sets and was dropped from the pull request [S151].
- **Open doubt:** no published γ exists for a code like JS8's (published best values are 0.35-0.83 on other codes). The 0.1 rests on our own measurement only. (L1143)

### Pile 1: ideas tried, not built
- **Give-up rule at set rounds** [S21]: the failed-check count does not tell which signals will decode. It lost 2 to 20 of 3,432 messages for at most 9% less time.
- **Lower try limit** (60 → 50/40/30): loses 2-4 crowded messages and at 30 still takes 1.26× today's time [S19].
- **Saturated belief propagation** (3 least reliable bits forced, 8 decodes) [S74] [S189]: 0 gained in both modes for +3.2% processor live Normal.
- **CRC bits inside the last try** [S108]: at today's wrong-frame risk it decodes the same (+0.5% to −0.5%).
- **Newer last-try search methods** [S97]: they save time at best; not recommended.

### Pile 1: ideas left to try
- **Busiest-check-first belief propagation** (node-wise residual) [S77]: tested only on a 1,944-bit code; a 2024 study says it loses its advantage on short codes [S74]. (L1266)
- **Faster last-try methods** that skip hopeless guesses [S79]. Time only. (L1268)
- **Early-stop rule retuned for scale 6.0**: might remove Deep's slowdown. Not tested. (L299)
- **ft8mon's gate:** run the last try only when 70 or more of 83 checks pass [S115]. (L1997)
- **Trained-network ordering** (Li and Yu): not tested (L3885).
- **Language model inside the last try** (Yue et al.): 1.5 dB for about 2× time, out of reach on a phone [S116] [S117].

---

## 2. Reading the tones

### `2ea88b2` 3-tone block reading
- **What it does:** builds bit readings from the best match over all 512 three-tone sequences. Used when the other passes fail.
- **Gain:** Normal +0.67% (146 gained, 0 lost).
- **Processor:** decode time +15% (192 synthetic Normal-speed frames).
- **Research done:** Franke, Somerville and Taylor [S1].

### `15d0cd2` 2-tone block reading and the Deep setting
- **What it does:** adds a 2-tone reading and creates Deep. Pass 9 (last try on the 2-tone reading) runs in Deep only.
- **Gain:** Normal −0.04% (2 gained, 10 lost). Deep, new: +0.30% over Normal mode (69 gained, 1 lost).
- **Processor:** crowded band up to 1.4× in Deep (lab: crowded 0.52 / 0.61 / 0.76 s for before / Normal / Deep).
- **Research done:** [S1] [S11]-[S13], L184-237.
- **Tried around it:** pass 9 in Normal mode, on 1,223 saved live periods: +7 / −0 for +1.1% processor, but 1.5× the wrong-frame chances on noise. Kept in Deep only. (S176, L3403)

### `4639d53` Reading scale 6.0 in Deep (Normal mode keeps 2.83)
- **What it does:** sets how strongly Deep trusts the tone readings.
- **Gain:** Normal no change; Deep +0.22% (51 gained, 1 lost).
- **Processor:** Deep crowded time 0.77 → 1.10 s (lab, 1.4×).
- **Research done:** [S1] [S2] [S14]-[S19], L245-310.
- **Tried around it:** values 2.0, 4.25, 4.9, 8, 10 and 12 (L269-278). Scale 6.0 in Normal mode, on saved live periods: +24 / −3 for +32.2% processor; not built (S176, L3401).
- **Open doubt:** the main scaling paper (Saeedi and Banihashemi 2007) was never reached. (L265)

### `4a8ec2a` Iterative demapping (pass 6 retired)
- **What it does:** after every decoding round, the tone readings are rebuilt from what the decoder now believes about each bit.
- **Gain:** Normal +0.27% (65 gained, 3 lost); Deep +0.16% (39 gained, 2 lost).
- **Processor:** crowded time unchanged (lab).
- **Research done:** Valenti-Cheng 2005, Ferrett-Valenti 2017 [S4] [S43] [S44] [S49], L661-718.
- **Tried around it:** keeping pass 6 gave 3,132 messages for +6% time (L684-695).

### `803477b` Bolder spread reading (1.4 Normal mode, 2.5 Deep)
- **What it does:** the spread-aware reading trusted its bits too little. Its weights are now multiplied by 1.4 in Normal mode and by 2.5 in Deep.
- **Gain:** Normal +0.05% (12 gained, 0 lost); Deep +0.07% (20 gained, 3 lost).
- **Processor:** crowded time +3% Normal, +8% Deep (lab).
- **Research done:** [S98] [S107] [S109], L1861-1911.
- **Tried around it:** factor 1.7 in Normal mode, +1.8% for +7%. Factor 2.5 in Normal mode, +2.6% for +11%. Factors 3.0 and 4.0 flatten out (L1876).

### Pile 2: ideas tried, not built
- **Reading scale per bit position** [S107]: the three bits of a tone want the same scale (within 0.1).
- **Per-bit starting belief from real traffic** (as ft8mon does) [S125]: 3.3 predictable bits of 72 per Normal frame, a tenth or less of what the published gains need. Closed, unless the frame-type bits turn out lopsided (they are not saved by `server.py`).
- **Phase-matched reading across the frame** [S173]: +1 frame on 1,040 saved live periods. The phase wanders a median 0.67 rad on strong frames. The patch is kept in `scorecard\live\phase_round.patch`.
- **Phase-coherent reading** [S99]: all three papers are for phase-keyed signals; not recommended.

### Pile 2: ideas left to try
- **Phase followed through the frame** from the decoder's own tone decisions (decision-aided tracking). Not tried. (L3290)
- **Coherent likelihoods** (idea from JS8Core main): main's decoder with this part got 8 of the 12 live frames that only main decoded. Not built in js8core-plus; its wrong frames and processor are not measured. (L3145, L3288)
- **Readings from the signal's own statistics** (ft8mon, Bayes instead of a fixed scale) [S115]. No figures. (L1993)
- **Expectation-maximization levels** with a noise level per sub-block (Torrieri) [S120]: 4 dB with 50 interferers; the gain for JS8 is not known.
- **Static-crash readings** (Mestrah et al.) [S100]: need real recordings with crashes.
- **Hagenauer / joint source-channel papers**: 5 listed, none read yet. (L2018-2024)

---

## 3. Fast fading

### `5ad9bbc` Spread-aware tone reading and pass 11
- **What it does:** when the sync tones show spread, each tone is read with its neighbours and gets a standard decode plus a last try.
- **Gain:** Normal +0.04% (8 gained, 0 lost); Deep +0.03% (6 gained, 0 lost).
- **Processor:** +0.9% crowded time (lab).
- **Research done:** [S41]-[S48], L593-659. On lab fading: Fast 10 Hz 139 → 353 of 800; Turbo 30 Hz 0 → 26 of 400.
- **Tried around it:** with no spread minimum, crowded chances doubled. A first version that ran on every failed candidate was 7% slower. (L621-624)
- **Open doubt:** the Gray-code explanation for why FT8 copes is not proven; the deciding test (Gray-mapped test audio) was not done. (L595)

### `07bdf6f` Wide spread reading (Normal and Slow speed)
- **What it does:** a spread signal is cut out 4 tones wider each side, and each tone is scored from bins up to 2 tones away.
- **Gain:** Normal −0.01% (1 gained, 4 lost); Deep −0.01% (1 gained, 3 lost).
- **Processor:** +0.6% (lab).
- **Research done:** [S1] [S42] [S51] [S56], L742-785.
- **Tried around it:** always on, it loses ordinary messages (3,128 → 3,067). At Fast speed it loses (465 → 401). A reach of 4 is worse than 2. (L752-765)
- **Open doubt:** why bins 2 tones away matter at 10 Hz is not proven. (L752)

### `798e6ce` Fit smoothing and weak-sync rescue
- **What it does:** under heavy spread, the time and frequency fit uses a sync score smoothed across neighbouring tones. A weak-sync signal is kept if the spread reading confirms 7 of its sync tones. Deep retries every failed signal with the smoothed fit.
- **Gain:** Normal +0.03% (6 gained, 0 lost); Deep +0.41% (93 gained, 0 lost).
- **Processor:** Normal mode unchanged; Deep crowded time +59% (lab).
- **Research done:** [S57] [S60] [S61], L885-1007.
- **Tried around it:** gate 0.3 loses 11 ordinary messages. The retry in Normal mode gives +5.7% but about 2.9× the original's time. On saved live periods, the smoothed second attempt in Normal mode gives +19 / −3 for +39.8% processor (S176). Deep keeping the higher sync count of its two fits gives +0.06% for +1.2% processor, with 1 made-up-station frame (S188). None built.
- **Open doubts:** it was built when Slow had a reach of 4, and its Slow behaviour at reach 2 is not measured (L4513). Deep's smoothed fit overwrites the sync count (9 to 6), so some frames miss the retry and hint rounds (L3204).

### `6cadbfb` Deep orders the spread last try with iterative demapping
- **What it does:** in Deep, pass 11's ordering rounds also redo the tone reading, for tones 10 Hz apart or closer.
- **Gain:** no change in either mode.
- **Processor:** Deep crowded +1.2% (lab).
- **Status:** taken out by `ed89e73` (main, 2026-12-14). Built with 0 warnings; unit tests not run. Still in the live test and in JS8Call Plus 1.0.8. (section 40, S209)
- **Research done:** [S4] [S33] [S34] [S50], L720-740.
- **Tried around it:** opening pass 11 to every candidate roughly doubled the noise chances, with 1 wrong frame. Rejected. (L735)

### `3fbf2c3` Wide reading reaches 4 tones at Slow speed
- **What it does:** sets the wide reading's reach so it covers 12.5 Hz each side at Slow, the same as at Normal speed.
- **Gain:** no change in either mode.
- **Processor:** no extra time (lab).
- **Status:** taken out by `ed89e73` (main, 2026-12-14). Still in the live test and in JS8Call Plus 1.0.8. (section 40, S209)
- **Research done:** [S54]-[S57], L787-863.
- **Open doubt:** arithmetic from Q65 predicts a reach of 3 at Slow, but the measured best was 4. Not checked. (L863)

### Pile 3: ideas tried, not built
- **Wide reading factor above 1.0**: at 3.0 the 10 Hz sets lost. (L1863)
- **Fit smoothing at Fast and Turbo**: +2 messages each, not applied. (L940)

### Pile 3: ideas left to try
- **Match the reading to fading speed** (5 classes, LogLab) [S76]: simulated only, +24% to +31% processor. (L1269)
- **30 Hz fading** decodes nothing at Normal and Fast speed. The candidate search misses these signals, no published method exists, and a fix would be our own design. (L783, L1252)
- **Slow time and frequency fit under spread**: still open. (L1248)

### Pile 3: open doubts
- **Upstream PR #10:** the spread stage's last try raises wrong frames on new audio from 0.0011% to 0.0016% of frames shown. A gap of 0.0045 or more refuses both new wrong frames, but costs 10.5% of right last-try answers. Rob's call. (S178, L2882)

---

## 4. Finding signals (start time and candidates)

### `4f21eb5` Candidate start time without the 1.5-step lag, and a second time fit
- **What it does:** candidate start times came out 1.5 coarse steps early; they now count from the true step. After the frequency fit, time is searched again, as WSJT-X does.
- **Gain:** Normal +1.99% (590 gained, 139 lost); Deep +2.09% (614 gained, 137 lost).
- **Processor:** crowded time 2.04× the original (lab, hints off).
- **Research done:** [S73] [S81]-[S83] [S85], L1285-1396.
- **Tried around it:** frequency steps of 0.1 Hz gave no gain. A time window twice as wide gained nothing once the second fit was in. A finer candidate time grid decoded less because of an error in the test copy, and was not retried. (L1294-1352)

### `4e9ecd2` Whole frame read at Normal, Fast and Turbo speeds
- **What it does:** each frame was read only to 12.64 s into the period (Normal speed), so its last sync tones read as silence. It is now read to 2,812 samples.
- **Gain:** Normal +1.30% (405 gained, 104 lost); Deep +1.42% (430 gained, 100 lost).
- **Processor:** no lab set more than 5.1% slower.
- **Research done:** found from 2 live misses (WB7TSQ, IU2SKJ) [S102]-[S105], L1674-1755.
- **Tried around it:** Slow speed was left out: +0.7% messages for 15% to 20% more wrong-frame chances (L37).
- **Open doubts:** why Slow gains almost nothing is not known (L1714). The frame `2 NB AT U BEBINGTON I` (Fast, −40 dB, DT +2.90 s) is not checked (S198, L4069).

### `6bc3bb0` Second start time per frequency, and a leftover pass
- **What it does:** each frequency also offers its best start time at least 1 symbol from the first. One more search runs on the audio left after subtraction, without the last try.
- **Gain:** Normal +0.96% (229 gained, 4 lost); Deep +1.08% (258 gained, 3 lost).
- **Processor:** +13% to +129% per lab file; Deep +105% on the 48 lab sets.
- **Research done:** [S140], L2478-2551.
- **Tried around it (48 lab sets, whole messages; wrong frames as a share of frames shown):**
  - Second start time alone: +0.81% messages, wrong 0.0033%.
  - Leftover pass alone: +0.77%, wrong 0.0091%.
  - Both without the filter: +1.80%, wrong 0.010%.
  - The built version: +1.62%, wrong 0.0033%; before it, 0.0030%. (L2488-2512)
- **Open doubts:** why the wrong start time scores top on fading frames is not checked (L2503). Which pass made 3 new Deep wrong frames is not checked (L2551). It was never tested on fresh seeds before going live (L2539).

### `e515ba6` A wrong-time neighbour no longer clears a real frame
- **What it does:** a neighbouring frequency bin is cleared only when its best start time is within 1 symbol of the candidate taken.
- **Gain:** Normal +0.18% (63 gained, 20 lost); Deep +0.25% (78 gained, 17 lost).
- **Processor:** +4.0% Normal, +6.2% Deep (1,420 saved live periods).
- **Research done:** JS8Call v2.2.0 `syncjs8.f90` read [S180]; own measurement [S181]. L3587-3617.
- **Open doubts:** it loses `WD4U: WW8O ACK` (−4 dB) and `KU4B: KI5ZLP` (L3597). It loses `N3IDR: @HB HEARTBEAT FN10`, and no later build gets it back (S198, L4070).

### Pile 4: ideas tried, not built
- **Re-reading the same audio with small changes** [S73] [S81]: +4.5% in Deep for twice the wrong-frame chances.
- **300-candidate limit** [S136]: never reached (largest 290). Closed.
- **One decode at the period end** instead of 13.64 s [S191]: +0.14% for 0% processor, with results 1.36 s later (saved live periods).
- **Second decode at the period end** [S203], on recorded band audio: Normal +0.38% for +80.7% processor; Deep +0.47% for +84.3%. Fast speed only: Normal +0.38% for +23.0%; Deep +0.37% for +17.3%.
- **Lower sync threshold** (JTDX): lost on a crowded file. (L1954)

### Pile 4: ideas left to try
- **Decode at a known frequency and time** (where the same station decoded the period before or after) [S193]: pool of 44 of 352 missed Normal frames (0.10% of all Normal frames). Not tested.
- **Next frame of a message at the same frequency and start time, no sync check**: needs engine work. JTDX's version gains about 1 dB on FT4. (L2633, L1955)
- **Drift search for Slow speed** (WSPR or LogLab method) [S75] [S170]: js8core-plus loses 24.2% on Slow drift sets. The worst live drift is −4.8 Hz/min, and no real Slow frame was seen live in 12.5 h. Parked. (L3172-3182)
- **Remaining fit ceiling**: at the true frequency and time, +7.7% more would decode (2,262 vs 2,437, lab). (L1314)

---

## 5. Subtraction

### `f1e6ca9` Subtraction window of 3 symbols (Normal, Fast and Slow speed)
- **What it does:** a decoded signal's strength and phase are measured over 3 symbols, not 1,400 samples, before it is removed. Turbo keeps 1,400 samples.
- **Gain:** Normal +0.16% (307 gained, 269 lost); Deep +0.23% (315 gained, 261 lost).
- **Processor:** no trend (lab).
- **Research done:** [S111]-[S113] [S126] [S130], L2062-2176.
- **Tried around it:** a 2-symbol window loses [S134]. A frame-end correction (WSJT-X, WSPR) had no effect, twice. (L2086, L2242)
- **Open doubt:** next to a stronger station, the 3-symbol window misses frames that decode with 1,400 samples (25 of 68, 18 of 65, 16 of 37 clips). `e63f511` takes back part of these. It also added 9 wrong frames, which led to `6012b1e`.

### `e63f511` Re-subtraction with the 1,400-sample window
- **What it does:** after the passes, every frame at −10 dB or stronger is put back and subtracted again with 1,400 samples. Candidates near it are then decoded. Not at Turbo.
- **Gain:** Normal +0.63% (157 gained, 3 lost); Deep +0.61% (154 gained, 3 lost).
- **Processor:** +6.4% Normal, +3.2% Deep (1,223 saved live periods).
- **Research done:** patent summaries (US 8,737,550, US 8,422,955) [S175]; own measurement [S174] [S175]. L3348-3385.
- **Tried around it:** redoing every frame, not only those at −10 dB or stronger: +13.2% / +6.6% processor for the same frames. A first version that retried failed candidates: +37. Neither kept.

### `f28d30c` Subtraction at the nearest sample
- **What it does:** before subtracting, a frame's start is searched to the nearest audio sample instead of the nearest 5 ms.
- **Gain:** Normal +0.59% (211 gained, 67 lost); Deep +0.57% (213 gained, 72 lost).
- **Processor:** +2.3% Normal, +0.9% Deep (1,420 saved live periods).
- **Research done:** own measurement [S182] [S183]. The live misses depended on the period start to the millisecond. L3623-3666.
- **Tried around it:** reading moved by 1/3 of a downsampled sample: +31 / −23, not kept. (L3653)
- **Open doubts:** `KD0MQO: KE2DMC HEARTBEAT SNR -01` at −38 dB is not checked (L4083). `KI4HDU: N0POO HEARTBEAT SNR -06`, found by `f1e6ca9`, is lost here (L4090). 3 gains copy the end of a real frame on another frequency (L3650).

### Pile 5: ideas left to try
- **Order of subtraction** (lead 10) [S73] [S79]: one example only, no measurement. (L1271)
- **Skip a subtraction that does not lower the decoded signal's power** (JS8Call-improved `691bdb4`). Not tested in js8core-plus. (L1458)
- **ft8mon:** refit frequency and time before subtracting, and subtract the last period's decodes first [S115]. (L1995-1996)

---

## 6. Second tries for damaged signals

### `3b929d4` Local-noise retry
- **What it does:** a frame that fails every pass with 14 or more sync matches is decoded once more, with each symbol's readings divided by the noise around it.
- **Gain:** Normal +0.62% (151 gained, 4 lost); Deep +0.43% (106 gained, 2 lost).
- **Processor:** crowded time −2% to +13% (lab, hints off). With hints on, the retry runs every hint try twice: +47% to +83% on crowded sets. (L2947)
- **Research done:** [S115] [S120] [S153] [S154]; JS8Call-improved v3.0.3's per-symbol noise scale read for the idea. L2921-2946.
- **Tried around it:** rules tested on 1,045 saved live periods. Ungated, +43 / −0, but on the lab sets wrong frames rose from 0.0023% to 0.0030% of frames shown (the built version: 0.0025%). Gate 16+: +19. No last try: +8. (L2923-2939)
- **Skip hint tries inside the retry** [S194]: Normal −0.12% for −3.3% processor. Not built; Rob does not give up frames for 3% less processor.

### `7ced39b` Noise level per tone
- **What it does:** after the passes, a frame that failed with 9 or more sync matches is tried once more, with each tone scored against its own noise and bursts weighted down.
- **Gain:** Normal +0.13% (32 gained, 0 lost); Deep +0.11% (26 gained, 0 lost).
- **Processor:** within run-to-run variation (1,040 saved live periods).
- **Research done:** Torrieri 2008, Li 2018, Souryal 2005, Lee 1984, WSJT-X `bmetd` [S120] [S168] [S171]. Idea from JS8Core's adaptive whitening; own code. L3151-3221.
- **Tried around it:** run inside the passes, it lost 2 strong frames under a weak one subtracted too early. (L3194)
- **Not tested:** with callsign hints on; Fast, Turbo and Slow lab sets in Deep. (L3223)

### `26fbc4d` part: Dead-start retry
- **What it does:** a frame that fails every try is tried once more, with each symbol weighted by local signal strength, so a late start or early end counts for little. It needs 24 or more live data symbols.
- **Gain:** measured inside `26fbc4d`, see the open doubt under "Across all piles". Own test: Normal +0.26% for +2.7% processor, Deep +0.14% for +1.4% (1,420 saved live periods, 0 lost).
- **Research done:** Viterbi ratio threshold test (summaries only); nothing found for soft-decision LDPC or late-started frames [S186] [S190].
- **Tried around it:**
  - A yes/no "dead symbol" rule finds half the dead symbols but marks 2,812 live ones.
  - With hints: Normal +0.51%, Deep +0.30%, but 2 gains name unseen callsigns and 1 made-up station frame.
  - With hints from 30 live symbols: Normal +0.39% for +6.5%, Deep +0.20% for +4.7%.
  - Not built with hints. (S186, S188)
- **Open doubt:** its only Normal gain on the recorded audio, `KC3TZA/AG HEARTBEAT SNR -15`, looks like a copy of the real −12 frame. (S198, L4068)

### Pile 6: ideas tried, not built
- **Combining a failed frame with a failed repeat** across periods (v3.0.3's soft combiner idea) [S189]: never produced a frame.
- **Noise level per stretch of frame** [S141]: closed at 9 frames, reopened for section 17.

### Pile 6: ideas left to try
- **A decoder that finds the dead part of a frame itself**: told the dead symbols, Normal decodes 10 of 38 misses and Deep 22 (Deep today 12). Gain, processor and wrong frames not known. (S184, S185, L3760)
- **Adaptive whitening** (JS8Core main): with only that part switched on, main got 10 of the 12 live frames that only main decoded. js8core-plus `d049bdf` got 0 of them. `7ced39b` is js8core-plus's own version of the idea. (S167, L3122-3157)
- **A gate between 14 and 16 sync** for the local-noise retry. (L2950)
- **Erasure tests for coded MFSK** (Baum-Pursley, Yang-Hanzo): known from summaries only. (L2919)

---

## 7. Callsign guessing

### `b85d0af` Callsign hints
- **What it does:** a weak directed frame that fails every pass is tried again with its callsigns assumed: to the operator's own callsign, or from a station heard in the last 10 minutes.
- **Gain:** Normal +1.95% (431 gained, 0 lost).
- **Processor:** about 0.25 s per 15 s period (test PC). Crowded Normal band: 40% of one core with hints on against 6.0% with hints off (README costs table, `f28d30c`).
- **Open doubt:** `CallsignHints::note` takes the type-2 (CompoundDirected) slot as a heard sender, but that slot holds the to-station. Found, not changed. (L3529)

### `d049bdf` Answered-station hint
- **What it does:** each decoded heartbeat reply names the station being answered. Failed frames with 9 or more sync matches are tried once more with the hint `anyone to <answered station>, HEARTBEAT SNR`. Normal mode uses belief propagation only; Deep adds the last try.
- **Gain:** Normal +0.89% (217 gained, 4 lost); Deep +1.60% (391 gained, 6 lost).
- **Processor:** no difference beyond run-to-run spread in Normal mode (1,441 saved live periods).
- **Research done:** [S106] [S162], L2958-3042.
- **Tried around it:** the full variant (with last try) in Normal mode gave +5.6%, but 776 wrong-frame chances and 2 wrong frames from made-up stations. Kept for Deep. (S162, S176)
- **Not tested:** the answered station learned from an earlier period (56% of on-air replies); compound callsigns; fading, drift and crowded audio. (L3020-3027)

### `26fbc4d` part: SNR never guessed (reply hint round)
- **What it does:** each heard station is tried as the sender of a reply to each answered station. The SNR and CRC are decoded from the audio, not taken from a list.
- **Gain (own test, recorded band audio, 4,377 periods):** Normal +0.09% for +0.6% processor; Deep 0.00% for −0.2%.
- **Research done:** [S201], L4240-4260.
- **Tried around it:** starting at 7 sync matches instead of 9 cost +15.3% processor for the same frames.

### `26fbc4d` part: 32 heard stations (was 16)
- **Gain (own test, recorded band audio):** Normal +0.66% for +4.5% processor; Deep +0.37% for +5.3%; 0 lost.
- **Research done:** [S201]. The live log shows a median of 19 stations in 10 minutes, and 63% of periods had more than 16. Over 60 minutes the median is 48 and the most is 60. (L1778)
- **Not measured:** a crowded band.

### Pile 7: ideas tried, not built
- **Heartbeat and CQ hints**, one per heard station [S84]: those frames +26% to +54%, 0 wrong, but crowded time +10% to +38%.

### Pile 7: ideas left to try
- **A heard list longer than 32**: the 60-minute median is 48 stations. Not tested.
- **Frequency and time per heard station** passed to the decoder: needs engine work. (L1835)

---

## 8. Heartbeat matching (whole frames)

### `baf982b` Whole-message matching of heartbeat replies
- **What it does:** once a period has a decoded heartbeat reply, every reply a heard station could send to the answered station is built as a whole frame. Failed frames with 7 or more sync matches are scored against the list.
- **Gain:** Normal +1.19% (288 gained, 2 lost); Deep +0.92% (227 gained, 1 lost).
- **Processor:** +5.2% Normal, +3.0% Deep (1,040 saved live periods).
- **Research done:** WSJT-X a7 / a8, mfsk-core, JTDX [S93] [S106] [S169] [S172]. The match rule gave 0 false matches on 50,000 unlisted replies. L3225-3260.
- **Tried around it:** WSJT-X's ratio of 1.3 gave 24 false matches on 50,000; 1.5 was chosen. (L1826)

### `928b364` Heartbeat matching (heartbeat list)
- **What it does:** the engine keeps every heartbeat frame it decodes (at most 150). A weak signal that fails every pass is scored against each one as a whole frame.
- **Gain:** Normal +1.21% (301 gained, 2 lost); Deep +1.08% (274 gained, 3 lost).
- **Processor:** +1.1% Normal, +0.2% Deep (1,420 saved live periods).
- **Research done:** [S196] [S197], L4012-4057.

### `26fbc4d` part: Heartbeat memory 1 hour (was 24 hours)
- **Gain (own test, 5.2 h recording):** Normal 0.00%, Deep 0.00%, no processor change.
- **Why:** a remembered heartbeat carries its grid, and one live station changed grid 6.5 hours apart. [S202]
- **Open doubt:** a 5.2 h recording cannot show frames that need a heartbeat heard more than 5 h earlier. (L4262-4275)

### Pile 8: ideas tried, not built
- **Heartbeat-list senders in the reply hint round** [S200]: Normal 0.00% for +1.1% processor, Deep 0.00% for +0.5%. A first test guessed the SNR and does not count.
- **Known frequency and time tries for listed replies** (lab): +78%, not built. (L1830)

### Pile 8: ideas left to try
- **CQ frames in the same list**: 1.4% of Normal frames. (L4033)
- **Other message kinds on the list** (SNR reports, RR). (L3260)
- **Frames heard before, beyond heartbeat replies** [S192]: 34 of 44,519 Normal frames (0.08%) were missed and heard within 24 h.
- **Whole-waveform matching** for repeated heartbeats and CQs (WSJT-X a8); 63% are repeats. (L3113)
- **Heartbeat memory 1 hour against 24 hours on the 89.7 h recording**, where heartbeats heard more than 5 h earlier can show.

### Pile 8: open doubts
- There is no time check for heartbeats from plain callsigns. (L4072)
- Fast-speed matches start about 3 s late. Rob says VE3VCG is real; LA8UU is not checked. `KL7UT: @HB HEARTBEAT DN35` (DT −3.23 s) and `9A3SWO: @HB HEARTBEAT JN76` (−32 dB) are doubted. (L4071-4090)
- False-match limits were tested only up to 64 senders × 3 answered stations; about 166 senders are not tested. (L4232)

---

## 9. Limits on guessing

### `62168de` A callsign heard cannot be guessed as a different callsign
- **What it does:** a hint keeps a heard callsign exactly as heard (no added or dropped "/P"). A guessed frame must land within 1 s of that station's last time.
- **Gain:** Normal +0.02% (16 gained, 10 lost); Deep +0.03% (15 gained, 8 lost).
- **Processor:** +0.6% (1,223 saved live periods, measured at the 0.5 s version). Stroked callsigns +0.3%; worst case +44% with 16 stroked calls every period.
- **Research done:** started from a user's report in JS8Call Plus 1.0.1 (`VA3OSO/P` at −60 dB) [S177], L3417-3527.
- **Tried around it:** a 0.5 s check lost 3 real frames, so it was changed to 1 s. A time check moved by the period's own shift failed. (L3470-3473)
- **Open doubts:** a made-up callsign passes inside the time check when it sits on a real station whose call differs only in the first letter (L3461). 2 live wrong frames from `d049bdf` were not replayed through it (L3544).

### `aaa8985` No guessing above 2,500 Hz
- **What it does:** callsign hints, answered-station hints, heartbeat-reply hints and the heartbeat list run only at or below 2,500 Hz.
- **Gain:** 0.00% for 0.00% processor on the live test and the recording, both of which search only to 2,500 Hz. In JS8Call Plus (0 to 5,000 Hz) it is not measured.
- **Research done:** JS8Call Plus issue #3; lab check: below 2,500 Hz 92 → 92 right, above it 49 guessed frames stopped, 0 wrong [S207]. L4433-4466.
- **Open doubt:** guessed −60 dB frames below 2,500 Hz are not covered: K7ETC at 330 Hz, and 10 live −60 dB frames, 8 of them from the heartbeat list. (L4453)

### `5f7d09f` Speed rule: a station is guessed only at a speed it was heard at
- **What it does:** heard-station hints, stroked-callsign hints, heartbeat-reply hints and the heartbeat list guess a sender only at a speed that station was heard at.
- **Gain:** not measured before going live. The live run since 15:29:43 UTC 10 Dec is its first measurement. (S208)
- **Research done:** live log: 79 of 22,717 frames (0.35%) from a station heard in the hour before came at a new speed. 10 of the 12 guessed −60 dB frames that no other decoder got were heartbeats at Fast or Turbo from stations heard only at Normal.

### Pile 9: ideas left to try
- **Measure the speed rule** on the 89.7 h recording, as for the other changes.

---

## 10. Blocking wrong messages

### `e186de1` and `7231c03` Runner-up check (Forney's rule), Deep then Normal mode
- **What it does:** a last-try answer must beat the second-best answer by 0.2% of the evidence.
- **Gain:** Normal −0.19% (0 gained, 42 lost); Deep −0.21% (0 gained, 48 lost).
- **Processor:** busy band slightly faster (lab: Deep 1.15 → 1.12 s, Normal 0.64 → 0.62 s).
- **Research done:** [S25]-[S30], L343-401. On the lab sets, 41-42% fewer wrong-frame chances for 1.6% fewer messages.

### `a962669` Runner-up gap 0.0025
- **Gain:** Normal −0.04% (0 gained, 9 lost); Deep −0.05% (0 gained, 11 lost).
- **Research done:** [S26] [S27] [S36], L444-458.
- **Open doubt:** Sauter cautions that gap tests lose benefit when the channel picture is off; on-air behaviour is not known. (L458)

### `6012b1e` Near-frame rule (removed by `e32cb68`)
- **What it did:** refused a last-try result where a frame with different text was already decoded within 3 Hz and 0.05 s.
- **Gain when added:** Normal −0.03% (0 gained, 6 lost); Deep −0.02% (1 gained, 6 lost). On the 48 lab sets it cut wrong frames from 0.0053% to 0.0030% of frames shown, with no right frame lost.
- **Removed by `e32cb68`:** Normal +0.14% (36 gained, 2 lost); Deep +0.17% (44 gained, 0 lost). Processor +0.6% / +0.2% in one run, not checked against run-to-run variation.
- **Why removed:** it was tuned on lab sets only and refused real heartbeat replies sent on top of another reply. [S199], L4129-4164
- **Left over:** `kLastTryNearHz` (3 Hz) is still used by the re-subtraction skip, under the old rule's name. (L4366)

### `149b046` Unreadable frames refused
- **What it does:** a frame that passes the CRC is refused when no unpacker reads it.
- **Gain:** Normal +0.00% (1 gained, 1 lost); Deep −0.01% (1 gained, 3 lost).
- **Research done:** [S142]-[S144]. On the 48 lab sets, wrong frames went from 0.0033% to 0.0023% of frames shown in Normal mode, and from 0.0062% to 0.0030% in Deep (L2601).
- **Open doubt:** checked at every pass, it loses right frames on random-text audio (Slow crowded 841 → 724). Checking last-try answers only would lose none; the upstream pull request does that. (L2774)

### Pile 10: ideas tried, not built
- **Other checks** (hard errors, sync and SNR, frame format): too little effect. (L375-386)
- **9 sync tones for Normal's 3-tone last try**: +0.4% for +9.9% wrong-frame chances; the rule stays at 10. [S37]-[S39]
- **Likely-text score**: random chat frames score like real ones. Closed. (L2592)
- **Callsign check**: fails 44 real live frames. (L2594)

### Pile 10: ideas left to try
- **Phase check against wrong decodes** (LogLab) [S76]: fast fading may scramble the phase. (L1265)
- **Mark unsure decodes with "?"** instead of dropping them [S78]: needs an output field and app support. (L1272)
- **Content checks on doubtful decodes only** (JTDX: weaker than −20.5 dB or hinted). (L1956)
- **Wrong-frame rate on real on-air audio**: still open. (L1249)

### Pile 10: open doubts
- On fresh lab sets Deep gives 3.8× Normal mode's wrong frames, and which passes accept them is not checked. (L2219)
- The N0AAS Fast frames at 380-395 Hz show −30 to −60 dB, and the SNR figure may be wrong there. `KC3TZA/AG ... -15` at 379 Hz may be a misreading of N0AAS. (L4074, L4078)

---

## 11. Tidying (same frames, faster or cleaner code)

### `02e9174` Faster last-try scoring
- **Gain:** no change. Identical output on 15 sets.
- **Processor:** crowded Fast 2.00 → 1.55× the original; crowded Normal speed 2.64 → 1.95× (lab). [S32]

### `d87fe38` Deep's retry skips a fit that repeats the first attempt
- **Gain:** no change.
- **Processor:** Deep crowded −14% at Normal speed, −11% at Slow (lab). [S63]

### `2c6f353` `attempt_decode` split into named steps
- **Gain:** 0.00% for 0% processor (5,602 recorded periods, every frame the same). [S204]

### 10 'Spaghetti code' fixes (`f70bfef`, `59e3f40`, `513535a`, `433341f`, `d9acec3`, `db70930`, `ffe2dcd`, `cbfdee0`, `23921b1`, `3adaa72`)
- **Gain:** 0.00%. Every frame is the same on 5,602 recorded periods.
- **Processor:** first seven fixes +0.1% Normal, +0.2% Deep; second batch +0.5% Normal, +0.6% Deep (one run each). [S205] [S206]

### Pile 11: left, Rob's call
- `ChannelDecoder` is one class with 40+ member functions.
- The nine `legacy/*.hpp` files form one translation unit.
- Long comments carry test results.
- There are no per-function tests.
- The engine's `start` (116 lines) and `render_tx_audio` (130 lines) are long.
- `varicode_support.cpp` has 2 unused-function warnings.
- Frame-layout numbers (7, 29, 36, 43) appear bare in the code.
- JS8Call Plus has unused files, and js8core-plus has 7. (L4365-4431)
- The README improvement tables still list `6cadbfb` and `3fbf2c3`, which `ed89e73` took out.

---

## Gears (processor settings)

Built 2026-12-16, not committed (note section 41, S210). `DecodeParams::gear`, `Js8Engine::set_decoder_gear`, `--gear` in the test program. Gear 1 is every part on.

- **Gear 2:** off: the leftover pass, the bolder spread reading, the wide spread reading, and in Deep the smoothed second attempt, reading scale 6.0 and the 2-tone last try.
- **Gear 3:** as gear 2, plus the callsign hints and the reply hint round off.

Check on 30 busy minutes of the recording (660 periods; not the measurement):

| Gear | Normal: frames | Normal: processor | Deep: frames | Deep: processor |
|---|---|---|---|---|
| 1 | 414, same as today | -0.7% | 416, same as today | -0.2% |
| 2 | -0.24% (1 lost) | -37.4% | -0.72% (3 lost) | -62.4% |
| 3 | -1.21% (5 lost) | -45.8% | -1.68% (7 lost) | -67.3% |

- **Left to do:** measure each gear on the 89.7 h recording.
- **Not built:** a gear setting in JS8Call Plus.

---

## Across all piles

- **`26fbc4d` loses on the 89.7 h recording:** Normal −0.79% (166 gained, 364 lost), Deep −0.65% (133 gained, 298 lost). Each of its four parts gained or broke even in its own test. The test program's inputs also changed at this build (32 heard calls, heartbeats kept 1 hour). Which part, or the input change, loses the frames is not traced.
- **The 89.7 h results are not in the research note yet:** 99 runs, 0 errors; `3adaa72` against the original: Normal +17.54%, Deep +19.27%.
- **All offline test audio comes from js8core-plus's own encoder**, so the lab tests are not independent. Open, Rob: later.
- **The recorded-audio measurement decodes whole periods**, not up to the engine's 13.64 s decode point. It reads 2 more Normal frames than the engine (1,065 vs 1,063). (L4281)
- **Engine period start:** the engine re-aligns to UTC only when a stamp is more than 250 ms late. After one early stamp, a later audio gap shifts every period (0.9 s on one live station). No fix is recorded. (L2123-2138)
- **Not measured:** phone speed, Raspberry Pi, Deep with callsign hints on, and hint lists shorter than 17 calls. (L3830)
- **Doubtful frames list** in note section 29 (S198): Rob asked to look at it later.
