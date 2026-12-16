#!/bin/bash
# Usage : tools/onkey/permanent/test.sh   (apres make -C plugins/x1home ; a relancer a chaque modification)
# Banc de test de l'installation permanente (chemins de l'ecran remplaces par des dossiers temporaires).
# Les commandes propres a l'ecran (mount, setprop, timeout -t) sont simulees.
R=$(cd "$(dirname "$0")/../../.." && pwd); P=$R/tools/onkey/permanent
V2=${V2_ROOT:-$R/backup/extracted}   # sauvegarde de VOTRE ecran, decompressee
[ -f $V2/rootfs/sbin/start_touchcali.sh ] || { echo "sauvegarde decompressee absente : $V2 (voir docs/installation.md)"; exit 2; }
fails=0; ok() { echo "OK   $1"; }; ko() { echo "FAIL $1"; fails=$((fails+1)); }
env_new() {   # fresh fake screen in $T
  T=$(mktemp -d)
  mkdir -p $T/nvm $T/tmp $T/app/lib/activity/default $T/key/permanent $T/bin
  echo STOCK > $T/app/lib/activity/default/libhomelauncher.so
  : > $T/mounts
  printf '#!/bin/sh\necho "overlay $*" >> %s/mounts\n' "$T" > $T/bin/mount       # records the overlay mount
  printf '#!/bin/sh\necho "$*" >> %s/setprop.log\n' "$T" > $T/bin/setprop
  printf '#!/bin/sh\n[ "$1" = -t ] && shift; exec timeout "$@"\n' > $T/bin/timeout_bb   # busybox syntax
  printf '#!/bin/sh\ncase "$1" in -cs) shift; exec /usr/bin/md5sum -c --status "$@";; esac\nexec /usr/bin/md5sum "$@"\n' > $T/bin/md5sum   # busybox -cs
  chmod +x $T/bin/*
  mkdir -p $T/mnt/sda1
  cp $R/build/x1home/libx1home.so $T/key/; cp $P/awk $P/boot.sh $P/collect.sh $P/permanent.sh $T/key/permanent/
}
fake() {   # screen paths -> fake paths, in a copy of script $1 written to $2
  sed -e "s|/media/flash/nvm|$T/nvm|g; s|/tmp/carscreen|$T/tmp/carscreen|g; s|/proc/mounts|$T/mounts|g" \
      -e "s|/usr/bin/awk|$(command -v awk)|g; s|timeout -t|$T/bin/timeout_bb -t|g; s|^mount |$T/bin/mount |" \
      -e "s|/tmp/sp/mnt|$T/mnt|g; s|setsid sh \([^ ]*collect.sh\)|echo collecteur \1 >> $T/collect.started; true|" -e "s|/proc/\[0-9\]\*/cmdline|$T/proc_cmdline|" "$1" > "$2"   # processus simules
  chmod +x "$2"
}

echo "== installation par la cle"
env_new; for f in permanent.sh awk boot.sh collect.sh; do fake $P/$f $T/key/permanent/$f; done; : > $T/key/installer_permanent
mkdir -p $T/nvm/carscreen; printf '[general]\ndriver=Test\nmodel=X1\n' > $T/nvm/carscreen/carscreen.ini
PATH=$T/bin:$PATH sh $T/key/permanent/permanent.sh
grep -q INSTALLE $T/key/permanent_rapport.txt && ok "rapport : INSTALLE" || { ko "installation"; cat $T/key/permanent_rapport.txt; }
[ -x $T/nvm/bin/awk ] && [ -f $T/nvm/carscreen/libx1home.so.gz ] && [ "$(cat $T/nvm/carscreen/bootfail)" = 0 ] && ok "fichiers en NVM, bootfail 0" || ko "fichiers NVM"
[ -f $T/key/installer_permanent.fait ] && [ ! -f $T/key/installer_permanent ] && ok "mode renomme en .fait" || ko "renommage"
[ ! -s $T/mounts ] && ok "pas de montage pendant l'installation (interface deja lancee)" || ko "montage inattendu"
grep -q '^driver=Test$' $T/nvm/carscreen/carscreen.ini && grep -q '^model=X1$' $T/nvm/carscreen/carscreen.ini && ok "carscreen.ini de l'utilisateur intact" || ko "carscreen.ini"
[ -x $T/nvm/carscreen/collect.sh ] && [ -d $T/key/carscreen_journaux ] && grep -q collecteur $T/collect.started && ok "collecteur installe, dossier cle cree, lance pour la session" || ko "collecteur a l'installation"

