# Private comparisons / Comparaisons privées

## English

Run `sh comparison/compare.sh` at the repository root with the packed compiler, Python 3.12 or later, cryptography 50.0.0, Rust and Cargo. The same C timer verifies each output. The signed order uses the original private application fixtures and a locked Cargo graph. Numeric Rust uses host CPU optimisations and a compiler barrier per pass. The checked build preserves overflow detection. The unchecked build is a throughput reference only on the supplied data. Use the same host for each comparison. Results may include process and import costs.

## Français

Lance `sh comparison/compare.sh` depuis la racine avec le compilateur autonome, Python 3.12 ou ultérieur, cryptography 50.0.0, Rust et Cargo. Le même chronomètre C contrôle chaque sortie. La commande signée reprend les cas privés initiaux et le verrou Cargo. Le Rust numérique utilise les optimisations de la machine et empêche le compilateur de supprimer les répétitions. La variante contrôlée vérifie les dépassements. La variante sans ce contrôle sert de témoin de débit uniquement pour les nombres fournis. Compare les résultats sur le même hôte. Les durées incluent l’ouverture des processus et les imports.
