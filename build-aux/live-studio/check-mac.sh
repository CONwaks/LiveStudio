#!/bin/zsh
# Does LiveStudio start on this Mac, load everything and close again?
#   build-aux/live-studio/check-mac.sh LiveStudio.app folder-for-the-results
set -euo pipefail
app=${1:A}
out=${2:A}
settings="$HOME/Library/Application Support/live-studio"
if [[ -e $settings ]]; then
  echo "LiveStudio has settings on this Mac, so the start check is left out."
  exit 0
fi
# Every window needs the icon service of macOS. On some of GitHub's Macs it never answers, and every
# app with windows waits for it. So ask it first, without LiveStudio.
start=$SECONDS
if ! perl -e 'alarm 120; exec @ARGV' osascript -l JavaScript \
  -e 'ObjC.import("AppKit"); $.NSWorkspace.sharedWorkspace.iconForFileType("txt").size.width' > /dev/null; then
  echo "NOT CHECKED: the icon service of this Mac did not answer in $((SECONDS - start)) s, also without LiveStudio"
  exit 0
fi
echo "The icon service of this Mac answered after $((SECONDS - start)) s"
# As if the windows of the first start were already answered: they would wait for a click.
mkdir -p $settings
print '[General]\nMacOSPermissionsDialogLastShown=1' > $settings/global.ini
print '[General]\nFirstRun=true' > $settings/user.ini
problem=
$app/Contents/MacOS/LiveStudio --multi > $out/start.txt 2>&1 &
pid=$!
sleep 30
screencapture -x $out/screen.png || true
if kill -INT $pid 2>/dev/null; then
  for i in {1..60}; do kill -0 $pid 2>/dev/null || break; sleep 1; done
  echo "Asked to close, waited $i s"
else
  problem="LiveStudio closed by itself"
fi
if kill -0 $pid 2>/dev/null; then
  problem="LiveStudio did not close by itself"
  # Where it waits, and what is on the screen.
  sample $pid 2 -mayDie -file $out/stuck.txt > /dev/null 2>&1 || true
  screencapture -x $out/screen-stuck.png || true
  kill -9 $pid 2>/dev/null || true
fi
code=0
wait $pid || code=$?
echo "Ended with code $code"
sleep 5
cp $HOME/Library/Logs/DiagnosticReports/LiveStudio*(N) $out/ 2>/dev/null || true
cp -R $settings/logs $out/logs || true
grep -q "Number of memory leaks" $out/logs/*.txt || problem="${problem:-LiveStudio stopped before it had closed completely}"
rm -r $settings
if [[ -n $problem ]]; then
  echo $problem
  exit 1
fi
echo "PASSED: LiveStudio opened and closed completely on macOS $(sw_vers -productVersion), $(uname -m)"