echo "== demarrage : le crochet awk comme start_touchcali.sh l'utilise"
# the files installed by the key are already adapted to the fake screen: used as they are
rm -f $T/tmp/carscreen.hooked; cp $T/nvm/bin/awk $T/nvm/bin/awk.f
out=$(echo "PANEL_TYPE c-type" | PATH=$T/bin:$PATH sh $T/nvm/bin/awk.f '/PANEL_TYPE/ { print "TOUCH_TYPE=" $2 " " }')
[ "$out" = "TOUCH_TYPE=c-type " ] && ok "sortie d'awk intacte" || ko "sortie d'awk : '$out'"
grep -q "overlay" $T/mounts && grep -q x1home <(cmp $T/tmp/carscreen/up/lib/activity/default/libhomelauncher.so $T/key/libx1home.so && echo x1home) && ok "accueil X1 installe en RAM + overlay" || ko "installation au demarrage"
[ "$(cat $T/nvm/carscreen/bootfail)" = 1 ] && ok "bootfail 0 -> 1" || ko "compteur"
[ "$(grep -c collecteur $T/collect.started)" = 1 ] && ok "boot.sh ne lance pas le collecteur (c'est l'interface)" || ko "collecteur au demarrage"
: > $T/mounts; echo x | PATH=$T/bin:$PATH sh $T/nvm/bin/awk.f '{print}' >/dev/null
[ ! -s $T/mounts ] && ok "2e appel d'awk : boot.sh pas relance" || ko "boot.sh relance"

echo "== securites de boot.sh"
run_boot() { rm -f $T/tmp/carscreen.hooked; : > $T/mounts; PATH=$T/bin:$PATH sh $T/nvm/carscreen/boot.sh; }
echo 1 > $T/nvm/carscreen/bootfail; run_boot; [ -s $T/mounts ] && [ "$(cat $T/nvm/carscreen/bootfail)" = 2 ] && ok "bootfail 1 -> installe, passe a 2" || ko "bootfail 1"
run_boot; [ ! -s $T/mounts ] && ok "bootfail 2 -> accueil d'origine" || ko "bootfail 2"
echo 0 > $T/nvm/carscreen/bootfail; : > $T/nvm/carscreen/disable; run_boot; [ ! -s $T/mounts ] && ok "disable -> accueil d'origine" || ko "disable"
rm $T/nvm/carscreen/disable; echo abc > $T/nvm/carscreen/bootfail; run_boot; [ -s $T/mounts ] && ok "bootfail illisible -> traite comme 0" || ko "bootfail illisible"
echo 0 > $T/nvm/carscreen/bootfail; printf 'X' >> $T/nvm/carscreen/libx1home.so.gz; run_boot; [ ! -s $T/mounts ] && ok "bibliotheque corrompue (md5) -> accueil d'origine" || ko "md5"

