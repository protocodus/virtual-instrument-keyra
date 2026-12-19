# Recording benchmark for 3.7.0 against 3.6.0

`Tools/benchmark_recordings.py` scored the train and dev cases from `Tools/corpus/split-helsinki-2026-10-28.json`. The split labels describe the corpus. They do not establish which recordings informed the model. The first tables show independently filtered means. Compare the same observations in the paired section. Lower errors are better.

## 3.6.0

| cases | partial_db | tuning_cents | decay_db_s | attack_db | early_db | sustain_db | noise_db | ild_db | icc | envelope_db | rise_ms | level_db |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| train (137) | 7.52 | 2.79 | 4.46 | 6.77 | 8.37 | 9.49 | 8.76 | 6.40 | 0.22 | 4.32 | 10.19 | 3.61 |
| dev (21) | 7.39 | 2.43 | 4.08 | 7.62 | 8.91 | 9.31 | 7.41 | 6.61 | 0.23 | 4.86 | 8.65 | 2.47 |
| train / bass A0-B2 (30) | 10.21 | 4.21 | 4.57 | 7.50 | 8.25 | 8.69 | 11.25 | 7.52 | 0.20 | 3.18 | 11.92 | 3.67 |
| train / middle C3-B5 (69) | 7.83 | 2.82 | 3.93 | 6.58 | 8.00 | 8.41 | 8.56 | 6.38 | 0.18 | 4.19 | 12.97 | 3.57 |
| train / treble C6-C8 (38) | 4.82 | 1.63 | 5.36 | 6.54 | 9.16 | 12.06 | 7.40 | 5.51 | 0.33 | 5.46 | 3.77 | 3.62 |
| dev / bass A0-B2 (5) | 9.37 | 2.46 | 3.44 | 10.08 | 10.59 | 8.25 | 7.30 | 4.32 | 0.27 | 2.92 | 11.19 | 3.46 |
| dev / middle C3-B5 (11) | 7.22 | 1.82 | 4.70 | 6.51 | 7.84 | 8.39 | 7.20 | 8.98 | 0.19 | 4.77 | 10.13 | 2.70 |
| dev / treble C6-C8 (5) | 5.81 | 3.77 | 3.36 | 7.62 | 9.60 | 12.41 | 7.94 | 3.68 | 0.28 | 6.99 | 2.85 | 0.98 |

## 3.7.0

| cases | partial_db | tuning_cents | decay_db_s | attack_db | early_db | sustain_db | noise_db | ild_db | icc | envelope_db | rise_ms | level_db |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| train (137) | 7.51 | 2.79 | 4.45 | 6.84 | 8.42 | 9.44 | 8.80 | 6.40 | 0.22 | 4.32 | 10.21 | 3.66 |
| dev (21) | 7.32 | 2.46 | 4.09 | 7.73 | 8.94 | 9.29 | 7.50 | 6.61 | 0.23 | 4.85 | 9.12 | 2.50 |
| train / bass A0-B2 (30) | 10.18 | 4.20 | 4.57 | 7.50 | 8.29 | 8.70 | 11.22 | 7.52 | 0.19 | 3.19 | 11.91 | 3.70 |
| train / middle C3-B5 (69) | 7.76 | 2.82 | 3.93 | 6.67 | 8.06 | 8.38 | 8.62 | 6.38 | 0.18 | 4.18 | 12.99 | 3.57 |
| train / treble C6-C8 (38) | 4.94 | 1.63 | 5.37 | 6.63 | 9.18 | 11.96 | 7.45 | 5.51 | 0.33 | 5.47 | 3.82 | 3.81 |
| dev / bass A0-B2 (5) | 9.26 | 2.52 | 3.45 | 10.19 | 10.62 | 8.27 | 7.53 | 4.32 | 0.27 | 2.93 | 13.07 | 3.60 |
| dev / middle C3-B5 (11) | 7.13 | 1.87 | 4.72 | 6.62 | 7.90 | 8.33 | 7.27 | 8.98 | 0.19 | 4.76 | 10.18 | 2.68 |
| dev / treble C6-C8 (5) | 5.82 | 3.70 | 3.35 | 7.72 | 9.56 | 12.43 | 7.99 | 3.69 | 0.28 | 6.99 | 2.84 | 0.99 |

