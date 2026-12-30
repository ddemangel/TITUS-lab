# TITUS 0.15.0 · Experiments / Expériences

Run the following commands at the root of a built kit. The line test runs the same executable with a new process per request and with a resident process. Every order generates fresh keys and receives a reply before the next one is sent. The timer stops at the reply. The resident series excludes the initial warm-up. Node.js is the test driver.

Lance ces commandes à la racine du kit compilé. Le test compare le même exécutable avec un processus neuf par commande puis avec un processus résident. Chaque commande utilise des clés neuves et reçoit une réponse avant la suivante. Le chronomètre s’arrête à la réponse. La série résidente exclut le premier échauffement. Node.js pilote les essais.

```sh
./bin/titus run bench/session.titus
TITUS_SAMPLES=101 node selfhost/tests/lines.cjs bin/titus
node selfhost/tests/shop.cjs bin/titus
```
