#!/bin/sh
set -eu
arch=$1
strip=$2
version=0.2.1
stage=build/package
rm -rf "$stage"
make DESTDIR="$PWD/$stage" install
"$strip" --strip-unneeded "$stage/usr/bin/kaarne" "$stage/usr/bin/kaarne-keyboard" "$stage/usr/bin/kaarne-file-picker" "$stage/usr/libexec/kaarne/desktop" "$stage/usr/libexec/kaarne/wifi" "$stage/usr/libexec/kaarne/settings-backend" "$stage/usr/libexec/kaarne/auth_kaarne" "$stage/usr/libexec/kaarne/saver_kaarne"
install -Dm644 LICENSE "$stage/usr/share/doc/kaarne/copyright"
mkdir -p "$stage/DEBIAN" dist
cat > "$stage/DEBIAN/control" <<EOF
Package: kaarne
Version: $version
Architecture: $arch
Maintainer: Kaarne Project <kaarne@users.noreply.github.com>
Depends: libc6, libcrypt1, libx11-6, libxext6, libxtst6, libxi6, libxkbcommon0, libatspi2.0-0t64, at-spi2-core, xkb-data, x11-xkb-utils, libxft2, libfontconfig1, libglib2.0-0t64, libgdk-pixbuf-2.0-0, librsvg2-common, shared-mime-info, fonts-dejavu-core
Recommends: openbox | matchbox-window-manager, libgdk-pixbuf2.0-bin, xsecurelock, brightnessctl, rfkill
Section: x11
Priority: optional
Description: Lightweight Linux desktop for electronic paper
 Native X11 shell, application catalog, panels and grayscale controls.
EOF
dpkg-deb --root-owner-group --build "$stage" "dist/kaarne_${version}_${arch}.deb"
dpkg-deb --info "dist/kaarne_${version}_${arch}.deb"
