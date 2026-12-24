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
# Without the website the app does not know the plans and leaves nothing out. The website offers only files named macos.
[[ ${LIVE_ACCOUNT_URL:-} == https://* ]] || name=LiveStudio-$version-test-mac-$arch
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

problem=
if [[ $arch == $(uname -m) ]]; then
  zsh $root/build-aux/live-studio/check-mac.sh $app $out || problem=yes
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
[[ -z $problem ]]
