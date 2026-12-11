# Recording benchmark: 3.3.0 against 3.2.0

Every train and dev note of `Tools/corpus/split-2026-10-27.json` scored by `Tools/benchmark_recordings.py` (metric definitions in its docstring; lower is better). Train recordings calibrated the candidate; dev recordings were never fitted. The first tables retain each run's independently filtered means; use the paired section for changes on the same observations.

## 3.2.0

| cases | partial_db | tuning_cents | decay_db_s | attack_db | early_db | sustain_db | noise_db | ild_db | icc | envelope_db | rise_ms | level_db |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| train (276) | 9.08 | 1.75 | 4.10 | 7.19 | 7.84 | 9.18 | 9.42 | 5.36 | 0.21 | 3.89 | 14.66 | 4.25 |
| dev (156) | 9.11 | 2.03 | 3.95 | 7.00 | 7.47 | 8.45 | 9.44 | 5.71 | 0.20 | 3.92 | 13.08 | 4.41 |
| train / bass A0-B2 (84) | 11.75 | 2.69 | 2.72 | 7.36 | 7.45 | 7.70 | 12.37 | 4.59 | 0.23 | 3.04 | 30.59 | 5.21 |
| train / middle C3-B5 (108) | 8.86 | 1.13 | 3.62 | 6.15 | 6.99 | 7.88 | 7.49 | 6.25 | 0.20 | 4.11 | 9.48 | 3.59 |
| train / treble C6-C8 (84) | 6.70 | 1.59 | 6.21 | 8.35 | 9.35 | 12.31 | 8.96 | 4.95 | 0.20 | 4.47 | 5.40 | 4.15 |
| dev / bass A0-B2 (44) | 11.97 | 3.46 | 2.53 | 7.33 | 7.23 | 7.23 | 11.97 | 4.20 | 0.21 | 2.65 | 29.75 | 5.24 |
| dev / middle C3-B5 (68) | 9.15 | 1.22 | 3.66 | 6.24 | 6.66 | 7.66 | 8.44 | 8.09 | 0.18 | 4.24 | 8.16 | 3.67 |
| dev / treble C6-C8 (44) | 6.18 | 1.84 | 5.86 | 7.84 | 8.94 | 10.88 | 8.44 | 3.44 | 0.23 | 4.67 | 4.02 | 4.71 |

## 3.3.0

| cases | partial_db | tuning_cents | decay_db_s | attack_db | early_db | sustain_db | noise_db | ild_db | icc | envelope_db | rise_ms | level_db |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| train (276) | 9.08 | 1.74 | 4.10 | 7.18 | 7.84 | 9.18 | 9.44 | 5.36 | 0.21 | 3.90 | 14.42 | 4.26 |
| dev (156) | 9.11 | 2.03 | 3.95 | 7.00 | 7.46 | 8.45 | 9.46 | 5.71 | 0.20 | 3.91 | 13.08 | 4.44 |
| train / bass A0-B2 (84) | 11.75 | 2.68 | 2.72 | 7.34 | 7.44 | 7.70 | 12.41 | 4.59 | 0.23 | 3.05 | 30.27 | 5.28 |
| train / middle C3-B5 (108) | 8.86 | 1.13 | 3.62 | 6.15 | 6.99 | 7.88 | 7.51 | 6.25 | 0.20 | 4.11 | 9.12 | 3.62 |
| train / treble C6-C8 (84) | 6.70 | 1.59 | 6.21 | 8.35 | 9.34 | 12.32 | 8.96 | 4.95 | 0.20 | 4.47 | 5.39 | 4.05 |
| dev / bass A0-B2 (44) | 11.97 | 3.46 | 2.53 | 7.33 | 7.23 | 7.23 | 12.04 | 4.20 | 0.21 | 2.65 | 29.79 | 5.39 |
| dev / middle C3-B5 (68) | 9.15 | 1.22 | 3.66 | 6.25 | 6.66 | 7.66 | 8.47 | 8.09 | 0.18 | 4.24 | 8.13 | 3.74 |
| dev / treble C6-C8 (44) | 6.18 | 1.84 | 5.86 | 7.83 | 8.92 | 10.87 | 8.43 | 3.44 | 0.23 | 4.67 | 4.02 | 4.60 |

