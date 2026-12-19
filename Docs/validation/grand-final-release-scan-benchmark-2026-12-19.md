# Recording benchmark for 3.6.0 against 3.5.2

`Tools/benchmark_recordings.py` scored the train and dev cases from `Tools/corpus/split-2026-10-27.json`. The split labels describe the corpus. They do not establish which recordings informed the model. The first tables show independently filtered means. Compare the same observations in the paired section. Lower errors are better.

## 3.5.2

| cases | partial_db | tuning_cents | decay_db_s | attack_db | early_db | sustain_db | noise_db | ild_db | icc | envelope_db | rise_ms | level_db |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| train (276) | 9.01 | 1.84 | 4.12 | 7.10 | 7.82 | 9.10 | 9.68 | 5.06 | 0.21 | 3.81 | 12.65 | 4.31 |
| dev (156) | 9.08 | 2.15 | 3.97 | 6.94 | 7.56 | 8.41 | 9.59 | 5.37 | 0.20 | 3.85 | 11.91 | 4.46 |
| train / bass A0-B2 (84) | 11.66 | 2.99 | 2.68 | 7.21 | 7.20 | 7.62 | 12.72 | 4.80 | 0.22 | 3.22 | 24.90 | 5.64 |
| train / middle C3-B5 (108) | 8.73 | 1.08 | 3.69 | 6.15 | 7.02 | 7.71 | 7.85 | 6.07 | 0.20 | 3.68 | 8.75 | 3.51 |
| train / treble C6-C8 (84) | 6.71 | 1.68 | 6.23 | 8.22 | 9.49 | 12.36 | 9.00 | 3.94 | 0.20 | 4.56 | 5.40 | 4.01 |
| dev / bass A0-B2 (44) | 12.01 | 3.94 | 2.51 | 7.25 | 7.13 | 7.24 | 12.16 | 4.50 | 0.21 | 2.76 | 26.64 | 5.69 |
| dev / middle C3-B5 (68) | 9.03 | 1.13 | 3.72 | 6.22 | 6.82 | 7.53 | 8.61 | 7.51 | 0.17 | 4.01 | 7.50 | 3.67 |
| dev / treble C6-C8 (44) | 6.23 | 1.91 | 5.88 | 7.75 | 9.13 | 10.94 | 8.52 | 2.81 | 0.23 | 4.70 | 3.99 | 4.45 |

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

## Independent-sample regressions (legacy)

Every note and role where 3.6.0 is worse than 3.5.2 by more than the tolerance (partial_db 0.5, tuning_cents 0.5, decay_db_s 1, attack_db 0.5, early_db 0.5, sustain_db 0.5, noise_db 0.5, ild_db 0.5, icc 0.02, envelope_db 0.5, rise_ms 1, level_db 0.5), largest first.

| note | role | metric | 3.5.2 | 3.6.0 |
|---|---|---|---|---|
| 66 | dev | sustain_db | 7.99 | 9.65 |
| 66 | train | sustain_db | 8.32 | 9.91 |
| 66 | dev | ild_db | 6.28 | 7.86 |
| 66 | train | ild_db | 6.14 | 7.66 |
| 108 | dev | decay_db_s | 4.15 | 6.92 |
| 66 | dev | partial_db | 10.55 | 11.93 |
| 99 | dev | rise_ms | 2.01 | 4.77 |
| 90 | dev | tuning_cents | 3.25 | 4.58 |
| 66 | train | partial_db | 10.96 | 12.24 |
| 90 | train | tuning_cents | 3.38 | 4.65 |
| 96 | dev | tuning_cents | 1.70 | 2.93 |
| 105 | train | partial_db | 4.34 | 5.45 |
| 81 | dev | ild_db | 5.69 | 6.77 |
| 105 | dev | partial_db | 4.07 | 5.14 |
| 81 | train | ild_db | 5.96 | 6.99 |
| 75 | dev | ild_db | 12.06 | 13.08 |
| 81 | dev | envelope_db | 4.25 | 5.27 |
| 96 | train | tuning_cents | 1.73 | 2.74 |
| 108 | train | decay_db_s | 4.97 | 6.95 |
| 69 | train | partial_db | 9.27 | 10.25 |
| 75 | dev | partial_db | 7.83 | 8.79 |
| 81 | train | envelope_db | 3.98 | 4.91 |
| 105 | dev | sustain_db | 10.50 | 11.42 |
| 108 | dev | sustain_db | 22.01 | 22.91 |
| 81 | dev | sustain_db | 7.35 | 8.21 |
| 69 | dev | partial_db | 9.57 | 10.39 |
| 84 | train | level_db | 4.11 | 4.92 |
| 93 | train | attack_db | 6.18 | 6.97 |
| 81 | train | sustain_db | 8.01 | 8.79 |
| 93 | train | early_db | 7.84 | 8.60 |
| 84 | dev | sustain_db | 16.08 | 16.84 |
| 75 | dev | sustain_db | 8.30 | 9.05 |
| 93 | dev | early_db | 7.94 | 8.67 |
| 84 | dev | level_db | 3.68 | 4.40 |
| 108 | train | sustain_db | 22.34 | 23.05 |
| 93 | train | partial_db | 4.54 | 5.23 |
| 81 | dev | partial_db | 5.22 | 5.91 |
| 84 | train | early_db | 11.54 | 12.22 |
| 84 | dev | early_db | 11.94 | 12.61 |
| 93 | dev | attack_db | 6.07 | 6.72 |
| 84 | dev | noise_db | 10.81 | 11.46 |
| 84 | train | noise_db | 10.92 | 11.56 |
| 105 | train | sustain_db | 11.21 | 11.84 |
| 24 | dev | rise_ms | 35.33 | 36.57 |
| 54 | dev | sustain_db | 5.96 | 6.58 |
| 54 | train | sustain_db | 6.26 | 6.86 |
| 84 | train | sustain_db | 15.51 | 16.08 |
| 66 | train | icc | 0.12 | 0.15 |
| 66 | train | early_db | 7.60 | 8.17 |
| 81 | train | partial_db | 5.37 | 5.93 |
| 66 | dev | early_db | 7.38 | 7.93 |
| 81 | train | early_db | 7.82 | 8.37 |
| 102 | dev | decay_db_s | 1.96 | 3.04 |
| 81 | dev | early_db | 7.76 | 8.27 |
| 54 | dev | noise_db | 11.46 | 11.96 |

