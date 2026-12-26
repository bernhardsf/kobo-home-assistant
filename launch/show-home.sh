#!/bin/sh
# Return from Kobo Home. A menu request only shows the native launcher.
set -eu
umask 077
cd /tmp/vinea-open-v2
stamp=$(awk 'NR==1 && $1>0 {printf "%.0f", $1*1000}' /proc/uptime)
[ -n "$stamp" ] && mkdir "open-$stamp"
