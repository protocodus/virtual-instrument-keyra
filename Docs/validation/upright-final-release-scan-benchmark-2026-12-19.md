# Recording benchmark for 3.6.0 against 3.5.2

`Tools/benchmark_recordings.py` scored the train and dev cases from `Tools/corpus/split-helsinki-2026-10-28.json`. The split labels describe the corpus. They do not establish which recordings informed the model. The first tables show independently filtered means. Compare the same observations in the paired section. Lower errors are better.

## 3.5.2

| cases | partial_db | tuning_cents | decay_db_s | attack_db | early_db | sustain_db | noise_db | ild_db | icc | envelope_db | rise_ms | level_db |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| train (137) | 7.35 | 2.66 | 4.45 | 6.95 | 8.40 | 9.74 | 9.02 | 6.45 | 0.22 | 4.26 | 10.53 | 3.61 |
| dev (21) | 7.19 | 2.41 | 5.03 | 7.75 | 8.87 | 9.32 | 7.58 | 6.61 | 0.23 | 5.03 | 8.51 | 2.66 |
| train / bass A0-B2 (30) | 10.13 | 4.05 | 4.60 | 7.38 | 8.16 | 8.72 | 11.37 | 7.42 | 0.20 | 3.03 | 13.65 | 3.63 |
| train / middle C3-B5 (69) | 7.62 | 2.61 | 4.06 | 6.60 | 7.95 | 8.49 | 8.63 | 6.46 | 0.18 | 4.20 | 12.91 | 3.62 |
| train / treble C6-C8 (38) | 4.66 | 1.65 | 5.08 | 7.26 | 9.40 | 12.90 | 8.08 | 5.62 | 0.33 | 5.35 | 3.74 | 3.59 |
| dev / bass A0-B2 (5) | 9.23 | 2.23 | 2.52 | 9.82 | 10.65 | 8.35 | 7.35 | 4.46 | 0.27 | 2.72 | 11.10 | 3.36 |
| dev / middle C3-B5 (11) | 6.97 | 1.84 | 4.18 | 6.43 | 7.67 | 8.28 | 7.10 | 8.66 | 0.19 | 4.82 | 9.92 | 2.72 |
| dev / treble C6-C8 (5) | 5.63 | 3.84 | 9.43 | 8.59 | 9.72 | 12.58 | 8.83 | 4.26 | 0.29 | 7.77 | 2.83 | 1.81 |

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

## Independent-sample regressions (legacy)

Every note and role where 3.6.0 is worse than 3.5.2 by more than the tolerance (partial_db 0.5, tuning_cents 0.5, decay_db_s 1, attack_db 0.5, early_db 0.5, sustain_db 0.5, noise_db 0.5, ild_db 0.5, icc 0.02, envelope_db 0.5, rise_ms 1, level_db 0.5), largest first.

| note | role | metric | 3.5.2 | 3.6.0 |
|---|---|---|---|---|
| 103 | train | decay_db_s | 3.00 | 9.36 |
| 96 | train | level_db | 5.81 | 7.35 |
| 84 | train | sustain_db | 9.10 | 10.40 |
| 96 | train | decay_db_s | 4.47 | 7.02 |
| 59 | dev | rise_ms | 5.71 | 8.17 |
| 94 | train | level_db | 3.89 | 5.07 |
| 92 | train | decay_db_s | 1.47 | 3.54 |
| 100 | train | level_db | 1.64 | 2.61 |
| 82 | train | early_db | 8.95 | 9.90 |
| 84 | train | envelope_db | 5.18 | 6.05 |
| 103 | train | partial_db | 3.51 | 4.29 |
| 78 | train | tuning_cents | 3.58 | 4.36 |
| 54 | train | sustain_db | 8.54 | 9.30 |
| 68 | train | envelope_db | 5.42 | 6.10 |
| 33 | train | rise_ms | 9.06 | 10.42 |
| 59 | dev | envelope_db | 4.39 | 5.05 |
| 59 | dev | ild_db | 8.06 | 8.72 |
| 103 | train | sustain_db | 19.73 | 20.38 |
| 84 | train | partial_db | 5.28 | 5.92 |
| 66 | train | partial_db | 10.52 | 11.15 |
| 100 | train | tuning_cents | 1.58 | 2.20 |
| 96 | train | envelope_db | 4.21 | 4.83 |
| 62 | train | rise_ms | 16.48 | 17.68 |
| 62 | train | sustain_db | 7.68 | 8.28 |
| 78 | train | sustain_db | 10.39 | 10.97 |
| 48 | train | rise_ms | 6.33 | 7.49 |
| 54 | train | partial_db | 9.35 | 9.93 |
| 76 | train | tuning_cents | 3.89 | 4.45 |
| 74 | train | icc | 0.15 | 0.17 |
| 100 | train | partial_db | 4.59 | 5.14 |

## Paired changes

Only observations measurable in both runs contribute to each metric. Both level errors use the baseline full-case median gain (14.0942 dB). All metric tolerances are unchanged.

