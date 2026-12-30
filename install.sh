#!/usr/bin/env bash
set -euo pipefail
IFS=$'\n\t'

REPO="Praveensenpai/gitou"
INSTALL_DIR="${XDG_DATA_HOME:-$HOME/.local/share}/gitou-app"
BIN_DIR="$HOME/.local/bin"
TMP_DIR="$(mktemp -d)"
trap 'rm -rf "$TMP_DIR"' EXIT

ARCHIVE="gitou-x86_64-linux.tar.gz"
URL="https://github.com/${REPO}/releases/latest/download/${ARCHIVE}"

echo "Downloading latest release of gitou..."
curl -fsSL "$URL" -o "$TMP_DIR/$ARCHIVE"

mkdir -p "$INSTALL_DIR" "$BIN_DIR"
rm -rf "$INSTALL_DIR"/*
tar -xzf "$TMP_DIR/$ARCHIVE" -C "$INSTALL_DIR"
chmod +x "$INSTALL_DIR/gitou"
ln -sf "$INSTALL_DIR/gitou" "$BIN_DIR/gitou"

echo "Installed to $INSTALL_DIR"
echo "Run: gitou"
