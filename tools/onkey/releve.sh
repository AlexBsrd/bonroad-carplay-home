#!/bin/sh
# carscreen RELEVE (lecture seule) : etat de l'ecran en marche NORMALE (interface d'origine, rien relance).
# Lance par gemn_auto.sh quand ce fichier est sur la cle. N'installe rien, ne tue rien, n'ecrit que sur la cle.
# But : voir par ou arrivent les donnees voiture (radars) : qui tient /dev/ttyS*, compteurs des ports serie,
# arbre materiel, modules, reglages. Echantillonne 5 min pour couvrir une marche arriere.
# Chaque etape est bornee (timeout, BusyBox 1.29 : -t) et synchronisee sur la cle : une lecture de /proc
# bloquee ne fait perdre que l'etape en cours (v1 : tout bloquait sur /proc/tty/driver, rien n'etait ecrit).
D=$(cd "$(dirname "$0")" && pwd)
n=1; while [ -e "$D/releve_$n" ]; do n=$((n+1)); done
O="$D/releve_$n"; mkdir -p "$O"
exec > "$O/00_log.txt" 2>&1
echo "releve $n start $(date) uptime $(cat /proc/uptime)"; sync

T="timeout -t 5"
# step <fichier> <commande sh> : 5 s max, journalisee, puis sync
step() { echo "> $1"; sync; $T sh -c "$2" > "$O/$1" 2>&1; echo "< $1 rc=$?"; sync; }

step 01_system.txt 'uname -a; echo; cat /proc/cmdline; echo; cat /proc/cpuinfo /proc/meminfo; echo; cat /proc/mtd; echo; cat /proc/mounts; echo; df'
step 02_devices.txt 'cat /proc/devices; echo; cat /proc/interrupts; echo; ls -l /dev /dev/input; echo; cat /proc/modules'
step 03_ps.txt 'ps -w'
step 04_fds.txt 'for p in /proc/[0-9]*; do echo "== $p $(tr "\0" " " < $p/cmdline)"; ls -l $p/fd; done'
pid=$(pidof Launcher 2>/dev/null | awk '{print $1}')
echo "Launcher pid=$pid"
if [ -n "$pid" ]; then
  step 05_launcher_maps.txt "cat /proc/$pid/maps"
  step 05_launcher_env.txt "tr '\0' '\n' < /proc/$pid/environ; echo; tr '\0' ' ' < /proc/$pid/cmdline; echo; readlink /proc/$pid/cwd; ls -l /proc/$pid/fd"
fi
step 07_dmesg.txt 'dmesg'
step 08_sys.txt 'ls -l /sys/class/tty /sys/class/misc /sys/class/gpio; for f in $(find /proc/device-tree -name compatible); do echo "$f: $(tr "\0" " " < $f)"; done'
step 09_device-tree.tar "tar -cf - /proc/device-tree"
step 10_nvm.tar "tar -cf - /media/flash/nvm"          # donnees perso : rester sur la cle, ne pas versionner
step 11_tmp.txt 'ls -lR /tmp /var'
# ports serie : liste des pilotes seulement. NE PAS lire /proc/tty/driver/Sunplus_UART : la lecture bloque
# dans le noyau (releve 1, 11/12), meme timeout ne peut pas l'interrompre.
step 06_tty_drivers.txt 'cat /proc/tty/drivers'

# 5 min : qui tient les ports serie, toutes les 2 s (faire une marche arriere pendant ce temps)
i=0
while [ $i -lt 150 ]; do
  {
    echo "== t=$(cut -d' ' -f1 /proc/uptime)"
    for p in /proc/[0-9]*; do
      l=$(ls -l $p/fd 2>/dev/null | grep -E 'ttyS|canbox|hc_mcu|input/event')
      [ -n "$l" ] && echo "$p $(tr '\0' ' ' < $p/cmdline 2>/dev/null): $l"
    done
  } >> "$O/12_samples.txt" 2>&1
  sync; sleep 2; i=$((i+1))
done
step 13_dmesg_end.txt 'dmesg'
# releve fait une fois : au prochain branchement, gemn_auto.sh installe l'accueil X1
mv -f "$D/releve.sh" "$D/releve.fait"
echo "done $(date) (releve.sh -> releve.fait)"
sync
