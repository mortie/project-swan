#!/bin/sh

set -ex

cd "$(dirname "$0")"
TOP="$PWD"
PFX="$TOP/pfx"
OUT="$TOP/out"

rm -rf "$OUT"
mkdir -p "$OUT"

SWAN_VERSION="$1"
if [ -z "$SWAN_VERSION" ]; then
	SWAN_VERSION="$(git describe --tags --always --dirty)+git"
fi

mkdir -p build

echo
echo "Building SWAN..."
rm -rf build/swan
../../meson/meson.py setup \
	-Dprefix="$OUT" \
	-Dswan_cxx_path="./bin/clang++" \
	-Dbuildtype=release \
	-Ddebug=true \
	-Dswan_version="$SWAN_VERSION" \
	-Dffmpeg=disabled \
	build/swan \
	"../.."
cd build/swan
nice ninja
ninja install
cd "$TOP"

echo
echo "Copying over headers..."
cp -r "$PFX/include"/* "$OUT/include/"

echo
echo "Compiling core mod..."
(cd "$OUT" && ./bin/swan-build core.mod .)
echo >>"$OUT/core.mod/mod.toml" "locked = true"
rm -rf "$OUT/core.mod/.swanbuild/obj"
rm -rf "$OUT/core.mod/.swanbuild/proto"
rm -rf "$OUT/core.mod/.swanbuild/swan.h.pch"

echo
echo "Creating launch script..."
cat >"$OUT/launch.sh" <<'EOF'
#!/bin/sh
cd "$(dirname "$0")"
exec ./bin/swan-launcher
EOF
chmod +x "$OUT/launch.sh"

echo
echo "Creating install script..."
cp "$TOP/install.sh" "$OUT/install.sh"
chmod +x "$OUT/install.sh"

echo
echo "Creating swan-version.txt..."
echo "$SWAN_VERSION" >"$OUT/swan-version.txt"
