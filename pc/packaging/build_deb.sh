#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PC_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"
PKG_NAME="driftless-pc"
VERSION="1.4.0"
ARCH="$(dpkg --print-architecture)"
OUT_DIR="$PC_DIR/dist"
STAGE="$OUT_DIR/${PKG_NAME}_${VERSION}_${ARCH}"

rm -rf "$STAGE"
mkdir -p \
  "$STAGE/DEBIAN" \
  "$STAGE/usr/bin" \
  "$STAGE/usr/share/applications" \
  "$STAGE/usr/share/icons/hicolor/scalable/apps" \
  "$STAGE/usr/lib/systemd/user"

cmake -S "$PC_DIR" -B "$PC_DIR/build" -DCMAKE_BUILD_TYPE=Release
cmake --build "$PC_DIR/build" -j"$(nproc)"

install -m 0755 "$PC_DIR/build/driftless-pc" "$STAGE/usr/bin/driftless-pc"
strip --strip-unneeded "$STAGE/usr/bin/driftless-pc"
install -m 0755 "$PC_DIR/src/tray_ui.py" "$STAGE/usr/bin/driftless-tray"
install -m 0644 "$PC_DIR/packaging/driftless.desktop" "$STAGE/usr/share/applications/driftless.desktop"
install -m 0644 "$PC_DIR/packaging/driftless.svg" "$STAGE/usr/share/icons/hicolor/scalable/apps/driftless.svg"

sed 's|%h/Projects/free-sound/pc/build/driftless-pc|/usr/bin/driftless-pc|g' \
  "$PC_DIR/packaging/driftless-pc.service" > "$STAGE/usr/lib/systemd/user/driftless-pc.service"
chmod 0644 "$STAGE/usr/lib/systemd/user/driftless-pc.service"

INSTALLED_KB="$(du -sk "$STAGE/usr" | awk '{print $1}')"

cat > "$STAGE/DEBIAN/control" <<EOF
Package: ${PKG_NAME}
Version: ${VERSION}
Section: sound
Priority: optional
Architecture: ${ARCH}
Installed-Size: ${INSTALLED_KB}
Depends: libc6 (>= 2.34), libstdc++6, libpulse0, pulseaudio-utils, python3, python3-gi, gir1.2-gtk-3.0, gir1.2-ayatanaappindicator3-0.1, gir1.2-notify-0.7, python3-qrcode, python3-pil
Recommends: pipewire-pulse | pulseaudio
Maintainer: Driftless Contributors <driftless@localhost>
Description: Zero-lag Wi-Fi and Tailscale PC-to-Android audio bridge
 Stream Ubuntu/Debian desktop audio over Wi-Fi or Tailscale to an Android
 phone so it plays through connected Bluetooth or BLE headphones with a
 strict Drop-Over-Delay policy. Includes both the driftless-pc CLI daemon
 and the driftless-tray GTK system tray companion.
EOF

cat > "$STAGE/DEBIAN/postinst" <<'EOF'
#!/bin/sh
set -e
if command -v update-desktop-database >/dev/null 2>&1; then
    update-desktop-database -q /usr/share/applications || true
fi
if command -v gtk-update-icon-cache >/dev/null 2>&1; then
    gtk-update-icon-cache -q -t -f /usr/share/icons/hicolor || true
fi
EOF
chmod 0755 "$STAGE/DEBIAN/postinst"

DEB_PATH="$OUT_DIR/${PKG_NAME}_${VERSION}_${ARCH}.deb"
dpkg-deb --build --root-owner-group "$STAGE" "$DEB_PATH"
echo "Built Debian package: $DEB_PATH"
