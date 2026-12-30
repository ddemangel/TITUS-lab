# Local deployment / Déploiement local

[English](#english) · [Français](#français) · [API](api.md) · [Status / État](status.md)

## English

### First run

Extract the entire private kit to a fresh folder. Keep `bin` and `lib` together. From that folder run `./bin/titus --version` and `./bin/titus demo shop`. In PowerShell use `.\bin\titus.exe`. One new sale, two replays, two rejected requests and eight notebooks remaining are the expected results. Each demo uses a temporary project. For lasting data copy [the database example](../titus/apps/database/) to a writable directory and run the importer, then the reader. Both commands below use the same project files.

```sh
./bin/titus run titus/apps/database/import.titus
./bin/titus run titus/apps/database/list.titus
```

- **Linux x86-64.** The packed build targets Debian 13. From a checked private source tree with the packed files at its root, `sh packaging/debian.sh` builds a local package. Use the extracted kit if another executable already owns `/usr/bin/titus`. The package uses the system directory and requires administrator access to install.
- **Apple Silicon.** The portable kit is relocatable. The optional local package installs to `/usr/local/opt/titus-lab`. The development build lacks a Developer ID signature and Apple notarization. Follow local security policy. If installation is blocked, rebuild the reviewed sources with Apple command line tools and Homebrew OpenSSL 3.5 or newer using `sh selfhost/desktop/build.sh`.
- **Windows x64.** Run the portable EXE directly. In the extracted tree, `packaging/install-windows.ps1` copies the kit to a new versioned folder below LocalAppData, checks the version and runs the stock example. No PATH change is needed. Native source builds use MSYS2 UCRT64, GCC, OpenSSL 3.5+, SQLite and zlib. Run `sh selfhost/desktop/build.sh` from the repository root.
- A direct build uses its local native kit. The optional C11 route needs the matching compiler, headers and development libraries. On Mac the link step looks for the Homebrew static OpenSSL library under `/opt/homebrew`. On Windows use the UCRT64 GCC directory on a trusted PATH. Build each target on its intended machine.

### Secret files

A trusted operator can supply the private-key password through `TITUS_KEY_PASSWORD_FILE`. The file contains 32 random bytes encoded as exactly 64 lowercase hexadecimal characters. One LF or CRLF is accepted at the end. Store the file outside the program, repository, temporary demo and backup of the encrypted keys. On POSIX use a private directory, the process owner, no group or other permissions, one regular file link, and no symbolic link. On Windows, use an NTFS file with an explicit, protected access list for the process user and the same user as owner. Provision it before writing the value. Inherited or shared entries are rejected. The [private test](../comparison/acceptance.py) uses a transient fixture. No password is included.

Set exactly one password source. The earlier `TITUS_KEY_PASSWORD` environment variable remains available for compatibility. Restrict process access and logs. File permissions do not replace a secret manager, rotation, backup and incident procedures. Before rotation, test that the previous keys remain recoverable. The runtime reads the selected source on each key operation. Keep production credentials away from all demos.

### HTTP and TLS

**Run the native example.** On Linux or macOS with OpenSSL 3 available, run `sh deploy/test-native-tls.sh` from the extracted kit. It generates short-lived test certificates in a private directory, starts the [server](../selfhost/tests/identity.titus) and connects twice with the native client. Expect `buyer 200` and `reader 403`. The credentials disappear on exit. On Windows the private source tests run the same roles through `python comparison/https.py platforms/windows-x86_64/bin/titus.exe` after the native build.

**Configure an isolated service.** Give the program one exact `allow listen "https://127.0.0.1:8765"` or `allow network "https://127.0.0.1:8765"` grant. HTTP and HTTPS have separate grants. Configure the following values outside the source.

| Setting | Server | Client |
|---|---|---|
| Granted origin, no path | `TITUS_TLS_SERVER_ORIGIN` | `TITUS_TLS_CLIENT_ORIGIN` |
| PEM chain, leaf first | `TITUS_TLS_SERVER_CERT` | `TITUS_TLS_CLIENT_CERT` |
| Owner-only PEM private key | `TITUS_TLS_SERVER_KEY` | `TITUS_TLS_CLIENT_KEY` |
| Trusted issuer file for peers | `TITUS_TLS_CLIENT_CA` | `TITUS_TLS_SERVER_CA` |

For an ephemeral listener the server origin ends in `:0`. Use the printed port for clients. The server certificate must identify the IP address 127.0.0.1. Set `TITUS_TLS_ROLES` on the server to comma-separated `fingerprint=role` entries. Use SHA-256 of the DER leaf certificate, 64 lowercase hex characters, no colons. Supply 1–64 unique fingerprints and role names of 1–32 ASCII letters, digits, underscores or hyphens. Unknown identities are rejected. The application must check the role for each operation. Request headers and body fields cannot set it.

Use explicit paths in a trusted directory. TLS keys must be readable without a password prompt, with the same private file checks as persisted keys and a 64 KiB limit. Keep the TLS keys separate from TITUS order keys. Refresh the role list and restart the listener when replacing or removing a certificate. No automatic revocation or account lifecycle is provided. A generic login system and resource ownership checks remain separate work.

The server accepts up to 16 simultaneous partial requests with a 32 MiB sum of declared body sizes. The input deadline is about five seconds. Handlers and response writes still run one at a time. Test long responses on your workload.

**SQLite.** Leave `TITUS_SQLITE_JOURNAL` unset for existing behaviour. On a new local database in a trusted writable directory, `TITUS_SQLITE_JOURNAL=wal` requests WAL and `synchronous=FULL`. The journal mode persists across restarts. Allow for the side files. Use the SQLite backup API for a consistent snapshot, then prepare a closed rollback-journal copy for `check --against`. Do not copy a live main file alone. The receipt lookup rechecks misses under the writer lock.

**Optional proxy.**

`127.0.0.1` is the network boundary for TITUS clients and servers. Use a remote access gateway only after separate authorization. The private [nginx profile](../deploy/nginx.conf) listens on loopback port 9443 and forwards to 8765. It requires a certificate issued by a configured client CA. This verifies client certificates. Role checks and authorization of each order remain application responsibilities. Other local processes can reach the backend if they share its network namespace. Isolate that namespace before attaching an external listener.

Run `sh deploy/test-tls.sh` on an isolated Linux test host with nginx, OpenSSL and curl installed and those two ports available. The script creates disposable certificates, checks the configuration, rejects a request without a client certificate, then verifies an authenticated POST and GET. It removes its temporary directory on exit. The default HTTP message limit is 1 MiB. `TITUS_HTTP_MAX_BYTES` accepts a decimal value from 1,024 to 16,777,216 inclusive. The proxy’s `client_max_body_size` is an independent ceiling. Review concurrent memory consumption, timeouts, certificate renewal and log policy before changing either.

### Process isolation

`allow` checks resource use in the language. For an additional Linux boundary use `sh deploy/test-container.sh` from the private source tree on the build host with Docker and the packed output. It tests a non-root identity with read-only files, no external network, no added privileges, dropped capabilities, 256 MiB of memory, one CPU and 32 processes. A local [Kubernetes Job](../deploy/job.yaml) is provided for inspection. It expects a preloaded private image and disables service account tokens. It has not been applied to a cluster. Supply a namespace-level network policy and a suitable runtime before use. These controls alone are insufficient for a public untrusted-code service.

## Français

### Premier lancement

Extrais tout le kit privé dans un nouveau dossier. Garde `bin` et `lib` ensemble. Lance `./bin/titus --version` puis `./bin/titus demo shop`. Dans PowerShell, utilise `.\bin\titus.exe`. Tu dois voir une vente, deux reprises, deux requêtes refusées et huit carnets restants. Chaque démo utilise un projet temporaire. Pour conserver les données, copie [l’exemple de base de données](../titus/apps/database/) dans un dossier accessible en écriture. Lance ces commandes pour importer puis relire les données dans deux processus.

```sh
./bin/titus run titus/apps/database/import.titus
./bin/titus run titus/apps/database/list.titus
```

- **Linux x86-64.** Le kit cible Debian 13. Depuis le dépôt privé reconstruit avec les fichiers compilés à la racine, `sh packaging/debian.sh` crée le paquet local. Utilise l’archive autonome si un autre programme occupe déjà `/usr/bin/titus`. Installer le paquet dans les dossiers système demande des droits d’administration.
- **Apple Silicon.** L’archive est déplaçable. Le paquet local facultatif utilise `/usr/local/opt/titus-lab`. La préversion ne dispose ni de signature Developer ID ni de notarisation Apple. Respecte les règles de sécurité locales. En cas de blocage, reconstruis les sources vérifiées avec les outils de compilation Apple et OpenSSL 3.5 ou supérieur installé par Homebrew via `sh selfhost/desktop/build.sh`.
- **Windows x64.** Lance directement l’exécutable de l’archive. Dans le dossier extrait, `packaging/install-windows.ps1` copie le kit dans un nouveau répertoire versionné sous LocalAppData, vérifie la version et lance le stock. Le script conserve le PATH. Pour reconstruire, utilise MSYS2 UCRT64, GCC, OpenSSL 3.5 ou supérieur, SQLite et zlib. Lance `sh selfhost/desktop/build.sh` depuis la racine du dépôt.
- La compilation directe utilise le kit local. Le mode C11 demande un compilateur et les bibliothèques de développement compatibles. Sur Mac, la liaison cherche la bibliothèque statique OpenSSL de Homebrew sous `/opt/homebrew`. Sous Windows, place GCC UCRT64 dans un PATH de confiance. Compile sur la machine cible.

### Fichiers secrets

L’opérateur peut fournir le mot de passe des clés privées via `TITUS_KEY_PASSWORD_FILE`. Il faut 32 octets aléatoires encodés sur 64 caractères hexadécimaux minuscules. Une fin de ligne LF ou CRLF est acceptée. Garde ce fichier à l’écart du programme, du dépôt, des démos et de la sauvegarde des clés chiffrées. Sous POSIX, réserve l’accès au propriétaire du processus, dans un répertoire privé, sur un fichier ordinaire à lien unique, sans lien symbolique. Sous Windows, utilise un fichier NTFS avec pour propriétaire l’utilisateur du processus et une liste de contrôle d’accès protégée, explicite et limitée à ce compte. Configure les droits avant d’écrire le mot de passe. Les droits hérités ou partagés provoquent un refus.

Choisis une seule source de mot de passe. La variable historique `TITUS_KEY_PASSWORD` reste compatible. Restreins l’accès aux processus et aux journaux. Prévois séparément la gestion centralisée, la rotation, les sauvegardes et la reprise après incident. Avant une rotation, vérifie que les anciennes clés restent récupérables. Le moteur relit la source à chaque opération sur une clé persistante. Réserve les démos aux données jetables.

### HTTP et TLS

**Essayer le HTTPS natif.** Sous Linux ou macOS avec OpenSSL 3, lance `sh deploy/test-native-tls.sh` à la racine du kit extrait. Le script génère des certificats temporaires dans un dossier privé, démarre le [serveur](../selfhost/tests/identity.titus) et utilise le client natif avec deux identités. Le résultat attendu est `buyer 200` puis `reader 403`. Le script supprime les clés à la fin. Sous Windows, le laboratoire vérifie ces rôles avec `python comparison/https.py platforms/windows-x86_64/bin/titus.exe` après compilation native.

**Configurer un service isolé.** Déclare l’origine exacte avec `allow listen "https://127.0.0.1:8765"` ou `allow network "https://127.0.0.1:8765"`. HTTP et HTTPS demandent des autorisations distinctes. Configure les valeurs suivantes en dehors des sources.

| Paramètre | Serveur | Client |
|---|---|---|
| Origine autorisée sans chemin | `TITUS_TLS_SERVER_ORIGIN` | `TITUS_TLS_CLIENT_ORIGIN` |
| Chaîne PEM, certificat final en premier | `TITUS_TLS_SERVER_CERT` | `TITUS_TLS_CLIENT_CERT` |
| Clé PEM privée réservée au propriétaire | `TITUS_TLS_SERVER_KEY` | `TITUS_TLS_CLIENT_KEY` |
| Autorités de confiance pour le correspondant | `TITUS_TLS_CLIENT_CA` | `TITUS_TLS_SERVER_CA` |

Pour un port temporaire, l’origine du serveur se termine par `:0`. Le client utilise le port affiché. Le certificat serveur doit identifier l’adresse IP 127.0.0.1. Sur le serveur, donne à `TITUS_TLS_ROLES` une liste de couples `empreinte=rôle` séparés par des virgules. Utilise le SHA-256 du certificat client final au format DER, avec 64 caractères hexadécimaux minuscules sans séparateur. Prévois de 1 à 64 empreintes distinctes. Un rôle contient de 1 à 32 lettres ASCII, chiffres, tirets ou traits de soulignement. Une identité inconnue est refusée. L’application contrôle le rôle pour chaque action. Les en-têtes et le corps de la requête ne peuvent pas l’attribuer.

Utilise des chemins explicites dans un répertoire de confiance. La clé TLS doit être lisible sans demande de mot de passe, avec les mêmes contrôles de fichier privé que les clés persistantes et une limite de 64 Kio. Sépare-la des clés des commandes TITUS. Lors d’un remplacement ou retrait, actualise la liste des rôles et redémarre le serveur. La révocation automatique, la gestion des comptes et la propriété des ressources restent à traiter séparément.

Le serveur reçoit simultanément jusqu’à 16 requêtes partielles. Le cumul de leurs corps déclarés est limité à 32 Mio. Le délai de réception est d’environ cinq secondes. Les traitements et l’envoi des réponses restent séquentiels. Mesure les longues réponses sur ta charge réelle.

**SQLite.** Laisse `TITUS_SQLITE_JOURNAL` absent pour conserver le fonctionnement habituel. Sur une nouvelle base locale dans un répertoire privé accessible en écriture, `TITUS_SQLITE_JOURNAL=wal` active WAL avec `synchronous=FULL`. Le mode de journalisation persiste après redémarrage. Prévois les fichiers auxiliaires. Utilise l’API de sauvegarde SQLite pour obtenir un instantané cohérent, puis une copie fermée avec journal classique pour `check --against`. Évite de copier uniquement le fichier principal d’une base ouverte. La recherche d’un reçu absent est répétée sous verrou d’écriture.

**Relais facultatif.**

Les clients et serveurs TITUS restent limités à `127.0.0.1`. Le [profil nginx](../deploy/nginx.conf) écoute sur le port local 9443 et relaie les appels vers 8765. Il exige un certificat signé par l’autorité configurée. L’application reste responsable des rôles et de l’autorisation des commandes. Un autre processus du même espace réseau peut joindre directement le serveur interne. Isole cet espace avant d’envisager une entrée extérieure.

Sur une machine Linux de test isolée avec nginx, OpenSSL, curl et les deux ports libres, lance `sh deploy/test-tls.sh`. Le script génère des certificats temporaires, vérifie la configuration, exige le refus d’une requête sans certificat puis contrôle une écriture et une lecture authentifiées. Il supprime ses fichiers à la fin. La limite HTTP par défaut est de 1 Mio. `TITUS_HTTP_MAX_BYTES` accepte de 1 024 à 16 777 216 octets. La limite `client_max_body_size` du relais s’applique séparément. Évalue la mémoire cumulée des requêtes, les délais, le renouvellement des certificats et les journaux avant tout changement.

### Isolation des processus

`allow` vérifie les ressources au niveau du langage. Pour ajouter une frontière Linux, lance `sh deploy/test-container.sh` depuis les sources privées sur l’hôte de compilation avec Docker et le kit compilé. Le test utilise un compte non privilégié, un système de fichiers en lecture seule, sans réseau externe ni capacités supplémentaires, avec une limite de 256 Mio, un processeur et 32 processus. Le [Job Kubernetes](../deploy/job.yaml) suppose une image privée préchargée et désactive les jetons du compte de service. Aucun déploiement sur cluster n’a été réalisé. Prévois une politique réseau et un environnement d’exécution appropriés. Ces contrôles seuls restent insuffisants pour un service public exécutant du code inconnu.

### References / Références

[SQLite read-only deserialization](https://www.sqlite.org/c3ref/deserialize.html) · [SQLite column metadata](https://www.sqlite.org/pragma.html#pragma_table_xinfo) · [nginx TLS](https://nginx.org/en/docs/http/ngx_http_ssl_module.html#ssl_verify_client) · [Docker](https://docs.docker.com/engine/containers/run/) · [Kubernetes](https://kubernetes.io/docs/concepts/security/pod-security-standards/) · [OpenSSL ML-DSA](https://docs.openssl.org/3.5/man7/EVP_PKEY-ML-DSA/) · [OpenSSL ML-KEM](https://docs.openssl.org/3.5/man7/EVP_PKEY-ML-KEM/) · [SQLite WAL](https://sqlite.org/wal.html) · [SQLite synchronous](https://sqlite.org/pragma.html#pragma_synchronous) · [OpenSSL TLS](https://docs.openssl.org/3.5/man3/SSL_CTX_set_verify/) · [OpenSSL IP](https://docs.openssl.org/3.5/man3/X509_VERIFY_PARAM_set_flags/) · [OpenSSL HKDF](https://docs.openssl.org/3.5/man7/EVP_KDF-HKDF/)
