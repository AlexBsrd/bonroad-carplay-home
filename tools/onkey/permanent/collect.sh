#!/bin/sh
# carscreen : collecte des journaux sur cle USB (accueil permanent). Lance par l'accueil X1 au demarrage
# de l'interface (et par permanent.sh / gemn_auto.sh s'il ne tourne pas). Toutes les 10 s, si une cle montee porte un dossier
# « carscreen_journaux » (branchee avant ou pendant le trajet), y AJOUTE les nouvelles lignes du journal de
# l'interface (rien n'est perdu quand l'interface plafonne son journal en RAM a 8 Mo) et recopie traces,
# dmesg et memoire, dans trajet_N (un par demarrage). Ne fait que lire en RAM et ecrire sur la cle.
J=carscreen_journaux
L=/tmp/carscreen/launcher.log
TRC=/media/flash/nvm/carscreen/trace.log
SYS=/sys/class/block; DEV=/dev; MNT=/tmp/carscreen/cle; USB=/sys/bus/usb/devices
d=""; off=0; seen=""; tour=0
echo "collect:run" >> $TRC
# cles candidates : tout systeme de fichiers FAT/exFAT monte (une cle presente au demarrage n'est pas
# forcement sous /tmp/sp/mnt : 11/12, rien collecte dans ce cas) + /tmp/sp/mnt/*
keys() { awk '$3 ~ /^(vfat|msdos|exfat|fuseblk|ntfs)$/ {print $2}' /proc/mounts 2>/dev/null; ls -d /tmp/sp/mnt/* 2>/dev/null; }
# Cle deja branchee au demarrage : personne ne la monte (le firmware monte une cle sur un branchement a chaud,
# /etc/usb_action_8368-U « mount flow is handled by upper layer program ») -> rien collecte jusqu'en v20.
# Si aucune cle montee ne porte carscreen_journaux, on monte nous-memes une partition sd* libre sur $MNT.
selfmount() {
  if grep -q " $MNT " /proc/mounts; then
    [ -d "$MNT/$J" ] && return
    umount -l "$MNT" 2>/dev/null          # cle retiree : montage perime
  fi
  for s in $SYS/sd*; do
    [ -r "$s/dev" ] || continue
    p=${s##*/}
    ls -d $SYS/$p[0-9]* >/dev/null 2>&1 && continue  # disque avec partitions : ce sont elles qu'on monte
    nd=$DEV/$p
    grep -q "^$nd " /proc/mounts && continue          # deja montee par le systeme : vue par keys()
    if [ ! -b "$nd" ]; then                            # pas de noeud (pas d'evenement au demarrage) : on le cree
      nd=/tmp/carscreen/dev_$p; rm -f "$nd"; mknod "$nd" b $(tr ':' ' ' < "$s/dev") 2>/dev/null || continue
    fi
    mkdir -p "$MNT"
    mount -t vfat "$nd" "$MNT" 2>/dev/null || continue
    if [ -d "$MNT/$J" ]; then echo "collect:montage $p" >> $TRC; return; fi
    umount "$MNT" 2>/dev/null
  done
}
while :; do
  sleep ${CARSCREEN_COLLECT_S:-10}
  # diagnostic une fois (2e tour, ~20 s), si aucune cle n'est vue : disques et montages connus du noyau
  tour=$((tour+1))
  [ "$tour" = 2 ] && [ -z "$seen" ] && echo "collect:diag usb=$(ls $USB 2>/dev/null | tr '\n' ' ')blocs=$(ls $SYS 2>/dev/null | tr '\n' ' ')disques=$(ls $DEV/sd* 2>/dev/null | tr '\n' ' ')montages=$(grep -E '^/dev/sd' /proc/mounts | cut -d' ' -f1-3 | tr '\n' ';')" >> $TRC
  found=""
  for k in $(keys | sort -u); do
    [ -d "$k/$J" ] || continue
    found=1
    [ "$seen" = "$k" ] || { seen="$k"; echo "collect:cle $k" >> $TRC; }
    if [ -z "$d" ] || [ ! -d "$d" ]; then
      n=1; while [ -e "$k/$J/trajet_$n" ]; do n=$((n+1)); done
      d="$k/$J/trajet_$n"; mkdir -p "$d" || { d=""; continue; }
      off=0
    fi
    # trames du boitier gardees en NVM par l'accueil (aussi celles des trajets ou la cle n'a pas ete vue) :
    # copiees en premier, une cle retiree tot (12/12) ne doit pas les perdre ; .tmp puis renomme
    for b in box box_prev; do
      [ -s /media/flash/nvm/carscreen/$b.log ] || continue
      t="$d/trames_nvm$([ $b = box_prev ] && echo _prec).log"
      cp -f /media/flash/nvm/carscreen/$b.log "$t.tmp" 2>/dev/null && mv -f "$t.tmp" "$t"
    done
    sync
    # nouvelles lignes seulement ; journal remis a zero (plafond 8 Mo) -> on repart du debut
    cur=$(wc -c < $L 2>/dev/null || echo 0)
    [ "$cur" -lt "$off" ] && off=0
    [ "$cur" -gt "$off" ] && tail -c +$((off + 1)) $L 2>/dev/null | head -c $((cur - off)) >> "$d/launcher.log" && off=$cur
    cp -f /media/flash/nvm/carscreen/trace.log "$d/trace.log" 2>/dev/null
    cp -f /media/flash/nvm/carscreen/trace_prev.log "$d/trace_trajet_precedent.log" 2>/dev/null
    cp -f /media/flash/nvm/carscreen/crash.log "$d/crash.log" 2>/dev/null
    dmesg | tail -n 150 > "$d/dmesg.txt" 2>/dev/null          # manque de memoire : « Out of memory: Kill process »
    ui=$(pidof Launcher 2>/dev/null | awk '{print $1}')
    echo "$(cut -d' ' -f1 /proc/uptime) $(date +%H:%M:%S) $(grep MemAvailable /proc/meminfo) $(grep SwapFree /proc/meminfo) ui:$(grep VmRSS /proc/$ui/status 2>/dev/null)" >> "$d/mem.log"
    sync
    break                                   # une seule cle (la meme peut etre montee a deux endroits)
  done
  [ -n "$found" ] || selfmount
done
