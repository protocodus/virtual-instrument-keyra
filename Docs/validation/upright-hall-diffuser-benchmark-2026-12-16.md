# Recording benchmark for 3.5.1 against 3.5.0

`Tools/benchmark_recordings.py` scored the train and dev cases from `Tools/corpus/split-helsinki-2026-10-28.json`. The split labels describe the corpus. They do not establish which recordings informed the model. The first tables show independently filtered means. Compare the same observations in the paired section. Lower errors are better.

## 3.5.0

| cases | partial_db | tuning_cents | decay_db_s | attack_db | early_db | sustain_db | noise_db | ild_db | icc | envelope_db | rise_ms | level_db |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| train (137) | 7.36 | 2.64 | 4.44 | 6.92 | 8.34 | 9.75 | 8.98 | 6.39 | 0.22 | 4.30 | 10.92 | 3.54 |
| dev (21) | 7.15 | 2.46 | 5.11 | 7.77 | 8.86 | 9.37 | 7.55 | 6.77 | 0.23 | 5.10 | 8.51 | 2.77 |
| train / bass A0-B2 (30) | 10.11 | 4.04 | 4.55 | 7.36 | 8.15 | 8.71 | 11.33 | 7.46 | 0.20 | 3.05 | 14.67 | 3.58 |
| train / middle C3-B5 (69) | 7.66 | 2.57 | 4.06 | 6.61 | 7.91 | 8.56 | 8.66 | 6.39 | 0.17 | 4.32 | 13.24 | 3.63 |
| train / treble C6-C8 (38) | 4.64 | 1.67 | 5.05 | 7.16 | 9.26 | 12.81 | 7.94 | 5.50 | 0.33 | 5.27 | 3.74 | 3.34 |
| dev / bass A0-B2 (5) | 9.11 | 2.21 | 2.51 | 9.77 | 10.70 | 8.35 | 7.29 | 4.29 | 0.26 | 2.70 | 11.10 | 3.40 |
| dev / middle C3-B5 (11) | 6.99 | 1.82 | 4.25 | 6.44 | 7.68 | 8.35 | 7.04 | 8.59 | 0.19 | 4.89 | 9.92 | 2.83 |
| dev / treble C6-C8 (5) | 5.55 | 4.12 | 9.60 | 8.68 | 9.62 | 12.65 | 8.86 | 5.25 | 0.29 | 7.98 | 2.83 | 1.98 |

## 3.5.1

| cases | partial_db | tuning_cents | decay_db_s | attack_db | early_db | sustain_db | noise_db | ild_db | icc | envelope_db | rise_ms | level_db |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| train (137) | 7.35 | 2.67 | 4.46 | 6.95 | 8.38 | 9.78 | 9.02 | 6.45 | 0.22 | 4.32 | 10.53 | 3.62 |
| dev (21) | 7.18 | 2.41 | 5.07 | 7.74 | 8.84 | 9.32 | 7.56 | 6.62 | 0.23 | 5.03 | 8.51 | 2.68 |
| train / bass A0-B2 (30) | 10.13 | 4.01 | 4.60 | 7.38 | 8.16 | 8.72 | 11.37 | 7.43 | 0.19 | 3.03 | 13.64 | 3.66 |
| train / middle C3-B5 (69) | 7.63 | 2.62 | 4.07 | 6.58 | 7.92 | 8.57 | 8.65 | 6.46 | 0.17 | 4.32 | 12.92 | 3.62 |
| train / treble C6-C8 (38) | 4.64 | 1.71 | 5.10 | 7.27 | 9.39 | 12.88 | 8.06 | 5.61 | 0.33 | 5.34 | 3.74 | 3.59 |
| dev / bass A0-B2 (5) | 9.22 | 2.20 | 2.52 | 9.82 | 10.65 | 8.35 | 7.36 | 4.46 | 0.27 | 2.72 | 11.10 | 3.37 |
| dev / middle C3-B5 (11) | 6.97 | 1.85 | 4.19 | 6.42 | 7.66 | 8.29 | 7.09 | 8.69 | 0.19 | 4.83 | 9.92 | 2.72 |
| dev / treble C6-C8 (5) | 5.62 | 3.88 | 9.53 | 8.57 | 9.64 | 12.56 | 8.76 | 4.24 | 0.29 | 7.77 | 2.83 | 1.90 |

## Independent-sample regressions (legacy)

Every note and role where 3.5.1 is worse than 3.5.0 by more than the tolerance (partial_db 0.5, tuning_cents 0.5, decay_db_s 1, attack_db 0.5, early_db 0.5, sustain_db 0.5, noise_db 0.5, ild_db 0.5, icc 0.02, envelope_db 0.5, rise_ms 1, level_db 0.5), largest first.