echo "== start_touchcali.sh simule : l'interface demarre-t-elle toujours ?"
touchcali() {   # $1 = awk hook content mode
  printf 'PANEL_TYPE c-type\nPANEL_HAS_KEY no\n' > $T/sp_touch; : > $T/setprop.log
  sed -e "s|/proc/sp_touch|$T/sp_touch|; s|md5sum -cs|false|" $V2/rootfs/sbin/start_touchcali.sh > $T/touchcali.sh
  PATH=$T/nvm/bin:$T/bin:$PATH timeout 40 bash $T/touchcali.sh >/dev/null 2>&1
  grep -q "ro.start.ncLauncher 1" $T/setprop.log
}
cp $T/nvm/bin/awk.f $T/nvm/bin/awk; rm -f $T/tmp/carscreen.hooked; echo 0 > $T/nvm/carscreen/bootfail
touchcali && ok "crochet normal : interface demarree" || ko "crochet normal"
: > $T/nvm/bin/awk; touchcali && ok "crochet VIDE : interface demarree quand meme" || ko "crochet vide"
printf 'if then fi ((\n' > $T/nvm/bin/awk; touchcali && ok "crochet ILLISIBLE : interface demarree quand meme" || ko "crochet illisible"
cp $T/nvm/bin/awk.f $T/nvm/bin/awk; rm -f $T/tmp/carscreen.hooked; printf 'sleep 300\n' > $T/nvm/carscreen/boot.sh
echo "   (crochet: $(grep -c boot.sh $T/nvm/bin/awk) ref. boot.sh ; marqueur absent: $([ -e $T/tmp/carscreen.hooked ] && echo non || echo oui))"
S0=$(date +%s); touchcali && ok "boot.sh BLOQUE : interface demarree apres $(( $(date +%s) - S0 )) s (timeout 10 s)" || ko "boot.sh bloque"

echo "== desinstallation par la cle"
: > $T/key/desinstaller_permanent; PATH=$T/bin:$PATH sh $T/key/permanent/permanent.sh
[ ! -e $T/nvm/bin/awk ] && [ ! -e $T/nvm/carscreen/libx1home.so.gz ] && grep -q DESINSTALLE $T/key/permanent_rapport.txt && ok "desinstalle" || ko "desinstallation"

echo "== installation avec une bibliotheque abimee sur la cle"
env_new; for f in permanent.sh awk boot.sh; do fake $P/$f $T/key/permanent/$f; done; : > $T/key/installer_permanent; : > $T/key/libx1home.so
PATH=$T/bin:$PATH sh $T/key/permanent/permanent.sh
[ ! -e $T/nvm/bin/awk ] && grep -q ERREUR $T/key/permanent_rapport.txt && ok "refusee, aucun crochet pose" || ko "bibliotheque abimee"

echo "== collecteur : cle avec carscreen_journaux, branchee pendant le trajet"
env_new; fake $P/collect.sh $T/collect.sh; mkdir -p $T/tmp/carscreen $T/nvm/carscreen $T/mnt/sdb1
echo "[box] 0x35 test" > $T/tmp/carscreen/launcher.log; echo "trace" > $T/nvm/carscreen/trace.log
CARSCREEN_COLLECT_S=0.1 timeout 1 sh $T/collect.sh; [ ! -e $T/mnt/sda1/carscreen_journaux ] && ok "cle sans dossier : rien ecrit" || ko "cle sans dossier"
mkdir -p $T/mnt/sdb1/carscreen_journaux/trajet_1
CARSCREEN_COLLECT_S=0.1 timeout 1 sh $T/collect.sh
grep -q "0x35 test" $T/mnt/sdb1/carscreen_journaux/trajet_2/launcher.log 2>/dev/null && [ -s $T/mnt/sdb1/carscreen_journaux/trajet_2/mem.log ] \
  && ok "journaux copies dans trajet_2 (trajet_1 existait)" || ko "collecte"
echo "0.5 12:00:00 0x35 00" > $T/nvm/carscreen/box.log; echo "ancien" > $T/nvm/carscreen/box_prev.log
CARSCREEN_COLLECT_S=0.1 timeout 1 sh $T/collect.sh
grep -q 0x35 $T/mnt/sdb1/carscreen_journaux/trajet_3/trames_nvm.log && grep -q ancien $T/mnt/sdb1/carscreen_journaux/trajet_3/trames_nvm_prec.log \
  && ok "trames gardees en NVM recopiees (box.log, box_prev.log)" || ko "trames NVM"
