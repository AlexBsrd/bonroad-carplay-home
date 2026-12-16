# Accueil X1 permanent : étude et installation

Objectif : l'accueil X1 au démarrage de l'écran, sans clé USB à brancher. Étude faite sur la sauvegarde v2
de la flash (firmware 2.0.34), sans rien écrire sur l'écran.

## Ce qui ne marche pas

- **Clé branchée avant le démarrage.** `/etc/usb_action_8368-U` ne lance `gemn_auto.sh` que sur un
  branchement à chaud (`ACTION=add`). Une clé présente au démarrage n'est jamais exécutée.
- **Déclarer notre accueil au framework.** Les activités sont cherchées dans des dossiers fixes de
  `/application` (squashfs, lecture seule) : pas de fichier de configuration à surcharger.
- **Remplacer `setprop`.** `start_touchcali.sh` démarre l'interface par `setprop ro.start.ncLauncher 1`, et
  un `setprop` dans la NVM passerait en premier. Mais un fichier abîmé empêcherait l'interface de démarrer.
  Or c'est l'interface qui active l'USB (`libexesvc` positionne `ro.sdkstep1.start` : `mdev`, pilotes
  ehci/ohci, `usb_control`) : sans elle, aucune clé ne pourrait réparer. Écarté.

## Ce qui marche : un crochet `awk` dans la NVM

- `init.gui.rc` (`on init`) met `/media/flash/nvm/bin` en tête du `PATH` de tout le système.
- La NVM (yaffs2, 9 Mo, 6,7 Mo libres) est montée dès `on init` (`init.platform.rc`).
- `start_touchcali.sh` (service `TouchCali`, juste avant l'interface) commence par
  `eval $(awk ... /proc/sp_touch)` puis lance l'interface **quel que soit le résultat d'awk** sur une dalle
  capacitive (branche `else`). Le `sh` de l'écran (BusyBox 1.29) cherche bien `awk` dans le `PATH`
  (vérifié sous qemu avec le vrai busybox).

Donc `/media/flash/nvm/bin/awk` est appelé une fois, en root, **avant** le démarrage de l'interface :

```
awk (crochet)  ->  boot.sh (une fois par démarrage, 10 s max, sortie jetée)  ->  exec /usr/bin/awk "$@"
boot.sh        ->  vérifie md5 + compteur  ->  gunzip de l'accueil en RAM  ->  overlay sur /application
```

L'interface démarre ensuite normalement et charge notre accueil, **sans relance** : pas de clignotement,
pas de conflit sur le port CAN (`/dev/ttyS1` n'a pas été ouvert par l'accueil d'origine).

## Sécurités

| Situation | Effet |
|---|---|
| Crochet `awk` vide ou illisible | l'interface démarre quand même (testé) |
| `boot.sh` bloqué | l'interface démarre après 10 s (testé) |
| Bibliothèque corrompue (md5) | version précédente gardée en secours (`libx1home.so.gz.prev`), sinon accueil d'origine (testé) |
| Mise à jour coupée (contact coupé pendant l'écriture) | nouvelle version écrite à côté (`.new`) puis renommée : la précédente démarre en secours, l'installation reste armée et reprend au branchement suivant (testé) |
| Accueil qui plante au démarrage | compteur `bootfail` : après 2 démarrages sans confirmation (l'accueil le remet à 0 après 20 s), accueil d'origine |
| Fichier `/media/flash/nvm/carscreen/disable` | accueil d'origine |
| Désinstaller | clé avec `desinstaller_permanent` (l'USB marche puisque l'interface démarre toujours) |

Écrit en flash (NVM uniquement, aucune partition système) : `bin/awk` (~1 ko), `carscreen/boot.sh`,
`carscreen/libx1home.so.gz` (2,5 Mo) + `.md5`, et le compteur `bootfail` à chaque démarrage.
La sauvegarde complète de la flash reste la référence en cas de souci.

## Utilisation de la clé

| Sur la clé | Action au branchement (écran démarré) |
|---|---|
| `installer_permanent` | installe (ou met à jour) ; rapport `permanent_rapport.txt` ; le fichier devient `.fait` à la fin seulement ; l'accueil affiche « Mise à jour installée » (active au prochain démarrage) |
| `desinstaller_permanent` | retire tout ; accueil d'origine au prochain démarrage |
| rien, accueil permanent installé | collecte seulement, ne relance JAMAIS l'interface (v22 : l'ancien test cherchait « /application overlay », or `/application` est un lien vers `/tmp/sp/application`) |
| rien, pas d'accueil permanent | ancien mode : installe l'accueil en RAM et relance l'interface |

## Collecte des journaux

La clé peut rester branchée en permanence : le collecteur (`carscreen/collect.sh`, lancé par l'accueil)
copie toutes les 10 s, dans `carscreen_journaux/trajet_N` (un dossier par démarrage) :

- `launcher.log` : sortie de l'interface (redirigée par l'accueil vers `/tmp/carscreen/launcher.log`, RAM, 8 Mo max) ;
- `trace.log`, `trace_trajet_precedent.log`, `crash.log`, `dmesg.txt`, `mem.log` ;
- `trames_nvm.log` (+ `_prec`) : les trames du boîtier CAN gardées par l'accueil dans la NVM
  (`carscreen/box.log`, 2 × 512 ko ≈ 1 h 30 de conduite, ajout par ouverture/fermeture toutes les 2 s :
  un fichier gardé ouvert cesse d'être écrit sur cette NVM).

Une clé présente au démarrage n'est pas toujours vue par le noyau (aléatoire ; ni la ré-autorisation des
concentrateurs ni la coupure de l'alimentation USB n'y changeaient rien : retirées en v30). Ce n'est pas bloquant : les trames
de ces trajets attendent dans la NVM et sont recopiées dès qu'une clé est vue. Si aucune clé n'est montée,
le collecteur monte lui-même une partition `sd*` libre sur `/tmp/carscreen/cle`.

## Tests

`tools/onkey/permanent/test.sh` : installation, démarrage, sécurités, `start_touchcali.sh` d'origine simulé
(crochet normal / vide / illisible / bloqué), désinstallation, clé abîmée, mise à jour coupée puis reprise,
mise à jour refusée, collecte (clé tardive, clé hors `/tmp/sp/mnt`, montage par le collecteur, relance USB,
trames NVM), branchement en mode permanent. `/proc/mounts` simulé comme sur l'écran.
