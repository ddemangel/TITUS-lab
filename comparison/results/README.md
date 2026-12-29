# TITUS 0.12.0-dev · Private measurements / Mesures privées

[English](#english) · [Français](#français) · [Data / Données](#data--données) · [References / Références](#references--références)

## English

These tests measure the elapsed time of complete, short-lived programs. Each table refers to a specific compiler commit. The first table contains the latest test. The next two preserve the earlier builds, including slower results. Machines can change between jobs. Only compare timings across columns of the same row. The [paired Linux tests](../../bench/) measure the difference from TITUS 0.11 on one host.

### What the latest run shows

On these nine numerical comparisons, TITUS took less time than Rust with overflow checks enabled. Against Rust release, the two Linux square tests were close, the Linux dot product favoured Rust and the three Apple Silicon intervals included parity. Rust release won all three Windows tests. The Linux signed order took 4.903 ms in TITUS and 2.086 ms in Rust. This is the largest remaining gap on these examples.

### How to read the tables

- Each time is **median / 95th percentile in ms**. Smaller is faster. A ratio above 1 favours TITUS. Ratios divide the Rust median by the TITUS median. Brackets give a 95% paired bootstrap interval within that job. They do not measure variation between hosts.
- Each build had two warm-ups and 31 timed invocations per task in shuffled rounds. The timer includes child process startup, imports and output. Compilation is separate. All runs must exit successfully and print the expected answer. Windows line endings are normalized. The 95th percentile is sample 30 in sorted order. The intervals use 3,000 resamples of 31 whole rounds with replacement, Python Random seed 1212 reset for each case, and the 75th and 2,925th ordered ratios.
- [Rust](../numeric.rs) uses optimisation level 3 and the native CPU. **Rust on** checks integer overflow. **Rust release** disables those checks on the numerical inputs, which are known to fit. A compiler barrier keeps passes independent. TITUS keeps its overflow semantics. [Python](../numeric.py) uses CPython with `math.sumprod`. The [desktop timer](../desktop.py) runs outside the child process. The [Linux timer](../../bench/measure.c) uses a POSIX process and a monotonic clock.
- The [small](../../selfhost/tests/numeric.titus) and [wide](../../bench/wide.titus) programs sum 32,768 squares 256 times. [Dot](../../bench/dot.titus) computes 128 inner products of two 32,768-element lists. These programs repeatedly scan cache-friendly data. They do not describe all scientific computing or the performance of a service under sustained load.
- The [signed order](../../bench/orders.titus) is a separate Linux application test. It includes key creation, verification, a rejected modification, encryption, in-memory SQLite and decryption. The [Rust](../cases/orders.rs) version uses Cargo release with a locked dependency graph. Its libraries and storage representation differ from [Python](../cases/orders.py) and TITUS. This measures three implementations of one business task. The source files have 20 lines in TITUS, 35 in Python and 64 in Rust, counting nonblank, non-comment lines including imports and braces. Dependencies and implementation of built-ins are excluded.
- macOS and Windows use the reduced desktop kit. The desktop tests check actual executables on Apple Silicon and Windows x64, including stock, invoice, recovery, rollback, columns, receipts and arithmetic. The Linux kit also includes the full signed shop. A production claim would require sustained workloads, external storage and network measurements.

## Français

On mesure le temps de programmes courts, de leur lancement à leur fin. Chaque tableau correspond à une révision précise. Le premier concerne la dernière version testée. Les deux autres conservent les essais précédents, y compris les résultats moins favorables. Les machines peuvent changer entre exécutions. Compare les colonnes d’une même ligne. Les [tests appariés Linux](../../bench/) permettent de mesurer l’évolution depuis TITUS 0.11 sur une seule machine.

### Résultats de la dernière série

TITUS est plus rapide que Rust avec contrôle des dépassements dans les neuf comparaisons numériques. Face à Rust en mode release, les deux calculs de carrés Linux sont proches et Rust devance TITUS sur le produit scalaire Linux. Les trois intervalles Apple Silicon comprennent l’égalité. Rust en mode release gagne les trois tests Windows. La commande signée sous Linux prend 4,903 ms en TITUS et 2,086 ms en Rust. C’est le principal écart encore observé ici.

### Lecture des tableaux

- Chaque durée indique la **médiane et le 95ᵉ centile en millisecondes**. Plus elle est faible, mieux c’est. Les deux dernières colonnes divisent la médiane de Rust par celle de TITUS. Au-dessus de 1, TITUS est plus rapide. Les crochets donnent un intervalle à 95 % par rééchantillonnage des tours appariés. Cet intervalle ne couvre pas le changement de machine.
- Deux passages de chauffe par version et 31 tours chronométrés en ordre mélangé. Le chronomètre inclut le démarrage du processus, les imports et la sortie. La compilation est séparée. Chaque programme doit terminer normalement et afficher le résultat attendu. Les fins de ligne Windows sont normalisées. Le 95ᵉ centile correspond au 30ᵉ temps trié. Les intervalles utilisent 3 000 tirages de 31 tours complets avec remise, la graine 1212 réinitialisée pour chaque série avec Random de Python et les rapports triés aux rangs 75 et 2 925.
- [Rust](../numeric.rs) est optimisé au niveau 3 pour le processeur hôte. **Rust on** contrôle les dépassements d’entiers. **Rust release** désactive cette vérification sur les seules données numériques dont les résultats tiennent dans 64 bits. Une barrière empêche le compilateur de supprimer les répétitions. TITUS conserve les contrôles. [Python](../numeric.py) utilise CPython et `math.sumprod`. Sur les postes de bureau, le [chronomètre](../desktop.py) se trouve dans le processus parent. Sous Linux, le [chronomètre C](../../bench/measure.c) utilise une horloge monotone.
- Les séries [numeric](../../selfhost/tests/numeric.titus) et [wide](../../bench/wide.titus) répètent 256 fois la somme de 32 768 carrés sur de petits et de plus grands entiers. [Dot](../../bench/dot.titus) répète 128 fois un produit scalaire de deux listes de 32 768 valeurs. Les mêmes données passent plusieurs fois en mémoire cache. Ces tests ne couvrent ni l’ensemble des calculs scientifiques ni un service en charge continue.
- La [commande signée](../../bench/orders.titus) est un essai applicatif distinct sur Linux. Elle comprend la création de clés, la signature, le refus d’une modification, le chiffrement, SQLite en mémoire et la relecture. [Rust](../cases/orders.rs) utilise Cargo en mode release avec ses dépendances verrouillées. Les bibliothèques et le stockage diffèrent de TITUS et de [Python](../cases/orders.py). Les sources comptent 20 lignes en TITUS, 35 en Python et 64 en Rust, en comptant les imports et les accolades et en excluant les lignes vides, les commentaires, les dépendances et l’implémentation des fonctions intégrées.
- Les profils de bureau exécutent les tests de stock, facture, reprise, annulation de transaction, colonnes, reçus et calcul sur Apple Silicon et Windows x64. La boutique signée complète fait partie du kit Linux. Une évaluation en production demande des essais prolongés, du stockage durable et des mesures réseau.

## Data / Données

### [5f421bc](https://github.com/ddemangel/TITUS-lab/tree/5f421bc062be8b26c9771b09a1436919f76b6bb1) · [GitHub Actions](https://github.com/ddemangel/TITUS-lab/actions/runs/52586376333)

| OS | Test | TITUS | Rust on | Rust release | CPython | Rust on / TITUS | Rust release / TITUS |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Linux x64 | numeric | 2.284 / 2.473 | 5.177 / 5.374 | 2.355 / 2.441 | 82.182 / 84.307 | 2.27× [2.24, 2.29] | 1.03× [1.02, 1.05] |
| Linux x64 | wide | 2.320 / 2.438 | 5.188 / 5.442 | 2.369 / 2.490 | 81.916 / 83.651 | 2.24× [2.21, 2.27] | 1.02× [1.01, 1.04] |
| Linux x64 | dot | 2.185 / 2.262 | 3.293 / 3.651 | 1.961 / 2.018 | 48.272 / 49.360 | 1.51× [1.49, 1.53] | 0.90× [0.89, 0.91] |
| Linux x64 | orders | 4.903 / 6.148 | — | 2.086 / 3.184 | 39.272 / 42.533 | — | 0.43× [0.40, 0.48] |
| Mac arm64 | numeric | 5.702 / 6.787 | 7.721 / 8.679 | 5.774 / 6.264 | 80.006 / 85.928 | 1.35× [1.29, 1.39] | 1.01× [0.96, 1.06] |
| Mac arm64 | wide | 5.620 / 6.688 | 7.416 / 8.413 | 5.625 / 6.783 | 79.008 / 87.746 | 1.32× [1.24, 1.37] | 1.00× [0.93, 1.04] |
| Mac arm64 | dot | 4.364 / 5.621 | 5.219 / 5.997 | 4.259 / 4.985 | 48.252 / 53.816 | 1.20× [1.11, 1.29] | 0.98× [0.89, 1.05] |
| Windows x64 | numeric | 11.424 / 14.944 | 14.042 / 20.558 | 10.834 / 15.800 | 414.930 / 475.254 | 1.23× [1.21, 1.25] | 0.95× [0.93, 0.97] |
| Windows x64 | wide | 11.322 / 15.147 | 13.865 / 21.104 | 10.442 / 15.075 | 413.537 / 475.619 | 1.22× [1.19, 1.25] | 0.92× [0.91, 0.96] |
| Windows x64 | dot | 11.337 / 15.624 | 12.375 / 15.450 | 10.365 / 13.478 | 223.814 / 250.552 | 1.09× [1.06, 1.13] | 0.91× [0.90, 0.95] |

[Linux x64](52586376333-linux.tsv) · [log](https://github.com/ddemangel/TITUS-lab/actions/runs/52586376333/job/162716209187) · [Mac arm64](52586376333-mac.tsv) · [log](https://github.com/ddemangel/TITUS-lab/actions/runs/52586376333/job/162717383421) · [Windows x64](52586376333-windows.tsv) · [log](https://github.com/ddemangel/TITUS-lab/actions/runs/52586376333/job/162717383477)

- Model name: INTEL(R) XEON(R) PLATINUM 8573C · Python 3.12.3 · rustc 1.100.1 (20ddd0171 2026-11-25) · host: x86_64-unknown-linux-gnu · LLVM version: 23.1.5
- macOS-26.7.3-arm64-arm-64bit arm64 3.12.10 (v3.12.10:0cc81280367, Apr 8 2025, 08:46:59) [Clang 13.0.0 (clang-1300.0.29.30)] · rustc 1.100.1 (20ddd0171 2026-11-25) · host: aarch64-apple-darwin · LLVM version: 23.1.5
- Windows-2025Server-10.0.26100-SP0 AMD64 3.12.10 (tags/v3.12.10:0cc8128, Apr 8 2025, 12:21:36) [MSC v.1943 64 bit (AMD64)] · rustc 1.100.1 (20ddd0171 2026-11-25) · host: x86_64-pc-windows-msvc · LLVM version: 23.1.5

### [27f7e30](https://github.com/ddemangel/TITUS-lab/tree/27f7e30cc8797c316113bf9b85abc2b89f468569) · [GitHub Actions](https://github.com/ddemangel/TITUS-lab/actions/runs/52585420955)

| OS | Test | TITUS | Rust on | Rust release | CPython | Rust on / TITUS | Rust release / TITUS |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Linux x64 | numeric | 2.066 / 2.164 | 5.340 / 5.511 | 2.162 / 2.286 | 103.534 / 107.690 | 2.58× [2.55, 2.60] | 1.05× [1.03, 1.06] |
| Linux x64 | wide | 2.064 / 2.159 | 5.330 / 5.564 | 2.151 / 2.209 | 103.573 / 107.739 | 2.58× [2.55, 2.63] | 1.04× [1.03, 1.06] |
| Linux x64 | dot | 2.049 / 2.217 | 3.282 / 3.517 | 2.082 / 2.146 | 60.784 / 63.943 | 1.60× [1.58, 1.63] | 1.02× [1.01, 1.03] |
| Linux x64 | orders | 5.291 / 6.602 | — | 2.624 / 4.061 | 42.164 / 45.313 | — | 0.50× [0.43, 0.54] |
| Mac arm64 | numeric | 6.712 / 7.698 | 8.378 / 9.575 | 6.601 / 8.025 | 83.987 / 94.700 | 1.25× [1.20, 1.30] | 0.98× [0.92, 1.02] |
| Mac arm64 | wide | 6.689 / 8.124 | 8.401 / 9.491 | 6.347 / 7.779 | 85.349 / 90.502 | 1.26× [1.21, 1.33] | 0.95× [0.92, 1.01] |
| Mac arm64 | dot | 4.970 / 5.815 | 5.834 / 6.669 | 4.725 / 5.872 | 53.066 / 56.049 | 1.17× [1.10, 1.24] | 0.95× [0.91, 1.03] |
| Windows x64 | numeric | 12.460 / 21.458 | 11.125 / 12.788 | 7.901 / 10.752 | 322.241 / 328.946 | 0.89× [0.86, 0.92] | 0.63× [0.61, 0.66] |
| Windows x64 | wide | 12.168 / 17.309 | 10.679 / 14.125 | 7.558 / 8.925 | 323.257 / 369.638 | 0.88× [0.85, 0.91] | 0.62× [0.60, 0.65] |
| Windows x64 | dot | 11.657 / 13.251 | 8.670 / 9.933 | 7.686 / 10.190 | 172.932 / 194.073 | 0.74× [0.72, 0.78] | 0.66× [0.64, 0.68] |

[Linux x64](52585420955-linux.tsv) · [log](https://github.com/ddemangel/TITUS-lab/actions/runs/52585420955/job/162712915724) · [Mac arm64](52585420955-mac.tsv) · [log](https://github.com/ddemangel/TITUS-lab/actions/runs/52585420955/job/162713986901) · [Windows x64](52585420955-windows.tsv) · [log](https://github.com/ddemangel/TITUS-lab/actions/runs/52585420955/job/162713987089)

- Model name: AMD EPYC 7763 64-Core Processor · Python 3.12.3 · rustc 1.100.1 (20ddd0171 2026-11-25) · host: x86_64-unknown-linux-gnu · LLVM version: 23.1.5
- macOS-26.7.3-arm64-arm-64bit arm64 3.12.10 (v3.12.10:0cc81280367, Apr 8 2025, 08:46:59) [Clang 13.0.0 (clang-1300.0.29.30)] · rustc 1.100.1 (20ddd0171 2026-11-25) · host: aarch64-apple-darwin · LLVM version: 23.1.5
- Windows-2025Server-10.0.26100-SP0 AMD64 3.12.10 (tags/v3.12.10:0cc8128, Apr 8 2025, 12:21:36) [MSC v.1943 64 bit (AMD64)] · rustc 1.100.1 (20ddd0171 2026-11-25) · host: x86_64-pc-windows-msvc · LLVM version: 23.1.5

### [79c394a](https://github.com/ddemangel/TITUS-lab/tree/79c394a0743e385f633620e72dd093d2aae74bed) · [GitHub Actions](https://github.com/ddemangel/TITUS-lab/actions/runs/52584673945)

| OS | Test | TITUS | Rust on | Rust release | CPython | Rust on / TITUS | Rust release / TITUS |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Linux x64 | numeric | 1.715 / 1.913 | 4.006 / 4.265 | 1.797 / 1.957 | 62.641 / 63.628 | 2.34× [2.25, 2.44] | 1.05× [1.01, 1.09] |
| Linux x64 | wide | 4.089 / 4.241 | 3.996 / 4.219 | 1.778 / 1.953 | 62.284 / 63.232 | 0.98× [0.97, 1.00] | 0.43× [0.43, 0.44] |
| Linux x64 | dot | 1.649 / 1.846 | 2.516 / 2.711 | 1.539 / 1.667 | 36.741 / 39.360 | 1.53× [1.50, 1.56] | 0.93× [0.92, 0.95] |
| Linux x64 | orders | 3.727 / 5.289 | — | 1.559 / 2.334 | 30.619 / 32.242 | — | 0.42× [0.38, 0.46] |
| Mac arm64 | numeric | 7.148 / 8.400 | 6.754 / 8.029 | 4.882 / 6.245 | 69.820 / 84.247 | 0.94× [0.91, 0.99] | 0.68× [0.65, 0.73] |
| Mac arm64 | wide | 7.024 / 8.225 | 6.469 / 7.322 | 4.784 / 5.729 | 70.581 / 77.133 | 0.92× [0.89, 0.98] | 0.68× [0.66, 0.73] |
| Mac arm64 | dot | 4.627 / 5.414 | 4.691 / 5.436 | 3.602 / 4.271 | 44.408 / 50.052 | 1.01× [0.93, 1.04] | 0.78× [0.72, 0.82] |
| Windows x64 | numeric | 15.172 / 23.511 | 12.854 / 16.157 | 9.994 / 10.749 | 413.208 / 427.592 | 0.85× [0.83, 0.88] | 0.66× [0.63, 0.68] |
| Windows x64 | wide | 14.968 / 21.467 | 12.941 / 13.791 | 9.823 / 12.258 | 408.536 / 423.655 | 0.86× [0.85, 0.90] | 0.66× [0.65, 0.68] |
| Windows x64 | dot | 12.233 / 20.314 | 11.397 / 17.035 | 9.733 / 13.024 | 219.395 / 243.169 | 0.93× [0.91, 0.96] | 0.80× [0.77, 0.82] |

[Linux x64](52584673945-linux.tsv) · [log](https://github.com/ddemangel/TITUS-lab/actions/runs/52584673945/job/162710333717) · [Mac arm64](52584673945-mac.tsv) · [log](https://github.com/ddemangel/TITUS-lab/actions/runs/52584673945/job/162711325134) · [Windows x64](52584673945-windows.tsv) · [log](https://github.com/ddemangel/TITUS-lab/actions/runs/52584673945/job/162711325213)

- Model name: Intel(R) Xeon(R) 6975P-C · Python 3.12.3 · rustc 1.100.1 (20ddd0171 2026-11-25) · host: x86_64-unknown-linux-gnu · LLVM version: 23.1.5
- macOS-26.7.3-arm64-arm-64bit arm64 3.12.10 (v3.12.10:0cc81280367, Apr 8 2025, 08:46:59) [Clang 13.0.0 (clang-1300.0.29.30)] · rustc 1.100.1 (20ddd0171 2026-11-25) · host: aarch64-apple-darwin · LLVM version: 23.1.5
- Windows-2025Server-10.0.26100-SP0 AMD64 3.12.10 (tags/v3.12.10:0cc8128, Apr 8 2025, 12:21:36) [MSC v.1943 64 bit (AMD64)] · rustc 1.100.1 (20ddd0171 2026-11-25) · host: x86_64-pc-windows-msvc · LLVM version: 23.1.5

## References / Références

- [Perceus, PLDI 2021](https://www.microsoft.com/en-us/research/publication/perceus-garbage-free-reference-counting-with-reuse-2/) examines reference counting and reuse. TITUS uses reusable storage for frames and reference-counted objects. The paper’s formal guarantees do not transfer to this implementation. TITUS réutilise la mémoire des appels et certains objets. Cette stratégie reste à distinguer d’une preuve formelle de propriété des objets.
- [Radtke and Weinzierl, 2025](https://arxiv.org/abs/2502.16517) study layout changes in C++ with annotations. [Gyurgyik, Root and Kjolstad, PLDI 2026](https://doi.org/10.1145/3808253) separate data layout from traversal for a different workload. TITUS selects columns only for eligible integer queries. Ces travaux motivent une comparaison de représentations. Ici, les lignes qui peuvent être partagées ou modifiées gardent leur disposition ordinaire.
- [LLVM reductions](https://llvm.org/docs/Vectorizers.html) and the [TITUS bound](../../selfhost/runtime/reduction.h) explain the two distinct issues of parallel arithmetic and exact signed overflow behavior. Pour n ≥ 32, le moteur choisit une puissance de deux b telle que n × b² < 2⁶³. Si tous les opérandes sont compris entre −b inclus et b exclu, chaque somme partielle est valide. Sinon le calcul est repris dans l’ordre avec les contrôles scalaires.
- [SQLite prepared statements](https://www.sqlite.org/c3ref/stmt.html) describe reuse after reset. The [TITUS transaction code](../../titus/native/once.c) keeps these statements on one connection. La reprise efface les paramètres et respecte la portée de la transaction.
- [Windows processor feature detection](https://learn.microsoft.com/en-us/windows/win32/api/processthreadsapi/nf-processthreadsapi-isprocessorfeaturepresent) gates the optional AVX2 code. Sur Windows, la voie portable reste disponible si AVX2 est absent.
