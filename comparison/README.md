# Private comparisons / Comparaisons privées

**[0.14 results / Résultats 0.14](results/0.14.md)** · **[0.13.1 results and signed shop / Résultats 0.13.1 et boutique signée](results/0.13.1.md)** · **[0.13 results and raw samples / Résultats 0.13 et mesures brutes](results/0.13.md)** · [0.12 archive / Archives 0.12](results/README.md)

## English

Run `sh comparison/compare.sh` at the repository root with the packed compiler, Python 3.12 or later, cryptography 50.0.0, Rust and Cargo. The same C timer verifies each output. The signed order uses the original private application fixtures and a locked Cargo graph. Numeric Rust uses host CPU optimisations and a compiler barrier per pass. The checked build preserves overflow detection. The unchecked build is a throughput reference only on the supplied data. Use the same host for each comparison. Results may include process and import costs.

## Français

Lance `sh comparison/compare.sh` depuis la racine avec le compilateur autonome, Python 3.12 ou ultérieur, cryptography 50.0.0, Rust et Cargo. Le même chronomètre C contrôle chaque sortie. La commande signée reprend les cas privés initiaux et le verrou Cargo. Le Rust numérique utilise les optimisations de la machine et empêche le compilateur de supprimer les répétitions. La variante contrôlée vérifie les dépassements. La variante sans ce contrôle sert de témoin de débit uniquement pour les nombres fournis. Compare les résultats sur le même hôte. Les durées incluent l’ouverture des processus et les imports.

### Apple Silicon and Windows x64

Use Python 3.12 or later and Rust on the target machine. Run `python comparison/desktop.py path/to/titus`. The timer checks the invoice, then launches each numeric program twice for warm-up and 31 times for measurement. Each trial shuffles the four builds and verifies the answer. Timings cover process launch through exit, including interpreter startup. The desktop numeric profile uses C. Linux also supports LLVM. The signed shop is tested for correctness separately on both desktops. Compare versions only within a single job.

### Apple Silicon et Windows x64

Utilise Python 3.12 ou ultérieur et Rust sur la machine cible. Lance `python comparison/desktop.py chemin/vers/titus`. Le script contrôle la facture, puis lance chaque programme numérique deux fois pour la chauffe et 31 fois pour les mesures. Chaque tour mélange les quatre variantes et vérifie leur sortie. Le temps couvre le processus complet, y compris le démarrage de l’interpréteur. Sur les postes de bureau, les calculs utilisent C. Linux prend aussi en charge LLVM. Une validation fonctionnelle séparée couvre la boutique signée sur les deux plateformes. Compare les durées à l’intérieur de chaque exécution sur une même machine.

## Local shop / Boutique locale

Provide two unpacked Linux kits in adjacent directories, with the current compiler in the source tree. Both builds receive the same signed requests. Keep the two runtime directories separate. Commands below repeat the paired tests. Allow temporary local processes, loopback and disk writes.

Place les deux kits Linux dans des dossiers voisins et installe le compilateur courant à la racine des sources. Chaque version reçoit les mêmes requêtes signées. Garde les bibliothèques de chaque version séparées. Les essais suivants ont besoin de processus temporaires, de la boucle locale et d’un dossier temporaire accessible en écriture.

```sh
python3 comparison/continuous.py bin/titus --reference ../lab/bin/titus --orders 256 --rounds 11
python3 comparison/continuous.py bin/titus --reference ../lab/bin/titus --orders 2048 --rounds 12
```

For the five local application pairs, compile the same sources in both versions before timing. Use the same binary labels as the archived local tests. Repeat with seed 9121.

Pour les cinq paires locales, compile les mêmes sources avec chaque version avant les mesures. Les noms des exécutables reprennent les essais archivés. Recommence avec la graine 9121.

```sh
set -eu
temp=$(mktemp -d)
cc -std=c11 -O2 bench/measure.c -o "$temp/measure"
for name in sum numeric wide dot orders; do
  src=bench/$name.titus
  if [ "$name" = numeric ]; then src=selfhost/tests/numeric.titus; fi
  ../lab/bin/titus build "$src" -o "$temp/lab-$name"
  bin/titus build "$src" -o "$temp/dev-$name"
  (cd "$temp" && TITUS_BENCH_SEED=1314 TITUS_BENCH_CASE=$name ./measure lab dev)
done
```


## Reproduce 0.14 / Reproduire la 0.14

Build both packed Linux versions in separate folders. Run these commands from the 0.14 project with `PREVIOUS` pointing to the 0.13.1 CLI. Each run creates a private temporary directory. Leave `TITUS_SQLITE_JOURNAL` unset for the comparison. The load driver sets it only for the WAL variant. The final command creates a new memory sample file on Linux.

Reconstruis les deux versions Linux dans des dossiers séparés. Lance ces commandes depuis le projet 0.14 avec `PREVIOUS` pointant sur le compilateur 0.13.1. Les essais utilisent des répertoires temporaires privés. Laisse la variable `TITUS_SQLITE_JOURNAL` absente. Le pilote l’active pour la variante WAL. La dernière commande crée un nouveau relevé mémoire sous Linux.

```sh
python3 comparison/https.py bin/titus
python3 comparison/transactions.py bin/titus --reference "$PREVIOUS" --rounds 41
python3 comparison/load.py bin/titus --reference "$PREVIOUS" --clients 1 --orders 256 --rounds 9
python3 comparison/load.py bin/titus --reference "$PREVIOUS" --clients 4 --orders 512 --rounds 9
python3 comparison/load.py bin/titus --reference "$PREVIOUS" --clients 8 --orders 8192 --windows 8
python3 comparison/load.py bin/titus --clients 8 --orders 16000 --deliveries 6 --wal-only --windows 12 --memory memory.tsv
```
