# TITUS 0.13.1-dev · Engineering review / Revue technique

**Internal preview · Préversion interne** · [API](api.md) · [Deployment / Déploiement](deploy.md) · [Private CI / Validation privée](../.github/workflows/private.yml)

[Native test run / Tests natifs](https://github.com/ddemangel/TITUS-lab/actions/runs/52714718199) · [Tested code / Code testé](https://github.com/ddemangel/TITUS-lab/tree/d9425246d609061268c267286e8b1cc34bfc8f66)

## English

In 0.13.1, the native shop tests one sale per signed ID, identical retries, conflicting requests, stock and receipts after restart. Recovery includes sums, compressed packets and single-message encryption and decryption.

The external review mixes three generations. The 0.10 public preview, the 0.12 private build and this branch have different capabilities. The previous lab already ran programs on [native machines](https://github.com/ddemangel/TITUS-lab/actions/runs/52586376333) after cross-compiling the desktop kits. In 0.13 the three hosts build and run their own kits. This distinction matters when diagnosing missing functionality.

| Topic | What changed and where the boundary remains |
|---|---|
| SQLite and workers | Persistent local files, named bindings and receipts on all three hosts. Each database retains one owning thread. Four independent writers and retry receipts are exercised on Linux. Batch operations use worker threads, and `parallel` runs separate read-only programs. General shared-state concurrency remains outside the language. |
| Desktop operations | OpenSSL key generation, signing, verification, encryption, key persistence, Base64 and zlib use native libraries. The test matrix exercises the interpreter, native images and C11 on selected workloads. Linux has wider historical coverage. Mac Intel, Linux ARM, network shares and Windows path encodings beyond the host code page remain unverified. |
| HTTP | Numeric loopback, explicit origins and a configurable message limit. The optional TLS proxy checks client certificates. There is no general Internet client, native HTTPS listener, end-user identity service or per-resource role engine. |
| Errors and numbers | Checked operations can propagate to a caller's catch block via normal function cleanup. Exact arithmetic rejects excess precision. Mixed lists use JSON values. Static record layouts remain fixed. Some library and system errors still exit. |
| Historical compatibility | Restored the closed-backup layout check. Portable source conversion has a shared subset. The old bytecode engine, WASI and Studio have separate execution models and are not bundled. |
| Editor and playground | The [public web demo](https://github.com/ddemangel/TITUS/blob/v0.10.1/playground/app.js) uses JavaScript and SQLite WebAssembly. Python appears in its instructions. Local Play now runs the installed compiler through stdin or a VS Code selection. Vim includes file detection and highlighting. The hosted demo has not been replaced. |
| Production | Password files, a private package for Debian, a Mac development installer, a Windows folder installer, a container test and a Kubernetes manifest. Signing identities, notarization, registry publication, a managed secret service and actual cluster testing remain outside this build. |
| Direct format | Two prelinked image sizes. A 256 KiB code region is used when possible. The full format permits 8 MiB of code and literals. Larger sources remain subject to the 16 MiB input limit, compiler register limits and toolchain constraints. |
| Documentation | This bilingual reference documents the CLI, native data model, deployment, tests and open limits. The [offline manual](index.html) includes search and runnable examples. No public documentation service was deployed. |

## Français

En 0.13.1, les essais de la boutique native vérifient la vente unique par identifiant signé, la répétition, les conflits, le stock et les reçus après redémarrage. La reprise couvre les sommes, les textes compressés et le chiffrement ou déchiffrement de messages individuels.

La critique mélange trois générations. La préversion publique 0.10, la 0.12 privée et cette branche ont des capacités différentes. Le laboratoire 0.12 exécutait déjà des programmes sur [des machines natives](https://github.com/ddemangel/TITUS-lab/actions/runs/52586376333) après compilation croisée des versions de bureau. Avec la 0.13, chaque système construit et exécute son propre kit.

| Sujet | Progrès et limites |
|---|---|
| SQLite et concurrence | Les trois systèmes utilisent des fichiers persistants, des paramètres nommés et des reçus. Une connexion conserve un seul fil propriétaire. Linux teste quatre rédacteurs indépendants et les reprises. Les lots cryptographiques utilisent plusieurs fils. La commande `parallel` exécute des programmes séparés en lecture seule. La concurrence générale avec état partagé reste à concevoir. |
| Fonctions de bureau | Les bibliothèques natives assurent les clés OpenSSL, la signature, la vérification, le chiffrement, la persistance, Base64 et zlib. Des scénarios ciblés passent dans l’interpréteur, en natif et en C11. Linux conserve une couverture historique plus large. Mac Intel, Linux ARM, les partages réseau et les chemins Windows hors de la page de codes locale restent à vérifier. |
| HTTP | Les origines sont explicites, la boucle locale est obligatoire et la limite est réglable. Le relais TLS facultatif vérifie les certificats clients. Il reste à développer un client Internet général, un serveur HTTPS natif, les identités utilisateur et la gestion des rôles par ressource. |
| Erreurs et nombres | Les opérations protégées peuvent remonter jusqu’au bloc de récupération de l’appelant en libérant les variables locales. Les calculs refusent les pertes de précision. Les listes mixtes utilisent des valeurs JSON. Les structures typées restent fixes. Certaines erreurs système ou de bibliothèque interrompent encore le programme. |
| Compatibilité | Le contrôle des colonnes sur une sauvegarde fermée est rétabli. La conversion de sources couvre le sous-ensemble commun. L’ancien bytecode, WASI et Studio ont des modèles d’exécution distincts et ne sont pas inclus. |
| Édition et essais | La [démo web publique](https://github.com/ddemangel/TITUS/blob/v0.10.1/playground/app.js) utilise JavaScript et SQLite en WebAssembly. Python figure dans ses instructions. Play exécute le compilateur installé via l’entrée standard ou une sélection VS Code. Vim reconnaît les fichiers et colore le code. La démo hébergée reste inchangée. |
| Production | Fichier de mot de passe, paquet Debian privé, installateur de développement Mac, copie locale Windows, conteneur testé et manifeste Kubernetes. La signature d’éditeur, la notarisation, les registres de paquets, la gestion centralisée des secrets et les essais sur un cluster restent à traiter. |
| Format direct | Le moteur choisit une zone de 256 Kio pour les petits programmes compatibles. Le format complet accepte 8 Mio de code et de littéraux. L’entrée reste limitée à 16 Mio et les contraintes de registres et de chaîne de compilation continuent de s’appliquer. |
| Documentation | La référence bilingue couvre les commandes, les types, le déploiement, les tests et les limites. Le [manuel hors ligne](index.html) propose une recherche et des exemples à exécuter. Il reste à publier un site de documentation séparé. |

## GitHub Linguist

The GitHub sidebar uses an [upstream language registry](https://github.com/github-linguist/linguist/blob/main/lib/linguist/languages.yml). A repository setting cannot register TITUS. For a common source extension, the [contribution criteria](https://github.com/github-linguist/linguist/blob/main/CONTRIBUTING.md) require at least 2,000 files indexed over the last year, excluding forks, and genuine distribution across unrelated owners and projects. Owner-heavy results can be filtered. Track adoption by independent users and maintain an editor grammar. The generated bootstrap is marked as generated. Source files keep their genuine extensions.

La rubrique Languages dépend du registre externe de GitHub. Tu peux concevoir le langage seul. Pour faire reconnaître une extension de sources comme `.titus`, Linguist demande au moins 2 000 fichiers indexés sur l’année, hors forks, répartis entre différents auteurs et projets. Les résultats concentrés chez un seul auteur peuvent être filtrés. Publier des bibliothèques utiles, aider les premiers utilisateurs et recueillir des exemples indépendants apportera des preuves d’usage. Le compilateur C généré est déclaré comme tel et les sources conservent leurs véritables extensions.
