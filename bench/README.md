# TITUS 0.15.0 · Experiments / Expériences

Run the following commands at the root of a built kit. The line test runs the same executable with a new process per request and with a resident process. Every order generates fresh keys and receives a reply before the next one is sent. The timer stops at the reply. The resident series excludes the initial warm-up. Node.js is the test driver.

Lance ces commandes à la racine du kit compilé. Le test compare le même exécutable avec un processus neuf par commande puis avec un processus résident. Chaque commande utilise des clés neuves et reçoit une réponse avant la suivante. Le chronomètre s’arrête à la réponse. La série résidente exclut le premier échauffement. Node.js pilote les essais.

```sh
./bin/titus run bench/session.titus
TITUS_SAMPLES=101 node selfhost/tests/lines.cjs bin/titus
node selfhost/tests/shop.cjs bin/titus
```

## 0.15.0 · Mesures privées du 30 décembre 2026

[Sources testées](https://github.com/ddemangel/TITUS-lab/tree/3c29f2cba1857b9341482961cbc19edfb502b137) · [Cinq machines natives](https://github.com/ddemangel/TITUS-lab/actions/runs/52822203347) · [Mesures individuelles](transactions-015.tsv) · [Processus neufs](cold-015.tsv)

### Une requête, une réponse

Le [programme](../titus/apps/orders/lines.titus) génère à chaque ligne une paire de clés de signature et une paire de clés de chiffrement. Il signe le message, accepte l’original, refuse une variante, chiffre le message, écrit une ligne SQLite en mémoire, la relit, la déchiffre et compare le texte. Cette ligne est remplacée à la commande suivante. Le programme sert à mesurer un aller-retour local. Pour les ventes persistantes avec contrôle des doublons, voir [la boutique](../titus/apps/shop/).

Le [pilote](../selfhost/tests/lines.cjs) alterne l'ordre des deux mesures à chaque tour. Le même binaire direct 0.15.0 traite le même message dans les deux cas. Il attend la réponse avant l'envoi suivant. Une requête initiale échauffe le processus résident. La mesure commence avant la création éventuelle du processus et se termine à la réception de la ligne complète. Elle exclut le temps de fermeture. Les clés et les résultats des vérifications ne sont jamais repris d’une commande à la suivante.

| Machine GitHub | Paires | Nouveau processus, médiane | Résident, médiane | Baisse de la médiane |
|---|---:|---:|---:|---:|
| Linux x86-64 | 101 | 4,239 ms | 1,269 ms | 70,1 % |
| Linux ARM64 | 11 | 3,821 ms | 0,978 ms | 74,4 % |
| Mac Apple Silicon | 11 | 8,516 ms | 1,337 ms | 84,3 % |
| Mac Intel | 11 | 20,673 ms | 2,602 ms | 87,4 % |
| Windows x64 | 11 | 12,006 ms | 0,853 ms | 92,9 % |

Sur Linux x86-64, le 95e centile passe de 5,666 à 2,413 ms. Le mode résident arrive en premier dans 101 paires sur 101. Les 11 paires par autre environnement donnent une indication sur chaque machine. Les hôtes, processeurs, bibliothèques et coûts de création d’un processus diffèrent. Éviter les classements entre machines. Ce test ne mesure ni les frais de réseau, ni le coût d’une signature isolée, ni la persistance disque.

### Un lancement par commande

Sur un autre hôte Linux x86-64 partagé, Debian 13, Xeon Platinum 8573C, [orders.titus](orders.titus) traite une commande et refuse une modification. La source est identique dans les deux versions. Le [pilote en C](measure.c) vérifie la sortie exacte et le code de fin. Il chronomètre du fork à la fin du processus, en incluant le démarrage et le nettoyage. Pour chaque graine, deux tours de chauffe puis 31 tours mesurés permutent les trois exécutables. Les 13 séries donnent 403 triplets. Le tableau utilise la médiane et le centile au rang immédiatement supérieur.

| Exécutable | Médiane | 95e centile | Plus rapide que la 0.14 dans la même série |
|---|---:|---:|---:|
| 0.14.0-dev direct | 9,088 ms | 15,203 ms | Référence |
| 0.15.0 direct | 8,894 ms | 14,964 ms | 215 sur 403 |
| 0.15.0 LLVM | 12,318 ms | 22,021 ms | 63 sur 403 |

L’écart entre les versions directes est faible et dépend de la série. Le générateur LLVM étend le choix des applications compilables. Le démarrage de cette commande est plus lent avec le binaire LLVM. Pour une suite de petites commandes, privilégier le processus résident direct et mesurer la charge réelle.

```sh
# OLD et NEW sont les chemins absolus des deux compilateurs Linux.
d=$(mktemp -d)
"$OLD" build bench/orders.titus -o "$d/prev-orders"
"$NEW" build bench/orders.titus -o "$d/new-orders"
"$NEW" build bench/orders.titus --target llvm -o "$d/llvm-orders"
cc -std=c11 -O2 -Wall -Wextra -Werror bench/measure.c -o "$d/measure"
(
  cd "$d"
  for seed in 124 248 361 591 894 1042 1212 1454 1665 2244 8024 9089 9393
  do
    TITUS_BENCH_CASE=orders TITUS_BENCH_SEED=$seed ./measure prev new llvm > "$seed.tsv"
  done
)
```

### Contrôles de fonctionnement

- 39 sorties de référence et 8 parcours supplémentaires concordent dans l’interpréteur, en direct, en C11 et avec LLVM. Les tests incluent les échanges client et serveur.
- Sur Linux x86-64, 1 200 opérations décimales par mode concordent avec la référence indépendante en entiers de précision arbitraire.
- Quatre processus ont soumis 800 commandes pour 200 ventes effectives et 600 renvois reconnus, avec le journal par défaut puis avec WAL.
- Sur l’hôte local, 10 000 lignes par binaire ont donné 20 000 réponses exactes. Le relevé mémoire après chaque millier reste à 7 428 Kio en direct et 5 608 Kio avec LLVM. Les observations ponctuelles ne permettent pas d’exclure des pics entre les relevés.