# append mode: lines added while collecting, then the RAM log reset (8 MB cap): every line once on the key
mkdir -p $T/mnt/sdc1/carscreen_journaux; rm -rf $T/mnt/sdb1/carscreen_journaux
printf 'ligne A\n' > $T/tmp/carscreen/launcher.log
CARSCREEN_COLLECT_S=0.2 setsid sh $T/collect.sh & CP=$!
/bin/sleep 0.6; printf 'ligne B\n' >> $T/tmp/carscreen/launcher.log
/bin/sleep 0.6; printf 'ligne C\n' > $T/tmp/carscreen/launcher.log      # reset by the cap
/bin/sleep 0.6; kill $CP 2>/dev/null; wait $CP 2>/dev/null
got=$(cat $T/mnt/sdc1/carscreen_journaux/trajet_1/launcher.log 2>/dev/null | tr '\n' '|')
[ "$got" = "ligne A|ligne B|ligne C|" ] && ok "collecte en ajout : A, B puis C apres remise a zero, sans doublon" || ko "collecte en ajout : '$got'"
# key mounted outside /tmp/sp/mnt (present at boot): found through the mount table
mkdir -p $T/usbdisk/carscreen_journaux; echo "/dev/sdb1 $T/usbdisk vfat rw 0 0" > $T/mounts; rm -rf $T/mnt/sdc1/carscreen_journaux
CARSCREEN_COLLECT_S=0.1 timeout 1 sh $T/collect.sh
[ -s $T/usbdisk/carscreen_journaux/trajet_1/launcher.log ] && grep -q "collect:cle $T/usbdisk" $T/nvm/carscreen/trace.log \
  && ok "cle montee hors /tmp/sp/mnt trouvee (table des montages), notee dans la trace" || ko "cle hors /tmp/sp/mnt"

