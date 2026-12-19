# Recording benchmark for 3.7.0 against 3.6.0

`Tools/benchmark_recordings.py` scored the train and dev cases from `Tools/corpus/split-2026-10-27.json`. The split labels describe the corpus. They do not establish which recordings informed the model. The first tables show independently filtered means. Compare the same observations in the paired section. Lower errors are better.

## 3.6.0

| cases | partial_db | tuning_cents | decay_db_s | attack_db | early_db | sustain_db | noise_db | ild_db | icc | envelope_db | rise_ms | level_db |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| train (276) | 9.31 | 1.95 | 3.94 | 6.94 | 7.60 | 9.14 | 9.37 | 4.97 | 0.21 | 3.60 | 11.39 | 3.88 |
| dev (156) | 9.40 | 2.20 | 3.87 | 6.71 | 7.25 | 8.52 | 9.22 | 5.32 | 0.20 | 3.72 | 11.03 | 3.83 |
| train / bass A0-B2 (84) | 11.70 | 3.09 | 2.80 | 7.27 | 7.15 | 7.64 | 12.46 | 4.80 | 0.22 | 3.24 | 23.13 | 5.40 |
| train / middle C3-B5 (108) | 9.25 | 1.10 | 3.91 | 5.94 | 7.22 | 7.95 | 7.87 | 6.19 | 0.21 | 3.58 | 7.17 | 3.47 |
| train / treble C6-C8 (84) | 6.98 | 1.91 | 5.18 | 7.90 | 8.52 | 12.19 | 8.20 | 3.45 | 0.19 | 4.00 | 5.08 | 2.89 |
| dev / bass A0-B2 (44) | 12.16 | 3.99 | 2.68 | 7.22 | 7.06 | 7.19 | 11.98 | 4.35 | 0.21 | 2.78 | 23.92 | 5.51 |
| dev / middle C3-B5 (68) | 9.55 | 1.14 | 3.84 | 6.02 | 6.97 | 7.90 | 8.59 | 7.75 | 0.17 | 3.89 | 6.79 | 3.67 |
| dev / treble C6-C8 (44) | 6.42 | 2.03 | 5.13 | 7.27 | 7.86 | 10.81 | 7.42 | 2.39 | 0.22 | 4.42 | 4.70 | 2.39 |

## 3.7.0

| cases | partial_db | tuning_cents | decay_db_s | attack_db | early_db | sustain_db | noise_db | ild_db | icc | envelope_db | rise_ms | level_db |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| train (276) | 9.03 | 1.95 | 3.97 | 6.98 | 7.47 | 8.98 | 9.35 | 4.97 | 0.21 | 3.59 | 11.56 | 3.94 |
| dev (156) | 9.14 | 2.20 | 3.84 | 6.74 | 7.13 | 8.40 | 9.09 | 5.32 | 0.20 | 3.71 | 10.77 | 3.81 |
| train / bass A0-B2 (84) | 11.52 | 3.08 | 2.79 | 7.33 | 7.11 | 7.55 | 12.38 | 4.81 | 0.22 | 3.24 | 23.70 | 5.33 |
| train / middle C3-B5 (108) | 8.88 | 1.10 | 3.92 | 5.89 | 7.09 | 7.83 | 7.87 | 6.19 | 0.21 | 3.57 | 7.10 | 3.54 |
| train / treble C6-C8 (84) | 6.72 | 1.92 | 5.31 | 8.02 | 8.33 | 11.90 | 8.21 | 3.44 | 0.19 | 3.98 | 5.17 | 3.06 |
| dev / bass A0-B2 (44) | 11.96 | 4.01 | 2.68 | 7.22 | 7.01 | 7.12 | 11.58 | 4.35 | 0.21 | 2.77 | 23.01 | 5.45 |
| dev / middle C3-B5 (68) | 9.17 | 1.15 | 3.82 | 5.97 | 6.84 | 7.75 | 8.54 | 7.76 | 0.17 | 3.88 | 6.85 | 3.75 |
| dev / treble C6-C8 (44) | 6.29 | 2.02 | 5.07 | 7.45 | 7.70 | 10.67 | 7.44 | 2.39 | 0.22 | 4.39 | 4.59 | 2.28 |

## Independent-sample regressions (legacy)

Every note and role where 3.7.0 is worse than 3.6.0 by more than the tolerance (partial_db 0.5, tuning_cents 0.5, decay_db_s 1, attack_db 0.5, early_db 0.5, sustain_db 0.5, noise_db 0.5, ild_db 0.5, icc 0.02, envelope_db 0.5, rise_ms 1, level_db 0.5), largest first.

