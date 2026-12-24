#!/bin/zsh
# Builds LiveStudio on a Mac with Xcode 26, starts it once as a check, and makes a .dmg:
#   build-aux/live-studio/package-mac.sh [arm64|x86_64] [folder for the result]
# LIVE_ACCOUNT_URL and LIVE_ACCOUNT_KEY connect it to the website, as on Windows.
# Without an Apple Developer ID the app is signed only for the computer itself, and
# customers have to allow it under System Settings, Privacy & Security.
set -euo pipefail
root=${0:A:h:h:h}
arch=${1:-$(uname -m)}
out=${2:-$root/build_macos/out}
config=RelWithDebInfo
version=33.0.3
name=LiveStudio-$version-macos-$arch
mkdir -p $out
out=${out:A}
cd $root
export CODESIGN_IDENT=${CODESIGN_IDENT:--} CODESIGN_TEAM=${CODESIGN_TEAM:-}

# The updater and the virtual camera would use the addresses and signatures of OBS.
# OBS takes the version from a git tag, which a copy of the source code does not have.
cmake --preset macos -DCMAKE_OSX_ARCHITECTURES=$arch -DOBS_VERSION_OVERRIDE=$version \
  -DSPARKLE_APPCAST_URL= -DSPARKLE_PUBLIC_KEY= \
  -DENABLE_VIRTUALCAM=OFF -DVIRTUALCAM_DEVICE_UUID= -DVIRTUALCAM_SOURCE_UUID= -DVIRTUALCAM_SINK_UUID= \
  -DLIVE_ACCOUNT_URL=${LIVE_ACCOUNT_URL:-} -DLIVE_ACCOUNT_KEY=${LIVE_ACCOUNT_KEY:-}
cd build_macos
if ! xcodebuild ONLY_ACTIVE_ARCH=NO -project obs-studio.xcodeproj -target obs-studio \
  -destination "generic/platform=macOS,name=Any Mac" -configuration $config \
  -parallelizeTargets -hideShellScriptEnvironment -IDEBuildingContinueBuildingAfterErrors=YES build > $out/build.log 2>&1; then
  grep -E "error:|Undefined symbols|ld: |BUILD FAILED" -A2 $out/build.log | awk '!seen[$0]++' | head -200
  exit 1
fi
app=$PWD/frontend/$config/LiveStudio.app
codesign --verify --deep --strict $app || codesign --force --deep --sign - $app

# Does it start, load everything and close again?
problem=
if [[ $arch == $(uname -m) ]]; then
  settings="$HOME/Library/Application Support/live-studio"
  if [[ -e $settings ]]; then
    echo "LiveStudio has settings on this Mac, so the start check is left out."
  else
    # Every window needs the icon service of macOS. On a new computer it can be slow, or never answer,
    # and then LiveStudio waits for it. So ask it first, without LiveStudio.
    icons=$SECONDS
    perl -e 'alarm 240; exec @ARGV' osascript -l JavaScript \
      -e 'ObjC.import("AppKit"); $.NSWorkspace.sharedWorkspace.iconForFileType("txt").size.width' \
      && echo "The icon service of this Mac answered after $((SECONDS - icons)) s" \
      || echo "The icon service of this Mac did not answer in $((SECONDS - icons)) s, also without LiveStudio"
    # As if the windows of the first start were already answered: they would wait for a click.
    mkdir -p $settings
    print '[General]\nMacOSPermissionsDialogLastShown=1' > $settings/global.ini
    print '[General]\nFirstRun=true' > $settings/user.ini
    $app/Contents/MacOS/LiveStudio --multi > $out/start.txt 2>&1 &
    pid=$!
    sleep 30
    screencapture -x $out/screen.png || true
    kill -0 $pid || { tail -50 $out/start.txt; echo "LiveStudio closed by itself"; exit 1; }
    kill -INT $pid
    for i in {1..90}; do kill -0 $pid 2>/dev/null || break; sleep 1; done
    if kill -0 $pid 2>/dev/null; then
      problem="LiveStudio did not close by itself"
      # Where it waits, and what is on the screen.
      sample $pid 2 -mayDie -file $out/stuck.txt > /dev/null 2>&1 || true
      screencapture -x $out/screen-stuck.png || true
      kill -9 $pid 2>/dev/null || true
    fi
    echo "Asked to close, waited $i s"
    code=0
    wait $pid || code=$?
    echo "Ended with code $code"
    sleep 5
    cp $HOME/Library/Logs/DiagnosticReports/LiveStudio*(N) $out/ 2>/dev/null || true
    cp -R $settings/logs $out/logs || true
    [[ -s $out/screen.png ]] || echo "No picture of the screen"
    grep -q "Number of memory leaks" $out/logs/*.txt || problem="${problem:-LiveStudio stopped before it had closed completely}"
    rm -r $settings
  fi
fi

stage=$(mktemp -d)
ditto $app $stage/LiveStudio.app
ln -s /Applications $stage/Applications
cp COPYING $stage/COPYING.txt 2>/dev/null || cp $root/COPYING $stage/COPYING.txt
hdiutil create -volname LiveStudio -srcfolder $stage -ov -format UDZO $out/$name.dmg > /dev/null
rm -r $stage
cd $out
shasum -a 256 $name.dmg > $name.dmg.sha256
ls -la $out
if [[ -n $problem ]]; then
  echo $problem
  exit 1
fi
