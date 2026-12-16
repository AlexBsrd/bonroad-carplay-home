#!/bin/sh
# carscreen : installe ou desinstalle l'accueil X1 PERMANENT (partition NVM de l'ecran, ecriture en flash).
# Lance par gemn_auto.sh quand la cle porte « installer_permanent » ou « desinstaller_permanent » ;
# le fichier de mode est renomme en .fait A LA FIN seulement (une installation coupee, contact coupe pendant
# l'ecriture le 12/12, est refaite au branchement suivant) ; rapport dans permanent_rapport.txt.
# Mise a jour : la version en place, si elle est valide, est gardee en secours (libx1home.so.gz.prev) ; boot.sh
# s'en sert si la nouvelle est abimee. Une coupure ou une erreur ne ramene donc plus l'accueil d'origine.
#
# Ce qui est ecrit (NVM uniquement, aucune partition systeme) :
#   /media/flash/nvm/carscreen/libx1home.so.gz (+ .md5)   l'accueil, compresse
#   /media/flash/nvm/carscreen/boot.sh                    l'installe en RAM avant le demarrage de l'interface
#   /media/flash/nvm/bin/awk                              crochet : lance boot.sh puis le vrai /usr/bin/awk
# Le crochet est pose EN DERNIER, apres verification de tout le reste et un essai reel ; au moindre doute,
# tout est retire (l'ecran redemarre alors sur son accueil d'origine).
D=$(cd "$(dirname "$0")/.." && pwd)        # racine de la cle (ce script est dans permanent/)
P="$D/permanent"
N=/media/flash/nvm; C=$N/carscreen; B=$N/bin
exec > "$D/permanent_rapport.txt" 2>&1
echo "carscreen permanent : $(date) uptime $(cut -d' ' -f1 /proc/uptime)"

remove() { rm -f $B/awk $B/awk.new $C/boot.sh $C/collect.sh $C/libx1home.so.gz* ; sync; }
valid() { ( cd $C 2>/dev/null && { md5sum -cs libx1home.so.gz.md5 || md5sum -cs libx1home.so.gz.prev.md5; } ) 2>/dev/null; }
fail() {
  rm -f $C/*.new $B/awk.new
  if [ -f $B/awk ] && [ -f $C/boot.sh ] && valid; then echo "ERREUR : $1 -> version deja installee conservee"
  else echo "ERREUR : $1 -> tout est retire, accueil d'origine au prochain demarrage"; remove; fi
  ls -l $B $C 2>&1; sync; exit 1
}

if [ -f "$D/desinstaller_permanent" ]; then
  mv -f "$D/desinstaller_permanent" "$D/desinstaller_permanent.fait"; sync
  remove
  [ -e $B/awk ] && echo "ERREUR : $B/awk toujours present" || echo "DESINSTALLE : accueil d'origine au prochain demarrage"
  ls -l $B $C 2>&1; sync; exit 0
fi
[ -f "$D/installer_permanent" ] || exit 0

echo "== type de dalle (le crochet ne doit rien changer au resultat d'awk) :"; cat /proc/sp_touch 2>&1
echo "== NVM avant :"; df $N
for f in "$D/libx1home.so" "$P/awk" "$P/boot.sh" "$P/collect.sh"; do [ -s "$f" ] || fail "$f absent sur la cle"; done
sh -n "$P/awk" && sh -n "$P/boot.sh" && sh -n "$P/collect.sh" || fail "erreur de syntaxe dans les scripts de la cle"
mkdir -p $B $C || fail "creation des dossiers NVM"

# 1) la bibliotheque, verifiee (un crochet sans bibliotheque valide ne fait rien). Version en place valide ->
#    gardee en secours ; la nouvelle est ecrite a cote (.new) et ne prend sa place qu'une fois verifiee.
if ( cd $C 2>/dev/null && md5sum -cs libx1home.so.gz.md5 ) 2>/dev/null; then
  mv -f $C/libx1home.so.gz $C/libx1home.so.gz.prev && ( cd $C && md5sum libx1home.so.gz.prev > libx1home.so.gz.prev.md5 ) \
    && sync && echo "version en place gardee en secours"
fi
gzip -c "$D/libx1home.so" > $C/libx1home.so.gz.new || fail "ecriture de la bibliotheque (place ?)"
gunzip -c $C/libx1home.so.gz.new | cmp -s - "$D/libx1home.so" || fail "relecture de la bibliotheque"
h=$(md5sum < $C/libx1home.so.gz.new | cut -d' ' -f1); [ -n "$h" ] || fail "md5 de la bibliotheque"
echo "$h  libx1home.so.gz" > $C/libx1home.so.gz.md5.new && sync
mv -f $C/libx1home.so.gz.new $C/libx1home.so.gz && mv -f $C/libx1home.so.gz.md5.new $C/libx1home.so.gz.md5 && sync
( cd $C && md5sum -cs libx1home.so.gz.md5 ) || fail "md5 de la bibliotheque"
# 2) le script de demarrage
cp -f "$P/boot.sh" $C/boot.sh && chmod 755 $C/boot.sh && cmp -s "$P/boot.sh" $C/boot.sh || fail "copie de boot.sh"
cp -f "$P/collect.sh" $C/collect.sh && chmod 755 $C/collect.sh && cmp -s "$P/collect.sh" $C/collect.sh || fail "copie de collect.sh"
# 3) le crochet, d'abord sous un autre nom, essaye comme start_touchcali.sh l'utilise
cp -f "$P/awk" $B/awk.new && chmod 755 $B/awk.new && cmp -s "$P/awk" $B/awk.new || fail "copie du crochet"
sync
: > /tmp/carscreen.hooked     # pas de boot.sh pendant l'essai (l'interface tourne deja)
out=$(echo "PANEL_TYPE c-type" | $B/awk.new '/PANEL_TYPE/ { print "TOUCH_TYPE=" $2 " " }')
[ "$out" = "TOUCH_TYPE=c-type " ] || fail "essai du crochet : sortie « $out »"
mv -f $B/awk.new $B/awk && sync
[ "$(command -v awk)" = "$B/awk" ] && echo "crochet trouve en premier dans le PATH" || echo "NB : PATH de ce script : $PATH (au demarrage, init.gui.rc met $B en tete)"
echo 0 > $C/bootfail; rm -f $C/disable; sync
echo "INSTALLE : accueil X1 au prochain demarrage (sans cle)."
mv -f "$D/installer_permanent" "$D/installer_permanent.fait"; sync
# l'accueil en cours l'affiche en notification (v23+) : on peut couper le contact
[ -d /tmp/carscreen ] && printf 'Mise à jour installée\nActive au prochain démarrage de la voiture\n' > /tmp/carscreen/notify 2>/dev/null
# collecte des journaux : dossier sur la cle + collecteur pour la session en cours s'il ne tourne pas deja
mkdir -p "$D/carscreen_journaux"
# motif 'collect[.]sh' : ne se reconnait pas lui-meme dans la ligne de commande du grep
if ! grep -qs 'collect[.]sh' /proc/[0-9]*/cmdline; then setsid sh $C/collect.sh </dev/null >/dev/null 2>&1 & echo "collecte lancee pour ce trajet"; fi
echo "Securites : 2 demarrages sans confirmation de l'accueil -> accueil d'origine ; $C/disable -> coupe ;"
echo "            cle avec « desinstaller_permanent » -> retire tout."
echo "== NVM apres :"; df $N; ls -l $B $C
sync
