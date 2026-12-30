#!/usr/bin/env bash
set -euo pipefail
IFS=$'\n\t'

REPO="Praveensenpai/fourth-beacon"
INSTALL_DIR="${XDG_DATA_HOME:-$HOME/.local/share}/fourth-beacon-app"
BIN_DIR="$HOME/.local/bin"
TMP_DIR="$(mktemp -d)"
trap 'rm -rf "$TMP_DIR"' EXIT

ARCHIVE="fourth-beacon-x86_64-linux.tar.gz"
URL="https://github.com/${REPO}/releases/latest/download/${ARCHIVE}"

echo "Downloading latest release of fourth-beacon..."
curl -fsSL "$URL" -o "$TMP_DIR/$ARCHIVE"

mkdir -p "$INSTALL_DIR" "$BIN_DIR"
rm -rf "$INSTALL_DIR"/*
tar -xzf "$TMP_DIR/$ARCHIVE" -C "$INSTALL_DIR"
chmod +x "$INSTALL_DIR/fourth-beacon"
ln -sf "$INSTALL_DIR/fourth-beacon" "$BIN_DIR/fourth-beacon"

echo "Installed to $INSTALL_DIR"
echo "Run: fourth-beacon"