| note | role | metric | 3.6.0 | 3.7.0 |
|---|---|---|---|---|
| 21 | train | rise_ms | 31.81 | 33.56 |
| 105 | dev | attack_db | 7.78 | 8.59 |
| 105 | train | attack_db | 7.67 | 8.42 |
| 105 | train | noise_db | 7.32 | 7.89 |
| 105 | dev | noise_db | 7.37 | 7.93 |
| 24 | train | rise_ms | 37.07 | 38.18 |
| 36 | train | rise_ms | 14.03 | 15.08 |
| 108 | train | level_db | 3.82 | 4.32 |

## Paired changes

Only observations measurable in both runs contribute to each metric. Both level errors use the baseline full-case median gain (26.2726 dB). All metric tolerances are unchanged.

| role | metric | paired n | baseline | candidate | change | baseline only | candidate only | neither |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| dev | partial_db | 156 | 9.4035 | 9.1445 | -0.2590 | 0 | 0 | 0 |
| dev | tuning_cents | 156 | 2.1961 | 2.1993 | 0.0032 | 0 | 0 | 0 |
| dev | decay_db_s | 155 | 3.8676 | 3.8414 | -0.0262 | 0 | 0 | 1 |
| dev | attack_db | 156 | 6.7117 | 6.7397 | 0.0280 | 0 | 0 | 0 |
| dev | early_db | 156 | 7.2463 | 7.1307 | -0.1156 | 0 | 0 | 0 |
| dev | sustain_db | 156 | 8.5215 | 8.3961 | -0.1253 | 0 | 0 | 0 |
| dev | noise_db | 156 | 9.2156 | 9.0871 | -0.1285 | 0 | 0 | 0 |
| dev | ild_db | 154 | 5.3197 | 5.3217 | 0.0020 | 0 | 0 | 2 |
| dev | icc | 154 | 0.1955 | 0.1958 | 0.0003 | 0 | 0 | 2 |
| dev | envelope_db | 156 | 3.7243 | 3.7126 | -0.0117 | 0 | 0 | 0 |
| dev | rise_ms | 156 | 11.0338 | 10.7698 | -0.2640 | 0 | 0 | 0 |
| dev | level_db | 156 | 3.8288 | 3.8204 | -0.0084 | 0 | 0 | 0 |
| train | partial_db | 276 | 9.3072 | 9.0252 | -0.2819 | 0 | 0 | 0 |
| train | tuning_cents | 276 | 1.9530 | 1.9529 | -0.0001 | 0 | 0 | 0 |
| train | decay_db_s | 271 | 3.9398 | 3.9737 | 0.0340 | 0 | 0 | 5 |
| train | attack_db | 276 | 6.9423 | 6.9767 | 0.0345 | 0 | 0 | 0 |
| train | early_db | 276 | 7.5960 | 7.4743 | -0.1217 | 0 | 0 | 0 |
| train | sustain_db | 276 | 9.1449 | 8.9823 | -0.1625 | 0 | 0 | 0 |
| train | noise_db | 276 | 9.3678 | 9.3478 | -0.0200 | 0 | 0 | 0 |
| train | ild_db | 270 | 4.9659 | 4.9667 | 0.0008 | 0 | 0 | 6 |
| train | icc | 270 | 0.2063 | 0.2065 | 0.0002 | 0 | 0 | 6 |
| train | envelope_db | 276 | 3.6022 | 3.5925 | -0.0097 | 0 | 0 | 0 |
| train | rise_ms | 276 | 11.3908 | 11.5631 | 0.1723 | 0 | 0 | 0 |
| train | level_db | 276 | 3.8832 | 3.9894 | 0.1062 | 0 | 0 | 0 |

### Paired note regressions

| note | role | metric | paired n | baseline | candidate | change |
|---|---|---|---:|---:|---:|---:|
| 21 | train | rise_ms | 12 | 31.8056 | 33.5625 | 1.7569 |
| 105 | dev | attack_db | 4 | 7.7807 | 8.5862 | 0.8055 |
| 105 | train | attack_db | 12 | 7.6683 | 8.4190 | 0.7507 |
| 108 | train | level_db | 12 | 3.8162 | 4.4804 | 0.6641 |
| 105 | train | noise_db | 12 | 7.3222 | 7.8945 | 0.5723 |
| 105 | dev | noise_db | 4 | 7.3660 | 7.9293 | 0.5634 |
| 24 | train | rise_ms | 12 | 37.0694 | 38.1771 | 1.1076 |
| 36 | train | rise_ms | 12 | 14.0295 | 15.0816 | 1.0521 |

### Metric availability changes

This table lists each change in the set of measurable observations. Only observations with both scores contribute to error changes.

None.
