# TITUS 0.14.0-dev · Engineering review / Revue technique

**Internal preview · Préversion interne** · [API](api.md) · [Deployment / Déploiement](deploy.md) · [Private CI / Validation privée](../.github/workflows/private.yml)

[Native test run / Tests natifs](https://github.com/ddemangel/TITUS-lab/actions/runs/52766766317) · [Tested code / Code testé](https://github.com/ddemangel/TITUS-lab/tree/ffb57c9769ede84b1ee73b08d0228d04c5008bc0)

## English

The 0.14 suite verifies concurrent deliveries of signed orders, conflict detection, stock, persistent receipts and restart. Native TLS 1.3 tests use disposable client identities. Six integer operations use LLVM on compatible Linux x86-64 systems. Other operations retain the existing native, C11 and interpreter paths.

The external review mixes three generations. The 0.10 public preview, the 0.12 private build and this branch have different capabilities. The previous lab already ran programs on [native machines](https://github.com/ddemangel/TITUS-lab/actions/runs/52586376333) after cross-compiling the desktop kits. In 0.13 the three hosts build and run their own kits. This distinction matters when diagnosing missing functionality.

| Topic | What changed and where the boundary remains |
|---|---|
| SQLite and workers | Persistent local files, named bindings and receipts on all three hosts. Each database retains one owning thread. Four independent writers and retry receipts are exercised on Linux. Batch operations use worker threads, and `parallel` runs separate read-only programs. General shared-state concurrency remains outside the language. |
| Desktop operations | OpenSSL key generation, signing, verification, encryption, key persistence, Base64 and zlib use native libraries. The test matrix exercises the interpreter, native images and C11 on selected workloads. Linux has wider historical coverage. Mac Intel, Linux ARM, network shares and Windows path encodings beyond the host code page remain unverified. |
| HTTP and HTTPS | Loopback origins only. The runtime multiplexes 16 incoming connections and invokes handlers serially. Native mutual TLS uses pinned client certificate fingerprints after chain verification. The program still decides each action. No general Internet access, user directory, password login or automatic revocation. |
| Errors and numbers | Checked operations can propagate to a caller's catch block via normal function cleanup. Exact arithmetic rejects excess precision. Mixed lists use JSON values. JSON objects can acquire and lose fields at runtime. Typed record layouts remain fixed. Some library and system errors still exit. |
| Historical compatibility | Restored the closed-backup layout check. Portable source conversion has a shared subset. The old bytecode engine, WASI and Studio have separate execution models and are not bundled. |
| Editor and playground | The [public web demo](https://github.com/ddemangel/TITUS/blob/v0.10.1/playground/app.js) uses JavaScript and SQLite WebAssembly. Python appears in its instructions. Local Play now runs the installed compiler through stdin or a VS Code selection. Vim includes file detection and highlighting. The hosted demo has not been replaced. |
| Production | Password files, a private package for Debian, a Mac development installer, a Windows folder installer, a container test and a Kubernetes manifest. Signing identities, notarization, registry publication, a managed secret service and actual cluster testing remain outside this build. |
| Direct format | Two prelinked image sizes. A 256 KiB code region is used when possible. The full format permits 8 MiB of code and literals. Larger sources remain subject to the 16 MiB input limit, compiler register limits and toolchain constraints. |
| Documentation | This bilingual reference documents the CLI, native data model, deployment, tests and open limits. The [offline manual](index.html) includes search and runnable examples. No public documentation service was deployed. |

## Français

Les tests 0.14 contrôlent les envois concurrents de commandes signées, les conflits, le stock, la persistance des reçus et le redémarrage. Le TLS 1.3 natif est testé avec des identités temporaires. Six calculs entiers utilisent LLVM sous Linux x86-64 compatible. Les autres opérations conservent les chemins natif, C11 et interprété existants.

La critique mélange trois générations. La préversion publique 0.10, la 0.12 privée et cette branche ont des capacités différentes. Le laboratoire 0.12 exécutait déjà des programmes sur [des machines natives](https://github.com/ddemangel/TITUS-lab/actions/runs/52586376333) après compilation croisée des versions de bureau. Avec la 0.13, chaque système construit et exécute son propre kit.

| Sujet | Progrès et limites |
|---|---|
| SQLite et concurrence | Les trois systèmes utilisent des fichiers persistants, des paramètres nommés et des reçus. Une connexion conserve un seul fil propriétaire. Linux teste quatre rédacteurs indépendants et les reprises. Les lots cryptographiques utilisent plusieurs fils. La commande `parallel` exécute des programmes séparés en lecture seule. La concurrence générale avec état partagé reste à concevoir. |
| Fonctions de bureau | Les bibliothèques natives assurent les clés OpenSSL, la signature, la vérification, le chiffrement, la persistance, Base64 et zlib. Des scénarios ciblés passent dans l’interpréteur, en natif et en C11. Linux conserve une couverture historique plus large. Mac Intel, Linux ARM, les partages réseau et les chemins Windows hors de la page de codes locale restent à vérifier. |
| HTTP et HTTPS | Boucle locale. Le moteur gère 16 connexions entrantes et exécute les traitements successivement. Le TLS mutuel associe une empreinte client à un rôle après validation de la chaîne. Le programme décide de chaque action. Pas d’accès Internet général, d’annuaire utilisateur, de connexion par mot de passe ni de révocation automatique. |
| Erreurs et nombres | Les opérations protégées peuvent remonter jusqu’au bloc de récupération de l’appelant en libérant les variables locales. Les calculs refusent les pertes de précision. Les listes mixtes utilisent des valeurs JSON. Les objets JSON acceptent l’ajout et le retrait de champs. Les structures typées restent fixes. Certaines erreurs système ou de bibliothèque interrompent encore le programme. |
| Compatibilité | Le contrôle des colonnes sur une sauvegarde fermée est rétabli. La conversion de sources couvre le sous-ensemble commun. L’ancien bytecode, WASI et Studio ont des modèles d’exécution distincts et ne sont pas inclus. |
| Édition et essais | La [démo web publique](https://github.com/ddemangel/TITUS/blob/v0.10.1/playground/app.js) utilise JavaScript et SQLite en WebAssembly. Python figure dans ses instructions. Play exécute le compilateur installé via l’entrée standard ou une sélection VS Code. Vim reconnaît les fichiers et colore le code. La démo hébergée reste inchangée. |
| Production | Fichier de mot de passe, paquet Debian privé, installateur de développement Mac, copie locale Windows, conteneur testé et manifeste Kubernetes. La signature d’éditeur, la notarisation, les registres de paquets, la gestion centralisée des secrets et les essais sur un cluster restent à traiter. |
| Format direct | Le moteur choisit une zone de 256 Kio pour les petits programmes compatibles. Le format complet accepte 8 Mio de code et de littéraux. L’entrée reste limitée à 16 Mio et les contraintes de registres et de chaîne de compilation continuent de s’appliquer. |
| Documentation | La référence bilingue couvre les commandes, les types, le déploiement, les tests et les limites. Le [manuel hors ligne](index.html) propose une recherche et des exemples à exécuter. Il reste à publier un site de documentation séparé. |

## GitHub Linguist

The GitHub sidebar uses an [upstream language registry](https://github.com/github-linguist/linguist/blob/main/lib/linguist/languages.yml). A repository setting cannot register TITUS. For a common source extension, the [contribution criteria](https://github.com/github-linguist/linguist/blob/main/CONTRIBUTING.md) require at least 2,000 files indexed over the last year, excluding forks, and genuine distribution across unrelated owners and projects. Owner-heavy results can be filtered. Track adoption by independent users and maintain an editor grammar. The generated bootstrap is marked as generated. Source files keep their genuine extensions.

La rubrique Languages dépend du registre externe de GitHub. Tu peux concevoir le langage seul. Pour faire reconnaître une extension de sources comme `.titus`, Linguist demande au moins 2 000 fichiers indexés sur l’année, hors forks, répartis entre différents auteurs et projets. Les résultats concentrés chez un seul auteur peuvent être filtrés. Publier des bibliothèques utiles, aider les premiers utilisateurs et recueillir des exemples indépendants apportera des preuves d’usage. Le compilateur C généré est déclaré comme tel et les sources conservent leurs véritables extensions.
