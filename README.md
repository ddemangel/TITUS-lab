# TITUS 0.14.0-dev

**[English](#english) · [Français](#français)**

## English

**[Offline manual](docs/index.html) · [Language and API](docs/api.md) · [Examples and deployment](docs/deploy.md) · [Platform status](docs/status.md) · [Private benchmarks](comparison/)**

Run the five-line shop below, or type `printf 'print 0.1 + 0.2\n' | ./bin/titus play`. The latter prints `0.3`. In Windows PowerShell, use `'print 0.1 + 0.2' | .\bin\titus.exe play`. In the [local VS Code extension](editors/vscode/), select a complete example and use **TITUS: Play selection or buffer locally**. [Vim support](editors/vim/) includes file detection, two-space indentation and syntax highlighting.

### New in 0.14

- Run `./bin/titus run selfhost/tests/dynamic.titus` for immutable JSON objects, nested updates, recoverable CSV and SQLite errors and the three new integer operations. `min`, `max` and `count_equal` bring Linux AVX2 coverage to six LLVM kernels. The three new operations use portable C on desktop.
- Try [128 sequential orders](bench/session.titus) with new keys for every order. The runtime reuses OpenSSL algorithm definitions and creates fresh cryptographic contexts per envelope. Replays of committed orders can read the stored receipt while another connection holds the writer slot.
- Up to 16 local requests can make progress while a client sends a partial header or body. Handlers run serially. The [deployment guide](docs/deploy.md) explains the optional SQLite WAL mode and the [mutual TLS example](selfhost/tests/identity.titus). Only a verified certificate mapped by the operator supplies `request.peer` and `request.role`.
- Keep the 0.14 compiler and runtime together. The native kit identifiers are now 14-D01 and 14-S01. The [recovery test](selfhost/tests/propagate.titus) also checks repeated failures through function calls.

### Included since 0.13.0

- Run `titus demo shop` to register a buyer, sign one order and retry delivery. Use `titus demo database` for CSV import and a persistent SQLite database in a temporary project. The demos clean up their own files.
- Recover from supported failures inside nested functions. Mix JSON-compatible items in a list and perform exact decimal arithmetic. Try [values.titus](selfhost/tests/values.titus) and [propagate.titus](selfhost/tests/propagate.titus).
- Build a direct application with up to 8 MiB of code and literals. Small programs automatically use a compact kit when their operations fit. Load a private key password from a restricted file and check a closed SQLite backup using `check --against`.
- Test Linux x86-64, Mac Apple Silicon and Windows x64 on native runners. The private development packages have no publisher signature or Apple notarization. The HTTP listener stays on loopback. A separate [local example](deploy/nginx.conf) checks TLS client certificates.

**Private source tree.** The product archive is built separately. This tree keeps external baselines in [comparison](comparison/). Rust and Python are confined to private tests and benchmarks. To prepare a Linux working copy, run the following commands at the repository root. The remaining tutorials describe the built kit. Check the available GitHub Actions allowance before dispatching the [private tests](.github/workflows/private.yml).

```sh
sh vendor/get.sh
make LLVM=1 packed
cp -R selfhost/build/packed/* .
```


**Private development build for Linux, Apple Silicon and Windows.** The [public release](https://github.com/ddemangel/TITUS/releases/tag/v0.10.1) remains 0.10.1. Use a separate directory for this experiment. Keep `bin/` and `lib/` together. The native runtime format changed, so rebuild applications from source. Earlier executables keep their original runtime. Keep private measurements out of public releases.

### A shop in five lines

Save this as `shop.titus`. A customer takes two of ten notebooks. Each costs €6.50. Store money in cents.

```titus
stock = 10
quantity = 2
cents = 650
print quantity * cents
print stock - quantity
```

From the extracted directory, run the following commands. The first example prints `1300` and `8`. Try quantity 3 to get `1950` and `7`.

```sh
./bin/titus --version
./bin/titus run shop.titus
./bin/titus run examples/quickstart/03_simple_shop.titus
./bin/titus run examples/quickstart/04_orders_with_signature.titus
./bin/titus demo shop
```

The [catalog](examples/quickstart/03_simple_shop.titus) handles an apostrophe in the product name. In the [signed order](examples/quickstart/04_orders_with_signature.titus), three delivery attempts create one sale. The [shop](titus/apps/shop/) runs a local client and server with disposable keys. Expect `applied`, two `replay` messages, HTTP 403 for a modified message, 409 for conflicting use of an order ID, then `8` items left. It demonstrates local ordering. Real payments and deployment require separate work.

**[0.14 measurements](comparison/results/0.14.md)**

On one Linux runner, four clients delivered signed orders and retries over loopback HTTP. Median throughput rose from 962 to 1,012 requests/s with the default SQLite configuration across nine paired trials. With optional WAL and full synchronization it reached 1,578 requests/s. Each sale generated two deliveries. The 128 KiB signed attachment case took 8.9% less time per item. The isolated small order including process launch showed no conclusive speedup. See the [complete comparison](comparison/results/0.14.md) for the other machines, raw samples and timing boundaries.

### Add a shopping cart

Two notebooks and one pen cost 1,480 cents. Both lists use the same product order. Save these lines in a file and run it with `./bin/titus run`.

```titus
quantities = [2, 1]
cents = [650, 180]
print dot(quantities, cents)
```

For records, read the quantities and prices by name. Try `./bin/titus run examples/invoice.titus`.

```titus
type Line
  units: number
  cents: number
cart = [Line(2, 650), Line(1, 180)]
print dot(column(cart, "units"), column(cart, "cents"))
```

The second program also gives `1480`. The `column` function returns an independent snapshot of an integer field. The `dot` function adds the pairwise products. It checks lengths, multiplications and every intermediate sum. On a type error, a missing field or mismatched lengths, TITUS reports an error.

### Changes in this experiment

- Repeated orders reuse private SQLite statements per connection. The [shop test](bench/shop.titus) sends each of 5,000 orders twice. The stock update and receipt remain in the same transaction.
- Eligible integer queries use a separate contiguous array for each column. The compiler keeps ordinary records for code that can share, mutate, return or index the result.
- Native calls reuse register slots in a 32 KiB arena per thread. Larger frames use the heap. Objects returned to the caller retain their independent reference counts.
- On Linux x86-64, LLVM provides six AVX2 kernels for integer sums, sums of squares, dot products, minima, maxima and equality counts. Scalar C checks values outside the vector bounds. The build remains usable without LLVM.

The allowed integer range depends on the number of items. For a dot product of 32,768 items, both operands may range from −8,388,608 to 8,388,607. The fast path checks the entire input block before accepting its result. If any value fails that bound, the scalar loop checks every operation in order. The desktop builds apply the same bound in C. On Windows x64, the runtime selects the AVX2 variant only when the operating system reports support.

### Analyse measurements

Save this as `energy.titus`. Squaring each signed reading and adding the results gives 25.

```titus
samples = [-3, 0, 4]
print sum_squares(samples)
```

```sh
./bin/titus build energy.titus -o energy
./energy
./bin/titus run selfhost/tests/numeric.titus
```

Use a new path for each output. The last program uses the familiar loop below and prints `750599939293184` over a larger input. This smaller version prints `25`.

```titus
samples = [-3, 0, 4]
total = 0
for each sample in samples
  total = total + sample * sample
print total
```

The compiler recognises a zero-initialised accumulator followed immediately by a single addition of the new loop variable or its square over an integer list. It keeps general loops for other bodies, previously bound loop variables and guarded blocks. The specialised operation reads the original list once on the fast path. It allocates no list of products. Integer overflow raises an error. A typed empty list gives zero.

### Build and test on Linux

The supplied compiler and native Linux programs need a compatible glibc. They were tested on Debian 13 x86-64. The optional AVX2 kernels are compiled ahead of time. The program checks the CPU and uses checked scalar C when necessary. LLVM only builds the six arithmetic kernels. The compiler still has the direct native generator, the C11 target and the interpreter.

For a source build, use GNU Make, GCC, binutils, a POSIX shell and standard utilities, OpenSSL 3.5+ with development headers, zlib, and SQLite 3. The packed configuration also uses static OpenSSL, zlib and Zstandard libraries. LLVM builds use `libLLVM.so.19.1`. The compiler, core test suite and demos need neither Python nor Rust. The private comparison suite has its own dependencies. Regenerate the offline manual with `node packaging/manual.cjs` and Pandoc. Language conversion remains in TITUS. Project export templates and the 0.7 web studio are outside this archive.

```sh
make test
make isolated
make LLVM=1 test
make LLVM=1 parity
make LLVM=1 packed
make vector-test
make frame-test
make docs-test
```

Portable builds use system SQLite. The packed build uses the verified SQLite 3.55.0 C source in [vendor](vendor/), matching the public Linux x86-64 configuration. The new tools are in `selfhost/build/bin/` or `selfhost/build/packed/bin/`. These targets preserve the supplied compiler. See [measurements](bench/README.md), [compiler sources](selfhost/src/), [C runtime](selfhost/runtime/), [specification](selfhost/spec.json), [MIT licence](LICENSE) and [third-party notices](licenses/).

## Français

**[Manuel hors ligne](docs/index.html) · [Langage et API](docs/api.md) · [Exemples et déploiement](docs/deploy.md) · [État des plateformes](docs/status.md) · [Mesures privées](comparison/)**

Essaie la boutique en cinq lignes ci-dessous, ou lance `printf 'print 0.1 + 0.2\n' | ./bin/titus play`. Le résultat est `0.3`. Dans PowerShell sous Windows, utilise `'print 0.1 + 0.2' | .\bin\titus.exe play`. Avec [l’extension locale VS Code](editors/vscode/), sélectionne un programme complet puis choisis **TITUS: Play selection or buffer locally**. [L’intégration Vim](editors/vim/) reconnaît les fichiers, règle l’indentation à deux espaces et colore la syntaxe.

### Nouveautés de la 0.14

- Lance `./bin/titus run selfhost/tests/dynamic.titus` pour voir comment modifier un objet JSON sans changer l’original, intercepter une erreur CSV ou SQLite et utiliser les trois nouveaux calculs. Avec `min`, `max` et `count_equal`, la version Linux AVX2 passe à six noyaux LLVM. Les trois nouveaux calculs utilisent du C portable sur Mac et Windows.
- Essaie [128 commandes successives](bench/session.titus) avec des clés neuves pour chaque commande. TITUS réutilise les définitions des algorithmes OpenSSL et crée un contexte pour chaque enveloppe. Il peut relire un reçu validé pendant qu’une autre connexion détient le verrou d’écriture.
- Jusqu’à 16 requêtes locales peuvent progresser pendant qu’un client transmet son en-tête ou son contenu. Les traitements applicatifs restent séquentiels. Le [guide de déploiement](docs/deploy.md) présente le mode SQLite WAL facultatif et [l’exemple TLS mutuel](selfhost/tests/identity.titus). Seul un certificat vérifié et associé à un rôle par l’opérateur renseigne `request.peer` et `request.role`.
- Garde ensemble le compilateur et les bibliothèques 0.14. Les formats natifs portent les identifiants 14-D01 et 14-S01. Le [test de récupération](selfhost/tests/propagate.titus) contrôle aussi les erreurs répétées à travers les appels de fonctions.

### Fonctions présentes depuis la 0.13.0

- Lance `titus demo shop` pour enregistrer un acheteur, signer une commande et la transmettre plusieurs fois. Avec `titus demo database`, importe un CSV dans une base SQLite sur disque. Ces démonstrations suppriment leurs fichiers temporaires à la fin.
- Intercepte les erreurs récupérables à travers plusieurs fonctions. Mélange des valeurs compatibles JSON dans une liste et calcule avec des décimaux exacts. Essaie [values.titus](selfhost/tests/values.titus) et [propagate.titus](selfhost/tests/propagate.titus).
- Compile directement jusqu’à 8 Mio de code et de littéraux. Le compilateur choisit automatiquement un modèle compact pour les petits programmes compatibles. Charge le mot de passe des clés depuis un fichier protégé et vérifie une copie SQLite fermée avec `check --against`.
- Les essais utilisent des machines Linux x86-64, Mac Apple Silicon et Windows x64. Les paquets de développement privés sont sans signature d’éditeur ni notarisation Apple. Le serveur HTTP écoute sur la boucle locale. Un [exemple séparé](deploy/nginx.conf) contrôle les certificats TLS des clients.

**Dépôt privé de sources.** Les témoins externes se trouvent dans [comparison](comparison/), à l’écart du langage distribué. Rust et Python restent réservés aux tests et aux mesures privés. Pour préparer la copie de travail Linux, exécute les commandes suivantes à la racine. Les tutoriels s’appliquent au kit construit. Vérifie le crédit GitHub Actions disponible avant de lancer les [tests privés](.github/workflows/private.yml).

```sh
sh vendor/get.sh
make LLVM=1 packed
cp -R selfhost/build/packed/* .
```


**Version de développement privée pour Linux, Apple Silicon et Windows.** La [version publique](https://github.com/ddemangel/TITUS/releases/tag/v0.10.1) reste la 0.10.1. Décompresse cette archive dans un dossier séparé. Conserve `bin/` et `lib/` ensemble. Le format du moteur natif a changé. Recompile tes applications depuis leurs sources. Les anciens exécutables conservent le moteur qu’ils embarquent. Les mesures comparatives restent privées.

### Une boutique en cinq lignes

Enregistre ce programme sous le nom `shop.titus`. Un client prend deux carnets sur dix. Chaque carnet coûte 6,50 €. Les montants sont en centimes.

```titus
stock = 10
quantity = 2
cents = 650
print quantity * cents
print stock - quantity
```

Lance les commandes suivantes depuis le dossier décompressé. Le premier exemple affiche `1300` puis `8`. Remplace la quantité par 3 pour obtenir `1950` puis `7`.

```sh
./bin/titus --version
./bin/titus run shop.titus
./bin/titus run examples/quickstart/03_simple_shop.titus
./bin/titus run examples/quickstart/04_orders_with_signature.titus
./bin/titus demo shop
```

Le [catalogue](examples/quickstart/03_simple_shop.titus) traite un nom de produit avec une apostrophe. Dans la [commande signée](examples/quickstart/04_orders_with_signature.titus), trois tentatives aboutissent à une seule vente. La [boutique](titus/apps/shop/) utilise un client et un serveur locaux avec des clés temporaires. Tu dois voir `applied`, deux fois `replay`, HTTP 403 pour le message modifié, HTTP 409 pour la réutilisation conflictuelle du numéro de commande, puis `8` carnets restants. Les paiements réels et le déploiement restent à traiter séparément.

**[Mesures de la 0.14](comparison/results/0.14.md)**

Sur une même machine Linux, quatre clients ont transmis des commandes signées et leurs répétitions en HTTP local. Sur neuf essais appariés, le débit médian passe de 962 à 1 012 requêtes/s en configuration SQLite habituelle. Avec WAL et la synchronisation complète, il atteint 1 578 requêtes/s. Chaque vente produit deux envois. Le temps par commande avec une pièce jointe signée de 128 Kio baisse de 8,9 %. Pour la petite commande isolée avec démarrage du programme, le gain reste incertain. La [comparaison complète](comparison/results/0.14.md) précise les autres plateformes, les données brutes et les limites des mesures.

### Ajouter un panier

Deux carnets et un stylo coûtent 1 480 centimes. Les deux listes suivent le même ordre de produits. Enregistre ces lignes dans un fichier et lance-le avec `./bin/titus run`.

```titus
quantities = [2, 1]
cents = [650, 180]
print dot(quantities, cents)
```

Pour un panier structuré, lis les quantités et les prix par leur nom. Essaie `./bin/titus run examples/invoice.titus`.

```titus
type Line
  units: number
  cents: number
cart = [Line(2, 650), Line(1, 180)]
print dot(column(cart, "units"), column(cart, "cents"))
```

Ce second programme donne aussi `1480`. La fonction `column` fournit une copie indépendante d’une colonne d’entiers. La fonction `dot` additionne les produits des valeurs de même position. Elle contrôle les longueurs, les multiplications et chaque somme intermédiaire. TITUS signale les erreurs de type, les champs inconnus et les différences de longueur.

### Nouveautés de cette version expérimentale

- La boutique réutilise les requêtes SQLite privées sur chaque connexion. Le [test de boutique](bench/shop.titus) livre chaque commande deux fois pour 5 000 commandes distinctes. Le stock et le reçu restent dans la même transaction.
- Pour les requêtes entières admissibles, chaque colonne dispose de son propre tableau contigu. Le compilateur conserve les enregistrements ordinaires quand le programme peut partager, modifier, retourner ou indexer le résultat.
- Les appels natifs réutilisent une zone de 32 Kio par fil pour les registres. Les appels trop volumineux passent sur le tas. Les objets retournés conservent leurs propres références.
- Sous Linux x86-64, LLVM fournit six noyaux AVX2 pour les sommes, les sommes de carrés, les produits scalaires, les minima, les maxima et le comptage des valeurs égales. Le calcul contrôlé en C prend le relais pour les valeurs hors limites. La compilation reste possible sans LLVM.

La plage d’entiers admissible dépend de la taille du tableau. Pour un produit scalaire de 32 768 termes, les deux opérandes peuvent aller de −8 388 608 à 8 388 607. Le calcul rapide vérifie le bloc entier avant de retenir la somme. Si une valeur dépasse la borne, le calcul scalaire reprend chaque opération dans l’ordre. Le profil de bureau applique la même borne en C. Sous Windows x64, le moteur sélectionne AVX2 uniquement lorsque le système confirme sa disponibilité.

### Analyser des mesures

Enregistre ce programme dans `energy.titus`. La somme des carrés de ces mesures signées vaut 25.

```titus
samples = [-3, 0, 4]
print sum_squares(samples)
```

```sh
./bin/titus build energy.titus -o energy
./energy
./bin/titus run selfhost/tests/numeric.titus
```

Choisis un nouveau chemin pour chaque exécutable. Le dernier programme utilise la boucle ci-dessous sur une série plus longue et affiche `750599939293184`. Cette version courte donne `25`.

```titus
samples = [-3, 0, 4]
total = 0
for each sample in samples
  total = total + sample * sample
print total
```

Le compilateur reconnaît un total initialisé à zéro, suivi immédiatement d’une boucle sur une liste d’entiers. Son unique instruction ajoute la nouvelle variable d’itération ou son carré. Les autres corps de boucle, les variables déjà liées et les blocs protégés gardent le traitement général. Le chemin rapide parcourt la liste initiale une seule fois, sans créer de liste intermédiaire de produits. Un dépassement d’entier provoque une erreur. Une liste d’entiers vide donne zéro.

### Reconstruire et tester sous Linux

Le compilateur fourni et les programmes Linux natifs demandent une glibc compatible. Les essais ont été réalisés sur Debian 13 x86-64. Les six noyaux AVX2 sont précompilés. Le programme vérifie le processeur et revient au calcul scalaire contrôlé en C si nécessaire. LLVM sert uniquement à compiler ces six noyaux arithmétiques. Le générateur natif direct, la cible C11 et l’interpréteur restent disponibles.

Pour reconstruire depuis les sources, prévois GNU Make, GCC, binutils, un shell POSIX et ses utilitaires, OpenSSL 3.5 ou supérieur avec les en-têtes de développement, zlib et SQLite 3. La distribution autonome utilise aussi les bibliothèques statiques OpenSSL, zlib et Zstandard. La construction avec LLVM utilise `libLLVM.so.19.1`. Le compilateur, ses essais principaux et les démos fonctionnent sans Python ni Rust. Les comparaisons privées ont leurs propres dépendances. Pour régénérer le manuel hors ligne, utilise `node packaging/manual.cjs` avec Pandoc installé. La conversion reste écrite en TITUS. Les modèles d’export de projets et le studio web 0.7 sont hors de cette archive.

```sh
make test
make isolated
make LLVM=1 test
make LLVM=1 parity
make LLVM=1 packed
make vector-test
make frame-test
make docs-test
```

La reconstruction portable utilise le SQLite du système. La distribution autonome reprend le [code C vérifié](vendor/) de SQLite 3.55.0 et les options de la version publique Linux x86-64. Les outils reconstruits se trouvent dans `selfhost/build/bin/` ou `selfhost/build/packed/bin/`. Le compilateur fourni est conservé. Voir les [mesures](bench/README.md), les [sources du compilateur](selfhost/src/), le [moteur C](selfhost/runtime/), la [spécification](selfhost/spec.json), la [licence MIT](LICENSE) et les [notices des dépendances](licenses/).
