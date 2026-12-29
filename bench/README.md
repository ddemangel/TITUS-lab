# TITUS 0.12.0-dev · Benchmarks / Mesures

**Internal tests / Essais internes** — Linux x86-64, AMD EPYC 9V74, AVX2, Debian 13, GCC 14.2, LLVM 19, OpenSSL 3.5.10, SQLite 3.55.0.

## English

The same TITUS sources ran on each compiler. Identical outputs and successful exits were required for all 2,511 timed launches plus warm-ups. Values show median / 95th percentile in milliseconds. Speed is the median of 0.11 divided by the median of 0.12 with LLVM. The numeric kernel is optional. Host load, CPU, database storage and library versions can change results.

| Program | 0.11 LLVM | 0.12 C | 0.12 LLVM | Speed |
| --- | ---: | ---: | ---: | ---: |
| numeric | 4.826 / 9.825 | 11.423 / 18.251 | 5.030 / 11.908 | 0.96× |
| wide | 13.218 / 27.279 | 11.175 / 18.725 | 12.566 / 25.668 | 1.05× |
| orders | 12.246 / 25.840 | 12.037 / 24.817 | 13.532 / 25.457 | 0.90× |
| find | 22.908 / 48.132 | 27.176 / 50.173 | 23.056 / 52.277 | 0.99× |
| shop | 205.532 / 294.338 | 77.501 / 142.742 | 78.954 / 157.264 | 2.60× |
| dot | 75.361 / 116.661 | 6.025 / 11.741 | 3.766 / 11.195 | 20.01× |
| range | 11.043 / 17.964 | 8.050 / 17.279 | 8.731 / 14.353 | 1.26× |
| columns | 53.841 / 105.906 | 12.701 / 27.776 | 12.289 / 27.381 | 4.38× |
| frames | 17.237 / 37.789 | 14.239 / 27.811 | 14.075 / 28.434 | 1.22× |

- [shop](shop.titus) runs 5,000 purchases, each delivered twice to an in-memory SQLite database. This measures receipt and stock updates. It excludes signing, disk latency and network activity. [orders](orders.titus) measures one signed, verified, encrypted and stored message with a rejected modification.
- [dot](dot.titus) repeats 128 dot products of 32,768 signed integers. [columns](columns.titus) creates 16,384 integer price rows, then sums units times price 64 times. [range](range.titus) builds and adds 64 lists. [frames](frames.titus) makes 200,000 native function calls.
- [numeric](../selfhost/tests/numeric.titus) and [wide](wide.titus) are the original 0.11 short and wide square reductions. [find](find.titus) reads 50,000 prices by key. We saw no reliable speedup on these controls or on a single signed order. Do not extrapolate the loop results to whole applications.
- Each compiler was built using the same SQLite object. [measure.c](measure.c) measures elapsed time using the monotonic clock, including process startup and output verification through the child process exit. Compilation and post-run checks are outside the timer. The order of the three variants changes within each round. Two warm-ups per variant precede 31 rounds in each series. The 89th sorted time of 93 is the 95th percentile.
- [Before](counters-011.tsv) and [after](counters-012.tsv) count selected calls from the C11 program and runtime, including heap entry points, SQLite prepare, exec and step. Calls inside shared libraries are outside these counters. Prepared control statements move work from exec to step. The number of steps alone is not a performance score.

## Français

Chaque compilateur exécute les mêmes fichiers TITUS. Les 2 511 lancements chronométrés et les passages de chauffe exigent la sortie exacte et un code de retour nul. Chaque case indique la médiane puis le 95ᵉ centile en millisecondes. Le facteur compare les médianes de la 0.11 et de la 0.12 avec LLVM.

- [shop](shop.titus) livre chaque commande deux fois pour 5 000 achats dans SQLite en mémoire. Ce test isole les reçus et le stock. La signature, le disque et le réseau sont exclus. [orders](orders.titus) vérifie séparément une commande signée, chiffrée et enregistrée avec refus du message modifié.
- [dot](dot.titus) répète 128 fois un produit scalaire de 32 768 entiers. [columns](columns.titus) crée 16 384 lignes puis additionne les produits quantité × prix 64 fois. [range](range.titus) construit et additionne 64 listes. [frames](frames.titus) effectue 200 000 appels natifs.
- [numeric](../selfhost/tests/numeric.titus) et [wide](wide.titus) reprennent les sommes de carrés de la 0.11. [find](find.titus) lit 50 000 prix par clé. Aucun gain net sur ces témoins ou la commande signée isolée. Les temps dépendent du processeur, des bibliothèques et de la charge de la machine.
- Les variantes utilisent le même objet SQLite. L’horloge monotone mesure le temps depuis la création du processus jusqu’à sa fin, chargement et sortie compris. La compilation et le contrôle de sortie sont exclus. Deux passages de chauffe par variante précèdent 31 tours mélangés par série. Le 95ᵉ centile est la 89ᵉ valeur sur 93.
- Les compteurs [avant](counters-011.tsv) et [après](counters-012.tsv) mesurent les appels explicites depuis les programmes C11 et le moteur. Ils excluent les appels internes aux bibliothèques partagées. La réutilisation des requêtes remplace des appels exec par des appels step.

## Reproduce / Reproduire

From the extracted root, set `OLD` to the 0.11.0-dev compiler. Its bin and lib directories must stay together. The supplied `bin/titus` is the 0.12.0-dev LLVM variant. From a source-only checkout, build the packed LLVM compiler first. The commands below rebuild the optional scalar control. Run them on a quiet machine.

Depuis la racine décompressée, définis `OLD` avec le chemin du compilateur 0.11.0-dev. Conserve ses dossiers bin et lib ensemble. Le fichier fourni `bin/titus` est la 0.12.0-dev avec LLVM. Pour un dépôt sans exécutables, reconstruis d’abord cette variante. Les commandes suivantes reconstruisent le témoin scalaire.

```sh
make packed
for seed in 1201 1202 1203; do
  TITUS_BENCH_SEED=$seed sh bench/run.sh "$OLD" "$PWD/bin/titus" "$PWD/selfhost/build/packed/bin/titus" > "local-$seed.tsv"
done
sh bench/counters.sh "$PWD"
OLD_CLI="$OLD" TITUS_TEST_CLI="$PWD/bin/titus" sh selfhost/tests/parallel-shop.sh
```

[1201](paired-1201.tsv) · [1202](paired-1202.tsv) · [1203](paired-1203.tsv)
