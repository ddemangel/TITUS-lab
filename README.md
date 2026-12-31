> [!NOTE]
> **Development continues in [ddemangel/TITUS](https://github.com/ddemangel/TITUS).** Use the [current guide](https://github.com/ddemangel/TITUS#english), [downloads](https://github.com/ddemangel/TITUS/releases) and [benchmarks](https://github.com/ddemangel/TITUS/tree/main/bench). This repository preserves the original experiments.
>
> **Le développement continue dans [ddemangel/TITUS](https://github.com/ddemangel/TITUS).** Consulte le [guide français](https://github.com/ddemangel/TITUS#français), les [téléchargements](https://github.com/ddemangel/TITUS/releases) et les [mesures](https://github.com/ddemangel/TITUS/tree/main/bench). Ce dépôt conserve les expériences d’origine.

# TITUS 0.15.0

**TITUS IS THE ULTIMATE SIMPLICITY**
Write less. Build safer.

[English](#english) · [Français](#français) · [GitHub Releases](https://github.com/ddemangel/TITUS/releases/tag/v0.15.0) · [MIT](LICENSE)

## English

TITUS is a native programming language with explicit resource permissions, parameterized SQLite queries, exact decimals and post-quantum signatures. The compiler is written in [TITUS](selfhost/src/) and bootstraps from its checked C seed.

**Download a native kit**

[Mac Apple Silicon](https://github.com/ddemangel/TITUS/releases/download/v0.15.0/TITUS-0.15.0-macos-arm64.tar.gz) · [Mac Intel](https://github.com/ddemangel/TITUS/releases/download/v0.15.0/TITUS-0.15.0-macos-x86_64.tar.gz) · [Windows x64](https://github.com/ddemangel/TITUS/releases/download/v0.15.0/TITUS-0.15.0-windows-x86_64.zip) · [Linux x64](https://github.com/ddemangel/TITUS/releases/download/v0.15.0/TITUS-0.15.0-linux-x86_64.tar.gz) · [Linux ARM64](https://github.com/ddemangel/TITUS/releases/download/v0.15.0/TITUS-0.15.0-linux-arm64.tar.gz)

Extract the complete folder into a fresh directory. Keep `bin/` and `lib/` together. From the extracted folder, run `./bin/titus demo shop` or `.\bin\titus.exe demo shop` in PowerShell. A signed order is applied once, two retries are recognized and a modified order is refused. Rebuild existing applications to use the 0.15 runtime. Linux kits target Debian 13. Desktop packages have no distribution signature or Apple notarization.

[Offline manual](docs/index.html) · [API](docs/api.md) · [Deployment](docs/deploy.md) · [Platforms](docs/status.md) · [Examples](examples/quickstart/) · [VS Code](editors/vscode/) · [Vim](editors/vim/)

### What changed in 0.15

- Process individual commands in one running program with `allow input "stdin"` and `serve_lines(handler)`. The [example](titus/apps/orders/lines.titus) generates fresh signing and encryption keys per order. It verifies the signature, rejects a changed message and checks a decrypted SQLite read. Each reply is flushed before the next request.
- Emit a complete LLVM module, including user functions, control flow, checked arithmetic and calls to the native runtime. Linux x86-64 can compile it ahead of time with LLVM 19 and the system linker. The default direct compiler still works without those tools.
- Keep the existing source converter for the common subset. Python and Rust sources, adapters and toolchains are absent from this distribution. Generated foreign programs that import adapters need those dependencies separately.
- Use `object()`, `put`, `remove` and `keys` for dynamic JSON fields. Try the [recovery examples](selfhost/tests/dynamic.titus) and [local mutual TLS](docs/deploy.md). HTTP and HTTPS stay on loopback.

```sh
./bin/titus build titus/apps/orders/lines.titus -o orders
printf 'A5 x 2\nB2 x 1\n' | ./orders
./bin/titus emit examples/invoice.titus --target llvm -o invoice.ll
# Linux x86-64 with the LLVM kit and development libraries
./bin/titus build examples/invoice.titus --target llvm -o invoice
./invoice
```

Run the five-line shop below, or type `printf 'print 0.1 + 0.2\n' | ./bin/titus play`. The latter prints `0.3`. In Windows PowerShell, use `'print 0.1 + 0.2' | .\bin\titus.exe play`. In the [local VS Code extension](editors/vscode/), select a complete example and use **TITUS: Play selection or buffer locally**. [Vim support](editors/vim/) includes file detection, two-space indentation and syntax highlighting.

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

### Runtime behaviour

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

Use GNU Make, GCC, binutils, OpenSSL 3.5+ with development headers, SQLite and zlib. The packed build uses the pinned [SQLite source](vendor/) plus static OpenSSL, zlib and Zstandard. The x86-64 LLVM build also needs `libLLVM.so.19.1`. The optional cross-platform tests use Node.js. The portable `make test` build uses system SQLite.

```sh
make test
make isolated
# Linux x86-64
test -f vendor/sqlite3.c || sh vendor/get.sh
make -j3 LLVM=1 -C selfhost test packed
cp -R selfhost/build/packed/* .
make docs-test vector-test frame-test
TITUS_TEST_CLI="$PWD/bin/titus" sh selfhost/tests/parity.sh llvm
./bin/titus demo shop
```

## Français

TITUS est un langage natif avec permissions explicites, requêtes SQLite paramétrées, calcul décimal exact et signatures post-quantiques. Le compilateur est écrit en [TITUS](selfhost/src/). Son premier démarrage depuis les sources utilise une version C vérifiée.

**Télécharger un kit natif**

[Mac Apple Silicon](https://github.com/ddemangel/TITUS/releases/download/v0.15.0/TITUS-0.15.0-macos-arm64.tar.gz) · [Mac Intel](https://github.com/ddemangel/TITUS/releases/download/v0.15.0/TITUS-0.15.0-macos-x86_64.tar.gz) · [Windows x64](https://github.com/ddemangel/TITUS/releases/download/v0.15.0/TITUS-0.15.0-windows-x86_64.zip) · [Linux x64](https://github.com/ddemangel/TITUS/releases/download/v0.15.0/TITUS-0.15.0-linux-x86_64.tar.gz) · [Linux ARM64](https://github.com/ddemangel/TITUS/releases/download/v0.15.0/TITUS-0.15.0-linux-arm64.tar.gz)

Extrais le dossier complet dans un nouveau répertoire. Garde `bin/` et `lib/` ensemble. Depuis le dossier extrait, lance `./bin/titus demo shop` ou `.\bin\titus.exe demo shop` dans PowerShell. La boutique enregistre une commande signée, reconnaît deux renvois et refuse une modification. Recompile tes applications pour utiliser le moteur 0.15. Les kits Linux ciblent Debian 13. Les paquets de bureau ne portent pas de signature de distribution et le paquet Mac n’est pas notarié.

[Manuel hors ligne](docs/index.html) · [API](docs/api.md) · [Déploiement](docs/deploy.md) · [Plateformes](docs/status.md) · [Exemples](examples/quickstart/) · [VS Code](editors/vscode/) · [Vim](editors/vim/)

### Nouveautés de la 0.15

- Traite chaque commande dans un processus qui reste ouvert grâce à `allow input "stdin"` et `serve_lines(handler)`. L’[exemple](titus/apps/orders/lines.titus) génère de nouvelles clés pour chaque commande, vérifie la signature, rejette une modification puis contrôle la relecture déchiffrée depuis SQLite. Chaque réponse est transmise avant la commande suivante.
- Produis un module LLVM complet avec fonctions, branchements, arithmétique contrôlée et appels au moteur natif. Sous Linux x86-64, LLVM 19 et l’éditeur de liens du système peuvent le compiler à l’avance. La compilation directe par défaut reste autonome.
- Le convertisseur écrit en TITUS conserve le sous-ensemble commun. La distribution ne contient ni sources Python ou Rust, ni adaptateurs, ni outils de ces langages. Les programmes étrangers qui importent des adaptateurs ont besoin de ces dépendances séparément.
- Utilise `object()`, `put`, `remove` et `keys` pour les champs JSON dynamiques. Essaie les [erreurs récupérables](selfhost/tests/dynamic.titus) et le [TLS mutuel local](docs/deploy.md). HTTP et HTTPS restent limités à la boucle locale.

```sh
./bin/titus build titus/apps/orders/lines.titus -o commandes
printf 'A5 x 2\nB2 x 1\n' | ./commandes
./bin/titus emit examples/invoice.titus --target llvm -o facture.ll
# Linux x86-64 avec le kit LLVM et les bibliothèques de développement
./bin/titus build examples/invoice.titus --target llvm -o facture
./facture
```

Essaie la boutique en cinq lignes ci-dessous, ou lance `printf 'print 0.1 + 0.2\n' | ./bin/titus play`. Le résultat est `0.3`. Dans PowerShell sous Windows, utilise `'print 0.1 + 0.2' | .\bin\titus.exe play`. Avec [l’extension locale VS Code](editors/vscode/), sélectionne un programme complet puis choisis **TITUS: Play selection or buffer locally**. [L’intégration Vim](editors/vim/) reconnaît les fichiers, règle l’indentation à deux espaces et colore la syntaxe.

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

### Fonctionnement du moteur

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

Prévois GNU Make, GCC, binutils, OpenSSL 3.5+ avec ses en-têtes de développement, SQLite et zlib. Le kit autonome utilise [SQLite vérifié](vendor/) et les bibliothèques statiques OpenSSL, zlib et Zstandard. La construction LLVM x86-64 demande aussi `libLLVM.so.19.1`. Les tests multiplateformes facultatifs utilisent Node.js. La construction portable `make test` utilise SQLite du système.

```sh
make test
make isolated
# Linux x86-64
test -f vendor/sqlite3.c || sh vendor/get.sh
make -j3 LLVM=1 -C selfhost test packed
cp -R selfhost/build/packed/* .
make docs-test vector-test frame-test
TITUS_TEST_CLI="$PWD/bin/titus" sh selfhost/tests/parity.sh llvm
./bin/titus demo shop
```