| role | metric | paired n | baseline | candidate | change | baseline only | candidate only | neither |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| dev | partial_db | 21 | 7.1868 | 7.3946 | 0.2078 | 0 | 0 | 0 |
| dev | tuning_cents | 21 | 2.4101 | 2.4326 | 0.0225 | 0 | 0 | 0 |
| dev | decay_db_s | 21 | 5.0340 | 4.0835 | -0.9505 | 0 | 0 | 0 |
| dev | attack_db | 21 | 7.7503 | 7.6233 | -0.1271 | 0 | 0 | 0 |
| dev | early_db | 21 | 8.8663 | 8.9127 | 0.0464 | 0 | 0 | 0 |
| dev | sustain_db | 21 | 9.3212 | 9.3135 | -0.0076 | 0 | 0 | 0 |
| dev | noise_db | 20 | 7.5813 | 7.4086 | -0.1728 | 0 | 0 | 1 |
| dev | ild_db | 21 | 6.6133 | 6.6117 | -0.0016 | 0 | 0 | 0 |
| dev | icc | 21 | 0.2293 | 0.2287 | -0.0006 | 0 | 0 | 0 |
| dev | envelope_db | 21 | 5.0251 | 4.8583 | -0.1668 | 0 | 0 | 0 |
| dev | rise_ms | 21 | 8.5119 | 8.6518 | 0.1399 | 0 | 0 | 0 |
| dev | level_db | 21 | 2.6593 | 2.4933 | -0.1660 | 0 | 0 | 0 |
| train | partial_db | 137 | 7.3487 | 7.5158 | 0.1672 | 0 | 0 | 0 |
| train | tuning_cents | 137 | 2.6585 | 2.7919 | 0.1333 | 0 | 0 | 0 |
| train | decay_db_s | 135 | 4.4515 | 4.4571 | 0.0056 | 0 | 0 | 2 |
| train | attack_db | 137 | 6.9548 | 6.7723 | -0.1826 | 0 | 0 | 0 |
| train | early_db | 137 | 8.3982 | 8.3736 | -0.0247 | 0 | 0 | 0 |
| train | sustain_db | 136 | 9.7387 | 9.4671 | -0.2715 | 0 | 1 | 0 |
| train | noise_db | 131 | 9.0163 | 8.7572 | -0.2591 | 0 | 0 | 6 |
| train | ild_db | 135 | 6.4489 | 6.4021 | -0.0468 | 0 | 0 | 2 |
| train | icc | 135 | 0.2202 | 0.2207 | 0.0005 | 0 | 0 | 2 |
| train | envelope_db | 137 | 4.2622 | 4.3230 | 0.0607 | 0 | 0 | 0 |
| train | rise_ms | 137 | 10.5275 | 10.1861 | -0.3414 | 0 | 0 | 0 |
| train | level_db | 137 | 3.6136 | 3.6538 | 0.0402 | 0 | 0 | 0 |

### Paired note regressions

| note | role | metric | paired n | baseline | candidate | change |
|---|---|---|---:|---:|---:|---:|
| 103 | train | decay_db_s | 3 | 2.9956 | 9.3582 | 6.3626 |
| 96 | train | level_db | 5 | 5.8124 | 7.8748 | 2.0624 |
| 94 | train | level_db | 5 | 3.8908 | 5.5949 | 1.7041 |
| 84 | train | sustain_db | 5 | 9.1007 | 10.4045 | 1.3038 |
| 96 | train | decay_db_s | 5 | 4.4681 | 7.0247 | 2.5566 |
| 100 | train | level_db | 4 | 1.6393 | 2.8748 | 1.2354 |
| 59 | dev | rise_ms | 1 | 5.7083 | 8.1667 | 2.4583 |
| 92 | train | decay_db_s | 5 | 1.4666 | 3.5423 | 2.0756 |
| 82 | train | early_db | 5 | 8.9499 | 9.9044 | 0.9546 |
| 84 | train | envelope_db | 5 | 5.1784 | 6.0453 | 0.8669 |
| 103 | train | partial_db | 4 | 3.5138 | 4.2941 | 0.7803 |
| 78 | train | tuning_cents | 5 | 3.5849 | 4.3586 | 0.7737 |
| 54 | train | sustain_db | 5 | 8.5407 | 9.2954 | 0.7547 |
| 68 | train | envelope_db | 5 | 5.4211 | 6.1018 | 0.6807 |
| 33 | train | rise_ms | 5 | 9.0625 | 10.4167 | 1.3542 |
| 59 | dev | envelope_db | 1 | 4.3881 | 5.0484 | 0.6603 |
| 59 | dev | ild_db | 1 | 8.0606 | 8.7163 | 0.6556 |
| 103 | train | sustain_db | 4 | 19.7314 | 20.3828 | 0.6515 |
| 84 | train | partial_db | 5 | 5.2817 | 5.9182 | 0.6365 |
| 66 | train | partial_db | 5 | 10.5186 | 11.1543 | 0.6357 |
| 100 | train | tuning_cents | 4 | 1.5763 | 2.1996 | 0.6232 |
| 96 | train | envelope_db | 5 | 4.2113 | 4.8252 | 0.6139 |
| 62 | train | rise_ms | 5 | 16.4750 | 17.6792 | 1.2042 |
| 62 | train | sustain_db | 5 | 7.6802 | 8.2773 | 0.5971 |
| 78 | train | sustain_db | 5 | 10.3864 | 10.9743 | 0.5878 |
| 48 | train | rise_ms | 5 | 6.3292 | 7.4875 | 1.1583 |
| 54 | train | partial_db | 5 | 9.3506 | 9.9258 | 0.5752 |
| 76 | train | tuning_cents | 5 | 3.8879 | 4.4546 | 0.5667 |
| 74 | train | icc | 5 | 0.1482 | 0.1700 | 0.0218 |
| 100 | train | partial_db | 4 | 4.5932 | 5.1357 | 0.5425 |

### Metric availability changes

This table lists each change in the set of measurable observations. Only observations with both scores contribute to error changes.

| case | note | role | metric | change | baseline | candidate |
|---|---|---|---|---|---:|---:|
| n100v1r1 | 100 | train | sustain_db | gained | - | 12.0574 |
