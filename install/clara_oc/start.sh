#!/bin/sh
# Started in the background by KOReader's 2-clara-oc.lua patch. Loads clara_opp.ko once
# per boot when the file "enabled" exists here. Its content is the top speed in kHz.
# After three starts that did not reach ten minutes with the module loaded, it
# disables itself by renaming "enabled". Delete "enabled" to switch the overclock off.
d=/mnt/onboard/.adds/clara_oc
log() { echo "$(date '+%F %T') $*" >> "$d/log.txt"; }
[ -f "$d/enabled" ] || exit 0
grep -qE '^clara_(opp|oc) ' /proc/modules && exit 0
[ "$(cut -d, -f3 /mnt/onboard/.kobo/version)" = 4.46.23852 ] ||
    { log 'not loading: firmware is not 4.46.23852'; exit 0; }
khz=$(tr -dc 0-9 < "$d/enabled")
[ -n "$khz" ] || khz=1303000
strikes=$(tr -dc 0-9 < "$d/strikes" 2>/dev/null)
[ -n "$strikes" ] || strikes=0
if [ "$strikes" -ge 3 ]; then
    mv "$d/enabled" "$d/disabled-after-unfinished-starts"
    log 'disabled: three starts in a row did not reach ten minutes'
    sync
    exit 0
fi
echo $((strikes + 1)) > "$d/strikes"
sync
sleep 30
if out=$(insmod "$d/clara_opp.ko" khz="$khz" 2>&1); then
    log "loaded at $khz kHz"
else
    log "insmod failed: $out"
    exit 0
fi
sleep 600
echo 0 > "$d/strikes"
log 'ten minutes with the module loaded'
sync
