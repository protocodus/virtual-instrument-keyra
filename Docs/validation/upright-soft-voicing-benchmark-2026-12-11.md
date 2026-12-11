# Recording benchmark: candidate 3.3.0 against shipping 3.2.0

Every train and dev note of `Tools/corpus/split-helsinki-2026-10-28.json` scored by `Tools/benchmark_recordings.py` (metric definitions in its docstring; lower is better). Train recordings calibrated the candidate; dev recordings were never fitted. The first tables retain each run's independently filtered means; use the paired section for changes on the same observations.

## shipping 3.2.0

| cases | partial_db | tuning_cents | decay_db_s | attack_db | early_db | sustain_db | noise_db | ild_db | icc | envelope_db | rise_ms | level_db |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| train (137) | 7.45 | 2.64 | 4.37 | 6.92 | 8.36 | 9.62 | 8.89 | 6.87 | 0.22 | 4.08 | 12.27 | 3.53 |
| dev (21) | 7.19 | 2.44 | 5.11 | 7.71 | 8.81 | 9.33 | 7.61 | 6.98 | 0.25 | 5.12 | 8.14 | 2.81 |
| train / bass A0-B2 (30) | 10.27 | 4.12 | 4.56 | 7.32 | 8.10 | 8.65 | 11.16 | 7.49 | 0.21 | 3.07 | 14.27 | 3.61 |
| train / middle C3-B5 (69) | 7.75 | 2.56 | 4.02 | 6.63 | 7.97 | 8.32 | 8.54 | 6.74 | 0.17 | 3.88 | 16.05 | 3.64 |
| train / treble C6-C8 (38) | 4.68 | 1.61 | 4.89 | 7.14 | 9.28 | 12.82 | 7.94 | 6.61 | 0.32 | 5.25 | 3.84 | 3.28 |
| dev / bass A0-B2 (5) | 9.08 | 2.18 | 2.49 | 9.66 | 10.66 | 8.31 | 7.42 | 4.83 | 0.27 | 2.63 | 7.22 | 3.47 |
| dev / middle C3-B5 (11) | 7.06 | 1.82 | 4.26 | 6.43 | 7.62 | 8.29 | 7.15 | 8.65 | 0.22 | 4.97 | 10.96 | 2.91 |
| dev / treble C6-C8 (5) | 5.57 | 4.06 | 9.59 | 8.57 | 9.59 | 12.62 | 8.77 | 5.45 | 0.29 | 7.94 | 2.86 | 1.92 |

## candidate 3.3.0

| cases | partial_db | tuning_cents | decay_db_s | attack_db | early_db | sustain_db | noise_db | ild_db | icc | envelope_db | rise_ms | level_db |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| train (137) | 7.45 | 2.64 | 4.37 | 6.91 | 8.36 | 9.61 | 8.91 | 6.87 | 0.22 | 4.08 | 12.13 | 3.53 |
| dev (21) | 7.19 | 2.44 | 5.11 | 7.72 | 8.81 | 9.32 | 7.59 | 6.97 | 0.25 | 5.12 | 8.14 | 2.83 |
| train / bass A0-B2 (30) | 10.27 | 4.12 | 4.56 | 7.29 | 8.10 | 8.65 | 11.25 | 7.50 | 0.21 | 3.07 | 14.28 | 3.56 |
| train / middle C3-B5 (69) | 7.75 | 2.56 | 4.02 | 6.63 | 7.97 | 8.32 | 8.55 | 6.74 | 0.17 | 3.88 | 15.76 | 3.67 |
| train / treble C6-C8 (38) | 4.67 | 1.61 | 4.89 | 7.13 | 9.26 | 12.81 | 7.93 | 6.61 | 0.32 | 5.25 | 3.84 | 3.24 |
| dev / bass A0-B2 (5) | 9.08 | 2.18 | 2.49 | 9.67 | 10.66 | 8.31 | 7.33 | 4.83 | 0.27 | 2.63 | 7.21 | 3.42 |
| dev / middle C3-B5 (11) | 7.07 | 1.82 | 4.26 | 6.45 | 7.62 | 8.29 | 7.15 | 8.64 | 0.22 | 4.97 | 10.96 | 2.96 |
| dev / treble C6-C8 (5) | 5.57 | 4.06 | 9.59 | 8.57 | 9.59 | 12.62 | 8.77 | 5.45 | 0.29 | 7.94 | 2.86 | 1.96 |

