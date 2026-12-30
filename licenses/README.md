# Dependencies / Dépendances

## English

The [MIT licence](../LICENSE) covers TITUS. The Linux native images include SQLite 3.55.0, zlib and, in the full profile, OpenSSL and Zstandard. See the accompanying notices. The optional helper uses the LLVM shared library installed on the build host. The Linux kit carries generated arithmetic kernels. The private source tree includes the helper code. LLVM remains a separate build dependency.

The SQLite amalgamation in [vendor/sqlite3.c](../vendor/) is public-domain C. Its SHA3-256 digest matches the verified C source from the [official release](https://www.sqlite.org/releaselog/3_55_0.html). The build uses C directly.

## Français

La [licence MIT](../LICENSE) couvre TITUS. Les images Linux incluent SQLite 3.55.0 et zlib. Le profil complet inclut aussi OpenSSL et Zstandard. Les notices jointes détaillent les licences. L’outil optionnel utilise la bibliothèque LLVM installée sur la machine de compilation. Le kit Linux contient les noyaux de calcul compilés. Le dépôt privé contient les sources de l’outil. LLVM reste une dépendance externe de compilation.

Le [fichier SQLite](../vendor/) est du code C du domaine public. Son empreinte SHA3-256 a été comparée à celle de la [publication officielle](https://www.sqlite.org/releaselog/3_55_0.html). Seul ce fichier C entre dans la compilation de SQLite.

- SQLite 3.55.0, SHA3-256 `0ec0baba5c3f7d2a1b50193495f90d4336bf218d7d10ee29af0c7dedf16d3156`
- [SQLite notice](libsqlite3-0.txt) · [zlib](zlib1g.txt) · [OpenSSL](libssl3t64.txt) · [Apache 2.0](Apache-2.0.txt) · [Zstandard](libzstd1.txt)
