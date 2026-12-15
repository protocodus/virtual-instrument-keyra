# Recording benchmark for 3.4.1 against 3.4.0

`Tools/benchmark_recordings.py` scored the train and dev cases from `Tools/corpus/split-helsinki-2026-10-28.json`. The split labels describe the corpus. They do not establish which recordings informed the model. The first tables show independently filtered means. Compare the same observations in the paired section. Lower errors are better.

## 3.4.0

| cases | partial_db | tuning_cents | decay_db_s | attack_db | early_db | sustain_db | noise_db | ild_db | icc | envelope_db | rise_ms | level_db |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| train (137) | 7.45 | 2.64 | 4.37 | 6.91 | 8.36 | 9.61 | 8.91 | 6.87 | 0.22 | 4.08 | 12.13 | 3.53 |
| dev (21) | 7.19 | 2.44 | 5.11 | 7.72 | 8.81 | 9.32 | 7.59 | 6.97 | 0.25 | 5.12 | 8.14 | 2.83 |
| train / bass A0-B2 (30) | 10.27 | 4.12 | 4.56 | 7.29 | 8.10 | 8.65 | 11.25 | 7.50 | 0.21 | 3.07 | 14.28 | 3.56 |
| train / middle C3-B5 (69) | 7.75 | 2.56 | 4.02 | 6.63 | 7.97 | 8.32 | 8.55 | 6.74 | 0.17 | 3.88 | 15.76 | 3.67 |
| train / treble C6-C8 (38) | 4.67 | 1.61 | 4.89 | 7.13 | 9.26 | 12.81 | 7.93 | 6.61 | 0.32 | 5.25 | 3.84 | 3.24 |
| dev / bass A0-B2 (5) | 9.08 | 2.18 | 2.49 | 9.67 | 10.66 | 8.31 | 7.33 | 4.83 | 0.27 | 2.63 | 7.21 | 3.42 |
| dev / middle C3-B5 (11) | 7.07 | 1.82 | 4.26 | 6.45 | 7.62 | 8.29 | 7.15 | 8.64 | 0.22 | 4.97 | 10.96 | 2.96 |
| dev / treble C6-C8 (5) | 5.57 | 4.06 | 9.59 | 8.57 | 9.59 | 12.62 | 8.77 | 5.45 | 0.29 | 7.94 | 2.86 | 1.96 |

## 3.4.1

| cases | partial_db | tuning_cents | decay_db_s | attack_db | early_db | sustain_db | noise_db | ild_db | icc | envelope_db | rise_ms | level_db |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| train (137) | 7.44 | 2.62 | 4.37 | 6.92 | 8.37 | 9.63 | 8.93 | 6.79 | 0.22 | 4.08 | 12.32 | 3.58 |
| dev (21) | 7.17 | 2.43 | 5.10 | 7.74 | 8.81 | 9.31 | 7.61 | 7.05 | 0.25 | 5.11 | 8.47 | 2.87 |
| train / bass A0-B2 (30) | 10.27 | 4.09 | 4.56 | 7.29 | 8.09 | 8.66 | 11.30 | 7.48 | 0.21 | 3.06 | 15.15 | 3.58 |
| train / middle C3-B5 (69) | 7.75 | 2.54 | 4.02 | 6.63 | 7.98 | 8.35 | 8.55 | 6.73 | 0.17 | 3.87 | 15.78 | 3.72 |
| train / treble C6-C8 (38) | 4.66 | 1.61 | 4.89 | 7.15 | 9.28 | 12.81 | 7.97 | 6.32 | 0.32 | 5.25 | 3.79 | 3.35 |
| dev / bass A0-B2 (5) | 9.08 | 2.18 | 2.50 | 9.68 | 10.67 | 8.33 | 7.34 | 4.70 | 0.27 | 2.62 | 9.07 | 3.41 |
| dev / middle C3-B5 (11) | 7.03 | 1.83 | 4.24 | 6.43 | 7.58 | 8.25 | 7.12 | 8.78 | 0.22 | 4.96 | 10.75 | 2.98 |
| dev / treble C6-C8 (5) | 5.56 | 3.99 | 9.59 | 8.68 | 9.66 | 12.63 | 8.89 | 5.60 | 0.29 | 7.93 | 2.85 | 2.07 |

