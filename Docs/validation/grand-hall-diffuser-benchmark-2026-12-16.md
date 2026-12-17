# Recording benchmark for 3.5.1 against 3.5.0

`Tools/benchmark_recordings.py` scored the train and dev cases from `Tools/corpus/split-2026-10-27.json`. The split labels describe the corpus. They do not establish which recordings informed the model. The first tables show independently filtered means. Compare the same observations in the paired section. Lower errors are better.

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

## 3.5.1

| cases | partial_db | tuning_cents | decay_db_s | attack_db | early_db | sustain_db | noise_db | ild_db | icc | envelope_db | rise_ms | level_db |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| train (276) | 9.03 | 1.81 | 4.12 | 7.10 | 7.82 | 9.11 | 9.64 | 5.06 | 0.21 | 3.81 | 12.88 | 4.30 |
| dev (156) | 9.09 | 2.12 | 3.96 | 6.93 | 7.53 | 8.41 | 9.54 | 5.37 | 0.20 | 3.85 | 11.90 | 4.45 |
| train / bass A0-B2 (84) | 11.66 | 3.01 | 2.68 | 7.21 | 7.21 | 7.63 | 12.71 | 4.80 | 0.22 | 3.21 | 25.71 | 5.63 |
| train / middle C3-B5 (108) | 8.79 | 1.07 | 3.70 | 6.16 | 7.04 | 7.74 | 7.81 | 6.07 | 0.20 | 3.68 | 8.72 | 3.50 |
| train / treble C6-C8 (84) | 6.70 | 1.55 | 6.23 | 8.19 | 9.45 | 12.34 | 8.90 | 3.94 | 0.20 | 4.56 | 5.40 | 4.01 |
| dev / bass A0-B2 (44) | 11.97 | 3.94 | 2.50 | 7.25 | 7.14 | 7.25 | 12.20 | 4.50 | 0.21 | 2.75 | 26.63 | 5.68 |
| dev / middle C3-B5 (68) | 9.06 | 1.14 | 3.72 | 6.23 | 6.83 | 7.54 | 8.60 | 7.50 | 0.18 | 4.00 | 7.47 | 3.67 |
| dev / treble C6-C8 (44) | 6.27 | 1.81 | 5.81 | 7.68 | 8.99 | 10.90 | 8.35 | 2.82 | 0.23 | 4.71 | 3.99 | 4.44 |

## Independent-sample regressions (legacy)

Every note and role where 3.5.1 is worse than 3.5.0 by more than the tolerance (partial_db 0.5, tuning_cents 0.5, decay_db_s 1, attack_db 0.5, early_db 0.5, sustain_db 0.5, noise_db 0.5, ild_db 0.5, icc 0.02, envelope_db 0.5, rise_ms 1, level_db 0.5), largest first.

| note | role | metric | 3.5.0 | 3.5.1 |
|---|---|---|---|---|
| 33 | train | rise_ms | 27.94 | 32.35 |
| 36 | dev | rise_ms | 16.51 | 20.25 |
| 105 | dev | level_db | 5.32 | 6.39 |
| 105 | train | level_db | 5.00 | 6.05 |
| 54 | train | rise_ms | 8.25 | 10.33 |
| 90 | dev | partial_db | 5.92 | 6.80 |
| 105 | dev | early_db | 8.64 | 9.31 |
| 105 | train | early_db | 8.64 | 9.29 |
| 105 | dev | envelope_db | 5.79 | 6.44 |
| 66 | train | rise_ms | 15.72 | 16.89 |
| 105 | train | envelope_db | 4.32 | 4.87 |
| 105 | dev | noise_db | 8.25 | 8.78 |

## Paired changes

Only observations measurable in both runs contribute to each metric. Both level errors use the baseline full-case median gain (25.2990 dB). All metric tolerances are unchanged.