## Paired changes

Only observations measurable in both runs contribute to each metric. Both level errors use the baseline full-case median gain (25.2852 dB). All metric tolerances are unchanged.

| role | metric | paired n | baseline | candidate | change | baseline only | candidate only | neither |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| dev | partial_db | 156 | 9.0810 | 9.4035 | 0.3225 | 0 | 0 | 0 |
| dev | tuning_cents | 156 | 2.1463 | 2.1961 | 0.0498 | 0 | 0 | 0 |
| dev | decay_db_s | 155 | 3.9740 | 3.8676 | -0.1063 | 0 | 0 | 1 |
| dev | attack_db | 156 | 6.9442 | 6.7117 | -0.2325 | 0 | 0 | 0 |
| dev | early_db | 156 | 7.5579 | 7.2463 | -0.3116 | 0 | 0 | 0 |
| dev | sustain_db | 156 | 8.4089 | 8.5215 | 0.1126 | 0 | 0 | 0 |
| dev | noise_db | 156 | 9.5868 | 9.2156 | -0.3713 | 0 | 0 | 0 |
| dev | ild_db | 154 | 5.3667 | 5.3197 | -0.0470 | 0 | 0 | 2 |
| dev | icc | 154 | 0.2003 | 0.1955 | -0.0048 | 0 | 0 | 2 |
| dev | envelope_db | 156 | 3.8510 | 3.7243 | -0.1267 | 0 | 0 | 0 |
| dev | rise_ms | 156 | 11.9123 | 11.0338 | -0.8785 | 0 | 0 | 0 |
| dev | level_db | 156 | 4.4617 | 3.8442 | -0.6175 | 0 | 0 | 0 |
| train | partial_db | 276 | 9.0081 | 9.3072 | 0.2991 | 0 | 0 | 0 |
| train | tuning_cents | 276 | 1.8437 | 1.9530 | 0.1093 | 0 | 0 | 0 |
| train | decay_db_s | 271 | 4.1159 | 3.9398 | -0.1762 | 0 | 0 | 5 |
| train | attack_db | 276 | 7.1030 | 6.9423 | -0.1607 | 0 | 0 | 0 |
| train | early_db | 276 | 7.8246 | 7.5960 | -0.2286 | 0 | 0 | 0 |
| train | sustain_db | 276 | 9.0964 | 9.1449 | 0.0485 | 0 | 0 | 0 |
| train | noise_db | 276 | 9.6813 | 9.3678 | -0.3135 | 0 | 0 | 0 |
| train | ild_db | 270 | 5.0611 | 4.9659 | -0.0952 | 0 | 0 | 6 |
| train | icc | 270 | 0.2073 | 0.2063 | -0.0009 | 0 | 0 | 6 |
| train | envelope_db | 276 | 3.8072 | 3.6022 | -0.2050 | 0 | 0 | 0 |
| train | rise_ms | 276 | 12.6479 | 11.3908 | -1.2571 | 0 | 0 | 0 |
| train | level_db | 276 | 4.3121 | 4.0005 | -0.3116 | 0 | 0 | 0 |

### Paired note regressions

