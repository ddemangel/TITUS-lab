# TITUS 0.15.0 · Reference / Référence

[English](#english) · [Français](#français) · [Specification / Spécification](../selfhost/spec.json) · [Sources](../selfhost/src/) · [Examples / Exemples](../examples/)

## English

Start with `bin/titus demo stock` or `bin/titus.exe demo stock`. A program uses UTF-8, two spaces of indentation and line comments beginning with `#`. Double the quote to include it inside a string. Double each literal brace. A single pair such as `"{price}"` interpolates a value. Functions infer the types supplied at their call sites. Give a recursive function a base return first.

### CLI

| Command after `titus` | Contract |
|---|---|
| `play` | Read a standalone program from stdin until EOF. Only the optional `database ":memory:"` grant is accepted. Modules and external resources are unavailable. Use trusted code. |
| `check FILE.titus [--json]` | Check syntax, inferred types, declared capabilities and schema. Read locked local modules when used. Return the first diagnostic. A successful check leaves runtime conditions to the program. |
| `check FILE.titus --against COPY.db [--json]` | Compare the columns of declared tables for exactly one file database. Use a closed SQLite backup in rollback-journal format, up to 48 MiB. The checker reads the copy into memory, opens it read-only and compares names, order, declared types, nullability, primary key positions and hidden columns. It leaves extra tables, rows, defaults, triggers, foreign keys and indexes outside this check. |
| `run FILE.titus` | Check and execute the typed instructions. Resolve declared resources beside the source. |
| `build FILE.titus -o APP` | Generate a native executable for the installed kit. Choose a new output name. Programs embed the resolved resource paths and the runtime. Rebuild on the intended host after relocating resources or upgrading the runtime. |
| `build FILE.titus --target c11 -o APP` | Generate C and invoke a compatible host compiler with the link kit. For C source alone use `emit FILE.titus -o APP.c`. |
| `emit FILE.titus --target llvm -o FILE.ll` | Write a complete LLVM IR module from checked instructions. No LLVM installation is needed for emission. |
| `build FILE.titus --target llvm -o APP` | Compile and verify LLVM IR on Linux x86-64 with the LLVM-enabled kit, LLVM 19, cc, SQLite, OpenSSL 3.5+ and zlib development files. The generated application links the native runtime and system libraries. |
| `serve_lines(handler)` | Requires `allow input "stdin"`. At top level, call a text-to-text handler once per complete nonempty UTF-8 input line (LF or CRLF). EOF ends the loop. A partial final line, NUL or malformed UTF-8 is fatal. Input and output have a 1 MiB limit per line. Return text without CR or LF and avoid extra prints. Application state persists between calls. Use a separate process per trust boundary. [Example](../titus/apps/orders/lines.titus) |
| `parallel -j 4 A.titus B.titus` | Check all inputs, then run at most 4 workers. The allowed range is 1–16 processes and 1–256 files. Results follow argument order. Grants are limited to reads and private memory databases. A worker failure fails the group. |
| `convert FILE --to titus` | Accept the portable subset of TITUS, Python or Rust. For exports, choose `python` or `rust` and an optional `-o FILE`. Generated projects may require separate templates. The converter rejects unsupported programs. |
| `demo stock`, `orders`, `batch`, `database`, `api`, `stream`, `shop` | Run an installed sample. HTTP demos start their own finite loopback server. Their files live in a temporary directory. |
| `spec --json`, `--version` | Print metadata and examples, or the compiler version. Reserve `self` for trusted compiler bootstraps. |

### Values, data and recovery

| Forms | Behaviour |
|---|---|
| `number(s)`, `text(v)`, `len(v)` | Checked signed 64-bit integer conversion, display and length. Length applies to lists, text and JSON arrays. |
| `a + b`, `a - b`, `a * b`, `a / b` | If either operand is decimal, arithmetic permits 38 integer and 28 fractional digits. Redundant trailing zeros are removed from arithmetic results. Integer division returns an exact finite decimal. Excess precision, overflow and zero denominators signal errors. Literal display and comparison preserve longer values. |
| `range(lo, hi)`, `append(xs, x)`, `xs[i]` | The upper bound is excluded and indexing starts at zero. Typed homogeneous lists retain their type. Mixed literals use JSON-compatible values. Access by index, extract numeric items with `number` and use `json_text` to serialize. |
| `type Line`, `Line(2, 650)`, `x.cents` | Fields are declared in constructor order. See [invoice](../examples/invoice.titus). Dynamic object keys can be read with `json_parse(s)[key]`. |
| `object()`, `put(map, key, value)`, `remove(map, key)` | Create or edit an immutable JSON object. A new key goes last. Replacing a key keeps its position. Removing a missing key leaves the same contents. Up to 1,024 fields per object. |
| `keys(map)`, `has_key(map, key)`, `len(map)` | Get a list of text keys, test membership or count the fields. Read with `map[key]` and catch missing fields. `len` also counts JSON array elements. A scalar has no JSON length. [Working example](../selfhost/tests/dynamic.titus) |
| `min(xs)`, `max(xs)`, `count_equal(xs, n)` | Signed 64-bit integer lists. An empty typed list raises a recoverable error for either extreme and gives a count of zero. |
| `column(rows, "field")`, `sum(xs)`, `sum_squares(xs)`, `dot(xs, ys)` | Snapshot one integer field, add integers, add squares or add products of equal-length integer lists. Each intermediate result must fit a signed 64-bit integer. |
| `json_parse`, `json_text`, `csv_parse`, `csv_text` | Parse or serialize in memory. JSON input rejects duplicate keys. CSV yields rows with text fields. |
| `read_text`, `read_lines`, `read_base64`, `read_json`, `read_csv` | Require an exact literal `allow read "filename"` grant. The filename is local to the source directory. Use Base64 for binary data. |
| `write_text`, `write_base64`, `write_json`, `write_csv` | Require `allow write "filename"`. Pass filename and value. The runtime creates a new file exclusively. |
| `pack_text(s)`, `unpack_text(packet)` | Compress or restore a UTF-8 message up to 16 MiB. Packets may retain the original text if compression would increase size. |
| `try`, `catch issue`, `ensure(test, reason)` | Protected arithmetic, indexing, supported conversions, JSON, CSV, HTTP, assertions, local file reads, exclusive writes, signing and SQLite write-step failures can transfer control through user calls. The handler gets a text diagnostic with the original line. A nearer handler can consume the error. Fatal I/O, key provider, memory, process and unsupported SQL failures may still terminate execution. |

### Recovery after an error

A duplicate SQLite key during an ordinary write can be caught. Earlier standalone statements remain committed. Use `once` to group receipt and order changes. A signature mismatch returns `False`. Permission errors detected by `check`, a bad listener configuration and failures to open a database remain outside this recovery path.

A protected call can fail inside `sum(xs)`, `sum(range(lo,hi))`, `pack_text`, `unpack_text`, `encrypt` or `decrypt`. An invalid packet or decryption error transfers control to `catch` without returning a plaintext value. An invalid signature normally returns `False` from `verify`. Check the result before changing any data. An application error outside an explicit transaction does not undo earlier writes.

```titus
function total(xs)
  return sum(xs)
try
  print total([9223372036854775807, 1, -1])
catch issue
  print "overflow"
print total([10, 4])
```

The first addition that exceeds 64 bits stops the sum, even if a later term would cancel it. The program prints `overflow`, then `14`. [Full test](../selfhost/tests/propagate.titus)

### SQL, messages and keys

Declare `allow database "orders.db"` before `db = database("orders.db")`. Use `":memory:"` for transient data. Introduce a SQL block with `db sql`. Name projected columns of type INTEGER or TEXT and bind values with `{name}`. A receipt from `once(db, scope, id)` distinguishes a new operation from an identical retry. Retain the same scope and identifier for retries. Each connection owns its statements on a single thread. [Example](../examples/quickstart/04_orders_with_signature.titus)

- `signing_keys()` and `encryption_keys()` return distinct pairs with `.private` and `.public`. Use `sign(message, private)`, `verify(message, proof, public)`, `encrypt(message, public)` and `decrypt(envelope, private)`. The runtime uses OpenSSL ML-DSA-65 and ML-KEM-768 with an authenticated encryption envelope. Verify the source of a public key separately.
- `sign_many`, `verify_many`, `encrypt_many` and `decrypt_many` take lists, the appropriate key and a final worker count of 1–16. Verification takes the proof list after the messages. Inputs are limited to 65,536 messages. [Batch example](../selfhost/tests/batch.titus)
- `sha256(text)` and `file_sha256("file")` calculate a digest. The file variant needs a read grant. `save_key("file", private)`, `load_signing_keys("file")` and `load_encryption_keys("file")` need an explicit key grant and a [password source](deploy.md). `secret(x)` is a redacted placeholder. It provides no recoverable secret store.
- `allow network "http://127.0.0.1:8765"` authorizes precisely this origin. Use `get_json(url)`, `post_json(url, value)` or their `_async` variants. `wait(ticket)` consumes the result. `wait_any(tickets)` returns a ready index. `cancel(ticket)` closes the local request. Use `get_json_many(urls)` or `get_json_stream(urls, width)` to read several responses. [Client](../titus/apps/api/client.titus)
- `allow listen` and `serve_json(origin, handler, count)` use a local listener. A count of zero keeps serving. The handler receives method, path and JSON body. A record with fields `status` and `data` selects the HTTP status. [Server](../titus/apps/api/server.titus)
- For HTTPS, the grant and the operator configuration must agree on scheme, IP and port. The runtime authenticates both peers. The handler gets a client certificate fingerprint in `request.peer` and an operator-assigned role in `request.role`. These fields are absent over plain HTTP. [Identity handler](../selfhost/tests/identity.titus) · [Configuration](deploy.md)

## Français

Démarre avec `bin/titus demo stock` ou `bin/titus.exe demo stock`. Écris en UTF-8, indente avec deux espaces et commence les commentaires par `#`. Double les guillemets ou les accolades pour les inclure dans un texte. Une paire simple comme `"{price}"` insère une valeur. Le compilateur déduit les types à partir des appels. Dans une fonction récursive, place le retour du cas de base en premier.

### Commandes

| Commande après `titus` | Effet |
|---|---|
| `play` | Lit un programme autonome sur l’entrée standard jusqu’à sa fermeture. La seule autorisation disponible est la base `":memory:"`. Les modules et les ressources externes sont exclus. Réserve ce mode au code de confiance. |
| `check FILE.titus [--json]` | Contrôle la syntaxe, les types, les autorisations et le schéma. Lit les modules locaux déclarés. Renvoie le premier diagnostic. Les erreurs dépendantes des données restent possibles. |
| `check FILE.titus --against COPY.db [--json]` | Compare les tables déclarées avec une sauvegarde SQLite fermée de 48 Mio au plus, au format journal classique, pour une seule base sur disque. La copie en mémoire est ouverte en lecture seule. La comparaison couvre l’ordre, les noms, les types, les contraintes de nullité, les positions de clé primaire et les colonnes cachées. Les tables supplémentaires, lignes, valeurs par défaut, déclencheurs, clés étrangères et index restent hors périmètre. |
| `run FILE.titus` | Vérifie et exécute les instructions typées. Les chemins déclarés sont résolus à côté de la source. |
| `build FILE.titus -o APP` | Construit un exécutable avec le moteur et les chemins résolus. Choisis un nouveau nom. Recompile sur la machine cible après un déplacement des données ou une mise à jour du moteur. |
| `build FILE.titus --target c11 -o APP` | Passe par le compilateur C local et les bibliothèques de développement. Pour obtenir seulement la source C, utilise `emit FILE.titus -o APP.c`. |
| `emit FILE.titus --target llvm -o FILE.ll` | Écrit le module LLVM IR complet à partir des instructions vérifiées. L’émission fonctionne sans installation de LLVM. |
| `build FILE.titus --target llvm -o APP` | Compile et vérifie le module sur Linux x86-64 avec le kit LLVM, LLVM 19, cc et les fichiers de développement SQLite, OpenSSL 3.5+ et zlib. L’application générée utilise le moteur natif et les bibliothèques système. |
| `serve_lines(handler)` | Exige `allow input "stdin"`. Au niveau principal, appelle une fonction texte vers texte par ligne UTF-8 non vide terminée par LF ou CRLF. La fin de fichier arrête la boucle. Une ligne tronquée, un octet nul ou un UTF-8 invalide arrêtent le programme. Limite de 1 Mio par ligne dans chaque sens. Renvoie un texte sans saut de ligne et évite les affichages supplémentaires. L’état du programme persiste. Isole les clients de niveaux de confiance différents. [Exemple](../titus/apps/orders/lines.titus) |
| `parallel -j 4 A.titus B.titus` | Vérifie tous les programmes avant de démarrer. Les limites vont de 1 à 16 processus et de 1 à 256 fichiers. Les résultats suivent l’ordre des arguments. Seules les lectures et les bases privées en mémoire sont permises. Une erreur de processus fait échouer le groupe. |
| `convert FILE --to titus` | Accepte le sous-ensemble commun TITUS, Python et Rust. Pour exporter, choisis `python` ou `rust` avec éventuellement `-o FILE`. Les projets complets peuvent nécessiter les modèles séparés. Les programmes hors périmètre sont refusés. |
| `demo stock`, `orders`, `batch`, `database`, `api`, `stream`, `shop` | Exécute une démonstration installée. Les exemples HTTP démarrent leur propre serveur local pour un nombre limité de requêtes. Les fichiers sont temporaires. |
| `spec --json`, `--version` | Affiche les métadonnées et exemples, ou la version. Réserve `self` à l’amorçage du compilateur depuis des sources de confiance. |

### Valeurs, données et erreurs

| Formes | Comportement |
|---|---|
| `number(s)`, `text(v)`, `len(v)` | Conversion en entier signé de 64 bits, affichage et longueur. La longueur concerne les listes, le texte et les tableaux JSON. |
| `a + b`, `a - b`, `a * b`, `a / b` | Avec un décimal, le calcul accepte 38 chiffres entiers et 28 décimales. Le résultat élimine les zéros fractionnaires superflus. La division entière donne un décimal fini exact. Un dépassement de capacité ou de précision et une division par zéro déclenchent une erreur. Les littéraux et comparaisons conservent les valeurs plus longues. |
| `range(lo, hi)`, `append(xs, x)`, `xs[i]` | La borne haute est exclue et le premier indice vaut zéro. Une liste homogène conserve son type. Une liste mixte contient des valeurs JSON. Accède aux éléments par indice, récupère un entier avec `number` et sérialise avec `json_text`. |
| `type Line`, `Line(2, 650)`, `x.cents` | Déclare les champs dans l’ordre du constructeur. Voir la [facture](../examples/invoice.titus). Pour une clé dynamique, utilise `json_parse(s)[key]`. |
| `object()`, `put(map, key, value)`, `remove(map, key)` | Crée ou modifie un objet JSON en préservant l’original. Une nouvelle clé vient en dernier. Le remplacement garde sa position. Retirer une clé absente conserve le contenu. Limite de 1 024 champs par objet. |
| `keys(map)`, `has_key(map, key)`, `len(map)` | Liste les clés texte, vérifie la présence d’une clé ou compte les champs. Lis avec `map[key]` et intercepte les absences. `len` compte aussi les éléments d’un tableau JSON. Un scalaire JSON n’a pas de longueur. [Exemple exécutable](../selfhost/tests/dynamic.titus) |
| `min(xs)`, `max(xs)`, `count_equal(xs, n)` | Listes d’entiers signés sur 64 bits. Sur une liste typée vide, le minimum et le maximum déclenchent une erreur récupérable et le compteur renvoie zéro. |
| `column(rows, "field")`, `sum(xs)`, `sum_squares(xs)`, `dot(xs, ys)` | Copie une colonne entière, additionne des entiers, des carrés ou les produits de deux listes de même taille. Chaque intermédiaire doit tenir sur 64 bits signés. |
| `json_parse`, `json_text`, `csv_parse`, `csv_text` | Analyse ou sérialise en mémoire. Les clés JSON en double sont refusées. Les champs des lignes CSV sont des textes. |
| `read_text`, `read_lines`, `read_base64`, `read_json`, `read_csv` | Exigent `allow read "fichier"` avec le nom exact à côté de la source. Utilise Base64 pour les données binaires. |
| `write_text`, `write_base64`, `write_json`, `write_csv` | Exigent `allow write "fichier"`. Passe le nom et la valeur. Le moteur crée exclusivement un nouveau fichier. |
| `pack_text(s)`, `unpack_text(packet)` | Compresse ou restaure un message UTF-8 de 16 Mio au plus. Un paquet conserve le texte brut si le compresser augmente sa taille. |
| `try`, `catch issue`, `ensure(test, reason)` | Les erreurs protégées de calcul, d’indice, de conversion, de JSON, de CSV, de HTTP, d’assertion, de lecture de fichiers, d’écriture exclusive, de signature et d’exécution d’écritures SQLite remontent à travers les fonctions. Le gestionnaire reçoit la ligne d’origine. Un gestionnaire plus proche peut traiter l’erreur. Les erreurs fatales d’entrée-sortie, de fournisseur de clés, de mémoire, de processus et certaines erreurs SQL peuvent encore arrêter le programme. |

### Reprendre après une erreur

Une clé SQLite en double lors d’une écriture ordinaire peut être interceptée. Les instructions indépendantes déjà validées restent enregistrées. Utilise `once` pour regrouper la modification du stock et le reçu. Une signature non conforme renvoie `False`. Un refus de permission à la compilation, un défaut de configuration du serveur ou un échec d’ouverture de la base restent hors de ce mécanisme.

Sous `try`, les échecs de `sum(xs)`, `sum(range(lo,hi))`, `pack_text`, `unpack_text`, `encrypt` et `decrypt` peuvent remonter à l’appelant. En cas de paquet invalide ou d’échec de déchiffrement, le programme rejoint `catch` sans renvoyer de texte déchiffré. Une signature invalide conduit normalement `verify` à renvoyer `False`. Vérifie ce résultat avant toute écriture. Une erreur applicative en dehors d’une transaction explicite laisse en place les écritures antérieures.

```titus
function total(xs)
  return sum(xs)
try
  print total([9223372036854775807, 1, -1])
catch issue
  print "dépassement"
print total([10, 4])
```

Le premier dépassement sur 64 bits interrompt la somme, même si le terme suivant aurait compensé cet écart. Le programme affiche `dépassement` puis `14`. [Test complet](../selfhost/tests/propagate.titus)

### SQL, messages et clés

Déclare `allow database "orders.db"` avant `db = database("orders.db")`. Utilise `":memory:"` pour des données temporaires. Commence un bloc par `db sql`, nomme les colonnes INTEGER ou TEXT et lie les valeurs avec `{name}`. Un reçu `once(db, scope, id)` distingue une opération nouvelle d’une répétition identique. Réutilise les mêmes identifiants pour les reprises. Chaque connexion conserve ses requêtes sur son fil d’exécution. [Exemple](../examples/quickstart/04_orders_with_signature.titus)

- `signing_keys()` et `encryption_keys()` produisent deux types de paires, avec `.private` et `.public`. Utilise `sign(message, private)`, `verify(message, proof, public)`, `encrypt(message, public)` et `decrypt(envelope, private)`. Le moteur emploie ML-DSA-65 et ML-KEM-768 via OpenSSL avec une enveloppe de chiffrement authentifiée. Vérifie séparément la provenance des clés publiques.
- `sign_many`, `verify_many`, `encrypt_many` et `decrypt_many` reçoivent des listes, une clé et un nombre de travailleurs de 1 à 16. Pour la vérification, place les preuves après les messages. Limite de 65 536 messages par lot. [Exemple](../selfhost/tests/batch.titus)
- `sha256(text)` et `file_sha256("file")` calculent une empreinte. La variante fichier exige une permission de lecture. `save_key("file", private)`, `load_signing_keys("file")` et `load_encryption_keys("file")` exigent une permission de clé et une [source de mot de passe](deploy.md). `secret(x)` est un marqueur masqué qui ne conserve pas le secret.
- `allow network "http://127.0.0.1:8765"` autorise cette origine précise. Utilise `get_json(url)`, `post_json(url, value)` ou leurs variantes `_async`. `wait(ticket)` consomme le résultat. `wait_any(tickets)` renvoie un indice prêt. `cancel(ticket)` ferme la requête locale. `get_json_many(urls)` et `get_json_stream(urls, width)` traitent plusieurs réponses. [Client](../titus/apps/api/client.titus)
- `allow listen` et `serve_json(origin, handler, count)` ouvrent une écoute locale. Avec zéro, le serveur continue à servir. Le gestionnaire reçoit la méthode, le chemin et le corps JSON. Un enregistrement avec `status` et `data` fixe le statut HTTP. [Serveur](../titus/apps/api/server.titus)
- En HTTPS, la permission et la configuration de l’opérateur doivent correspondre sur le protocole, l’adresse et le port. Le moteur authentifie les deux parties. Le gestionnaire reçoit l’empreinte du certificat client dans `request.peer` et le rôle attribué dans `request.role`. Ces champs sont absents en HTTP simple. [Exemple avec identités](../selfhost/tests/identity.titus) · [Configuration](deploy.md)
