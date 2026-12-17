# Contributing / Contribuer

**[English](#english)** · **[Français](#français)**

## English

This project was built on one display in one car. Every other display or car someone gets it running on teaches
something the next person will need. Issues and pull requests are welcome, in English or French.

### What helps the most

- **Your display.** Even if nothing works yet, open an issue with: the display (brand, size, resolution, car model it was
  sold for), the firmware version if you know it (ours: `2024.11.26-S6-QA2-v2.0.34`), the CAN box version, and the
  partition table (`01_mtd.txt` from your backup). That is enough to tell whether it is the same platform.
- **CAN frames from another car.** The CAN box protocol (`2e CMD LEN DATA CHK` on `/dev/ttyS1`) is shared by many cars;
  the meaning of the bytes is not. If you decode frames on your car, add them to [docs/trames-can.md](docs/trames-can.md)
  under a section with the car model and the CAN box version, with the same reliability marks: ✔ checked in the car,
  ≈ deduced from the frames only. Frames that do not exist on your car are worth writing down too.
- **What broke.** A trap you fell into, with its fix, belongs in [docs/pieges.md](docs/pieges.md).
- **Restore.** Nobody has ever had to restore a backup here. If you do, how you did it is precious.

### Before you share anything

- **Never** publish your flash backup, or any file from the vendor (libraries, firmware): they contain your
  Bluetooth pairings and Wi-Fi settings, and the vendor's software.
- Logs and CAN recordings contain speed, mileage, time and dates: they describe your trips. Cut them down to the
  frames you are talking about.
- Car pictures: only pictures you own.

### Code

Keep the scripts that run on the display compatible with its BusyBox 1.29 `sh`, and read-only unless their name says
otherwise. Say in the pull request what was tested on a real display and what only on a PC.

## Français

Ce projet a été fait sur un seul écran, dans une seule voiture. Chaque écran ou voiture de plus où quelqu'un le fait
marcher apprend quelque chose dont le suivant aura besoin. Issues et pull requests bienvenues, en français ou en anglais.

### Ce qui aide le plus

- **Votre écran.** Même si rien ne marche encore, ouvrez une issue avec : l'écran (marque, taille, résolution, modèle de
  voiture pour lequel il est vendu), la version du firmware si vous la connaissez (la nôtre :
  `2024.11.26-S6-QA2-v2.0.34`), la version du boîtier CAN, et la table des partitions (`01_mtd.txt` de votre sauvegarde). Cela suffit pour savoir si
  c'est la même plateforme.
- **Les trames CAN d'une autre voiture.** Le protocole du boîtier CAN (`2e CMD LEN DONNÉES CHK` sur `/dev/ttyS1`) est
  commun à beaucoup de voitures ; le sens des octets ne l'est pas. Si vous décodez des trames sur la vôtre, ajoutez-les à
  [docs/trames-can.md](docs/trames-can.md) dans une section au nom du modèle et de la version du boîtier, avec les mêmes
  marques de fiabilité : ✔ vérifié en voiture, ≈ déduit des trames seules. Ce que votre voiture n'envoie pas mérite
  aussi d'être noté.
- **Ce qui a cassé.** Un piège, avec sa solution, a sa place dans [docs/pieges.md](docs/pieges.md).
- **La restauration.** Personne ici n'a encore eu à restaurer une sauvegarde. Si vous le faites, la façon de faire est
  précieuse.

### Avant de partager quoi que ce soit

- Ne publiez **jamais** votre sauvegarde de la flash, ni aucun fichier du fabricant (bibliothèques, firmware) : ils
  contiennent vos appairages Bluetooth, votre Wi-Fi et le logiciel du fabricant.
- Les journaux et enregistrements CAN contiennent vitesse, kilométrage, heures et dates : ils décrivent vos trajets.
  Ne gardez que les trames dont vous parlez.
- Photos de voiture : seulement les vôtres.

### Code

Les scripts qui tournent sur l'écran doivent rester compatibles avec son `sh` BusyBox 1.29, et en lecture seule sauf si
leur nom dit le contraire. Indiquez dans la pull request ce qui a été testé sur un vrai écran et ce qui ne l'a été que sur PC.
