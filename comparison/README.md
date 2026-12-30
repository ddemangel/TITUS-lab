# Private comparisons / Comparaisons privées

**[0.13 results and raw samples / Résultats 0.13 et mesures brutes](results/0.13.md)** · [0.12 archive / Archives 0.12](results/README.md)

## English

Run `sh comparison/compare.sh` at the repository root with the packed compiler, Python 3.12 or later, cryptography 50.0.0, Rust and Cargo. The same C timer verifies each output. The signed order uses the original private application fixtures and a locked Cargo graph. Numeric Rust uses host CPU optimisations and a compiler barrier per pass. The checked build preserves overflow detection. The unchecked build is a throughput reference only on the supplied data. Use the same host for each comparison. Results may include process and import costs.

## Français

Lance `sh comparison/compare.sh` depuis la racine avec le compilateur autonome, Python 3.12 ou ultérieur, cryptography 50.0.0, Rust et Cargo. Le même chronomètre C contrôle chaque sortie. La commande signée reprend les cas privés initiaux et le verrou Cargo. Le Rust numérique utilise les optimisations de la machine et empêche le compilateur de supprimer les répétitions. La variante contrôlée vérifie les dépassements. La variante sans ce contrôle sert de témoin de débit uniquement pour les nombres fournis. Compare les résultats sur le même hôte. Les durées incluent l’ouverture des processus et les imports.

### Apple Silicon and Windows x64

Use Python 3.12 or later and Rust on the target machine. Run `python comparison/desktop.py path/to/titus`. The timer checks the invoice, then launches each numeric program twice for warm-up and 31 times for measurement. Each trial shuffles the four builds and verifies the answer. Timings cover process launch through exit, including interpreter startup. The desktop numeric profile uses C. Linux also supports LLVM. The signed shop is tested for correctness separately on both desktops. Compare versions only within a single job.

### Apple Silicon et Windows x64

Utilise Python 3.12 ou ultérieur et Rust sur la machine cible. Lance `python comparison/desktop.py chemin/vers/titus`. Le script contrôle la facture, puis lance chaque programme numérique deux fois pour la chauffe et 31 fois pour les mesures. Chaque tour mélange les quatre variantes et vérifie leur sortie. Le temps couvre le processus complet, y compris le démarrage de l’interpréteur. Sur les postes de bureau, les calculs utilisent C. Linux prend aussi en charge LLVM. Une validation fonctionnelle séparée couvre la boutique signée sur les deux plateformes. Compare les durées à l’intérieur de chaque exécution sur une même machine.