| role | metric | paired n | baseline | candidate | change | baseline only | candidate only | neither |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| dev | partial_db | 156 | 9.0896 | 9.0921 | 0.0025 | 0 | 0 | 0 |
| dev | tuning_cents | 156 | 2.1409 | 2.1185 | -0.0224 | 0 | 0 | 0 |
| dev | decay_db_s | 155 | 3.9694 | 3.9558 | -0.0136 | 0 | 0 | 1 |
| dev | attack_db | 156 | 6.9357 | 6.9275 | -0.0082 | 0 | 0 | 0 |
| dev | early_db | 156 | 7.5287 | 7.5263 | -0.0024 | 0 | 0 | 0 |
| dev | sustain_db | 156 | 8.4138 | 8.4068 | -0.0070 | 0 | 0 | 0 |
| dev | noise_db | 156 | 9.5428 | 9.5423 | -0.0005 | 0 | 0 | 0 |
| dev | ild_db | 154 | 5.4474 | 5.3669 | -0.0806 | 0 | 0 | 2 |
| dev | icc | 154 | 0.2043 | 0.2005 | -0.0038 | 0 | 0 | 2 |
| dev | envelope_db | 156 | 3.8336 | 3.8486 | 0.0150 | 0 | 0 | 0 |
| dev | rise_ms | 156 | 11.9569 | 11.8960 | -0.0609 | 0 | 0 | 0 |
| dev | level_db | 156 | 4.4407 | 4.4546 | 0.0139 | 0 | 0 | 0 |
| train | partial_db | 276 | 9.0391 | 9.0260 | -0.0132 | 0 | 0 | 0 |
| train | tuning_cents | 276 | 1.7748 | 1.8061 | 0.0313 | 0 | 0 | 0 |
| train | decay_db_s | 271 | 4.1202 | 4.1214 | 0.0012 | 0 | 0 | 5 |
| train | attack_db | 276 | 7.0987 | 7.0986 | -0.0002 | 0 | 0 | 0 |
| train | early_db | 276 | 7.8100 | 7.8238 | 0.0138 | 0 | 0 | 0 |
| train | sustain_db | 276 | 9.1010 | 9.1067 | 0.0056 | 0 | 0 | 0 |
| train | noise_db | 276 | 9.6210 | 9.6359 | 0.0149 | 0 | 0 | 0 |
| train | ild_db | 270 | 5.2345 | 5.0622 | -0.1723 | 0 | 0 | 6 |
| train | icc | 270 | 0.2124 | 0.2076 | -0.0048 | 0 | 0 | 6 |
| train | envelope_db | 276 | 3.7794 | 3.8059 | 0.0265 | 0 | 0 | 0 |
| train | rise_ms | 276 | 12.8462 | 12.8810 | 0.0348 | 0 | 0 | 0 |
| train | level_db | 276 | 4.2617 | 4.3036 | 0.0419 | 0 | 0 | 0 |

### Paired note regressions

| note | role | metric | paired n | baseline | candidate | change |
|---|---|---|---:|---:|---:|---:|
| 33 | train | rise_ms | 12 | 27.9410 | 32.3542 | 4.4132 |
| 36 | dev | rise_ms | 4 | 16.5104 | 20.2500 | 3.7396 |
| 105 | dev | level_db | 4 | 5.3189 | 6.4216 | 1.1027 |
| 105 | train | level_db | 12 | 4.9956 | 6.0766 | 1.0810 |
| 54 | train | rise_ms | 12 | 8.2483 | 10.3264 | 2.0781 |
| 90 | dev | partial_db | 4 | 5.9212 | 6.8036 | 0.8824 |
| 105 | dev | early_db | 4 | 8.6369 | 9.3086 | 0.6717 |
| 105 | train | early_db | 12 | 8.6380 | 9.2896 | 0.6516 |
| 105 | dev | envelope_db | 4 | 5.7870 | 6.4384 | 0.6513 |
| 66 | train | rise_ms | 12 | 15.7240 | 16.8941 | 1.1701 |
| 105 | train | envelope_db | 12 | 4.3245 | 4.8659 | 0.5414 |
| 105 | dev | noise_db | 4 | 8.2471 | 8.7775 | 0.5304 |

### Metric availability changes

This table lists each change in the set of measurable observations. Only observations with both scores contribute to error changes.

None.