## Independent-sample regressions (legacy)

Every note and role where 3.3.0 is worse than 3.2.0 by more than the tolerance (partial_db 0.5, tuning_cents 0.5, decay_db_s 1, attack_db 0.5, early_db 0.5, sustain_db 0.5, noise_db 0.5, ild_db 0.5, icc 0.02, envelope_db 0.5, rise_ms 1, level_db 0.5), largest first.

| note | role | metric | 3.2.0 | 3.3.0 |
|---|---|---|---|---|
| 33 | train | rise_ms | 16.29 | 17.64 |
| 48 | train | level_db | 3.69 | 4.20 |

## Paired changes

Only observations measurable in both runs contribute to each metric. Both level errors use the baseline full-case median gain (25.3207 dB). Lower errors are better; no metric tolerance changed.

| role | metric | paired n | baseline | candidate | change | baseline only | candidate only | neither |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| dev | partial_db | 156 | 9.1075 | 9.1072 | -0.0003 | 0 | 0 | 0 |
| dev | tuning_cents | 156 | 2.0280 | 2.0273 | -0.0007 | 0 | 0 | 0 |
| dev | decay_db_s | 155 | 3.9508 | 3.9500 | -0.0008 | 0 | 0 | 1 |
| dev | attack_db | 156 | 6.9981 | 6.9992 | 0.0011 | 0 | 0 | 0 |
| dev | early_db | 156 | 7.4668 | 7.4596 | -0.0071 | 0 | 0 | 0 |
| dev | sustain_db | 156 | 8.4474 | 8.4469 | -0.0006 | 0 | 0 | 0 |
| dev | noise_db | 156 | 9.4351 | 9.4624 | 0.0273 | 0 | 0 | 0 |
| dev | ild_db | 154 | 5.7100 | 5.7090 | -0.0010 | 0 | 0 | 2 |
| dev | icc | 154 | 0.2040 | 0.2039 | -0.0000 | 0 | 0 | 2 |
| dev | envelope_db | 156 | 3.9153 | 3.9145 | -0.0008 | 0 | 0 | 0 |
| dev | rise_ms | 156 | 13.0809 | 13.0805 | -0.0004 | 0 | 0 | 0 |
| dev | level_db | 156 | 4.4071 | 4.4463 | 0.0392 | 0 | 0 | 0 |
| train | partial_db | 276 | 9.0814 | 9.0839 | 0.0025 | 0 | 0 | 0 |
| train | tuning_cents | 276 | 1.7461 | 1.7439 | -0.0021 | 0 | 0 | 0 |
| train | decay_db_s | 271 | 4.0951 | 4.0954 | 0.0002 | 0 | 0 | 5 |
| train | attack_db | 276 | 7.1865 | 7.1808 | -0.0057 | 0 | 0 | 0 |
| train | early_db | 276 | 7.8446 | 7.8435 | -0.0012 | 0 | 0 | 0 |
| train | sustain_db | 276 | 9.1751 | 9.1781 | 0.0030 | 0 | 0 | 0 |
| train | noise_db | 276 | 9.4224 | 9.4435 | 0.0211 | 0 | 0 | 0 |
| train | ild_db | 270 | 5.3563 | 5.3561 | -0.0002 | 0 | 0 | 6 |
| train | icc | 270 | 0.2081 | 0.2082 | 0.0001 | 0 | 0 | 6 |
| train | envelope_db | 276 | 3.8919 | 3.8961 | 0.0042 | 0 | 0 | 0 |
| train | rise_ms | 276 | 14.6621 | 14.4219 | -0.2402 | 0 | 0 | 0 |
| train | level_db | 276 | 4.2526 | 4.2543 | 0.0017 | 0 | 0 | 0 |

### Paired note regressions

| note | role | metric | paired n | baseline | candidate | change |
|---|---|---|---:|---:|---:|---:|
| 33 | train | rise_ms | 12 | 16.2934 | 17.6441 | 1.3507 |
| 48 | train | level_db | 12 | 3.6881 | 4.1900 | 0.5019 |

### Metric availability changes

Gaining or losing a score is not an error delta. Every changed observation is listed; lost coverage is not silently treated as improvement.

None.
