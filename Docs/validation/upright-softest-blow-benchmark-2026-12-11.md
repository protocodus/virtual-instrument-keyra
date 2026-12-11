# Recording benchmark: 3.2.0 against 3.1.0 (18659e3)

Every train and dev note of `Tools/corpus/split-helsinki-2026-10-28.json` scored by `Tools/benchmark_recordings.py` (metric definitions in its docstring; lower is better). Train recordings calibrated the candidate; dev recordings were never fitted. The first tables retain each run's independently filtered means; use the paired section for changes on the same observations.

## 3.1.0 (18659e3)

| cases | partial_db | tuning_cents | decay_db_s | attack_db | early_db | sustain_db | noise_db | ild_db | icc | envelope_db | rise_ms | level_db |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| train (137) | 8.32 | 2.74 | 4.31 | 7.81 | 8.99 | 10.09 | 9.48 | 6.80 | 0.23 | 4.30 | 12.66 | 6.05 |
| dev (21) | 8.18 | 2.48 | 5.12 | 8.77 | 9.74 | 9.84 | 9.04 | 6.82 | 0.26 | 5.55 | 8.28 | 5.40 |
| train / bass A0-B2 (30) | 11.14 | 4.37 | 4.53 | 7.96 | 8.89 | 9.46 | 11.57 | 7.44 | 0.22 | 3.12 | 16.51 | 5.70 |
| train / middle C3-B5 (69) | 8.57 | 2.64 | 3.99 | 7.44 | 8.36 | 8.94 | 8.82 | 6.65 | 0.18 | 3.99 | 15.70 | 6.08 |
| train / treble C6-C8 (38) | 5.64 | 1.64 | 4.74 | 8.35 | 10.22 | 12.74 | 9.23 | 6.57 | 0.32 | 5.78 | 4.09 | 6.28 |
| dev / bass A0-B2 (5) | 9.86 | 2.29 | 2.46 | 10.09 | 11.48 | 9.24 | 8.89 | 4.66 | 0.28 | 3.27 | 7.12 | 5.74 |
| dev / middle C3-B5 (11) | 8.13 | 1.85 | 4.25 | 7.67 | 8.47 | 9.10 | 8.44 | 8.36 | 0.23 | 5.02 | 11.30 | 5.40 |
| dev / treble C6-C8 (5) | 6.61 | 4.05 | 9.70 | 9.87 | 10.79 | 12.07 | 10.48 | 5.60 | 0.30 | 9.01 | 2.80 | 5.05 |

## 3.2.0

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

## Independent-sample regressions (legacy)

Every note and role where 3.2.0 is worse than 3.1.0 (18659e3) by more than the tolerance (partial_db 0.5, tuning_cents 0.5, decay_db_s 1, attack_db 0.5, early_db 0.5, sustain_db 0.5, noise_db 0.5, ild_db 0.5, icc 0.02, envelope_db 0.5, rise_ms 1, level_db 0.5), largest first.

| note | role | metric | 3.1.0 (18659e3) | 3.2.0 |
|---|---|---|---|---|
| 58 | train | rise_ms | 46.37 | 58.11 |
| 52 | train | rise_ms | 5.52 | 10.89 |
| 78 | train | noise_db | 15.27 | 17.06 |
| 78 | train | early_db | 12.87 | 14.37 |
| 60 | train | rise_ms | 16.46 | 19.39 |
| 59 | dev | level_db | 1.98 | 2.88 |
| 78 | train | partial_db | 7.85 | 8.53 |
| 92 | train | icc | 0.33 | 0.36 |
| 84 | train | sustain_db | 8.53 | 9.09 |
| 86 | train | sustain_db | 10.27 | 10.84 |
| 88 | dev | sustain_db | 12.07 | 12.62 |
| 66 | train | noise_db | 8.34 | 8.87 |
| 74 | train | icc | 0.16 | 0.18 |
| 58 | train | noise_db | 5.90 | 6.41 |

## Paired changes

Only observations measurable in both runs contribute to each metric. Both level errors use the baseline full-case median gain (14.3979 dB). Lower errors are better; no metric tolerance changed.

