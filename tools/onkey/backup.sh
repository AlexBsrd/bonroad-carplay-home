#!/bin/sh
# carscreen SAUVEGARDE. Lecture seule : lit les partitions de l'ecran et les copie
# sur la cle. N'ECRIT RIEN dans la memoire de l'ecran.
# Lance automatiquement par /etc/usb_action a l'insertion de la cle.
# Copier a la racine d'une cle FAT32 sous le nom gemn_auto.sh, brancher une fois l'ecran demarre,
# attendre carscreen_backup/99_done.txt (environ une minute, 130 Mo).
# Si 99_ERREUR.txt apparait a la place, la sauvegarde n'est PAS utilisable : lire 09_dd_errors.txt.
# ATTENTION : mtd*-nvm.bin et mtd*-userdata.bin contiennent vos appairages Bluetooth et le Wi-Fi.
# Ne jamais publier cette sauvegarde, qui contient aussi le logiciel du fabricant.
#
# Base : le script qui a fait la sauvegarde d'origine (11/12/2026, BusyBox 1.29), avec en plus :
# ne jamais ecraser une sauvegarde complete, garder une sauvegarde interrompue de cote, verifier la
# place libre, verifier la taille de chaque partition copiee, et 99_done.txt seulement si tout est bon.
D=$(cd "$(dirname "$0")" && pwd)
O="$D/carscreen_backup"
MTD=${MTD:-/proc/mtd}; DEV=${DEV:-/dev}     # surcharges pour le test sur PC

# Une sauvegarde complete existe deja : ne rien toucher.
if [ -f "$O/99_done.txt" ]; then
  echo "carscreen_backup contient deja une sauvegarde complete, rien n'a ete fait." > "$D/carscreen_backup_DEJA_FAITE.txt"
  sync; exit 0
fi
rm -f "$D/carscreen_backup_DEJA_FAITE.txt"
# Une sauvegarde interrompue ou en erreur : la mettre de cote, recommencer.
if [ -e "$O" ]; then
  i=1; while [ -e "$D/carscreen_backup_incomplete_$i" ]; do i=$((i+1)); done
  mv "$O" "$D/carscreen_backup_incomplete_$i" || exit 1
fi
mkdir -p "$O" || exit 1

echo "started $(date)" > "$O/00_started.txt"
cat "$MTD"        > "$O/01_mtd.txt"      2>&1
cat /proc/cmdline > "$O/02_cmdline.txt"  2>&1
: > "$O/09_dd_errors.txt"
sync

fail() { echo "ERREUR $*" >> "$O/09_dd_errors.txt"; err=1; }
err=0

# Place libre sur la cle : la somme des partitions plus 1 Mo.
need=0
while read -r m size rest; do
  case "$m" in mtd[0-9]*:) need=$((need + 0x$size)) ;; esac
done < "$MTD"
free=$(df -k "$D" 2>/dev/null | awk 'NR>1 && $4 ~ /^[0-9]+$/ { f=$4 } END { print f }')
if [ "$need" -eq 0 ]; then
  fail "aucune partition dans $MTD"
elif [ -n "$free" ] && [ $((free * 1024)) -lt $((need + 1048576)) ]; then
  fail "place insuffisante sur la cle : $((need / 1048576 + 1)) Mo necessaires, $((free / 1024)) Mo libres"
fi

# Pour chaque partition mtdN, copier son contenu brut sur la cle et verifier sa taille.
if [ $err = 0 ]; then
  while read -r m size rest; do
    case "$m" in mtd[0-9]*:) ;; *) continue ;; esac
    m=${m%:}
    n=${rest#*\"}; n=${n%\"*}; n=$(echo "$n" | tr -d ' /')
    src=$DEV/${m}ro; [ -e "$src" ] || src=$DEV/$m
    f="$O/$m-$n.bin"
    dd if="$src" of="$f" bs=131072 < /dev/null 2>> "$O/09_dd_errors.txt" || fail "$m : dd a echoue"
    sync
    got=$(wc -c < "$f" 2>/dev/null); want=$((0x$size))
    [ "${got:-0}" -eq "$want" ] || fail "$m : ${got:-0} octets copies, $want attendus"
  done < "$MTD"
fi

set -- "$O"/mtd*.bin
[ -e "$1" ] && { md5sum "$@" > "$O/10_md5.txt" 2>&1 || fail "md5sum"; }
ls -l "$O"           > "$O/11_list.txt" 2>&1
sync
# 99_done.txt seulement si toutes les partitions ont ete lues en entier.
if [ $err = 0 ]; then
  echo "done $(date)" > "$O/99_done.txt"
else
  { echo "SAUVEGARDE INCOMPLETE, ne pas l'utiliser. Detail :"; grep '^ERREUR' "$O/09_dd_errors.txt"; } > "$O/99_ERREUR.txt"
fi
sync