## Independent-sample regressions (legacy)

Every note and role where 3.7.0 is worse than 3.6.0 by more than the tolerance (partial_db 0.5, tuning_cents 0.5, decay_db_s 1, attack_db 0.5, early_db 0.5, sustain_db 0.5, noise_db 0.5, ild_db 0.5, icc 0.02, envelope_db 0.5, rise_ms 1, level_db 0.5), largest first.

| note | role | metric | 3.6.0 | 3.7.0 |
|---|---|---|---|---|
| 39 | dev | rise_ms | 11.19 | 13.07 |
| 94 | train | partial_db | 4.03 | 4.68 |

## Paired changes

Only observations measurable in both runs contribute to each metric. Both level errors use the baseline full-case median gain (14.6209 dB). All metric tolerances are unchanged.

| role | metric | paired n | baseline | candidate | change | baseline only | candidate only | neither |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| dev | partial_db | 21 | 7.3946 | 7.3223 | -0.0723 | 0 | 0 | 0 |
| dev | tuning_cents | 21 | 2.4326 | 2.4600 | 0.0275 | 0 | 0 | 0 |
| dev | decay_db_s | 21 | 4.0835 | 4.0937 | 0.0102 | 0 | 0 | 0 |
| dev | attack_db | 21 | 7.6233 | 7.7317 | 0.1085 | 0 | 0 | 0 |
| dev | early_db | 21 | 8.9127 | 8.9401 | 0.0274 | 0 | 0 | 0 |
| dev | sustain_db | 21 | 9.3135 | 9.2904 | -0.0232 | 0 | 0 | 0 |
| dev | noise_db | 20 | 7.4086 | 7.5024 | 0.0938 | 0 | 0 | 1 |
| dev | ild_db | 21 | 6.6117 | 6.6086 | -0.0031 | 0 | 0 | 0 |
| dev | icc | 21 | 0.2287 | 0.2286 | -0.0000 | 0 | 0 | 0 |
| dev | envelope_db | 21 | 4.8583 | 4.8531 | -0.0052 | 0 | 0 | 0 |
| dev | rise_ms | 21 | 8.6518 | 9.1200 | 0.4683 | 0 | 0 | 0 |
| dev | level_db | 21 | 2.4705 | 2.4632 | -0.0073 | 0 | 0 | 0 |
| train | partial_db | 137 | 7.5158 | 7.5104 | -0.0055 | 0 | 0 | 0 |
| train | tuning_cents | 137 | 2.7919 | 2.7948 | 0.0030 | 0 | 0 | 0 |
| train | decay_db_s | 135 | 4.4571 | 4.4537 | -0.0035 | 0 | 0 | 2 |
| train | attack_db | 137 | 6.7723 | 6.8423 | 0.0700 | 0 | 0 | 0 |
| train | early_db | 137 | 8.3736 | 8.4216 | 0.0480 | 0 | 0 | 0 |
| train | sustain_db | 137 | 9.4860 | 9.4419 | -0.0442 | 0 | 0 | 0 |
| train | noise_db | 131 | 8.7572 | 8.7968 | 0.0396 | 0 | 0 | 6 |
| train | ild_db | 135 | 6.4021 | 6.4033 | 0.0012 | 0 | 0 | 2 |
| train | icc | 135 | 0.2207 | 0.2207 | -0.0000 | 0 | 0 | 2 |
| train | envelope_db | 137 | 4.3230 | 4.3185 | -0.0045 | 0 | 0 | 0 |
| train | rise_ms | 137 | 10.1861 | 10.2089 | 0.0228 | 0 | 0 | 0 |
| train | level_db | 137 | 3.6075 | 3.6703 | 0.0628 | 0 | 0 | 0 |

### Paired note regressions

| note | role | metric | paired n | baseline | candidate | change |
|---|---|---|---:|---:|---:|---:|
| 39 | dev | rise_ms | 5 | 11.1917 | 13.0750 | 1.8833 |
| 94 | train | partial_db | 5 | 4.0279 | 4.6794 | 0.6516 |
| 96 | train | level_db | 5 | 7.3480 | 7.9686 | 0.6206 |

### Metric availability changes

This table lists each change in the set of measurable observations. Only observations with both scores contribute to error changes.

None.