| role | metric | paired n | baseline | candidate | change | baseline only | candidate only | neither |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| dev | partial_db | 21 | 8.1797 | 7.1868 | -0.9928 | 0 | 0 | 0 |
| dev | tuning_cents | 21 | 2.4785 | 2.4402 | -0.0383 | 0 | 0 | 0 |
| dev | decay_db_s | 21 | 5.1212 | 5.1090 | -0.0122 | 0 | 0 | 0 |
| dev | attack_db | 21 | 8.7667 | 7.7073 | -1.0594 | 0 | 0 | 0 |
| dev | early_db | 21 | 9.7406 | 8.8136 | -0.9270 | 0 | 0 | 0 |
| dev | sustain_db | 21 | 9.8422 | 9.3251 | -0.5171 | 0 | 0 | 0 |
| dev | noise_db | 20 | 9.0427 | 7.6092 | -1.4334 | 0 | 0 | 1 |
| dev | ild_db | 21 | 6.8206 | 6.9790 | 0.1584 | 0 | 0 | 0 |
| dev | icc | 21 | 0.2555 | 0.2494 | -0.0061 | 0 | 0 | 0 |
| dev | envelope_db | 21 | 5.5511 | 5.1181 | -0.4330 | 0 | 0 | 0 |
| dev | rise_ms | 21 | 8.2837 | 8.1419 | -0.1419 | 0 | 0 | 0 |
| dev | level_db | 21 | 5.3971 | 2.9284 | -2.4687 | 0 | 0 | 0 |
| train | partial_db | 137 | 8.3193 | 7.4478 | -0.8715 | 0 | 0 | 0 |
| train | tuning_cents | 137 | 2.7425 | 2.6365 | -0.1059 | 0 | 0 | 0 |
| train | decay_db_s | 135 | 4.3107 | 4.3729 | 0.0622 | 0 | 0 | 2 |
| train | attack_db | 137 | 7.8063 | 6.9204 | -0.8859 | 0 | 0 | 0 |
| train | early_db | 137 | 8.9924 | 8.3628 | -0.6296 | 0 | 0 | 0 |
| train | sustain_db | 136 | 10.0904 | 9.6151 | -0.4752 | 0 | 0 | 1 |
| train | noise_db | 131 | 9.4834 | 8.8861 | -0.5973 | 0 | 0 | 6 |
| train | ild_db | 135 | 6.8037 | 6.8739 | 0.0701 | 0 | 0 | 2 |
| train | icc | 135 | 0.2252 | 0.2216 | -0.0036 | 0 | 0 | 2 |
| train | envelope_db | 137 | 4.2987 | 4.0822 | -0.2165 | 0 | 0 | 0 |
| train | rise_ms | 137 | 12.6591 | 12.2710 | -0.3881 | 0 | 0 | 0 |
| train | level_db | 137 | 6.0535 | 3.5780 | -2.4754 | 0 | 0 | 0 |

### Paired note regressions

| note | role | metric | paired n | baseline | candidate | change |
|---|---|---|---:|---:|---:|---:|
| 58 | train | rise_ms | 4 | 46.3698 | 58.1094 | 11.7396 |
| 52 | train | rise_ms | 5 | 5.5208 | 10.8875 | 5.3667 |
| 78 | train | noise_db | 5 | 15.2684 | 17.0614 | 1.7929 |
| 78 | train | early_db | 5 | 12.8656 | 14.3727 | 1.5071 |
| 60 | train | rise_ms | 5 | 16.4625 | 19.3875 | 2.9250 |
| 78 | train | partial_db | 5 | 7.8465 | 8.5312 | 0.6847 |
| 92 | train | icc | 5 | 0.3298 | 0.3559 | 0.0261 |
| 84 | train | sustain_db | 5 | 8.5290 | 9.0947 | 0.5657 |
| 86 | train | sustain_db | 5 | 10.2725 | 10.8364 | 0.5639 |
| 88 | dev | sustain_db | 5 | 12.0668 | 12.6230 | 0.5562 |
| 66 | train | noise_db | 5 | 8.3441 | 8.8746 | 0.5305 |
| 74 | train | icc | 5 | 0.1609 | 0.1813 | 0.0203 |
| 58 | train | noise_db | 4 | 5.8988 | 6.4060 | 0.5071 |

### Metric availability changes

Gaining or losing a score is not an error delta. Every changed observation is listed; lost coverage is not silently treated as improvement.

None.
