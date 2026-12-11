# Recording benchmark: 3.2.0 against 3.1.0 (18659e3)

Every train and dev note of `Tools/corpus/split-2026-10-27.json` scored by `Tools/benchmark_recordings.py` (metric definitions in its docstring; lower is better). Train recordings calibrated the candidate; dev recordings were never fitted. The first tables retain each run's independently filtered means; use the paired section for changes on the same observations.

## 3.1.0 (18659e3)

| cases | partial_db | tuning_cents | decay_db_s | attack_db | early_db | sustain_db | noise_db | ild_db | icc | envelope_db | rise_ms | level_db |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| train (276) | 9.95 | 1.80 | 4.35 | 7.81 | 8.28 | 9.76 | 9.75 | 5.30 | 0.21 | 4.02 | 14.71 | 5.28 |
| dev (156) | 9.46 | 2.03 | 3.97 | 7.29 | 7.62 | 8.68 | 9.51 | 5.64 | 0.21 | 3.95 | 13.52 | 4.76 |
| train / bass A0-B2 (84) | 12.35 | 2.79 | 2.74 | 7.73 | 7.79 | 8.17 | 12.58 | 4.58 | 0.23 | 3.07 | 30.11 | 5.72 |
| train / middle C3-B5 (108) | 9.98 | 1.16 | 3.82 | 6.96 | 7.74 | 8.52 | 8.01 | 6.13 | 0.20 | 4.20 | 9.82 | 5.08 |
| train / treble C6-C8 (84) | 7.51 | 1.61 | 6.79 | 8.99 | 9.48 | 12.95 | 9.17 | 4.95 | 0.19 | 4.74 | 5.62 | 5.10 |
| dev / bass A0-B2 (44) | 12.17 | 3.53 | 2.53 | 7.47 | 7.40 | 7.41 | 12.02 | 4.19 | 0.21 | 2.66 | 31.84 | 5.24 |
| dev / middle C3-B5 (68) | 9.82 | 1.24 | 3.80 | 6.65 | 7.07 | 8.06 | 8.65 | 7.92 | 0.18 | 4.33 | 7.73 | 4.52 |
| dev / treble C6-C8 (44) | 6.19 | 1.75 | 5.69 | 8.10 | 8.70 | 10.90 | 8.33 | 3.46 | 0.23 | 4.67 | 4.14 | 4.66 |

## 3.2.0

| cases | partial_db | tuning_cents | decay_db_s | attack_db | early_db | sustain_db | noise_db | ild_db | icc | envelope_db | rise_ms | level_db |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| train (276) | 9.08 | 1.75 | 4.09 | 7.19 | 7.84 | 9.18 | 9.42 | 5.36 | 0.21 | 3.89 | 14.66 | 4.25 |
| dev (156) | 9.10 | 2.03 | 3.95 | 7.00 | 7.47 | 8.45 | 9.42 | 5.71 | 0.20 | 3.92 | 13.08 | 4.41 |
| train / bass A0-B2 (84) | 11.76 | 2.69 | 2.72 | 7.36 | 7.45 | 7.70 | 12.37 | 4.59 | 0.23 | 3.04 | 30.59 | 5.21 |
| train / middle C3-B5 (108) | 8.86 | 1.13 | 3.62 | 6.15 | 6.99 | 7.88 | 7.48 | 6.25 | 0.20 | 4.11 | 9.48 | 3.59 |
| train / treble C6-C8 (84) | 6.70 | 1.59 | 6.21 | 8.35 | 9.35 | 12.31 | 8.96 | 4.95 | 0.20 | 4.47 | 5.40 | 4.15 |
| dev / bass A0-B2 (44) | 11.95 | 3.48 | 2.54 | 7.33 | 7.23 | 7.23 | 11.92 | 4.20 | 0.21 | 2.65 | 29.75 | 5.24 |
| dev / middle C3-B5 (68) | 9.15 | 1.22 | 3.66 | 6.24 | 6.66 | 7.66 | 8.44 | 8.09 | 0.18 | 4.24 | 8.16 | 3.67 |
| dev / treble C6-C8 (44) | 6.18 | 1.84 | 5.87 | 7.84 | 8.94 | 10.88 | 8.44 | 3.44 | 0.23 | 4.67 | 4.02 | 4.71 |