## Independent-sample regressions (legacy)

Every note and role where 3.4.1 is worse than 3.4.0 by more than the tolerance (partial_db 0.5, tuning_cents 0.5, decay_db_s 1, attack_db 0.5, early_db 0.5, sustain_db 0.5, noise_db 0.5, ild_db 0.5, icc 0.02, envelope_db 0.5, rise_ms 1, level_db 0.5), largest first.

| note | role | metric | 3.4.0 | 3.4.1 |
|---|---|---|---|---|
| 24 | train | rise_ms | 4.11 | 9.43 |
| 39 | dev | rise_ms | 7.21 | 9.07 |
| 52 | train | ild_db | 5.25 | 5.79 |

## Paired changes

Only observations measurable in both runs contribute to each metric. Both level errors use the baseline full-case median gain (14.0997 dB). All metric tolerances are unchanged.

| role | metric | paired n | baseline | candidate | change | baseline only | candidate only | neither |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| dev | partial_db | 21 | 7.1877 | 7.1686 | -0.0191 | 0 | 0 | 0 |
| dev | tuning_cents | 21 | 2.4401 | 2.4268 | -0.0134 | 0 | 0 | 0 |
| dev | decay_db_s | 21 | 5.1080 | 5.1014 | -0.0066 | 0 | 0 | 0 |
| dev | attack_db | 21 | 7.7210 | 7.7398 | 0.0188 | 0 | 0 | 0 |
| dev | early_db | 21 | 8.8116 | 8.8118 | 0.0002 | 0 | 0 | 0 |
| dev | sustain_db | 21 | 9.3246 | 9.3148 | -0.0098 | 0 | 0 | 0 |
| dev | noise_db | 20 | 7.5929 | 7.6072 | 0.0143 | 0 | 0 | 1 |
| dev | ild_db | 21 | 6.9728 | 7.0495 | 0.0766 | 0 | 0 | 0 |
| dev | icc | 21 | 0.2495 | 0.2488 | -0.0007 | 0 | 0 | 0 |
| dev | envelope_db | 21 | 5.1182 | 5.1148 | -0.0034 | 0 | 0 | 0 |
| dev | rise_ms | 21 | 8.1389 | 8.4683 | 0.3294 | 0 | 0 | 0 |
| dev | level_db | 21 | 2.8289 | 2.8669 | 0.0379 | 0 | 0 | 0 |
| train | partial_db | 137 | 7.4456 | 7.4418 | -0.0038 | 0 | 0 | 0 |
| train | tuning_cents | 137 | 2.6379 | 2.6238 | -0.0141 | 0 | 0 | 0 |
| train | decay_db_s | 135 | 4.3739 | 4.3712 | -0.0027 | 0 | 0 | 2 |
| train | attack_db | 137 | 6.9133 | 6.9165 | 0.0031 | 0 | 0 | 0 |
| train | early_db | 137 | 8.3575 | 8.3680 | 0.0105 | 0 | 0 | 0 |
| train | sustain_db | 136 | 9.6145 | 9.6290 | 0.0146 | 0 | 0 | 1 |
| train | noise_db | 131 | 8.9078 | 8.9303 | 0.0225 | 0 | 0 | 6 |
| train | ild_db | 135 | 6.8731 | 6.7901 | -0.0829 | 0 | 0 | 2 |
| train | icc | 135 | 0.2217 | 0.2210 | -0.0007 | 0 | 0 | 2 |
| train | envelope_db | 137 | 4.0829 | 4.0769 | -0.0060 | 0 | 0 | 0 |
| train | rise_ms | 137 | 12.1273 | 12.3195 | 0.1922 | 0 | 0 | 0 |
| train | level_db | 137 | 3.5294 | 3.5844 | 0.0550 | 0 | 0 | 0 |

### Paired note regressions

| note | role | metric | paired n | baseline | candidate | change |
|---|---|---|---:|---:|---:|---:|
| 24 | train | rise_ms | 5 | 4.1125 | 9.4250 | 5.3125 |
| 39 | dev | rise_ms | 5 | 7.2125 | 9.0750 | 1.8625 |
| 52 | train | ild_db | 5 | 5.2487 | 5.7897 | 0.5410 |

### Metric availability changes

This table lists each change in the set of measurable observations. Only observations with both scores contribute to error changes.

None.
