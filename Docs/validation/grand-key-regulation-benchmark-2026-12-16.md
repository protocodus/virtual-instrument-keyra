# Recording benchmark for 3.5.0 against 3.4.4

`Tools/benchmark_recordings.py` scored the train and dev cases from `Tools/corpus/split-2026-10-27.json`. The split labels describe the corpus. They do not establish which recordings informed the model. The first tables show independently filtered means. Compare the same observations in the paired section. Lower errors are better.

## 3.4.4

| cases | partial_db | tuning_cents | decay_db_s | attack_db | early_db | sustain_db | noise_db | ild_db | icc | envelope_db | rise_ms | level_db |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| train (276) | 9.13 | 1.76 | 4.09 | 7.14 | 7.95 | 9.24 | 9.49 | 5.23 | 0.21 | 3.91 | 15.05 | 4.18 |
| dev (156) | 9.13 | 2.03 | 3.95 | 6.94 | 7.60 | 8.49 | 9.48 | 5.45 | 0.20 | 3.92 | 14.11 | 4.37 |
| train / bass A0-B2 (84) | 11.84 | 2.72 | 2.72 | 7.34 | 7.51 | 7.81 | 12.40 | 4.83 | 0.22 | 3.03 | 31.17 | 5.24 |
| train / middle C3-B5 (108) | 8.88 | 1.15 | 3.60 | 6.15 | 7.15 | 7.94 | 7.68 | 6.22 | 0.21 | 4.14 | 10.02 | 3.58 |
| train / treble C6-C8 (84) | 6.73 | 1.59 | 6.20 | 8.21 | 9.41 | 12.34 | 8.89 | 4.30 | 0.20 | 4.48 | 5.40 | 3.87 |
| dev / bass A0-B2 (44) | 12.07 | 3.46 | 2.53 | 7.33 | 7.33 | 7.35 | 11.98 | 4.48 | 0.21 | 2.65 | 33.18 | 5.34 |
| dev / middle C3-B5 (68) | 9.12 | 1.22 | 3.65 | 6.20 | 6.85 | 7.67 | 8.58 | 7.61 | 0.18 | 4.26 | 8.32 | 3.72 |
| dev / treble C6-C8 (44) | 6.20 | 1.84 | 5.86 | 7.70 | 9.03 | 10.90 | 8.38 | 2.98 | 0.23 | 4.67 | 3.99 | 4.39 |

## 3.5.0

| cases | partial_db | tuning_cents | decay_db_s | attack_db | early_db | sustain_db | noise_db | ild_db | icc | envelope_db | rise_ms | level_db |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| train (276) | 9.04 | 1.77 | 4.12 | 7.10 | 7.81 | 9.10 | 9.62 | 5.23 | 0.21 | 3.78 | 12.85 | 4.26 |
| dev (156) | 9.09 | 2.14 | 3.97 | 6.94 | 7.53 | 8.41 | 9.54 | 5.45 | 0.20 | 3.83 | 11.96 | 4.44 |
| train / bass A0-B2 (84) | 11.69 | 2.96 | 2.68 | 7.22 | 7.20 | 7.64 | 12.69 | 4.83 | 0.22 | 3.22 | 25.88 | 5.64 |
| train / middle C3-B5 (108) | 8.79 | 1.05 | 3.72 | 6.15 | 7.05 | 7.72 | 7.81 | 6.23 | 0.22 | 3.68 | 8.50 | 3.49 |
| train / treble C6-C8 (84) | 6.71 | 1.52 | 6.20 | 8.19 | 9.40 | 12.33 | 8.88 | 4.29 | 0.20 | 4.47 | 5.40 | 3.88 |
| dev / bass A0-B2 (44) | 11.99 | 3.89 | 2.52 | 7.26 | 7.13 | 7.26 | 12.19 | 4.47 | 0.21 | 2.76 | 26.70 | 5.70 |
| dev / middle C3-B5 (68) | 9.08 | 1.15 | 3.71 | 6.24 | 6.82 | 7.56 | 8.59 | 7.61 | 0.18 | 3.99 | 7.57 | 3.66 |
| dev / treble C6-C8 (44) | 6.20 | 1.92 | 5.86 | 7.69 | 9.01 | 10.89 | 8.37 | 2.97 | 0.23 | 4.67 | 3.99 | 4.40 |

## Independent-sample regressions (legacy)

Every note and role where 3.5.0 is worse than 3.4.4 by more than the tolerance (partial_db 0.5, tuning_cents 0.5, decay_db_s 1, attack_db 0.5, early_db 0.5, sustain_db 0.5, noise_db 0.5, ild_db 0.5, icc 0.02, envelope_db 0.5, rise_ms 1, level_db 0.5), largest first.

| note | role | metric | 3.4.4 | 3.5.0 |
|---|---|---|---|---|
| 21 | train | level_db | 5.60 | 6.90 |
| 21 | dev | tuning_cents | 4.79 | 5.86 |
| 21 | train | tuning_cents | 4.81 | 5.87 |
| 21 | dev | level_db | 5.25 | 6.29 |
| 36 | dev | envelope_db | 4.70 | 5.67 |
| 36 | dev | noise_db | 10.63 | 11.53 |
| 36 | train | envelope_db | 4.64 | 5.54 |
| 24 | train | level_db | 5.69 | 6.56 |
| 36 | train | noise_db | 11.46 | 12.31 |
| 21 | dev | partial_db | 13.08 | 13.89 |
| 69 | train | partial_db | 8.74 | 9.51 |
| 69 | dev | partial_db | 9.05 | 9.80 |
| 27 | dev | tuning_cents | 4.72 | 5.46 |
| 42 | dev | envelope_db | 2.43 | 3.13 |
| 21 | train | partial_db | 13.31 | 14.00 |
| 42 | train | envelope_db | 2.47 | 3.16 |
| 57 | train | noise_db | 10.66 | 11.26 |
| 24 | dev | level_db | 4.96 | 5.54 |
| 57 | dev | noise_db | 9.74 | 10.31 |
| 45 | dev | noise_db | 11.00 | 11.55 |
| 54 | dev | noise_db | 10.91 | 11.44 |

