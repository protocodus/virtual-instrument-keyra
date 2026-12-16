# Recording benchmark for 3.5.0 against 3.4.4

`Tools/benchmark_recordings.py` scored the train and dev cases from `Tools/corpus/split-helsinki-2026-10-28.json`. The split labels describe the corpus. They do not establish which recordings informed the model. The first tables show independently filtered means. Compare the same observations in the paired section. Lower errors are better.

## 3.4.4

| cases | partial_db | tuning_cents | decay_db_s | attack_db | early_db | sustain_db | noise_db | ild_db | icc | envelope_db | rise_ms | level_db |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| train (137) | 7.42 | 2.62 | 4.35 | 6.92 | 8.38 | 9.62 | 8.92 | 6.40 | 0.22 | 4.07 | 12.68 | 3.57 |
| dev (21) | 7.15 | 2.44 | 5.10 | 7.73 | 8.83 | 9.29 | 7.54 | 6.76 | 0.23 | 5.12 | 8.84 | 2.85 |
| train / bass A0-B2 (30) | 10.19 | 4.07 | 4.56 | 7.31 | 8.13 | 8.69 | 11.35 | 7.48 | 0.20 | 3.06 | 15.27 | 3.58 |
| train / middle C3-B5 (69) | 7.73 | 2.55 | 4.02 | 6.61 | 7.99 | 8.34 | 8.54 | 6.39 | 0.17 | 3.86 | 16.49 | 3.68 |
| train / treble C6-C8 (38) | 4.67 | 1.60 | 4.83 | 7.16 | 9.28 | 12.76 | 7.95 | 5.50 | 0.33 | 5.24 | 3.73 | 3.36 |
| dev / bass A0-B2 (5) | 9.10 | 2.17 | 2.50 | 9.76 | 10.67 | 8.33 | 7.34 | 4.28 | 0.26 | 2.67 | 11.08 | 3.43 |
| dev / middle C3-B5 (11) | 6.98 | 1.83 | 4.24 | 6.38 | 7.62 | 8.20 | 7.02 | 8.58 | 0.19 | 4.95 | 10.55 | 2.95 |
| dev / treble C6-C8 (5) | 5.55 | 4.06 | 9.58 | 8.67 | 9.64 | 12.64 | 8.85 | 5.24 | 0.29 | 7.95 | 2.83 | 2.07 |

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

## Independent-sample regressions (legacy)

Every note and role where 3.5.0 is worse than 3.4.4 by more than the tolerance (partial_db 0.5, tuning_cents 0.5, decay_db_s 1, attack_db 0.5, early_db 0.5, sustain_db 0.5, noise_db 0.5, ild_db 0.5, icc 0.02, envelope_db 0.5, rise_ms 1, level_db 0.5), largest first.

| note | role | metric | 3.4.4 | 3.5.0 |
|---|---|---|---|---|
| 66 | train | sustain_db | 10.41 | 12.59 |
| 62 | train | envelope_db | 2.60 | 4.70 |
| 100 | train | decay_db_s | 2.24 | 6.38 |
| 66 | train | envelope_db | 2.74 | 4.80 |
| 60 | train | envelope_db | 2.12 | 3.64 |
| 59 | dev | early_db | 4.21 | 5.70 |
| 59 | dev | attack_db | 6.34 | 7.59 |
| 100 | train | sustain_db | 18.41 | 19.63 |
| 60 | train | sustain_db | 6.25 | 7.46 |
| 59 | dev | sustain_db | 5.65 | 6.80 |
| 59 | dev | noise_db | 10.21 | 11.21 |
| 66 | train | partial_db | 9.77 | 10.73 |
| 54 | train | envelope_db | 3.86 | 4.59 |
| 58 | train | noise_db | 6.16 | 6.87 |
| 52 | train | noise_db | 8.51 | 9.17 |
| 27 | train | tuning_cents | 5.49 | 6.12 |

## Paired changes

Only observations measurable in both runs contribute to each metric. Both level errors use the baseline full-case median gain (14.1010 dB). All metric tolerances are unchanged.

