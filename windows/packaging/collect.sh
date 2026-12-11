#!/usr/bin/env bash
set -euo pipefail

STAGE_DIR="build/win-stage"
INPUT_EXES=(
  "build/win-rel/takt.exe"
  "build/win-rel/takt.com"
  "build/win-rel/takt-settings.exe"
)
GDBUS_EXE="/ucrt64/bin/gdbus.exe"

for exe in "${INPUT_EXES[@]}"; do
  if [[ ! -f "$exe" ]]; then
    echo "Error: missing input executable $exe" >&2
    exit 1
  fi
done

if [[ ! -f "$GDBUS_EXE" ]]; then
  echo "Error: missing $GDBUS_EXE" >&2
  exit 1
fi

rm -rf "$STAGE_DIR"
mkdir -p "$STAGE_DIR/bin"
mkdir -p "$STAGE_DIR/share/glib-2.0/schemas"
mkdir -p "$STAGE_DIR/share/icons"
mkdir -p "$STAGE_DIR/lib"
mkdir -p "$STAGE_DIR/share/takt/assets"
mkdir -p "$STAGE_DIR/share/takt/packs"
mkdir -p "$STAGE_DIR/etc/gtk-4.0"
# The settings window is designed dark-only and GTK on Windows defaults to the light theme.
cat > "$STAGE_DIR/etc/gtk-4.0/settings.ini" << 'EOF'
[Settings]
gtk-interface-color-scheme=dark
EOF

for exe in "${INPUT_EXES[@]}"; do
  cp "$exe" "$STAGE_DIR/bin/"
done
cp "$GDBUS_EXE" "$STAGE_DIR/bin/"

DLLS=$(ntldd -R "${INPUT_EXES[@]}" "$GDBUS_EXE" \
  | grep -i "ucrt64[/\\]bin" \
  | sed -e 's/.*=>[[:space:]]*//' -e 's/[[:space:]]*(.*//' \
  | sort -u \
  | cygpath -u -f -)

for dll in $DLLS; do
  if [[ -f "$dll" ]]; then
    cp "$dll" "$STAGE_DIR/bin/"
  fi
done

# Disable GWin32AppInfo's eager DllMain background registry watcher in libgio-2.0-0.dll
# so takt.exe and gdbus.exe do not leak ~410 HKCR Key handles on every shell/drive mount event.
if [[ -f "$STAGE_DIR/bin/libgio-2.0-0.dll" ]]; then
  python3 - "$STAGE_DIR/bin/libgio-2.0-0.dll" << 'PY'
import pathlib, sys
p = pathlib.Path(sys.argv[1])
data = p.read_bytes()
needle = bytes.fromhex("48890dd9b2160031c9e80a4e0500b801000000")
patched = bytes.fromhex("48890dd9b2160031c99090909090b801000000")
if needle in data:
    p.write_bytes(data.replace(needle, patched, 1))
PY
fi

cp /ucrt64/share/glib-2.0/schemas/gschemas.compiled "$STAGE_DIR/share/glib-2.0/schemas/"
cp -a /ucrt64/share/icons/hicolor "$STAGE_DIR/share/icons/"
cp -a /ucrt64/share/icons/Adwaita "$STAGE_DIR/share/icons/"
cp -a /ucrt64/lib/gdk-pixbuf-2.0 "$STAGE_DIR/lib/"

cp assets/*.wav "$STAGE_DIR/share/takt/assets/"

if [[ -d "build/win-packs" ]]; then
  cp -a build/win-packs/. "$STAGE_DIR/share/takt/packs/"
fi

echo "Staging complete: $STAGE_DIR"
