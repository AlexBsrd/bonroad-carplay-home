#!/bin/sh
# carscreen dev access (started by init, class normal_start)
#   telnet <ip-of-the-screen> 23   -> root shell
#   ftp    <ip-of-the-screen> 21   -> read/write file transfer
# The screen's Wi-Fi access point (wlan0) is the usual way in.
LOG=/tmp/carscreen_dev.log
echo "carscreen_dev start $(date)" >> $LOG
/usr/sbin/telnetd -p 23 -l /bin/sh >> $LOG 2>&1
/usr/bin/tcpsvd -E 0.0.0.0 21 /usr/sbin/ftpd -w / >> $LOG 2>&1 &
