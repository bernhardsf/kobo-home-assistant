#!/bin/sh
# Return from Kobo Home. A menu request only shows the native launcher.
set -eu
umask 077
cd /tmp/kobo-ha-open
stamp=$(awk 'NR==1 && $1>0 {printf "%.0f", $1*1000}' /proc/uptime)
[ -n "$stamp" ] && mkdir "open-$stamp"
