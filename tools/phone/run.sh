#!/usr/bin/env bash
# The test phone, from Git Bash:  bash tools/phone/run.sh <command>
#   install            the app and the game library package built here
#   data <folder>      copies game/ and the install disc's packages to /sdcard/AWEvolved
#   options [A=B ...]  the run's switches (options.txt); none empties the file
#   shot <file.png>    the screen
#   log                the runtime's log, from the app's folder
#   mem                the game process's memory
# The phone is shared: take d:/ports/PHONE_LOCK.txt first.
set -u
export MSYS_NO_PATHCONV=1
ADB="${ADB:-$LOCALAPPDATA/Android/Sdk/platform-tools/adb.exe}"
APP=com.androidevolved.aw
FILES=/sdcard/Android/data/$APP/files
HERE=$(cd "$(dirname "$0")/../.." && pwd -W 2>/dev/null || pwd)
case "${1:-}" in
install)
    "$ADB" install -r "$HERE/android/app/build/outputs/apk/awTu0/release/app-aw-tu0-release.apk"
    [ "${2:-}" = app ] || "$ADB" install -r "$HERE/android/game/build/outputs/apk/debug/game-debug.apk" ;;
data)
    "$ADB" shell mkdir -p /sdcard/AWEvolved/dlc
    "$ADB" push --sync "$2/game" /sdcard/AWEvolved/ | tail -1
    for package in 41560914051BF3C0 4156091407406280; do
        "$ADB" push --sync "$2/dlc/00000002/$package" /sdcard/AWEvolved/dlc/ | tail -1
    done ;;
options)
    shift; printf '%s\n' "$@" > "$HERE/out/options.txt"
    "$ADB" push "$HERE/out/options.txt" $FILES/options.txt ;;
shot) "$ADB" exec-out screencap -p > "$2" ;;
log) "$ADB" logcat -d -v time | grep -aE "MW2|libc|DEBUG|lowmemorykiller|ActivityManager.*$APP" ;;
mem) "$ADB" shell "dumpsys meminfo $APP:game | grep -E 'TOTAL|Native Heap|GL|Gfx|Unknown|EGL' ; grep -E 'MemAvail|SwapFree' /proc/meminfo" ;;
*) sed -n 2,11p "$0"; exit 1 ;;
esac
