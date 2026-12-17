#!/bin/sh
# carscreen SAUVEGARDE. Lecture seule : lit les partitions de l'ecran et les copie
# sur la cle. N'ECRIT RIEN dans la memoire de l'ecran.
# Lance automatiquement par /etc/usb_action a l'insertion de la cle.
# Copier a la racine d'une cle FAT32 sous le nom gemn_auto.sh, brancher une fois l'ecran demarre,
# attendre carscreen_backup/99_done.txt (environ 130 Mo).
# ATTENTION : mtd*-nvm.bin et mtd*-userdata.bin contiennent vos appairages Bluetooth et le Wi-Fi.
# Ne jamais publier cette sauvegarde, qui contient aussi le logiciel du fabricant.
D=$(cd "$(dirname "$0")" && pwd)
O="$D/carscreen_backup"
mkdir -p "$O"
echo "started $(date)" > "$O/00_started.txt"
cat /proc/mtd      > "$O/01_mtd.txt"      2>&1
cat /proc/cmdline  > "$O/02_cmdline.txt"  2>&1
: > "$O/09_dd_errors.txt"

# Pour chaque partition mtdN, copier son contenu brut sur la cle.
for M in $(grep -o '^mtd[0-9]*' /proc/mtd); do
  N=$(grep "^$M:" /proc/mtd | sed 's/.*"\(.*\)".*/\1/' | tr -d ' /')
  dd if=/dev/$M of="$O/$M-$N.bin" bs=131072 2>> "$O/09_dd_errors.txt"
  sync
done

md5sum "$O"/*.bin > "$O/10_md5.txt" 2>&1
ls -l "$O"        > "$O/11_list.txt" 2>&1
sync
echo "done $(date)" > "$O/99_done.txt"
sync
