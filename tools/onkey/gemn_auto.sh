#!/bin/sh
# carscreen ACCUEIL X1 v14 (installation permanente possible : permanent/ ; radars ; journal des trames ;
# se detache tout de suite (l'ecran attend la fin du script) ; journal de l'UI en RAM, recopie sur la cle
# (une cle qui decroche ne peut plus figer l'ecran) ; un dossier run_N par branchement ;
# NB : le script ne part qu'au BRANCHEMENT (ACTION=add) : brancher la cle une fois l'ecran demarre ;
# km, temp. ext., autonomie, reservoir, heure, paliers km ; canal voiture dans un fil a part ;
# chien de garde : etat noyau des fils dans hang.txt, retour a l'accueil d'origine si rien ne s'affiche en 60 s).
# 1) recupere les balises du plantage precedent (gardees dans la NVM)
# 2) retire les interrupteurs safe_fx / safe_font (mode complet)
# 3) installe l'accueil X1 en RAM et relance l'interface. N'ECRIT RIEN en flash (hors NVM carscreen).
D=$(cd "$(dirname "$0")" && pwd)
# /etc/usb_action_8368-U lance ce script et ATTEND sa fin (gestionnaire USB bloque 10 min en v12) :
# relance en arriere-plan, detachee, et rend la main tout de suite
if [ -z "$CARSCREEN_BG" ]; then CARSCREEN_BG=1 setsid sh "$D/gemn_auto.sh" </dev/null >/dev/null 2>&1 & exit 0; fi
# releve.sh present sur la cle : releve en lecture seule de l'ecran d'origine, sans installer l'accueil
[ -f "$D/releve.sh" ] && exec sh "$D/releve.sh"
# installation / desinstallation de l'accueil permanent (NVM) : voir permanent/permanent.sh
if [ -f "$D/installer_permanent" ] || [ -f "$D/desinstaller_permanent" ]; then exec sh "$D/permanent/permanent.sh"; fi
# un dossier par lancement (cle laissee branchee : un par trajet)
n=1; while [ -e "$D/carscreen_v14/run_$n" ]; do n=$((n+1)); done
O="$D/carscreen_v14/run_$n"; mkdir -p "$O"
exec > "$O/00_log.txt" 2>&1
echo "start $(date) uptime $(cut -d' ' -f1 /proc/uptime)"
# NB : /application est un lien vers /tmp/sp/application, c'est ce chemin que montre /proc/mounts. v14-v21
# cherchaient « /application overlay » : jamais trouve, l'interface permanente etait tuee et relancee depuis la
# cle, en pleine session CarPlay (ecran fige, 12/12 11:22, cle vue au demarrage).
# accueil permanent deja actif (installe au demarrage par la NVM) : ne rien relancer ; la collecte des journaux
# est faite par collect.sh (lance au demarrage) dans carscreen_journaux/ : il suffit que ce dossier existe
# Accueil permanent installe (crochet NVM present) : la cle ne relance JAMAIS l'interface, elle ne sert qu'a collecter.
if [ -f /media/flash/nvm/bin/awk ] || { [ -e /tmp/carscreen.hooked ] && [ ! -s /tmp/carscreen/launcher.env ] && grep -qE " (/tmp/sp)?/application overlay" /proc/mounts; }; then
  mkdir -p "$D/carscreen_journaux"
  echo "accueil permanent actif : journaux dans carscreen_journaux/ (rien n'est relance)"
  # collecteur normalement lance par l'interface ; sinon depuis ici (processus du branchement : survivent)
  if ! grep -qs 'collect[.]sh' /proc/[0-9]*/cmdline; then
    setsid sh /media/flash/nvm/carscreen/collect.sh </dev/null >/dev/null 2>&1 & echo "collecteur lance"
  fi
  exit 0
fi
# au cas ou l'ecran demarre encore : attendre l'interface d'origine (2 min max) et ses reglages
w=0; while ! pidof Launcher >/dev/null 2>&1 && [ $w -lt 120 ]; do sleep 1; w=$((w+1)); done
echo "Launcher present apres ${w} s"; sleep 5; sync
PLUGIN="$D/libx1home.so"
[ -f "$PLUGIN" ] || { echo "ERREUR: libx1home.so absent"; exit 1; }
C=/media/flash/nvm/carscreen
TR=$C/trace.log; PH=$C/phase.log
mkdir -p $C 2>/dev/null
cp -f "$TR" "$O/trace_prev.log" 2>/dev/null && echo "trace precedente recuperee"
cp -f "$PH" "$O/phase_prev.log" 2>/dev/null && echo "phase precedente recuperee"
sync
: > "$TR" 2>/dev/null; : > "$PH" 2>/dev/null
rm -f $C/safe_fx $C/safe_font && echo "mode complet (interrupteurs retires)"
ls -l $C > "$O/01_nvm_dir.txt" 2>&1

UP=/tmp/carscreen/up; WK=/tmp/carscreen/wk; ENVF=/tmp/carscreen/launcher.env
mkdir -p "$UP" "$WK" /tmp/carscreen
ORIG=/tmp/carscreen/orig_homelauncher.so
if ! grep -qE " (/tmp/sp)?/application overlay" /proc/mounts; then
  cp -f /application/lib/activity/default/libhomelauncher.so $ORIG && echo "accueil d'origine sauvegarde en RAM"
  mount -t overlay -o lowerdir=/application,upperdir=$UP,workdir=$WK overlay /application \
    && echo "overlay actif" || { echo "ERREUR overlay"; exit 1; }
