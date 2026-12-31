#!/usr/bin/env bash
set -euo pipefail
IFS=$'\n\t'

DATA_HOME="${XDG_DATA_HOME:-$HOME/.local/share}"
INSTALL_DIR="${DATA_HOME}/gitou-app"
BIN_LINK="$HOME/.local/bin/gitou"
DESKTOP_FILE="${DATA_HOME}/applications/gitou.desktop"
HOME_DESKTOP_FILE="$HOME/Desktop/gitou.desktop"
ICON_FILE="${DATA_HOME}/icons/hicolor/scalable/apps/gitou.svg"
SAVE_DIR="${DATA_HOME}/gitou"

purge=false
for arg in "$@"; do
  case "$arg" in
    --purge) purge=true ;;
    -h|--help)
      echo "Usage: uninstall.sh [--purge]"
      echo "  --purge  Also remove saved games and settings (${SAVE_DIR})"
      exit 0
      ;;
    *)
      echo "Unknown option: $arg" >&2
      exit 2
      ;;
  esac
done

rm -rf "$INSTALL_DIR"
rm -f "$BIN_LINK" "$DESKTOP_FILE" "$HOME_DESKTOP_FILE" "$ICON_FILE"

if [[ "$purge" == "true" ]]; then
  rm -rf "$SAVE_DIR"
  echo "Removed app files, launcher entry, icon, and saved data."
else
  echo "Removed app files, launcher entry, and icon."
  if [[ -d "$SAVE_DIR" ]]; then
    echo "Saved data kept at ${SAVE_DIR} (re-run with --purge to remove)."
  fi
fi

if command -v update-desktop-database >/dev/null 2>&1; then
  update-desktop-database "${DATA_HOME}/applications" >/dev/null 2>&1 || true
fi
if command -v gtk-update-icon-cache >/dev/null 2>&1; then
  gtk-update-icon-cache -f -t "${DATA_HOME}/icons/hicolor" >/dev/null 2>&1 || true
fi
