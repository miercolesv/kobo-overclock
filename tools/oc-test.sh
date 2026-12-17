#!/bin/sh
# Supervised overclock trial for one N365 on 4.46.23852. Writes nothing to storage.
# Loads /tmp/clara_oc.ko for about a minute under a checksum workload, then unloads it.
# If the reader freezes, hold the power button until it switches off. A reboot is stock.
# Usage over SSH: sh -s -- KHZ SHA256_OF_KO < tools/oc-test.sh
set -eu
p=/sys/devices/system/cpu/cpufreq/policy0
z=/sys/class/thermal/thermal_zone0
pll=/sys/kernel/debug/clk/armpll/clk_rate
ko=/tmp/clara_oc.ko
# Touch boost pins the policy to 1 GHz on every touch, which ends the overclock.
tb=/proc/perfmgr/tchbst/kernel/tb_enable
win=10
# Any whole MHz from 1050000 to 1400000 kHz. The PLL must land within 50 kHz.
case "${1:-}" in
    1[0-4][0-9][0-9]000) khz=$1;;
    *) khz=0;;
esac
[ "$khz" -ge 1050000 ] && [ "$khz" -le 1400000 ] ||
    { echo 'Choose a kHz value from 1050000 to 1400000 in 1000 steps' >&2; exit 2; }
near() { awk -v a="$1" -v b="$khz" 'BEGIN { d = a - b * 1000; exit !(d < 50000 && d > -50000) }'; }
[ "$(uname -m)" = armv7l ] && [ -r /mnt/onboard/.kobo/version ] &&
    [ "$(cut -d, -f3 /mnt/onboard/.kobo/version)" = 4.46.23852 ] &&
    case "$(uname -v)" in *e5649aba8-20251107T154948*) true;; *) false;; esac &&
    [ "$(cat "$p/scaling_driver")" = mtk-cpufreq ] &&
    [ "$(cat "$p/scaling_max_freq")" = 1000000 ] &&
    [ "$(cat "$z/type")" = mtktscpu ] && [ -r "$pll" ] ||
    { echo 'Unexpected device, kernel or CPU policy' >&2; exit 1; }
for c in sha256sum md5sum dd insmod rmmod date; do
    command -v "$c" >/dev/null || { echo "Missing $c on the reader" >&2; exit 1; }
done
[ "$(sha256sum "$ko" | cut -d' ' -f1)" = "${2:-}" ] || { echo 'Module checksum differs' >&2; exit 1; }
! grep -q '^clara_oc ' /proc/modules || { echo 'clara_oc already loaded' >&2; exit 1; }
governor="$p/scaling_governor"
old=$(cat "$governor")
old_tb=
[ -w "$tb" ] && old_tb=$(cat "$tb")
loaded=
cleanup() {
    trap - EXIT HUP INT TERM
    if [ -n "$loaded" ]; then rmmod clara_oc || echo 'rmmod failed. Reboot to restore stock.' >&2; fi
    echo "$old" > "$governor"
    if [ -n "$old_tb" ]; then echo "$old_tb" > "$tb"; fi
    echo "Touch boost $(cat "$tb" 2>/dev/null || echo absent)" >&2
    echo "Governor $(cat "$governor"), policy $(cat "$p/scaling_cur_freq") kHz, PLL $(cat "$pll") Hz" >&2
}
temp() {
    t=$(cat "$z/temp")
    case "$t" in ''|*[!0-9]*) echo bad;; *) [ "$t" -lt 55000 ] && echo "$t" || echo hot;; esac
}
work() { dd if=/dev/zero bs=65536 count=256 2>/dev/null | md5sum | cut -d' ' -f1; }
# Checked workload rounds completed in $win seconds, or a reason to stop.
rounds() {
    n=0
    end=$(($(date +%s) + win))
    while [ "$(date +%s)" -lt "$end" ]; do
        [ "$(work)" = "$ref" ] || { echo mismatch; return; }
        case "$(temp)" in hot|bad) echo hot; return;; esac
        n=$((n + 1))
    done
    echo "$n"
}
# Kernel log of whatever ended the overclock: the module's trace=1 call stacks.
why() {
    dmesg 2>/dev/null | awk '/clara_oc: [0-9]+ kHz at/ { on = 1; p = 0; n = 0 }
        on && /clara_oc: (leaving|policy update)/ { p = 1 }
        p && n < 80 { print; n++ }' || true
}
stop_if() {
    case "$1" in
        mismatch) echo 'Checksum mismatch: computation errors at this speed' >&2; exit 1;;
        hot) echo 'Stopped at the 55 C trial limit' >&2; exit 1;;
    esac
}
case "$(temp)" in hot|bad) echo 'CPU too warm or unreadable to start' >&2; exit 1;; esac
trap cleanup EXIT
trap 'exit 1' HUP INT TERM
sync
if [ -n "$old_tb" ]; then echo 0 > "$tb"; fi
echo userspace > "$governor"
echo 1000000 > "$p/scaling_setspeed"
ref=$(work)
base=$(rounds)
stop_if "$base"
echo "Stock 1000000 kHz: $base rounds in $win s, PLL $(cat "$pll") Hz"
sync
insmod "$ko" khz="$khz" trace=1
loaded=1
got=$(cat "$pll")
near "$got" || { echo "PLL at $got Hz, not $khz kHz: the clock did not change" >&2; dmesg | grep -E 'clara_oc|cpu0' | tail -5 >&2 || true; exit 1; }
echo 'sample,policy_kHz,pll_Hz,millidegrees_C,rounds'
n=1
while [ "$n" -le 6 ]; do
    r=$(rounds)
    stop_if "$r"
    cur=$(cat "$p/scaling_cur_freq")
    got=$(cat "$pll")
    echo "$n,$cur,$got,$(temp),$r"
    [ "$cur" = "$khz" ] || { echo 'A policy update ended the overclock' >&2; why; exit 0; }
    near "$got" || { echo "PLL left $khz kHz without a policy update" >&2; exit 1; }
    n=$((n + 1))
done
echo "Passed: $khz kHz for $((6 * win)) s with matching checksums"
