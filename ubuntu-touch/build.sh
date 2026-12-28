#!/bin/bash
# Builds XCSoar for the click package. Clickable runs this script and sets ROOT, BUILD_DIR, INSTALL_DIR,
# ARCH_TRIPLET and NUM_PROCS.
set -ex

HERE=$ROOT/ubuntu-touch
FONTS=/usr/share/fonts/truetype/dejavu

# The SDL2 of the Clickable image has no usable sdl2.pc
mkdir -p "$BUILD_DIR/pkgconfig"
cp "$HERE/sdl2.pc" "$BUILD_DIR/pkgconfig/"
export PKG_CONFIG_LIBDIR=$BUILD_DIR/pkgconfig:/usr/lib/$ARCH_TRIPLET/pkgconfig:/usr/share/pkgconfig

# SDL plays the sound through PulseAudio: the AppArmor profile blocks ALSA.
# GEOTIFF=n: libgeotiff needs PROJ and its database (about 10 MB).
MAKE_ARGS=(TARGET=UNIX TARGET_OUTPUT_DIR="output/$ARCH_TRIPLET"
    TCPREFIX="$ARCH_TRIPLET-" HOST_TRIPLET="$ARCH_TRIPLET"
    DEBUG=n ENABLE_SDL=y ENABLE_ALSA=n GEOTIFF=n)
make -C "$ROOT" -j"$NUM_PROCS" "${MAKE_ARGS[@]}" all mo
# Not in the build: make exports DESTDIR, and the CMake install of ZXing would use it.
make -C "$ROOT" "${MAKE_ARGS[@]}" DESTDIR="$INSTALL_DIR" install-mo

install -D -m 0755 "$ROOT/output/$ARCH_TRIPLET/bin/xcsoar" "$INSTALL_DIR/bin/xcsoar"
"$ARCH_TRIPLET-gcc" -O2 -Wall -DARCH_TRIPLET="\"$ARCH_TRIPLET\"" "$HERE/launcher.c" -o "$INSTALL_DIR/bin/launcher"
"$ARCH_TRIPLET-g++" -O2 -Wall -fPIC "$HERE/gps-helper.cpp" -o "$INSTALL_DIR/bin/gps-helper" \
    $(pkg-config --cflags --libs Qt5Positioning Qt5Network)

install -d "$INSTALL_DIR/usr/share/fonts/truetype/dejavu"
install -m 0644 "$FONTS"/DejaVuSansCondensed*.ttf "$FONTS/DejaVuSansMono.ttf" \
    "$INSTALL_DIR/usr/share/fonts/truetype/dejavu/"

install -m 0644 "$ROOT/Data/graphics/logo.svg" "$INSTALL_DIR/xcsoar.svg"
install -m 0644 "$HERE/xcsoar.desktop" "$HERE/xcsoar.apparmor" "$INSTALL_DIR/"
sed "s/@VERSION@/$(cat "$ROOT/VERSION.txt")/" "$HERE/manifest.json.in" > "$INSTALL_DIR/manifest.json" #"