## Paired changes

Only observations measurable in both runs contribute to each metric. Both level errors use the baseline full-case median gain (25.1398 dB). All metric tolerances are unchanged.

| role | metric | paired n | baseline | candidate | change | baseline only | candidate only | neither |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| dev | partial_db | 156 | 9.1302 | 9.0896 | -0.0407 | 0 | 0 | 0 |
| dev | tuning_cents | 156 | 2.0257 | 2.1409 | 0.1152 | 0 | 0 | 0 |
| dev | decay_db_s | 155 | 3.9458 | 3.9694 | 0.0236 | 0 | 0 | 1 |
| dev | attack_db | 156 | 6.9434 | 6.9357 | -0.0077 | 0 | 0 | 0 |
| dev | early_db | 156 | 7.5989 | 7.5287 | -0.0701 | 0 | 0 | 0 |
| dev | sustain_db | 156 | 8.4926 | 8.4138 | -0.0788 | 0 | 0 | 0 |
| dev | noise_db | 156 | 9.4833 | 9.5428 | 0.0594 | 0 | 0 | 0 |
| dev | ild_db | 154 | 5.4514 | 5.4474 | -0.0040 | 0 | 0 | 2 |
| dev | icc | 154 | 0.2036 | 0.2043 | 0.0007 | 0 | 0 | 2 |
| dev | envelope_db | 156 | 3.9220 | 3.8336 | -0.0884 | 0 | 0 | 0 |
| dev | rise_ms | 156 | 14.1128 | 11.9569 | -2.1560 | 0 | 0 | 0 |
| dev | level_db | 156 | 4.3658 | 4.4353 | 0.0695 | 0 | 0 | 0 |
| train | partial_db | 276 | 9.1254 | 9.0391 | -0.0863 | 0 | 0 | 0 |
| train | tuning_cents | 276 | 1.7610 | 1.7748 | 0.0138 | 0 | 0 | 0 |
| train | decay_db_s | 271 | 4.0868 | 4.1202 | 0.0334 | 0 | 0 | 5 |
| train | attack_db | 276 | 7.1386 | 7.0987 | -0.0398 | 0 | 0 | 0 |
| train | early_db | 276 | 7.9465 | 7.8100 | -0.1365 | 0 | 0 | 0 |
| train | sustain_db | 276 | 9.2381 | 9.1010 | -0.1370 | 0 | 0 | 0 |
| train | noise_db | 276 | 9.4869 | 9.6210 | 0.1341 | 0 | 0 | 0 |
| train | ild_db | 270 | 5.2342 | 5.2345 | 0.0003 | 0 | 0 | 6 |
| train | icc | 270 | 0.2121 | 0.2124 | 0.0004 | 0 | 0 | 6 |
| train | envelope_db | 276 | 3.9064 | 3.7794 | -0.1270 | 0 | 0 | 0 |
| train | rise_ms | 276 | 15.0526 | 12.8462 | -2.2064 | 0 | 0 | 0 |
| train | level_db | 276 | 4.1751 | 4.2680 | 0.0929 | 0 | 0 | 0 |

### Paired note regressions

| note | role | metric | paired n | baseline | candidate | change |
|---|---|---|---:|---:|---:|---:|
| 21 | train | level_db | 12 | 5.5953 | 7.0612 | 1.4659 |
| 21 | dev | level_db | 4 | 5.2484 | 6.4475 | 1.1991 |
| 21 | dev | tuning_cents | 4 | 4.7933 | 5.8582 | 1.0648 |
| 21 | train | tuning_cents | 12 | 4.8132 | 5.8709 | 1.0576 |
| 24 | train | level_db | 12 | 5.6862 | 6.6967 | 1.0105 |
| 36 | dev | envelope_db | 4 | 4.6990 | 5.6708 | 0.9718 |
| 36 | dev | noise_db | 4 | 10.6290 | 11.5332 | 0.9042 |
| 36 | train | envelope_db | 12 | 4.6429 | 5.5405 | 0.8976 |
| 36 | train | noise_db | 12 | 11.4614 | 12.3081 | 0.8468 |
| 21 | dev | partial_db | 4 | 13.0771 | 13.8890 | 0.8118 |
| 69 | train | partial_db | 12 | 8.7433 | 9.5149 | 0.7715 |
| 69 | dev | partial_db | 4 | 9.0482 | 9.8022 | 0.7540 |
| 27 | dev | tuning_cents | 16 | 4.7176 | 5.4599 | 0.7422 |
| 24 | dev | level_db | 4 | 4.9574 | 5.6729 | 0.7155 |
| 42 | dev | envelope_db | 4 | 2.4283 | 3.1266 | 0.6983 |
| 21 | train | partial_db | 12 | 13.3059 | 13.9993 | 0.6934 |
| 42 | train | envelope_db | 12 | 2.4723 | 3.1632 | 0.6910 |
| 57 | train | noise_db | 12 | 10.6624 | 11.2643 | 0.6019 |
| 57 | dev | noise_db | 4 | 9.7424 | 10.3077 | 0.5653 |
| 45 | dev | noise_db | 4 | 10.9969 | 11.5467 | 0.5497 |
| 54 | dev | noise_db | 4 | 10.9134 | 11.4372 | 0.5239 |

### Metric availability changes

This table lists each change in the set of measurable observations. Only observations with both scores contribute to error changes.

None.