echo "== collecteur : cle deja branchee au demarrage, montee par personne"
env_new; mkdir -p $T/tmp/carscreen $T/nvm/carscreen $T/sys/sda/sda1 $T/sys/mmcblk0 $T/dev $T/usbdisk/carscreen_journaux $T/bin2
sed -e "s|SYS=/sys/class/block; DEV=/dev;|SYS=$T/sys; DEV=$T/dev;|" $P/collect.sh > $T/collect0.sh; fake $T/collect0.sh $T/collect.sh
echo 8:0 > $T/sys/sda/dev; echo 8:1 > $T/sys/sda/sda1/dev; ln -s sda/sda1 $T/sys/sda1; echo 179:0 > $T/sys/mmcblk0/dev
echo "[box] demarrage" > $T/tmp/carscreen/launcher.log; echo "trace" > $T/nvm/carscreen/trace.log
# mknod/mount/umount simules : le montage fait de $4 un lien vers la cle et l'ajoute a la table des montages
printf '#!/bin/sh
echo "$*" >> %s/mknod.log; : > "$1"
' "$T" > $T/bin2/mknod
printf '#!/bin/sh
[ "$1" = -t ] && shift 2; echo "$*" >> %s/mount.log; rmdir "$2" && ln -s %s/usbdisk "$2" && echo "$1 $2 vfat rw 0 0" >> %s/mounts
' "$T" "$T" "$T" > $T/bin2/mount
printf '#!/bin/sh
echo "umount $*" >> %s/mount.log
' "$T" > $T/bin2/umount
chmod +x $T/bin2/*
PATH=$T/bin2:$PATH CARSCREEN_COLLECT_S=0.1 timeout 1 sh $T/collect.sh
grep -q "8 1" $T/mknod.log 2>/dev/null && ! grep -q "179\|8 0" $T/mknod.log && ok "noeud cree pour sda1 seulement (8:1), pas pour le disque ni la flash" || ko "mknod : $(cat $T/mknod.log 2>/dev/null)"
[ "$(wc -l < $T/mount.log 2>/dev/null)" = 1 ] && grep -q "dev_sda1 $T/tmp/carscreen/cle" $T/mount.log && ok "montee une fois sur /tmp/carscreen/cle" || ko "montage : $(cat $T/mount.log 2>/dev/null)"
grep -q "demarrage" $T/usbdisk/carscreen_journaux/trajet_1/launcher.log 2>/dev/null && grep -q "collect:montage sda1" $T/nvm/carscreen/trace.log \
  && ok "journaux collectes sur la cle montee par le collecteur, note dans la trace" || ko "collecte apres montage"
# deja montee par le systeme (/dev/sda1 dans la table) : on ne monte rien
env_new; mkdir -p $T/tmp/carscreen $T/nvm/carscreen $T/sys/sda1 $T/dev $T/bin2 $T/usbdisk/carscreen_journaux
sed -e "s|SYS=/sys/class/block; DEV=/dev;|SYS=$T/sys; DEV=$T/dev;|" $P/collect.sh > $T/collect0.sh; fake $T/collect0.sh $T/collect.sh
echo 8:1 > $T/sys/sda1/dev; echo "$T/dev/sda1 $T/usbdisk vfat rw 0 0" > $T/mounts; : > $T/tmp/carscreen/launcher.log
printf '#!/bin/sh
echo "$*" >> %s/mount.log
' "$T" > $T/bin2/mount; chmod +x $T/bin2/mount
PATH=$T/bin2:$PATH CARSCREEN_COLLECT_S=0.1 timeout 1 sh $T/collect.sh
[ ! -e $T/mount.log ] && [ -d $T/usbdisk/carscreen_journaux/trajet_1 ] && ok "cle deja montee par le systeme : pas de second montage" || ko "double montage"

echo "== cle branchee alors que l'accueil permanent tourne : rien n'est relance"
env_new; mkdir -p $T/tmp/carscreen; : > $T/tmp/carscreen.hooked; echo "overlay /tmp/sp/application overlay rw,relatime,lowerdir=/application 0 0" > $T/mounts   # /application -> /tmp/sp/application (lien) : c est ce chemin que montre le noyau
sed -e "s|/media/flash/nvm|$T/nvm|g; s|/tmp/carscreen|$T/tmp/carscreen|g; s|/proc/mounts|$T/mounts|g" \
    -e "s|/proc/\[0-9\]\*/cmdline|$T/proc_cmdline|; s|setsid sh \([^ ]*collect.sh\)|echo collecteur \1 >> $T/collect.started; true|" $R/tools/onkey/gemn_auto.sh > $T/key/gemn_auto.sh
PATH=$T/bin:$PATH sh $T/key/gemn_auto.sh
for k in $(seq 1 30); do [ -d $T/key/carscreen_journaux ] && break; /bin/sleep 0.1; done
[ -d $T/key/carscreen_journaux ] && grep -q "rien n'est relance" $T/key/carscreen_v14/run_1/00_log.txt && [ ! -e $T/tmp/carscreen/launcher.env ] \
  && ok "dossier carscreen_journaux cree, pas de relance" || { ko "cle en mode permanent"; cat $T/key/carscreen_v14/run_1/00_log.txt; }
grep -q collecteur $T/collect.started && ok "collecteur relance par le branchement" || ko "collecteur au branchement"
echo "== cle branchee, accueil permanent installe mais sans overlay (demarrage de secours) : rien n'est relance non plus"
env_new; mkdir -p $T/tmp/carscreen $T/nvm/bin; : > $T/nvm/bin/awk; : > $T/mounts
sed -e "s|/media/flash/nvm|$T/nvm|g; s|/tmp/carscreen|$T/tmp/carscreen|g; s|/proc/mounts|$T/mounts|g" \
    -e "s|/proc/\[0-9\]\*/cmdline|$T/proc_cmdline|; s|setsid sh \([^ ]*collect.sh\)|echo collecteur \1 >> $T/collect.started; true|" $R/tools/onkey/gemn_auto.sh > $T/key/gemn_auto.sh