| note | role | metric | paired n | baseline | candidate | change |
|---|---|---|---:|---:|---:|---:|
| 66 | dev | sustain_db | 4 | 7.9922 | 9.6509 | 1.6587 |
| 66 | train | sustain_db | 12 | 8.3166 | 9.9088 | 1.5923 |
| 66 | dev | ild_db | 4 | 6.2844 | 7.8626 | 1.5782 |
| 66 | train | ild_db | 12 | 6.1408 | 7.6639 | 1.5230 |
| 108 | dev | decay_db_s | 3 | 4.1467 | 6.9229 | 2.7762 |
| 66 | dev | partial_db | 4 | 10.5476 | 11.9284 | 1.3808 |
| 99 | dev | rise_ms | 16 | 2.0091 | 4.7669 | 2.7578 |
| 90 | dev | tuning_cents | 4 | 3.2452 | 4.5772 | 1.3320 |
| 66 | train | partial_db | 12 | 10.9625 | 12.2376 | 1.2751 |
| 90 | train | tuning_cents | 12 | 3.3842 | 4.6528 | 1.2686 |
| 96 | dev | tuning_cents | 4 | 1.7047 | 2.9290 | 1.2243 |
| 105 | train | partial_db | 12 | 4.3414 | 5.4536 | 1.1122 |
| 81 | dev | ild_db | 4 | 5.6895 | 6.7730 | 1.0836 |
| 105 | dev | partial_db | 4 | 4.0731 | 5.1350 | 1.0619 |
| 81 | train | ild_db | 12 | 5.9563 | 6.9875 | 1.0312 |
| 75 | dev | ild_db | 16 | 12.0581 | 13.0791 | 1.0210 |
| 81 | dev | envelope_db | 4 | 4.2535 | 5.2658 | 1.0123 |
| 96 | train | tuning_cents | 12 | 1.7335 | 2.7353 | 1.0018 |
| 108 | train | decay_db_s | 8 | 4.9658 | 6.9463 | 1.9805 |
| 69 | train | partial_db | 12 | 9.2687 | 10.2487 | 0.9800 |
| 75 | dev | partial_db | 16 | 7.8340 | 8.7922 | 0.9582 |
| 81 | train | envelope_db | 12 | 3.9760 | 4.9054 | 0.9294 |
| 105 | dev | sustain_db | 4 | 10.4994 | 11.4164 | 0.9170 |
| 108 | dev | sustain_db | 4 | 22.0136 | 22.9082 | 0.8946 |
| 81 | dev | sustain_db | 4 | 7.3476 | 8.2053 | 0.8577 |
| 69 | dev | partial_db | 4 | 9.5734 | 10.3852 | 0.8118 |
| 93 | train | attack_db | 12 | 6.1784 | 6.9738 | 0.7955 |
| 81 | train | sustain_db | 12 | 8.0097 | 8.7894 | 0.7797 |
| 93 | train | early_db | 12 | 7.8388 | 8.6043 | 0.7655 |
| 84 | dev | sustain_db | 4 | 16.0767 | 16.8410 | 0.7643 |
| 75 | dev | sustain_db | 16 | 8.3033 | 9.0518 | 0.7485 |
| 93 | dev | early_db | 4 | 7.9413 | 8.6725 | 0.7312 |
| 108 | train | sustain_db | 12 | 22.3425 | 23.0464 | 0.7039 |
| 93 | train | partial_db | 12 | 4.5367 | 5.2301 | 0.6935 |
| 81 | dev | partial_db | 4 | 5.2211 | 5.9054 | 0.6843 |
| 84 | train | early_db | 12 | 11.5429 | 12.2199 | 0.6770 |
| 84 | dev | early_db | 4 | 11.9433 | 12.6118 | 0.6685 |
| 93 | dev | attack_db | 4 | 6.0673 | 6.7214 | 0.6541 |
| 84 | dev | noise_db | 4 | 10.8140 | 11.4583 | 0.6443 |
| 84 | train | noise_db | 12 | 10.9206 | 11.5609 | 0.6403 |
| 105 | train | sustain_db | 12 | 11.2088 | 11.8436 | 0.6347 |
| 24 | dev | rise_ms | 4 | 35.3333 | 36.5677 | 1.2344 |
| 54 | dev | sustain_db | 4 | 5.9643 | 6.5784 | 0.6140 |
| 54 | train | sustain_db | 12 | 6.2613 | 6.8593 | 0.5980 |
| 84 | train | sustain_db | 12 | 15.5072 | 16.0837 | 0.5765 |
| 66 | train | icc | 12 | 0.1233 | 0.1461 | 0.0228 |
| 66 | train | early_db | 12 | 7.5986 | 8.1663 | 0.5677 |
| 81 | train | partial_db | 12 | 5.3669 | 5.9313 | 0.5644 |
| 66 | dev | early_db | 4 | 7.3849 | 7.9335 | 0.5486 |
| 81 | train | early_db | 12 | 7.8214 | 8.3659 | 0.5445 |
| 102 | dev | decay_db_s | 4 | 1.9570 | 3.0416 | 1.0846 |
| 81 | dev | early_db | 4 | 7.7612 | 8.2664 | 0.5052 |
| 54 | dev | noise_db | 4 | 11.4617 | 11.9646 | 0.5028 |

### Metric availability changes

This table lists each change in the set of measurable observations. Only observations with both scores contribute to error changes.

None.
