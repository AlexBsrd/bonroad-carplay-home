# BONROAD CarPlay / Android Auto display: custom home / accueil sur mesure (BMW X1 E84)

**[English](#english)** · **[Français](#français)** · **[Screenshots / Captures](#screenshots--captures)**

| Before / Avant | After / Après |
|---|---|
| ![Stock home / Accueil d'origine](docs/captures/origine_accueil.jpg) | ![Custom home / Accueil X1](docs/captures/x1_accueil_jour.jpg) |

## English

This project replaces the stock home of an aftermarket 10.25" wireless CarPlay / Android Auto display (head unit) with our own: the car, range,
fuel, outside temperature, a service logbook, parking sensors drawn over CarPlay. It starts with the car,
without reflashing any system partition, and can be removed with a USB stick.

It is also the story of how we got there: root access, a Qt plugin for a framework without an SDK, and the
decoding of the car's CAN box. The interface and the detailed docs are in French.

> **Unofficial project**, not affiliated with BONROAD, BMW, Apple or Sunplus. You work on your own display at your
> own risk. Do not handle the display while driving.

### Will it work on mine?

Tested on **one** display only:

| | |
|---|---|
| Display | BONROAD 10.25", 1920x720, for BMW X1 E84 with CIC |
| Firmware | `2024.11.26-S6-QA2-v2.0.34` |
| CAN box | `W-CCC/CIC-4.00-250827` (RZC protocol) |
| SoC | Sunplus "Gemini" SPHE8368, ARMv7, Linux 4.9.217 |
| UI | Qt 5.3.2 (vendor-modified) on DirectFB |

Your display is probably a close relative if its firmware updates come as `GEMINI_PACK.BIN` and `ISPBOOOT.BIN`
(ours: vendor package `QD505-QD517-bmw-QA2-S6`). The same hardware is often sold under other brands and for other cars. Other displays with the same SoC may be close, but the
plugin depends on the exact binary layout of the vendor libraries. Make the backup first: if `tools/extract-backup.sh` or the build fails, stop there.

### How it works

1. **The way in.** When a USB stick is plugged in, the display runs `gemn_auto.sh` from its root folder, as root.
2. **The plugin.** The stock UI loads its screens as Qt plugins. Ours takes the place of the stock home in a RAM
   overlay on `/application`. A reboot brings the stock home back.
3. **Permanent start.** A small `awk` wrapper in the writable NVM partition is called just before the UI starts. It
   checks our plugin (MD5, failure counter), puts it in RAM, then hands over to the real `awk`.
4. **Car data.** The CAN box talks to the display over `/dev/ttyS1`. We read the same bytes and decode them.

### Before you start

- **Back up the flash first.** Nobody here has ever had to restore it, so no restore procedure has been tested.
- The permanent install writes to the NVM partition only. After two starts without confirmation, the stock home returns.
- The backup contains **your Bluetooth pairings and Wi-Fi settings**, and the vendor's software. Never publish it.
- The home keeps CAN frames (speed, odometer, time) in the NVM and copies logs to a stick carrying a
  `carscreen_journaux` folder. They describe your trips: look before you share them.
- This repository contains no vendor file. The libraries needed to build come from your own backup.

### Install

You need a FAT32 stick with an MBR partition table, Linux or WSL, and the ARM GCC 9.2 toolchain
(`arm-linux-gnueabihf-*` in the `PATH`). Always plug the stick in **after** the display has started.

1. **Back up.** Copy `tools/onkey/backup.sh` to the stick as `gemn_auto.sh`, plug it in, wait for
   `carscreen_backup/99_done.txt`. Copy the folder to your PC.
2. **Build.**
   ```bash
   tools/extract-backup.sh /path/to/carscreen_backup
   tools/setup-sdk.sh
   make -C plugins/x1home
   ```
3. **Try it in RAM.** Put `build/x1home/libx1home.so`, `tools/onkey/gemn_auto.sh` and `tools/onkey/permanent/` at the
   root of the stick, plug it in. Switching the car off brings the stock home back.
4. **Install.** Add an empty file named `installer_permanent` to the stick and plug it in again. Wait for
   `permanent_rapport.txt` to say `INSTALLE`. The home appears at the next start.
5. **Remove.** Same stick, with an empty file named `desinstaller_permanent`.

Details, updates and settings: [docs/installation.md](docs/installation.md).

`backup.sh` is the script that made the original backup on 2026-12-11 (28 partitions, md5 checked on the PC), made
sturdier: it never overwrites a complete backup, checks the free space and the size of each partition, and writes
`99_ERREUR.txt` instead of `99_done.txt` when something went wrong. It only reads the display.

### Your car

The X1 picture seen in the screenshots is **not provided and not covered by the licence**: we do not own it. The
repository ships a plain drawing instead (last screenshot below).

Replace `assets/home/car_off.png` and `car_on.png` (headlights on) with your own cut-out picture, see
[docs/installation.md](docs/installation.md#mettre-sa-voiture).

### Known limits

- The CarPlay button must not be used without a phone connected: the stock CarPlay module loops until a reboot.
- No engine temperature, average consumption or radio volume: the CAN box does not send them.
- Without precomputed backgrounds (`tools/bake.sh`), the first image takes longer. Only the version with them has run in the car.

### What we learned (in French)

- [Traps and fixes](docs/pieges.md): modified `QPixmap`, broken `foreach`, black screen after CarPlay
- [CAN box frames](docs/trames-can.md): odometer, range, speed, rpm, sensors, lights
- [Permanent start](docs/permanent.md): what works, what does not, safeguards
- [Reverse engineering](docs/reverse.md): firmware format, plugins, boot logo

### Contributing

Built on one display in one car: the next car is where the project grows. If you try it on another display or decode
the CAN frames of another car, share it, even if it does not work yet. The frames especially: the CAN box protocol is
common to many cars, the meaning of the bytes is not, and [docs/trames-can.md](docs/trames-can.md) can hold one section
per car. How, and what never to publish: [CONTRIBUTING.md](CONTRIBUTING.md).

### Licence

Our code and drawings: [MIT](LICENSE). Inter font: [SIL OFL](assets/fonts/Inter-LICENSE.txt). The screenshots show the
vendor's interface and a car picture that belong to their owners: they are not covered. Product names are trademarks of their owners.

## Français

Ce projet remplace l'accueil d'origine d'un écran CarPlay / Android Auto sans fil 10,25" par le nôtre : la voiture, l'autonomie, le
réservoir, la température extérieure, un carnet d'entretien, et les radars par-dessus CarPlay. Il démarre avec la
voiture, sans réécrire de partition système, et s'enlève avec une clé USB.

Il raconte aussi comment on y est arrivé : l'accès root, un plugin Qt pour un framework sans SDK, et le décodage du
boîtier CAN de la voiture.

> **Projet non officiel**, sans lien avec BONROAD, BMW, Apple ou Sunplus. Vous intervenez sur votre propre écran, à vos
> risques. Ne manipulez pas l'écran en conduisant.

### Est-ce que ça marchera sur le mien ?

Testé sur **un seul** écran :

| | |
|---|---|
| Écran | BONROAD 10,25", 1920x720, pour BMW X1 E84 avec CIC |
| Firmware | `2024.11.26-S6-QA2-v2.0.34` |
| Boîtier CAN | `W-CCC/CIC-4.00-250827` (protocole RZC) |
| SoC | Sunplus « Gemini » SPHE8368, ARMv7, Linux 4.9.217 |
| Interface | Qt 5.3.2 (modifié par le fabricant) sur DirectFB |

Votre écran est sans doute un proche parent si ses mises à jour arrivent sous forme de `GEMINI_PACK.BIN` et
`ISPBOOOT.BIN` (le nôtre : paquet du fabricant `QD505-QD517-bmw-QA2-S6`). Le même matériel est souvent vendu sous
d'autres marques et pour d'autres voitures. D'autres écrans avec le même SoC peuvent être proches, mais le plugin dépend
de l'organisation binaire exacte des bibliothèques du fabricant. Commencez par la sauvegarde : si `tools/extract-backup.sh` ou la compilation échoue,
arrêtez-vous là.

### Comment ça marche

1. **La porte d'entrée.** Au branchement d'une clé USB, l'écran exécute en root le fichier `gemn_auto.sh` de sa racine.
2. **Le plugin.** L'interface charge ses écrans comme des plugins Qt. Le nôtre prend la place de l'accueil dans un
   overlay en RAM sur `/application`. Un redémarrage rend l'accueil d'origine.
3. **Le démarrage permanent.** Un petit `awk` placé dans la partition NVM est appelé juste avant l'interface. Il
   vérifie notre plugin (MD5, compteur d'échecs), le met en RAM, puis passe la main au vrai `awk`.
4. **Les données de la voiture.** Le boîtier CAN parle à l'écran par `/dev/ttyS1`. On lit et décode les mêmes octets.

### Avant de commencer

- **Sauvegardez d'abord la flash.** Nous n'avons jamais eu à la restaurer : aucune procédure de restauration n'est testée.
- L'installation permanente n'écrit que dans la partition NVM. Après deux démarrages sans confirmation, l'accueil
  d'origine revient.
- La sauvegarde contient **vos appairages Bluetooth et vos réglages Wi-Fi**, et le logiciel du fabricant. Ne la publiez jamais.
- L'accueil garde des trames CAN (vitesse, compteur, heure) dans la NVM et copie ses journaux sur une clé qui porte un
  dossier `carscreen_journaux`. Ils décrivent vos trajets : regardez-les avant de les partager.
- Ce dépôt ne contient aucun fichier du fabricant. Les bibliothèques nécessaires viennent de votre propre sauvegarde.

### Installer

Il faut une clé FAT32 avec une table de partitions MBR, Linux ou WSL, et la toolchain ARM GCC 9.2
(`arm-linux-gnueabihf-*` dans le `PATH`). Branchez toujours la clé **après** le démarrage de l'écran.

1. **Sauvegarder.** Copier `tools/onkey/backup.sh` sur la clé sous le nom `gemn_auto.sh`, la brancher, attendre
   `carscreen_backup/99_done.txt`. Copier le dossier sur le PC.
2. **Compiler.**
   ```bash
   tools/extract-backup.sh /chemin/vers/carscreen_backup
   tools/setup-sdk.sh
   make -C plugins/x1home
   ```
3. **Essayer en RAM.** Mettre `build/x1home/libx1home.so`, `tools/onkey/gemn_auto.sh` et `tools/onkey/permanent/` à la
   racine de la clé, la brancher. Couper le contact rend l'accueil d'origine.
4. **Installer.** Ajouter un fichier vide `installer_permanent` et rebrancher la clé. Attendre que
   `permanent_rapport.txt` indique `INSTALLE`. L'accueil apparaît au démarrage suivant.
5. **Désinstaller.** Même clé, avec un fichier vide `desinstaller_permanent`.

Détails, mises à jour et réglages : [docs/installation.md](docs/installation.md).

`backup.sh` est le script qui a fait la sauvegarde d'origine le 11/12/2026 (28 partitions, md5 vérifiés sur le PC), rendu
plus sûr : il n'écrase jamais une sauvegarde complète, vérifie la place libre et la taille de chaque partition, et écrit
`99_ERREUR.txt` au lieu de `99_done.txt` en cas de problème. Il ne fait que lire l'écran.

### Votre voiture

La photo du X1 visible dans les captures n'est **pas fournie et pas couverte par la licence** : elle ne nous appartient
pas. Le dépôt contient un dessin neutre à la place (dernière capture ci-dessous).

Remplacez `assets/home/car_off.png` et `car_on.png` (phares allumés) par votre photo détourée, voir
[docs/installation.md](docs/installation.md#mettre-sa-voiture).

### Limites connues

- Ne pas toucher le bouton CarPlay sans téléphone connecté : le module d'origine boucle jusqu'au redémarrage.
- Pas de température moteur, de consommation moyenne ni de volume de l'autoradio : le boîtier CAN ne les envoie pas.
- Sans fonds précalculés (`tools/bake.sh`), la première image est plus longue à venir. Seule la version avec ces fonds a roulé.

### Ce qu'on a appris

- [Pièges et solutions](docs/pieges.md) : `QPixmap` modifié, `foreach` cassé, écran noir après CarPlay
- [Trames du boîtier CAN](docs/trames-can.md) : compteur, autonomie, vitesse, régime, radars, feux
- [Démarrage permanent](docs/permanent.md) : ce qui marche, ce qui ne marche pas, les sécurités
- [Rétro-ingénierie](docs/reverse.md) : format du firmware, plugins, logo de démarrage

### Contribuer

Fait sur un seul écran, dans une seule voiture : c'est avec la voiture suivante que le projet grandit. Si vous l'essayez
sur un autre écran ou décodez les trames CAN d'une autre voiture, partagez-le, même si ça ne marche pas encore. Les
trames surtout : le protocole du boîtier CAN est commun à beaucoup de voitures, le sens des octets non, et
[docs/trames-can.md](docs/trames-can.md) peut accueillir une section par voiture. Comment faire, et ce qu'il ne faut
jamais publier : [CONTRIBUTING.md](CONTRIBUTING.md#français).

### Licence

Notre code et nos dessins : [MIT](LICENSE). Police Inter : [SIL OFL](assets/fonts/Inter-LICENSE.txt). Les captures montrent
l'interface du fabricant et une photo de voiture qui appartiennent à leurs propriétaires : elles ne sont pas couvertes.
Les noms de produits sont des marques de leurs propriétaires.

## Screenshots / Captures

Rendered on a PC with the real code and the display's own libraries under `qemu-arm`. The logbook and the odometer are made up.
The sensors, notifications and goodbye screen also show over CarPlay.

Rendues sur PC avec le vrai code et les bibliothèques de l'écran sous `qemu-arm`. Le carnet et le compteur sont fictifs.
Les radars, les notifications et l'écran « Au revoir » s'affichent aussi par-dessus CarPlay.

| Night, headlights on / Nuit, phares allumés | Goodbye, engine off / Au revoir, moteur coupé |
|---|---|
| ![Night, headlights on / Nuit, phares allumés](docs/captures/x1_accueil_nuit.jpg) | ![Goodbye, engine off / Au revoir, moteur coupé](docs/captures/x1_au_revoir.jpg) |

| Service reminders / Entretien | Logbook / Carnet |
|---|---|
| ![Service reminders / Entretien](docs/captures/x1_vehicule.jpg) | ![Logbook / Carnet](docs/captures/x1_carnet.jpg) |

| New entry / Nouvelle entrée | Reminder settings / Réglage d'un rappel |
|---|---|
| ![New entry / Nouvelle entrée](docs/captures/x1_carnet_ajout.jpg) | ![Reminder settings / Réglage d'un rappel](docs/captures/x1_rappel.jpg) |

| Parking sensors / Radars | Ice warning / Verglas (≤ 3 °C) |
|---|---|
| ![Parking sensors / Radars](docs/captures/x1_radars.jpg) | ![Ice warning / Verglas (≤ 3 °C)](docs/captures/x1_verglas.jpg) |

| Mileage milestone / Palier de kilométrage | Placeholder car provided / Voiture neutre fournie |
|---|---|
| ![Mileage milestone / Palier de kilométrage](docs/captures/x1_notification.jpg) | ![Placeholder car provided / Voiture neutre fournie](docs/captures/x1_silhouette.jpg) |
