# Installation détaillée

Le [README](../README.md#français) donne les étapes. Ce document donne les détails.

## Outils sur le PC

Linux ou WSL. Paquets Ubuntu : `g++ make git perl python3 python3-pil unzip squashfs-tools`, et `qemu-user` pour
l'aperçu sur PC.

Compilateur : « GNU Toolchain for the A-profile Architecture 9.2-2019.12 », la version qui a servi au fabricant. Les
binaires doivent être visibles sous le nom `arm-linux-gnueabihf-*` (faire des liens depuis
`arm-none-linux-gnueabihf-*`). Le GCC d'Ubuntu, plus récent, peut produire un `.so` que l'écran refuse ; la compilation le
signale (`ABI check FAILED`).

`tools/setup-sdk.sh` télécharge les en-têtes de Qt 5.3.2, les adapte à l'écran, compile `moc`, et pointe vers les
bibliothèques de votre sauvegarde.

## La clé USB

- FAT32, table de partitions **MBR** (pas GPT), sur le câble USB **de l'écran**, pas celui de la voiture.
- À brancher une fois l'écran démarré : `gemn_auto.sh` n'est lancé que sur un branchement à chaud.

| Contenu de la clé | Effet au branchement |
|---|---|
| `backup.sh` renommé `gemn_auto.sh` | sauvegarde de la flash, rien d'autre |
| `gemn_auto.sh`, `libx1home.so`, `permanent/` | accueil en RAM, perdu au redémarrage |
| idem + `installer_permanent` | installe ou met à jour l'accueil permanent |
| idem + `desinstaller_permanent` | retire l'accueil permanent |
| idem, accueil permanent déjà installé | collecte des journaux seulement |

La sauvegarde n'écrase jamais un dossier `carscreen_backup` complet (avec `99_done.txt`) : elle laisse alors
`carscreen_backup_DEJA_FAITE.txt` à la racine et s'arrête. Une sauvegarde interrompue est renommée
`carscreen_backup_incomplete_N` et la sauvegarde recommence. Si `99_ERREUR.txt` apparaît (clé trop pleine, partition
mal lue), la sauvegarde n'est pas utilisable : le détail est dans le fichier, libérer de la place ou changer de clé,
puis rebrancher. Il faut environ 130 Mo libres.

## Mettre à jour

Recompiler, recopier `libx1home.so`, recréer `installer_permanent`, rebrancher. Attendre la fin avant de couper le contact.
La version précédente est gardée en secours.

## Réglages

`/media/flash/nvm/carscreen/carscreen.ini`, créé au premier lancement : prénom affiché, modèle, seuils de rappel,
intervalles d'entretien, échéances fixes.

Le carnet est dans `/media/flash/nvm/carscreen/carnet.csv` (`date;km;type;note`). Il est vide au départ. Pour le remplir
d'avance, compléter `assets/carnet/carnet_initial.csv` avant de compiler : il n'est lu que s'il n'existe pas encore de carnet sur l'écran.

**Ajoutez une première entrée « Kilométrage »** : les paliers de 1000 km ne s'ajoutent seuls qu'à partir d'un kilométrage connu.

## Mettre sa voiture

1. Une photo de trois quarts avant, avant de la voiture à gauche. Masquer la plaque, détourer, fond transparent.
2. Deux PNG de 1085 x 539 : `assets/home/car_off.png` et `assets/home/car_on.png` (mêmes contours, phares allumés). Sans
   seconde photo, mettre deux fois la même.
3. Le reflet suppose que les roues visibles touchent le sol en (466, 534) à l'avant et (987, 415) à l'arrière. Recadrer la
   photo pour s'en approcher, ou changer `groundLine` dans `plugins/x1home/theme.cpp`.
4. Facultatif : `assets/home/car_top.png`, vue de dessus pour les radars (`tools/mkcartop.py`). Sinon, l'image de
   l'écran d'origine est utilisée.
5. Précalculer les fonds, puis recompiler :

```bash
tools/build-arm-tools.sh
tools/bake.sh
make -C plugins/x1home
```

Après un nouveau changement de photo, supprimer `assets/baked/` avant de recommencer.

## Aperçu et tests sur PC

```bash
tools/build-arm-tools.sh                 # outils ARM, avec contrôles
tools/run-arm-preview.sh /tmp/apercu     # écrans en PNG
REPLAY=tools/preview/canbox_sample.bin tools/run-arm-preview.sh /tmp/rejeu   # trames CAN rejouées
tools/onkey/permanent/test.sh            # installation, coupures, secours, désinstallation
tools/doc-captures.sh                    # refait docs/captures
```

`canbox_sample.bin` est un enregistrement réel dont le compteur et la date ont été remplacés.

## Firmware modifié v3 : jamais flashé

`tools/fw.py`, `tools/build-devfw.sh`, `tools/build-diagfw.sh` et `overlay/` fabriquent des paquets de mise à jour modifiés à
partir du firmware v3.0.7 du fabricant (accès telnet et FTP). **Aucun n'a été flashé** : l'écran en v2.0.34 refuse même le
paquet v3 d'origine (« Burn failed »), car la table des partitions est différente. Ils sont là pour documenter le format. Ce
firmware ouvrirait aussi un shell root sans mot de passe à quiconque est sur le Wi-Fi de l'écran.
