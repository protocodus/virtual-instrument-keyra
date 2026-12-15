# Recording benchmark for 3.4.1 against 3.4.0

`Tools/benchmark_recordings.py` scored the train and dev cases from `Tools/corpus/split-2026-10-27.json`. The split labels describe the corpus. They do not establish which recordings informed the model. The first tables show independently filtered means. Compare the same observations in the paired section. Lower errors are better.

## 3.4.0

| cases | partial_db | tuning_cents | decay_db_s | attack_db | early_db | sustain_db | noise_db | ild_db | icc | envelope_db | rise_ms | level_db |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| train (276) | 9.08 | 1.74 | 4.09 | 7.18 | 7.84 | 9.18 | 9.45 | 5.36 | 0.21 | 3.90 | 14.42 | 4.25 |
| dev (156) | 9.10 | 2.03 | 3.95 | 7.00 | 7.46 | 8.45 | 9.46 | 5.71 | 0.20 | 3.91 | 13.08 | 4.44 |
| train / bass A0-B2 (84) | 11.75 | 2.68 | 2.72 | 7.34 | 7.44 | 7.70 | 12.43 | 4.59 | 0.23 | 3.05 | 30.27 | 5.28 |
| train / middle C3-B5 (108) | 8.86 | 1.13 | 3.62 | 6.15 | 6.99 | 7.88 | 7.51 | 6.25 | 0.20 | 4.11 | 9.12 | 3.62 |
| train / treble C6-C8 (84) | 6.70 | 1.59 | 6.21 | 8.35 | 9.34 | 12.32 | 8.96 | 4.95 | 0.20 | 4.47 | 5.39 | 4.05 |
| dev / bass A0-B2 (44) | 11.95 | 3.47 | 2.54 | 7.33 | 7.23 | 7.23 | 12.04 | 4.20 | 0.21 | 2.65 | 29.79 | 5.39 |
| dev / middle C3-B5 (68) | 9.15 | 1.22 | 3.66 | 6.25 | 6.66 | 7.66 | 8.47 | 8.09 | 0.18 | 4.24 | 8.13 | 3.74 |
| dev / treble C6-C8 (44) | 6.18 | 1.84 | 5.87 | 7.83 | 8.92 | 10.87 | 8.43 | 3.44 | 0.23 | 4.67 | 4.02 | 4.60 |

## 3.4.1

| cases | partial_db | tuning_cents | decay_db_s | attack_db | early_db | sustain_db | noise_db | ild_db | icc | envelope_db | rise_ms | level_db |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| train (276) | 9.09 | 1.75 | 4.09 | 7.18 | 7.84 | 9.18 | 9.45 | 5.34 | 0.21 | 3.89 | 14.46 | 4.25 |
| dev (156) | 9.10 | 2.03 | 3.95 | 7.00 | 7.46 | 8.45 | 9.45 | 5.70 | 0.20 | 3.91 | 13.10 | 4.44 |
| train / bass A0-B2 (84) | 11.77 | 2.69 | 2.72 | 7.34 | 7.44 | 7.70 | 12.42 | 4.59 | 0.23 | 3.05 | 30.29 | 5.27 |
| train / middle C3-B5 (108) | 8.85 | 1.14 | 3.62 | 6.15 | 6.98 | 7.87 | 7.51 | 6.22 | 0.20 | 4.11 | 9.21 | 3.61 |
| train / treble C6-C8 (84) | 6.71 | 1.59 | 6.21 | 8.35 | 9.35 | 12.32 | 8.96 | 4.94 | 0.20 | 4.47 | 5.39 | 4.06 |
| dev / bass A0-B2 (44) | 11.96 | 3.47 | 2.54 | 7.33 | 7.23 | 7.23 | 12.02 | 4.20 | 0.21 | 2.65 | 29.80 | 5.38 |
| dev / middle C3-B5 (68) | 9.14 | 1.23 | 3.66 | 6.25 | 6.66 | 7.66 | 8.46 | 8.06 | 0.18 | 4.24 | 8.17 | 3.73 |
| dev / treble C6-C8 (44) | 6.19 | 1.84 | 5.87 | 7.83 | 8.92 | 10.87 | 8.43 | 3.44 | 0.23 | 4.67 | 4.02 | 4.61 |

