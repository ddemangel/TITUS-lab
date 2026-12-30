# TITUS 0.15.0 · Platforms / Plateformes

[API](api.md) · [Deployment / Déploiement](deploy.md) · [CI](https://github.com/ddemangel/TITUS/actions)

## English

| Target | Distribution and requirements |
|---|---|
| Linux x86-64 | Debian 13. Direct native, C11, interpreter and LLVM AOT. The optional LLVM path requires system development packages. AVX2 kernels check CPU support separately. |
| Linux ARM64 | Debian 13. Native build, interpreter, C11 and LLVM IR output. |
| macOS Intel and Apple Silicon | Separate native kits. C11 needs the Apple tools and Homebrew OpenSSL. Use the correct processor architecture. No Developer ID or notarization. |
| Windows x64 | UCRT64 native build. C11 requires a matching GCC installation. No publisher signature. |

Keep matching compiler and runtime files together. The 15-D01 and 15-S01 formats replace older kits. Direct builds embed the runtime and resolved resource paths. Each platform can emit IR. The integrated LLVM object builder targets Linux x86-64 applications. Self-hosting continues through C and direct native compilation.

When a provider cannot duplicate a private key, the batch queue keeps a single owner of that key. Signatures and decryption still use a separate context per message.

HTTPS authenticates local clients by certificate. The handler decides which roles may perform an action. Up to 16 simultaneous clients can send data. Application handlers and each SQLite connection remain single-owner. `allow` enforces language rules. Use operating system isolation for untrusted code. Some system errors remain fatal. Typed layouts remain fixed.

## Français

Si le fournisseur ne peut pas dupliquer une clé privée, un seul fil traite la file avec cette clé. Chaque message conserve son propre contexte de signature ou de déchiffrement.

| Cible | Distribution et prérequis |
|---|---|
| Linux x86-64 | Debian 13. Natif direct, C11, interprétation et LLVM AOT. La cible LLVM facultative demande les bibliothèques de développement du système. Les noyaux AVX2 vérifient séparément le processeur. |
| Linux ARM64 | Debian 13. Compilation native, interprétation, C11 et émission LLVM IR. |
| macOS Intel et Apple Silicon | Deux kits natifs. C11 nécessite les outils Apple et OpenSSL via Homebrew. Choisis l’architecture adaptée. Sans Developer ID ni notarisation. |
| Windows x64 | Construction native UCRT64. C11 nécessite une installation compatible de GCC. Sans signature de distribution. |

Garde le compilateur et ses bibliothèques ensemble. Les formats 15-D01 et 15-S01 remplacent les anciens kits. Le mode direct incorpore le moteur et les chemins résolus. Chaque plateforme peut produire du code LLVM IR. La compilation intégrée de ce code cible les applications Linux x86-64. Le compilateur se reconstruit toujours par C et par génération native directe.

HTTPS authentifie les clients locaux par certificat. L’application contrôle les rôles pour chaque action. Jusqu’à 16 clients peuvent transmettre des données simultanément. Le traitement et les accès à une connexion SQLite restent séquentiels. `allow` applique les règles du langage. Isole le code non fiable au niveau du système. Certaines erreurs système restent fatales. Les structures typées conservent leurs champs fixes.

## GitHub Linguist

The compiler sources keep their `.titus` extension. GitHub’s language summary depends on Linguist support. See [the language sources](../selfhost/src/).

Les sources du compilateur conservent leur extension `.titus`. Le résumé GitHub dépend de la reconnaissance par Linguist. Consulte les [sources du langage](../selfhost/src/).
