#!/bin/bash
set -eu
block=$1
out=$2
id=$(./window-id "$block Metal window")
test -n "$id"
screencapture -x -o -l"$id" "$out"
pid=$(pgrep -x "$(echo "$block" | tr A-Z a-z)-window")
osascript -e "tell application \"System Events\" to tell (first process whose unix id is $pid) to click (first button whose subrole is \"AXCloseButton\") of window 1"