## Independent-sample regressions (legacy)

Every note and role where 3.4.1 is worse than 3.4.0 by more than the tolerance (partial_db 0.5, tuning_cents 0.5, decay_db_s 1, attack_db 0.5, early_db 0.5, sustain_db 0.5, noise_db 0.5, ild_db 0.5, icc 0.02, envelope_db 0.5, rise_ms 1, level_db 0.5), largest first.

| note | role | metric | 3.4.0 | 3.4.1 |
|---|---|---|---|---|
| 81 | dev | rise_ms | 5.26 | 6.31 |

## Paired changes

Only observations measurable in both runs contribute to each metric. Both level errors use the baseline full-case median gain (25.1424 dB). All metric tolerances are unchanged.

| role | metric | paired n | baseline | candidate | change | baseline only | candidate only | neither |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| dev | partial_db | 156 | 9.1040 | 9.1033 | -0.0006 | 0 | 0 | 0 |
| dev | tuning_cents | 156 | 2.0307 | 2.0312 | 0.0005 | 0 | 0 | 0 |
| dev | decay_db_s | 155 | 3.9541 | 3.9538 | -0.0003 | 0 | 0 | 1 |
| dev | attack_db | 156 | 6.9992 | 6.9992 | -0.0000 | 0 | 0 | 0 |
| dev | early_db | 156 | 7.4596 | 7.4573 | -0.0023 | 0 | 0 | 0 |
| dev | sustain_db | 156 | 8.4471 | 8.4474 | 0.0003 | 0 | 0 | 0 |
| dev | noise_db | 156 | 9.4634 | 9.4542 | -0.0092 | 0 | 0 | 0 |
| dev | ild_db | 154 | 5.7090 | 5.6983 | -0.0107 | 0 | 0 | 2 |
| dev | icc | 154 | 0.2039 | 0.2039 | -0.0000 | 0 | 0 | 2 |
| dev | envelope_db | 156 | 3.9145 | 3.9136 | -0.0009 | 0 | 0 | 0 |
| dev | rise_ms | 156 | 13.0805 | 13.0992 | 0.0187 | 0 | 0 | 0 |
| dev | level_db | 156 | 4.4445 | 4.4417 | -0.0029 | 0 | 0 | 0 |
| train | partial_db | 276 | 9.0849 | 9.0867 | 0.0018 | 0 | 0 | 0 |
| train | tuning_cents | 276 | 1.7441 | 1.7488 | 0.0047 | 0 | 0 | 0 |
| train | decay_db_s | 271 | 4.0945 | 4.0949 | 0.0003 | 0 | 0 | 5 |
| train | attack_db | 276 | 7.1808 | 7.1818 | 0.0010 | 0 | 0 | 0 |
| train | early_db | 276 | 7.8434 | 7.8420 | -0.0014 | 0 | 0 | 0 |
| train | sustain_db | 276 | 9.1781 | 9.1757 | -0.0024 | 0 | 0 | 0 |
| train | noise_db | 276 | 9.4484 | 9.4468 | -0.0016 | 0 | 0 | 0 |
| train | ild_db | 270 | 5.3561 | 5.3438 | -0.0122 | 0 | 0 | 6 |
| train | icc | 270 | 0.2082 | 0.2084 | 0.0002 | 0 | 0 | 6 |
| train | envelope_db | 276 | 3.8962 | 3.8949 | -0.0013 | 0 | 0 | 0 |
| train | rise_ms | 276 | 14.4219 | 14.4634 | 0.0415 | 0 | 0 | 0 |
| train | level_db | 276 | 4.2550 | 4.2535 | -0.0015 | 0 | 0 | 0 |

### Paired note regressions

| note | role | metric | paired n | baseline | candidate | change |
|---|---|---|---:|---:|---:|---:|
| 81 | dev | rise_ms | 4 | 5.2552 | 6.3073 | 1.0521 |

### Metric availability changes

This table lists each change in the set of measurable observations. Only observations with both scores contribute to error changes.

None.