PATH=$T/bin:$PATH sh $T/key/gemn_auto.sh
for k in $(seq 1 30); do [ -d $T/key/carscreen_journaux ] && break; /bin/sleep 0.1; done
grep -q "rien n'est relance" $T/key/carscreen_v14/run_1/00_log.txt 2>/dev/null && [ ! -e $T/tmp/carscreen/launcher.env ] \
  && ok "crochet present : collecte seulement, interface jamais tuee" || ko "crochet present : $(cat $T/key/carscreen_v14/run_1/00_log.txt 2>/dev/null)"
echo "== mise a jour coupee pendant l'ecriture (contact coupe, 12/12) puis refaite"
env_new; for f in permanent.sh awk boot.sh collect.sh; do fake $P/$f $T/key/permanent/$f; done; mkdir -p $T/tmp/carscreen
echo V1 > $T/key/libx1home.so; : > $T/key/installer_permanent; PATH=$T/bin:$PATH sh $T/key/permanent/permanent.sh   # version 1 installee
grep -q INSTALLE $T/key/permanent_rapport.txt && grep -q "Mise à jour installée" $T/tmp/carscreen/notify && ok "v1 installee, notification pour l'accueil" || ko "v1 : $(tail -3 $T/key/permanent_rapport.txt)"
mkdir -p $T/bin3; printf '#!/bin/sh\nhead -c 10 /dev/urandom\nkill -9 $PPID\n' > $T/bin3/gzip; chmod +x $T/bin3/gzip   # coupure en pleine ecriture
echo V2-plus-longue > $T/key/libx1home.so; : > $T/key/installer_permanent
PATH=$T/bin3:$T/bin:$PATH sh $T/key/permanent/permanent.sh 2>/dev/null
[ -f $T/key/installer_permanent ] && ! grep -q INSTALLE $T/key/permanent_rapport.txt && ok "coupee : installation toujours armee (refaite au prochain branchement)" || ko "armement apres coupure"
[ -x $T/nvm/bin/awk ] && ok "coupee : crochet toujours en place" || ko "crochet apres coupure"
rm -f $T/tmp/carscreen.hooked; : > $T/mounts; echo 0 > $T/nvm/carscreen/bootfail; PATH=$T/bin:$PATH sh $T/nvm/carscreen/boot.sh
[ -s $T/mounts ] && [ "$(cat $T/tmp/carscreen/up/lib/activity/default/libhomelauncher.so)" = V1 ] && grep -q "boot:secours" $T/nvm/carscreen/trace.log \
  && ok "demarrage apres coupure : version precedente (V1) en secours, pas l'accueil d'origine" || ko "secours : $(cat $T/mounts)"
PATH=$T/bin:$PATH sh $T/key/permanent/permanent.sh
rm -f $T/tmp/carscreen.hooked; : > $T/mounts; echo 0 > $T/nvm/carscreen/bootfail; rm -rf $T/tmp/carscreen/up; PATH=$T/bin:$PATH sh $T/nvm/carscreen/boot.sh
grep -q INSTALLE $T/key/permanent_rapport.txt && [ -f $T/key/installer_permanent.fait ] && [ "$(cat $T/tmp/carscreen/up/lib/activity/default/libhomelauncher.so)" = V2-plus-longue ] \
  && ok "refaite : V2 installee et demarree, mode renomme en .fait" || ko "reprise : $(tail -3 $T/key/permanent_rapport.txt)"
echo "== mise a jour refusee (bibliotheque abimee sur la cle) alors qu'une version tourne"
: > $T/key/libx1home.so; : > $T/key/installer_permanent; PATH=$T/bin:$PATH sh $T/key/permanent/permanent.sh
grep -q "version deja installee conservee" $T/key/permanent_rapport.txt && [ -x $T/nvm/bin/awk ] && ( cd $T/nvm/carscreen && md5sum -c --status libx1home.so.gz.md5 ) \
  && ok "refusee : version en place conservee, crochet garde" || ko "refus : $(tail -3 $T/key/permanent_rapport.txt)"
echo "== $fails echec(s) au total"; exit $fails
