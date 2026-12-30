#!/usr/bin/env bash
set -euo pipefail
IFS=$'\n\t'

REPO="Praveensenpai/gitou"
DATA_HOME="${XDG_DATA_HOME:-$HOME/.local/share}"
INSTALL_DIR="${DATA_HOME}/gitou-app"
BIN_DIR="$HOME/.local/bin"
APPS_DIR="${DATA_HOME}/applications"
ICON_DIR="${DATA_HOME}/icons/hicolor/scalable/apps"
TMP_DIR="$(mktemp -d)"
trap 'rm -rf "$TMP_DIR"' EXIT

ARCHIVE="gitou-x86_64-linux.tar.gz"
URL="https://github.com/${REPO}/releases/latest/download/${ARCHIVE}"
ICON_URL="https://raw.githubusercontent.com/${REPO}/main/assets/icon.svg"

echo "Downloading latest release of gitou..."
curl -fsSL "$URL" -o "$TMP_DIR/$ARCHIVE"

mkdir -p "$INSTALL_DIR" "$BIN_DIR" "$APPS_DIR" "$ICON_DIR"
rm -rf "${INSTALL_DIR:?}"/*
tar -xzf "$TMP_DIR/$ARCHIVE" -C "$INSTALL_DIR"
chmod +x "$INSTALL_DIR/gitou"
ln -sf "$INSTALL_DIR/gitou" "$BIN_DIR/gitou"

# Install app icon (bundled asset first, fallback to raw GitHub asset)
if [[ -f "$INSTALL_DIR/assets/icon.svg" ]]; then
  cp "$INSTALL_DIR/assets/icon.svg" "$ICON_DIR/gitou.svg"
else
  curl -fsSL "$ICON_URL" -o "$ICON_DIR/gitou.svg" || true
fi

# Install desktop launcher entry
DESKTOP_FILE="$APPS_DIR/gitou.desktop"
cat << EOF > "$DESKTOP_FILE"
[Desktop Entry]
Type=Application
Name=Gitou (偽灯)
GenericName=Visual Novel
Comment=Japanese-voiced coastal lighthouse mystery visual novel
Exec=${INSTALL_DIR}/gitou
Path=${INSTALL_DIR}
Icon=gitou
Terminal=false
Categories=Game;AdventureGame;
StartupNotify=true
EOF
chmod +x "$DESKTOP_FILE"

if [[ -d "$HOME/Desktop" ]]; then
  cp "$DESKTOP_FILE" "$HOME/Desktop/gitou.desktop"
  chmod +x "$HOME/Desktop/gitou.desktop"
fi

if command -v update-desktop-database >/dev/null 2>&1; then
  update-desktop-database "$APPS_DIR" >/dev/null 2>&1 || true
fi
if command -v gtk-update-icon-cache >/dev/null 2>&1; then
  gtk-update-icon-cache -f -t "${DATA_HOME}/icons/hicolor" >/dev/null 2>&1 || true
fi

echo "Installed to $INSTALL_DIR"
echo "Added to your app launcher as 'Gitou (偽灯)' (no terminal needed)."