## Independent-sample regressions (legacy)

Every note and role where candidate 3.3.0 is worse than shipping 3.2.0 by more than the tolerance (partial_db 0.5, tuning_cents 0.5, decay_db_s 1, attack_db 0.5, early_db 0.5, sustain_db 0.5, noise_db 0.5, ild_db 0.5, icc 0.02, envelope_db 0.5, rise_ms 1, level_db 0.5), largest first.

| note | role | metric | shipping 3.2.0 | candidate 3.3.0 |
|---|---|---|---|---|
| 50 | train | noise_db | 8.60 | 9.54 |
| 58 | train | level_db | 1.92 | 2.50 |
| 36 | train | noise_db | 9.93 | 10.44 |

## Paired changes

Only observations measurable in both runs contribute to each metric. Both level errors use the baseline full-case median gain (13.7041 dB). Lower errors are better; no metric tolerance changed.

| role | metric | paired n | baseline | candidate | change | baseline only | candidate only | neither |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| dev | partial_db | 21 | 7.1868 | 7.1877 | 0.0009 | 0 | 0 | 0 |
| dev | tuning_cents | 21 | 2.4402 | 2.4401 | -0.0000 | 0 | 0 | 0 |
| dev | decay_db_s | 21 | 5.1090 | 5.1080 | -0.0009 | 0 | 0 | 0 |
| dev | attack_db | 21 | 7.7073 | 7.7210 | 0.0137 | 0 | 0 | 0 |
| dev | early_db | 21 | 8.8136 | 8.8116 | -0.0020 | 0 | 0 | 0 |
| dev | sustain_db | 21 | 9.3251 | 9.3246 | -0.0004 | 0 | 0 | 0 |
| dev | noise_db | 20 | 7.6092 | 7.5929 | -0.0163 | 0 | 0 | 1 |
| dev | ild_db | 21 | 6.9790 | 6.9728 | -0.0061 | 0 | 0 | 0 |
| dev | icc | 21 | 0.2494 | 0.2495 | 0.0001 | 0 | 0 | 0 |
| dev | envelope_db | 21 | 5.1181 | 5.1182 | 0.0001 | 0 | 0 | 0 |
| dev | rise_ms | 21 | 8.1419 | 8.1389 | -0.0030 | 0 | 0 | 0 |
| dev | level_db | 21 | 2.8090 | 2.8273 | 0.0183 | 0 | 0 | 0 |
| train | partial_db | 137 | 7.4478 | 7.4456 | -0.0022 | 0 | 0 | 0 |
| train | tuning_cents | 137 | 2.6365 | 2.6380 | 0.0014 | 0 | 0 | 0 |
| train | decay_db_s | 135 | 4.3729 | 4.3739 | 0.0010 | 0 | 0 | 2 |
| train | attack_db | 137 | 6.9204 | 6.9133 | -0.0070 | 0 | 0 | 0 |
| train | early_db | 137 | 8.3628 | 8.3575 | -0.0053 | 0 | 0 | 0 |
| train | sustain_db | 136 | 9.6151 | 9.6145 | -0.0007 | 0 | 0 | 1 |
| train | noise_db | 131 | 8.8861 | 8.9078 | 0.0217 | 0 | 0 | 6 |
| train | ild_db | 135 | 6.8739 | 6.8731 | -0.0008 | 0 | 0 | 2 |
| train | icc | 135 | 0.2216 | 0.2217 | 0.0001 | 0 | 0 | 2 |
| train | envelope_db | 137 | 4.0822 | 4.0829 | 0.0007 | 0 | 0 | 0 |
| train | rise_ms | 137 | 12.2710 | 12.1273 | -0.1437 | 0 | 0 | 0 |
| train | level_db | 137 | 3.5343 | 3.5300 | -0.0043 | 0 | 0 | 0 |

### Paired note regressions

| note | role | metric | paired n | baseline | candidate | change |
|---|---|---|---:|---:|---:|---:|
| 50 | train | noise_db | 3 | 8.6015 | 9.5397 | 0.9381 |
| 58 | train | level_db | 4 | 1.9237 | 2.5160 | 0.5923 |
| 48 | train | level_db | 5 | 5.7317 | 6.2428 | 0.5112 |
| 36 | train | noise_db | 4 | 9.9293 | 10.4367 | 0.5074 |

### Metric availability changes

Gaining or losing a score is not an error delta. Every changed observation is listed; lost coverage is not silently treated as improvement.

None.