## Independent-sample regressions (legacy)

Every note and role where 3.2.0 is worse than 3.1.0 (18659e3) by more than the tolerance (partial_db 0.5, tuning_cents 0.5, decay_db_s 1, attack_db 0.5, early_db 0.5, sustain_db 0.5, noise_db 0.5, ild_db 0.5, icc 0.02, envelope_db 0.5, rise_ms 1, level_db 0.5), largest first.

| note | role | metric | 3.1.0 (18659e3) | 3.2.0 |
|---|---|---|---|---|
| 36 | dev | rise_ms | 20.35 | 27.83 |
| 105 | dev | level_db | 4.04 | 6.06 |
| 33 | train | rise_ms | 12.41 | 16.29 |
| 105 | train | level_db | 3.83 | 5.74 |
| 48 | dev | rise_ms | 35.92 | 39.68 |
| 21 | train | rise_ms | 32.75 | 36.45 |
| 54 | dev | rise_ms | 1.84 | 5.13 |
| 45 | train | rise_ms | 56.05 | 59.24 |
| 108 | train | partial_db | 9.04 | 10.51 |
| 108 | dev | early_db | 12.21 | 13.38 |
| 96 | dev | level_db | 4.49 | 5.63 |
| 108 | train | icc | 0.24 | 0.29 |
| 84 | dev | partial_db | 9.49 | 10.60 |
| 108 | dev | sustain_db | 20.95 | 22.03 |
| 108 | train | sustain_db | 21.26 | 22.27 |
| 108 | train | early_db | 12.04 | 13.04 |
| 99 | dev | level_db | 4.84 | 5.78 |
| 108 | dev | partial_db | 9.99 | 10.87 |
| 108 | dev | noise_db | 12.61 | 13.44 |
| 66 | dev | rise_ms | 13.17 | 14.78 |
| 108 | train | noise_db | 12.48 | 13.16 |
| 93 | dev | partial_db | 5.63 | 6.26 |
| 75 | dev | ild_db | 11.93 | 12.48 |

## Paired changes

Only observations measurable in both runs contribute to each metric. Both level errors use the baseline full-case median gain (26.1745 dB). Lower errors are better; no metric tolerance changed.

| role | metric | paired n | baseline | candidate | change | baseline only | candidate only | neither |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| dev | partial_db | 156 | 9.4601 | 9.1035 | -0.3566 | 0 | 0 | 0 |
| dev | tuning_cents | 156 | 2.0317 | 2.0321 | 0.0004 | 0 | 0 | 0 |
| dev | decay_db_s | 155 | 3.9651 | 3.9538 | -0.0113 | 0 | 0 | 1 |
| dev | attack_db | 156 | 7.2886 | 6.9980 | -0.2906 | 0 | 0 | 0 |
| dev | early_db | 156 | 7.6214 | 7.4668 | -0.1546 | 0 | 0 | 0 |
| dev | sustain_db | 156 | 8.6804 | 8.4476 | -0.2328 | 0 | 0 | 0 |
| dev | noise_db | 156 | 9.5098 | 9.4202 | -0.0896 | 0 | 0 | 0 |
| dev | ild_db | 154 | 5.6386 | 5.7100 | 0.0714 | 0 | 0 | 2 |
| dev | icc | 154 | 0.2062 | 0.2040 | -0.0023 | 0 | 0 | 2 |
| dev | envelope_db | 156 | 3.9537 | 3.9153 | -0.0384 | 0 | 0 | 0 |
| dev | rise_ms | 156 | 13.5186 | 13.0809 | -0.4376 | 0 | 0 | 0 |
| dev | level_db | 156 | 4.7631 | 4.4825 | -0.2806 | 0 | 0 | 0 |
| train | partial_db | 276 | 9.9500 | 9.0827 | -0.8673 | 0 | 0 | 0 |
| train | tuning_cents | 276 | 1.7954 | 1.7457 | -0.0497 | 0 | 0 | 0 |
| train | decay_db_s | 271 | 4.3509 | 4.0943 | -0.2566 | 0 | 0 | 5 |
| train | attack_db | 276 | 7.8085 | 7.1865 | -0.6221 | 0 | 0 | 0 |
| train | early_db | 276 | 8.2847 | 7.8446 | -0.4401 | 0 | 0 | 0 |
| train | sustain_db | 276 | 9.7618 | 9.1751 | -0.5867 | 0 | 0 | 0 |
| train | noise_db | 276 | 9.7527 | 9.4169 | -0.3358 | 0 | 0 | 0 |
| train | ild_db | 270 | 5.3047 | 5.3563 | 0.0515 | 0 | 0 | 6 |
| train | icc | 270 | 0.2072 | 0.2081 | 0.0009 | 0 | 0 | 6 |
| train | envelope_db | 276 | 4.0204 | 3.8920 | -0.1284 | 0 | 0 | 0 |
| train | rise_ms | 276 | 14.7149 | 14.6621 | -0.0528 | 0 | 0 | 0 |
| train | level_db | 276 | 5.2788 | 4.2867 | -0.9921 | 0 | 0 | 0 |

