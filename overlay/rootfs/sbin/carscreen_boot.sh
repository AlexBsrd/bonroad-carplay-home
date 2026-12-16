#!/bin/sh
# carscreen: apply the custom home stored on NVM (RAM overlay on /application).
# Safety: skipped after 2 boots where the home never confirmed it ran, or if $D/disable exists.
D=/media/flash/nvm/carscreen
[ -f $D/libx1home.so ] && [ ! -f $D/disable ] || exit 0
n=$(cat $D/bootfail 2>/dev/null || echo 0)
[ "$n" -ge 2 ] && exit 0
echo $((n + 1)) > $D/bootfail
U=/tmp/carscreen/up; mkdir -p $U/lib/activity/default /tmp/carscreen/wk
cp $D/libx1home.so $U/lib/activity/default/libhomelauncher.so
mount -t overlay -o lowerdir=/application,upperdir=$U,workdir=/tmp/carscreen/wk overlay /application
