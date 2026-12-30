# TITUS Play · VS Code

## English

Open this folder as a local development extension. In a trusted workspace, set `titus.executable` to the absolute path of the private CLI. Keep its adjacent distribution intact. Select TITUS in a new buffer. Type `print 0.1 + 0.2`, then use **TITUS: Play selection or buffer locally**. The output panel should show `0.3`. Select a complete program to run only that section. Play reads the current text via standard input, with a five-second timeout and a one MiB output buffer per stream. The ordinary run and build commands operate on saved files.

## Français

Ouvre ce dossier en tant qu’extension locale de développement. Dans un espace de confiance, renseigne le chemin absolu de la commande privée dans `titus.executable`. Conserve la distribution complète. Ouvre un document TITUS, saisis `print 0.1 + 0.2` et lance **TITUS: Play selection or buffer locally**. Le panneau affiche `0.3`. Une sélection complète suffit pour jouer un exemple sans enregistrer le fichier. La commande dispose de cinq secondes et de 1 Mio par flux de sortie. Les commandes ordinaires de lancement et de compilation utilisent les fichiers enregistrés.

`TEST_TITUS="$PWD/bin/titus" node editors/vscode/test.cjs` tests the CLI with a simulated editor host / teste la CLI avec un éditeur simulé.