| note | role | metric | 3.5.0 | 3.5.1 |
|---|---|---|---|---|
| 58 | train | rise_ms | 27.67 | 36.19 |
| 103 | train | level_db | 1.74 | 2.72 |
| 74 | train | ild_db | 8.43 | 9.13 |
| 96 | train | level_db | 5.12 | 5.76 |
| 86 | train | level_db | 2.23 | 2.85 |
| 103 | train | noise_db | 9.21 | 9.77 |
| 103 | train | attack_db | 7.68 | 8.23 |

## Paired changes

Only observations measurable in both runs contribute to each metric. Both level errors use the baseline full-case median gain (13.9856 dB). All metric tolerances are unchanged.

| role | metric | paired n | baseline | candidate | change | baseline only | candidate only | neither |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| dev | partial_db | 21 | 7.1546 | 7.1840 | 0.0294 | 0 | 0 | 0 |
| dev | tuning_cents | 21 | 2.4614 | 2.4137 | -0.0478 | 0 | 0 | 0 |
| dev | decay_db_s | 21 | 5.1093 | 5.0653 | -0.0440 | 0 | 0 | 0 |
| dev | attack_db | 21 | 7.7689 | 7.7437 | -0.0252 | 0 | 0 | 0 |
| dev | early_db | 21 | 8.8601 | 8.8405 | -0.0195 | 0 | 0 | 0 |
| dev | sustain_db | 21 | 9.3750 | 9.3214 | -0.0536 | 0 | 0 | 0 |
| dev | noise_db | 20 | 7.5453 | 7.5599 | 0.0146 | 0 | 0 | 1 |
| dev | ild_db | 21 | 6.7698 | 6.6194 | -0.1504 | 0 | 0 | 0 |
| dev | icc | 21 | 0.2281 | 0.2293 | 0.0012 | 0 | 0 | 0 |
| dev | envelope_db | 21 | 5.1036 | 5.0273 | -0.0763 | 0 | 0 | 0 |
| dev | rise_ms | 21 | 8.5109 | 8.5109 | 0.0000 | 0 | 0 | 0 |
| dev | level_db | 21 | 2.7658 | 2.6725 | -0.0933 | 0 | 0 | 0 |
| train | partial_db | 137 | 7.3594 | 7.3494 | -0.0100 | 0 | 0 | 0 |
| train | tuning_cents | 137 | 2.6440 | 2.6712 | 0.0272 | 0 | 0 | 0 |
| train | decay_db_s | 135 | 4.4363 | 4.4624 | 0.0261 | 0 | 0 | 2 |
| train | attack_db | 137 | 6.9243 | 6.9490 | 0.0247 | 0 | 0 | 0 |
| train | early_db | 137 | 8.3360 | 8.3787 | 0.0427 | 0 | 0 | 0 |
| train | sustain_db | 136 | 9.7510 | 9.7752 | 0.0242 | 0 | 0 | 1 |
| train | noise_db | 131 | 8.9820 | 9.0179 | 0.0359 | 0 | 0 | 6 |
| train | ild_db | 135 | 6.3930 | 6.4466 | 0.0536 | 0 | 0 | 2 |
| train | icc | 135 | 0.2202 | 0.2201 | -0.0001 | 0 | 0 | 2 |
| train | envelope_db | 137 | 4.3047 | 4.3173 | 0.0127 | 0 | 0 | 0 |
| train | rise_ms | 137 | 10.9174 | 10.5303 | -0.3872 | 0 | 0 | 0 |
| train | level_db | 137 | 3.5377 | 3.6213 | 0.0836 | 0 | 0 | 0 |

### Paired note regressions

| note | role | metric | paired n | baseline | candidate | change |
|---|---|---|---:|---:|---:|---:|
| 58 | train | rise_ms | 4 | 27.6667 | 36.1927 | 8.5260 |
| 103 | train | level_db | 4 | 1.7434 | 2.5525 | 0.8091 |
| 96 | train | level_db | 5 | 5.1246 | 5.9234 | 0.7988 |
| 74 | train | ild_db | 5 | 8.4321 | 9.1261 | 0.6940 |
| 103 | train | noise_db | 4 | 9.2052 | 9.7743 | 0.5691 |
| 103 | train | attack_db | 4 | 7.6759 | 8.2331 | 0.5572 |
| 74 | train | level_db | 5 | 4.2439 | 4.7526 | 0.5086 |

### Metric availability changes

This table lists each change in the set of measurable observations. Only observations with both scores contribute to error changes.

None.
