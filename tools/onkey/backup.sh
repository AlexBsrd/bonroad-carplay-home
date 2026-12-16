#!/bin/sh
# carscreen : sauvegarde complete de la flash de l'ecran sur la cle USB. LECTURE SEULE pour l'ecran.
# Copier ce fichier a la racine d'une cle FAT32 sous le nom « gemn_auto.sh », brancher la cle une fois
# l'ecran demarre, attendre 99_done.txt (environ une minute, 130 Mo).
# ATTENTION : mtd*-nvm.bin et mtd*-userdata.bin contiennent vos donnees personnelles (appairages
# Bluetooth, Wi-Fi). Ne jamais publier cette sauvegarde, qui contient aussi le logiciel du fabricant.
D=$(cd "$(dirname "$0")" && pwd)
# l'ecran attend la fin de ce script : se detacher et rendre la main tout de suite
if [ -z "$CARSCREEN_BG" ]; then CARSCREEN_BG=1 setsid sh "$0" </dev/null >/dev/null 2>&1 & exit 0; fi
O="$D/carscreen_backup"
[ -e "$O" ] && exit 0      # deja faite : ne jamais ecraser une sauvegarde
mkdir -p "$O" || exit 1
MTD=${MTD:-/proc/mtd}; DEV=${DEV:-/dev}     # surcharges pour le test sur PC
echo "started $(date)" > "$O/00_started.txt"
cat "$MTD" > "$O/01_mtd.txt"; cat /proc/cmdline > "$O/02_cmdline.txt"; sync
err=0
while IFS= read -r l; do
  case "$l" in mtd[0-9]*) ;; *) continue ;; esac
  m=${l%%:*}; n=${l#*\"}; n=${n%\"*}
  src=$DEV/${m}ro; [ -e "$src" ] || src=$DEV/$m
  dd if="$src" of="$O/$m-$n.bin" bs=128k 2>> "$O/09_dd_errors.txt" || { echo "ERREUR $m" >> "$O/09_dd_errors.txt"; err=1; }
  sync
done < "$MTD"
md5sum "$O"/mtd*.bin > "$O/10_md5.txt"; sync
# 99_done.txt seulement si toutes les partitions ont ete lues
if [ $err = 0 ]; then echo "done $(date)" > "$O/99_done.txt"; else echo "voir 09_dd_errors.txt" > "$O/99_ERREUR.txt"; fi
sync