fi
rm -f /application/lib/activity/libx1home.so 2>/dev/null
mkdir -p /application/lib/activity/default
cp -f "$PLUGIN" /application/lib/activity/default/libhomelauncher.so && echo "accueil X1 installe"
sync
pid=$(pidof Launcher 2>/dev/null | awk '{print $1}')
echo "Launcher pid=$pid"
if [ -n "$pid" ]; then
  tr '\0' '\n' < /proc/$pid/environ | grep -v '^$' > $ENVF
  tr '\0' '\n' < /proc/$pid/cmdline | grep -v '^$' > $ENVF.cmd
  readlink /proc/$pid/cwd > $ENVF.cwd 2>/dev/null
  kill $pid; sleep 1; kill -9 $pid 2>/dev/null
fi
[ -s $ENVF.cmd ] || { echo "ERREUR: etat Launcher introuvable"; exit 1; }

# etat noyau de tous les fils d'un processus + processus bloques (etat D) -> hang.txt
snap() {
  { echo "== $1 (pid $2) uptime $(cut -d' ' -f1 /proc/uptime)"
    for tk in /proc/$2/task/*; do   # pas "t" : c'est le compteur de la boucle principale
      echo "-- tid $(basename $tk) $(cat $tk/comm 2>/dev/null) etat=$(sed 's/.*) //' $tk/stat 2>/dev/null | cut -d' ' -f1) wchan=$(cat $tk/wchan 2>/dev/null)"
      cat $tk/stack 2>/dev/null
    done
    echo "-- processus en etat D :"; sed -n 's/^\([0-9]*\) (\(.*\)) D .*/\1 \2/p' /proc/[0-9]*/stat 2>/dev/null
  } >> "$O/hang.txt" 2>&1
  sync
}
# l'ancien Launcher tenait /dev/ttyS1 : attendre sa fin (10 s max) et noter s'il reste bloque
n=0; while [ -n "$pid" ] && [ -d /proc/$pid ] && [ $n -lt 10 ]; do sleep 1; n=$((n+1)); done
if [ -n "$pid" ] && [ -d /proc/$pid ]; then echo "ancien Launcher encore present apres 10 s"; snap "ancien Launcher" $pid; else echo "ancien Launcher termine (${n} s)"; fi

cd "$(cat $ENVF.cwd 2>/dev/null || echo /application)"
# ecoute brute du port CAN (/dev/ttyS1) : bibliotheque copiee en RAM puis prechargee dans l'UI relancee
TAP=""
if [ -f "$D/libcantap.so" ]; then cp -f "$D/libcantap.so" /tmp/carscreen/libcantap.so && TAP=/tmp/carscreen/libcantap.so && echo "ecoute ttyS1 active"; fi
OLDPRE=$(grep '^LD_PRELOAD=' $ENVF | head -1 | cut -d= -f2-)
set --
while IFS= read -r l; do case "$l" in LD_PRELOAD=*) ;; *) set -- "$@" "$l";; esac; done < $ENVF
[ -n "$TAP$OLDPRE" ] && set -- "$@" "LD_PRELOAD=$TAP${OLDPRE:+ $OLDPRE}"
while IFS= read -r l; do set -- "$@" "$l"; done < $ENVF.cmd
# journal de l'UI en RAM (jamais directement sur la cle) ; recopie periodique plus bas
L=/tmp/carscreen
setsid env -i "$@" > "$L/launcher.log" 2>&1 &
UIPID=$!
echo "UI relancee pid $UIPID"
sync
FALLBACK=0
# 3 h (le trajet) ; CARSCREEN_LOOPS raccourcit pour le banc de test
LOOPS=${CARSCREEN_LOOPS:-5400}
i=0; while [ $i -lt $LOOPS ]; do
  t=$((i*2))
  cp -f "$TR" "$O/trace_live.log" 2>/dev/null
  # journal de l'UI vers la cle toutes les 10 s
  [ $((i % 5)) -eq 0 ] && cp -f $L/launcher*.log "$O/" 2>/dev/null
  # memoire (ecran : 256 Mo) et port CAN toutes les 30 s
  [ $((i % 15)) -eq 0 ] && { echo "t=${t}s $(grep MemAvailable /proc/meminfo) ui:$(grep VmRSS /proc/$UIPID/status 2>/dev/null) ttyS1:$(ls -l /proc/[0-9]*/fd 2>/dev/null | grep -c ttyS1)"; } >> "$O/mem.log" 2>&1
  # etat des fils de l'UI a 30 s (canal voiture lance vers 20-25 s), 60 s et 120 s
  case $t in 30|60|120) snap "UI t=${t}s" $UIPID ;; esac
  # filet de securite : accueil X1 pas affiche en 60 s -> accueil d'origine
  if [ $t -eq 60 ] && [ $FALLBACK -eq 0 ] && ! grep -q "home:paint:first:done" "$TR" 2>/dev/null; then
    echo "accueil X1 non affiche apres 60 s : retour a l'accueil d'origine"
    FALLBACK=1
    kill -9 $UIPID 2>/dev/null
    n=0; while [ -d /proc/$UIPID ] && [ $n -lt 10 ]; do sleep 1; n=$((n+1)); done
    cp -f $ORIG /application/lib/activity/default/libhomelauncher.so && sync
    setsid env -i "$@" > "$L/launcher_origine.log" 2>&1 &
    UIPID=$!
    echo "accueil d'origine relance pid $UIPID"
  fi
  sync; sleep 2; i=$((i+1))
done
cp -f $L/launcher*.log "$O/" 2>/dev/null
sync
echo "done $(date)"
sync