### Paired note regressions

| note | role | metric | paired n | baseline | candidate | change |
|---|---|---|---:|---:|---:|---:|
| 36 | dev | rise_ms | 4 | 20.3542 | 27.8333 | 7.4792 |
| 105 | dev | level_db | 4 | 4.0375 | 6.9136 | 2.8761 |
| 105 | train | level_db | 12 | 3.8349 | 6.5965 | 2.7616 |
| 96 | dev | level_db | 4 | 4.4882 | 6.4883 | 2.0001 |
| 33 | train | rise_ms | 12 | 12.4149 | 16.2934 | 3.8785 |
| 48 | dev | rise_ms | 4 | 35.9219 | 39.6823 | 3.7604 |
| 21 | train | rise_ms | 12 | 32.7465 | 36.4462 | 3.6997 |
| 99 | dev | level_db | 16 | 4.8385 | 6.6321 | 1.7936 |
| 54 | dev | rise_ms | 4 | 1.8385 | 5.1302 | 3.2917 |
| 45 | train | rise_ms | 12 | 56.0521 | 59.2431 | 3.1910 |
| 108 | train | partial_db | 12 | 9.0450 | 10.5118 | 1.4668 |
| 81 | dev | level_db | 4 | 4.2005 | 5.4213 | 1.2208 |
| 108 | dev | early_db | 4 | 12.2086 | 13.3811 | 1.1725 |
| 108 | train | icc | 7 | 0.2446 | 0.2899 | 0.0453 |
| 84 | dev | partial_db | 4 | 9.4903 | 10.6046 | 1.1143 |
| 108 | dev | sustain_db | 4 | 20.9511 | 22.0339 | 1.0829 |
| 96 | train | level_db | 12 | 5.1797 | 6.2125 | 1.0328 |
| 108 | train | sustain_db | 12 | 21.2556 | 22.2689 | 1.0134 |
| 108 | train | early_db | 12 | 12.0362 | 13.0435 | 1.0073 |
| 108 | dev | partial_db | 4 | 9.9923 | 10.8718 | 0.8794 |
| 108 | dev | noise_db | 4 | 12.6089 | 13.4371 | 0.8282 |
| 66 | dev | rise_ms | 4 | 13.1667 | 14.7813 | 1.6146 |
| 108 | train | noise_db | 12 | 12.4837 | 13.1623 | 0.6786 |
| 93 | dev | partial_db | 4 | 5.6338 | 6.2564 | 0.6226 |
| 75 | dev | ild_db | 16 | 11.9268 | 12.4829 | 0.5561 |

### Metric availability changes

Gaining or losing a score is not an error delta. Every changed observation is listed; lost coverage is not silently treated as improvement.

None.
