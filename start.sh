#!/usr/bin/env bash
# CurseStone launcher for Linux and Termux (Android).
cd "$(dirname "$0")" || exit 1

# Permissions first.
chmod +x "$0" ./CurseStone 2>/dev/null

# F15 monolithic: the Linux/Android archives ship ONE binary — the whole
# core is linked inside CurseStone, and plugins in plugins/ resolve their
# SDK symbols against the executable at dlopen time. This script
# deliberately NEVER looks for libcursestone-sdk:
#   - monolithic archives have no such library at all;
#   - CURSESTONE_MONOLITHIC=OFF builds (custom distributions) place it
#     next to the binary, where the dynamic loader finds it through its
#     $ORIGIN RUNPATH on its own.
# The script must stay correct for both layouts without second-guessing
# either.

BIN="./CurseStone"

if [ ! -f "$BIN" ]; then
  echo "[start] CurseStone binary not found in this folder"
  exit 1
fi

# Restart automatically after a crash; stop on a clean exit.
while true; do
  "$BIN" "$@"
  code=$?
  [ "$code" -eq 0 ] && break
  echo "[start] Server exited with code $code, restarting in 5s (Ctrl+C to cancel)..."
  sleep 5
done
