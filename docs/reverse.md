# Notes de rétro-ingénierie

Écrites sur le paquet de mise à jour v3.0.7 du fabricant, sauf mention contraire. L'écran testé est en v2.0.34 : sa table des
partitions est différente et il refuse ce paquet.

## Paquet de mise à jour `GEMINI_PACK.BIN`

- `0x000` en-tête « GEMINI », entrée `ISP_UPDT.BIN`, `MD5SUM` (`0xEA`) = md5(fichier[0x400:]).
- `0x420` uImage « Gemini_ISP_image » : script d'init (charge le script principal).
- `0xC80` table des partitions, 0x80 octets/entrée : nom[32], md5 hex[32], u32 0,
  u32 offset (relatif à 0x400), u32 taille de slot, ...
- Script principal (uImage « main update script ») : pour chaque partition, efface,
  écrit par blocs de 2 Mio, relit et compare le `md5sum` de chaque bloc.
- Aucune signature : repacker = recalculer md5 des blocs (script), md5 de slot (table),
  CRC de l'uImage du script, md5 global. `tools/fw.py` le fait et vérifie le résultat.

| partition | offset | slot | contenu |
|---|---|---|---|
| spapp. | 0x0004000 | 0x18b0000 | squashfs : `/application` (UI, plugins, polices) |
| spsdk. | 0x18b4000 | 0x2851000 | squashfs : `/usr/local` (Qt 5.3.2, services, CarPlay) |
| rootfs. | 0x4105000 | 0x03b4000 | squashfs : rootfs, `init.rc`, busybox |
| kernel | 0x44b9000 | 0x03ef400 | uImage |
| uboot2 | 0x48a8400 | 0x006e400 | U-Boot |
| ecos | 0x4916800 | 0x0367000 | eCos (MCU / servo) |

squashfs : LZO `lzo1x_999` niveau 9, blocs de 32 Kio, non exportable.
La marge de `rootfs` est faible (~2,5 Kio) : `fw.py` repasse en blocs de 128 Kio si besoin.

## Démarrage

- `LD_LIBRARY_PATH` et `PATH` commencent par `/media/flash/nvm/lib` et `/media/flash/nvm/bin`
  (partition NVM inscriptible) : piste pour surcharger une bibliothèque sans reflasher.
- L'UI est le service init `Launcher` (`/application/bin/Launcher`), démarré par la propriété
  `ro.start.Launcher=1`.
- `/system/etc` est déjà un overlayfs : le noyau supporte overlay.

## Plugins d'écran (« activities »)

- Plugin Qt standard : `Q_PLUGIN_METADATA(IID "activity/0.1")`,
  `Q_INTERFACES(spappframework::Activity)`, classe = `QObject` + `Activity`.
- Chargés depuis `/application/lib/activity` (et `.../default` pour l'accueil).
- Cycle de vie (`Activity`, ordre de vtable) : dtor, `onCreat`, `onDestory`, `onStart`,
  `onStop`, `getProperty` (retourne `QSharedPointer<ActivityProperty>`). Retour 0 = OK.
- `onCreat` du plugin AUX : parent = `UIManager::getUIHerarchy(1)`, crée la vue,
  `property->setUiObj(vue)`, `vue->show()`. `onDestory` : `delete getUiObj()`.
- `ActivityProperty` (40 octets) : nom, icônes, type, callback, priorité, animation,
  reprise, widget. Le plugin AUX utilise `("auxin", 0, null, [":/auxinimages/01_auxin"], 4, 0, 1)`.
  `getDispString()` = `tr("auxin")` (libellé traduit par le .qm), `getDependModules()` = `["auxin"]`.
- `ActivityManager::self()` renvoie `QSharedPointer<ActivityManager>` ;
  `runDefaultActivty()` revient à l'accueil.

## Traductions

- `libsysset.so` embarque 20 catalogues Qt `:/lang/lang_xx.qm` (ressources rcc).
- `lang_fr.qm` est compressé (zlib) : 243 entrées contre 328 en anglais, plusieurs erreurs.
- `tools/qm.py` extrait/décode les catalogues.

## Toolchain d'origine

- Bibliothèques : GCC 9.2.1 (« GNU Toolchain for the A-profile Architecture 9.2-2019.12 »).
- Qt 5.3.2 compilé avec `-qreal float`.
- Ici : la même toolchain, liaison contre les .so de l'écran et contrôle des versions de symboles
  (`tools/check_abi.py`).

## Logo de démarrage (partition `logo`, hors GEMINI_PACK)

- Table des partitions de `ISPBOOOT.BIN` à `0x100000` (entrées de 0x80 : nom, md5, offset, taille).
  `logo` : offset fichier `0x4df1800`, taille `0x546400`. `anm_logo` (vidéo `logo.mkv`) : taille 0, inutilisée.
- Format : en-tête `PART` (u32 taille totale 0x546050, u32 0x10, u32 0x20, nom `logo.bin` sur 32 octets,
  u32 taille entrée 0x546020, u32 offset 0x30), puis en-tête `OGOL` (magic, 0, 0, largeur 1920, hauteur 720,
  format 3, 0, 0) puis 1920×720 pixels BGRA 8 bits.
- `/application/bin/changelogo <fichier>` écrit le fichier tel quel dans la mtd `logo` (effacement + écriture).
  `tools/mklogo.py` fabrique ce fichier depuis un PNG. Sauvegarder la mtd d'origine avant (`cat /dev/mtdN`).

## API véhicule (`libappmcucommunication.so`)

- `SettingProxy::getSettingInstance()` renvoie `Setting*` (singleton, QObject en offset 0).
- Signaux utiles (connexion par `SIGNAL()` texte) : `iLLLightStatus(bool)` (feux allumés),
  `carReverseStatus(bool)`, `carBrakeStatus(bool)`, `reverseFrontRadarChanged(int,int,int,int)`,
  `reverseRearRadarChanged(int,int,int,int)`, `carDoorsStateChanged(bool)`, `carRawDataSig(uchar*,int)`.
- Getters non virtuels : `bool getAccState()` (contact), `bool getPowerState()`.
- Volume : `ComVolumeView` (libcomviews) contient un `VolSlider` (QAbstractSlider).
- Noms d'activités vus dans l'accueil d'origine : `carplay`, `androidauto`, `autolink`, `device`,
  `iosmirror`, `originalcarinterface`, `setup` (réglages, plugin `directstage/libsetup.so`).

## Traductions (suite)

- Catalogues compressés zlib dans `libsysset` : anglais (328 entrées, formulaires), fr, es, it, ar.
- Union de toutes les clés (contexte, source) des 20 catalogues : 777. Le français en couvre 241.
