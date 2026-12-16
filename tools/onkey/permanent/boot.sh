#!/bin/sh
# carscreen : accueil X1 permanent. Lance par /media/flash/nvm/bin/awk avant le demarrage de l'interface :
# installe l'accueil (NVM, compresse) en RAM sur /application (overlay), comme la cle USB, sans relance.
# Securites : rien si $D/disable existe, si la bibliotheque ne correspond pas a son md5, ou apres 2
# demarrages ou l'accueil n'a pas confirme son lancement (il remet bootfail a 0 apres 20 s).
D=/media/flash/nvm/carscreen
{ [ -f $D/libx1home.so.gz ] || [ -f $D/libx1home.so.gz.prev ]; } && [ ! -f $D/disable ] || exit 0
grep -qE " (/tmp/sp)?/application overlay" /proc/mounts && exit 0
n=$(cat $D/bootfail 2>/dev/null); case "$n" in ''|*[!0-9]*) n=0 ;; esac
[ "$n" -ge 2 ] && exit 0
echo $((n + 1)) > $D/bootfail
# trace du trajet precedent (arret, contact coupe...) gardee a part ; la trace ne grossit pas indefiniment
mv -f $D/trace.log $D/trace_prev.log 2>/dev/null
# rapports de plantage gardes d'un demarrage a l'autre ; nouveau fichier au-dela de 256 ko
[ "$(wc -c < $D/crash.log 2>/dev/null || echo 0)" -gt 262144 ] && mv -f $D/crash.log $D/crash_old.log
sync
# nouvelle version abimee (mise a jour coupee) -> version precedente gardee en secours par permanent.sh
cd $D || exit 0
if md5sum -cs libx1home.so.gz.md5; then G=libx1home.so.gz
elif md5sum -cs libx1home.so.gz.prev.md5; then G=libx1home.so.gz.prev; echo "boot:secours" >> $D/trace.log
else exit 0; fi
U=/tmp/carscreen/up; mkdir -p $U/lib/activity/default /tmp/carscreen/wk
gunzip -c $D/$G > $U/lib/activity/default/libhomelauncher.so || { rm -f $U/lib/activity/default/libhomelauncher.so; exit 0; }
mount -t overlay -o lowerdir=/application,upperdir=$U,workdir=/tmp/carscreen/wk overlay /application
# la collecte des journaux (collect.sh) est lancee par l'interface : lancee d'ici (service TouchCali),
# elle ne survivait pas a la fin du service (11/12)