| role | metric | paired n | baseline | candidate | change | baseline only | candidate only | neither |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| dev | partial_db | 21 | 7.1469 | 7.1546 | 0.0077 | 0 | 0 | 0 |
| dev | tuning_cents | 21 | 2.4409 | 2.4614 | 0.0205 | 0 | 0 | 0 |
| dev | decay_db_s | 21 | 5.0971 | 5.1093 | 0.0121 | 0 | 0 | 0 |
| dev | attack_db | 21 | 7.7292 | 7.7689 | 0.0397 | 0 | 0 | 0 |
| dev | early_db | 21 | 8.8277 | 8.8601 | 0.0324 | 0 | 0 | 0 |
| dev | sustain_db | 21 | 9.2864 | 9.3750 | 0.0885 | 0 | 0 | 0 |
| dev | noise_db | 20 | 7.5400 | 7.5453 | 0.0053 | 0 | 0 | 1 |
| dev | ild_db | 21 | 6.7623 | 6.7698 | 0.0075 | 0 | 0 | 0 |
| dev | icc | 21 | 0.2282 | 0.2281 | -0.0000 | 0 | 0 | 0 |
| dev | envelope_db | 21 | 5.1241 | 5.1036 | -0.0205 | 0 | 0 | 0 |
| dev | rise_ms | 21 | 8.8383 | 8.5109 | -0.3274 | 0 | 0 | 0 |
| dev | level_db | 21 | 2.8512 | 2.7713 | -0.0800 | 0 | 0 | 0 |
| train | partial_db | 137 | 7.4219 | 7.3594 | -0.0625 | 0 | 0 | 0 |
| train | tuning_cents | 137 | 2.6174 | 2.6440 | 0.0267 | 0 | 0 | 0 |
| train | decay_db_s | 135 | 4.3534 | 4.4363 | 0.0829 | 0 | 0 | 2 |
| train | attack_db | 137 | 6.9152 | 6.9243 | 0.0090 | 0 | 0 | 0 |
| train | early_db | 137 | 8.3808 | 8.3360 | -0.0448 | 0 | 0 | 0 |
| train | sustain_db | 136 | 9.6189 | 9.7510 | 0.1321 | 0 | 0 | 1 |
| train | noise_db | 131 | 8.9247 | 8.9820 | 0.0573 | 0 | 0 | 6 |
| train | ild_db | 135 | 6.3953 | 6.3930 | -0.0023 | 0 | 0 | 2 |
| train | icc | 135 | 0.2206 | 0.2202 | -0.0004 | 0 | 0 | 2 |
| train | envelope_db | 137 | 4.0676 | 4.3047 | 0.2370 | 0 | 0 | 0 |
| train | rise_ms | 137 | 12.6832 | 10.9174 | -1.7658 | 0 | 0 | 0 |
| train | level_db | 137 | 3.5692 | 3.5369 | -0.0323 | 0 | 0 | 0 |

### Paired note regressions

| note | role | metric | paired n | baseline | candidate | change |
|---|---|---|---:|---:|---:|---:|
| 66 | train | sustain_db | 5 | 10.4073 | 12.5858 | 2.1784 |
| 62 | train | envelope_db | 5 | 2.6003 | 4.7025 | 2.1021 |
| 100 | train | decay_db_s | 3 | 2.2385 | 6.3811 | 4.1426 |
| 66 | train | envelope_db | 5 | 2.7381 | 4.8005 | 2.0624 |
| 60 | train | envelope_db | 5 | 2.1162 | 3.6408 | 1.5246 |
| 59 | dev | early_db | 1 | 4.2107 | 5.6968 | 1.4861 |
| 59 | dev | attack_db | 1 | 6.3364 | 7.5891 | 1.2526 |
| 100 | train | sustain_db | 3 | 18.4084 | 19.6295 | 1.2212 |
| 60 | train | sustain_db | 5 | 6.2458 | 7.4617 | 1.2159 |
| 59 | dev | sustain_db | 1 | 5.6488 | 6.7991 | 1.1503 |
| 59 | dev | noise_db | 1 | 10.2058 | 11.2121 | 1.0064 |
| 66 | train | partial_db | 5 | 9.7709 | 10.7315 | 0.9607 |
| 54 | train | envelope_db | 5 | 3.8642 | 4.5948 | 0.7307 |
| 58 | train | noise_db | 4 | 6.1586 | 6.8690 | 0.7103 |
| 52 | train | noise_db | 5 | 8.5073 | 9.1723 | 0.6650 |
| 27 | train | tuning_cents | 5 | 5.4913 | 6.1152 | 0.6240 |

### Metric availability changes

This table lists each change in the set of measurable observations. Only observations with both scores contribute to error changes.

None.
