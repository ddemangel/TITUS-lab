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

Les clients et serveurs TITUS restent limités à `127.0.0.1`. Le [profil nginx](../deploy/nginx.conf) écoute sur le port local 9443 et relaie les appels vers 8765. Il exige un certificat signé par l’autorité configurée. L’application reste responsable des rôles et de l’autorisation des commandes. Un autre processus du même espace réseau peut joindre directement le serveur interne. Isole cet espace avant d’envisager une entrée extérieure.

Sur une machine Linux de test isolée avec nginx, OpenSSL, curl et les deux ports libres, lance `sh deploy/test-tls.sh`. Le script génère des certificats temporaires, vérifie la configuration, exige le refus d’une requête sans certificat puis contrôle une écriture et une lecture authentifiées. Il supprime ses fichiers à la fin. La limite HTTP par défaut est de 1 Mio. `TITUS_HTTP_MAX_BYTES` accepte de 1 024 à 16 777 216 octets. La limite `client_max_body_size` du relais s’applique séparément. Évalue la mémoire cumulée des requêtes, les délais, le renouvellement des certificats et les journaux avant tout changement.

### Isolation des processus

`allow` vérifie les ressources au niveau du langage. Pour ajouter une frontière Linux, lance `sh deploy/test-container.sh` depuis les sources privées sur l’hôte de compilation avec Docker et le kit compilé. Le test utilise un compte non privilégié, un système de fichiers en lecture seule, sans réseau externe ni capacités supplémentaires, avec une limite de 256 Mio, un processeur et 32 processus. Le [Job Kubernetes](../deploy/job.yaml) suppose une image privée préchargée et désactive les jetons du compte de service. Aucun déploiement sur cluster n’a été réalisé. Prévois une politique réseau et un environnement d’exécution appropriés. Ces contrôles seuls restent insuffisants pour un service public exécutant du code inconnu.

### References / Références

[SQLite read-only deserialization](https://www.sqlite.org/c3ref/deserialize.html) · [SQLite column metadata](https://www.sqlite.org/pragma.html#pragma_table_xinfo) · [nginx TLS](https://nginx.org/en/docs/http/ngx_http_ssl_module.html#ssl_verify_client) · [Docker](https://docs.docker.com/engine/containers/run/) · [Kubernetes](https://kubernetes.io/docs/concepts/security/pod-security-standards/) · [OpenSSL ML-DSA](https://docs.openssl.org/3.5/man7/EVP_PKEY-ML-DSA/) · [OpenSSL ML-KEM](https://docs.openssl.org/3.5/man7/EVP_PKEY-ML-KEM/)
