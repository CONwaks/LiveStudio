#!/bin/bash
# Builds LiveStudio on Ubuntu and makes an installable package. It is installed in /opt/livestudio with its own name,
# so it can stand next to OBS Studio. Run it in a folder with the source code:
#
#   build-aux/live-studio/package-linux.sh tools      once, installs what is needed to build (asks for your password)
#   LIVE_ACCOUNT_URL=https://YOUR-SITE LIVE_ACCOUNT_KEY=<text of https://YOUR-SITE/api/key> \
#     build-aux/live-studio/package-linux.sh <output folder>
#
# The browser source is left out: it needs a separate download of Chromium. So is libfdk-aac, whose licence does not
# allow it to be distributed with a GPL program.
set -euo pipefail
cd "$(dirname "$0")/../.."
root=$PWD build=$PWD/build_linux
version=${VERSION:-33.0.3}

if [ "${1:-}" = tools ]; then
  sudo apt-get update
  sudo apt-get install -y --no-install-recommends build-essential cmake ninja-build git pkg-config \
    extra-cmake-modules lsb-release libglib2.0-dev libcurl4-openssl-dev libavcodec-dev libavdevice-dev \
    libavfilter-dev libavformat-dev libavutil-dev libswresample-dev libswscale-dev libjansson-dev libx11-xcb-dev \
    libgles2-mesa-dev libwayland-dev libpipewire-0.3-dev libpulse-dev libx264-dev libmbedtls-dev libgl1-mesa-dev \
    uthash-dev libsimde-dev libluajit-5.1-dev python3-dev libx11-dev libxcb-randr0-dev libxcb-shm0-dev \
    libxcb-xinerama0-dev libxcb-composite0-dev libxinerama-dev libxcb1-dev libxcb-xfixes0-dev swig libxss-dev \
    libglvnd-dev libxkbcommon-dev libasound2-dev libfontconfig-dev libfreetype-dev libjack-jackd2-dev libsndio-dev \
    libspeexdsp-dev libudev-dev libv4l-dev libva-dev libvlc-dev libpci-dev libdrm-dev nlohmann-json3-dev \
    libwebsocketpp-dev libasio-dev libqrcodegencpp-dev libffmpeg-nvenc-dev librist-dev libsrt-openssl-dev \
    qt6-base-dev libqt6svg6-dev qt6-base-private-dev libvpl-dev libvpl2
  exit
fi
out=$(realpath "${1:?Give a folder for the package}")

# Neither the name of this computer's user nor its folders belong in the program.
hide="-ffile-prefix-map=$root=."
cmake --preset ubuntu -B "$build" -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_INSTALL_PREFIX=/opt/livestudio \
  -DENABLE_RELOCATABLE=ON -DENABLE_BROWSER=OFF -DOBS_VERSION_OVERRIDE="$version" \
  -DCMAKE_C_FLAGS="$hide" -DCMAKE_CXX_FLAGS="$hide" \
  -DLIVE_ACCOUNT_URL="${LIVE_ACCOUNT_URL:-}" -DLIVE_ACCOUNT_KEY="${LIVE_ACCOUNT_KEY:-}"
cmake --build "$build" --parallel "${JOBS:-$(nproc)}"

stage=$build/package
rm -rf "$stage" "$build/debian"
DESTDIR=$stage cmake --install "$build" --strip > "$build/install.log"
app=$stage/opt/livestudio
[ -s "$app/share/obs/obs-studio/models/ggml-small.en-q5_1.bin" ] || { echo "The speech models are missing" >&2; exit 1; }
rm -rf "$app/include" "$app/lib/"*/cmake "$app/lib/"*/pkgconfig "$app/share/applications" "$app/share/metainfo"
# The script bindings still name the folder. The replacement has the same length, or the files would break.
grep -rlaF "$root" "$app" | while read -r binary; do
  FROM=$root TO=$(printf '%s' "$root" | tr -c / x) perl -0pi -e 's/\Q$ENV{FROM}\E/$ENV{TO}/g' "$binary"
done
mkdir -p "$stage/usr/bin" "$stage/usr/share/applications" "$stage/usr/share/doc/livestudio" "$stage/DEBIAN" "$build/debian"
mv "$app/share/icons" "$stage/usr/share/icons"
find "$stage/usr/share/icons" -name 'com.obsproject.Studio.*' | while read -r icon; do
  mv "$icon" "$(dirname "$icon")/livestudio.${icon##*.}"
done
ln -s /opt/livestudio/bin/obs "$stage/usr/bin/livestudio"
cp build-aux/live-studio/livestudio.desktop "$stage/usr/share/applications/"
cat frontend/data/license/THIRD-PARTY.txt COPYING > "$stage/usr/share/doc/livestudio/copyright"

# Which Ubuntu packages the program needs, read from the program itself.
printf 'Source: livestudio\nPackage: livestudio\nArchitecture: any\n' > "$build/debian/control"
libraries=$(cd "$build" && find "$stage" -type f \( -name '*.so*' -o -path '*/bin/*' \) -print0 |
  xargs -0 dpkg-shlibdeps -O --ignore-missing-info -l"$(echo "$app"/lib/*-linux-gnu)" 2> "$build/shlibdeps.log" |
  sed -n 's/^shlibs:Depends=//p')
[ -n "$libraries" ] || { cat "$build/shlibdeps.log" >&2; exit 1; }
# The date makes every package newer than the one before, or Ubuntu would not install an update.
cat > "$stage/DEBIAN/control" <<END
Package: livestudio
Version: $version+$(date -u +%Y%m%d.%H%M)
Architecture: $(dpkg --print-architecture)
Maintainer: ConsoftRix Ltd <noreply@livestudio.invalid>
Installed-Size: $(du -sk "$stage" | cut -f1)
Depends: $libraries, qt6-svg-plugins
Recommends: qt6-wayland, poppler-utils
Suggests: libreoffice-impress
Section: video
Priority: optional
Description: Live production for churches
 Scenes, streaming, Bible verses, songs, slides and a service timer in one
 program. Based on OBS Studio, and not made or endorsed by the OBS Project.
END
find "$stage" -type d -exec chmod 755 {} +
. /etc/os-release
file=LiveStudio-$version-linux-ubuntu$VERSION_ID-$(dpkg --print-architecture).deb
# Most of the size is speech models, which hardly get smaller.
dpkg-deb --root-owner-group -Zzstd -z6 --build "$stage" "$out/${file%.deb}.part.deb"
mv "$out/${file%.deb}.part.deb" "$out/$file"
(cd "$out" && sha256sum "$file" > "$file.sha256")
ls -la "$out/$file"
