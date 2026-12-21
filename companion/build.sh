#!/bin/bash
# Builds the plugins, the app and build-vita/ReturnToLauncher.vpk.
# vita-pack-vpk cannot take paths with spaces, so it runs inside the
# staging folder with relative paths.
set -e
cd "$(dirname "$0")"
export PATH="$VITASDK/bin:$PATH"
V=$(head -n 1 ../VERSION)
# the Vita's APP_VER is XX.YY: 1.2.3 -> 01.23, so minor and patch stay 0-9
if [[ ! "$V" =~ ^([0-9]+)\.([0-9])\.([0-9])$ ]]; then
  echo "VERSION must be MAJOR.MINOR.PATCH with minor and patch 0-9, not '$V'" >&2
  exit 1
fi
SFO_VER=$(printf '%02d.%s%s' "${BASH_REMATCH[1]}" "${BASH_REMATCH[2]}" "${BASH_REMATCH[3]}")
make -C ../hide-livearea >/dev/null
make -C ../plugin >/dev/null
cmake -S . -B build-vita >/dev/null
make -C build-vita
S=build-vita/stage
rm -rf "$S"
mkdir -p "$S/sce_sys/livearea/contents"
cp build-vita/eboot.bin "$S/eboot.bin"
cp ../plugin/build/return-to-launcher.suprx "$S/return-to-launcher.suprx"
cp ../hide-livearea/build/return-to-launcher-hide-livearea.skprx "$S/return-to-launcher-hide-livearea.skprx"
cp sce_sys/icon0.png "$S/sce_sys/"
cp preview_game.png "$S/"
cp sce_sys/livearea/contents/* "$S/sce_sys/livearea/contents/"
ARGS=()
for f in ../themes/*/*; do # the example themes
  f=${f#../}
  mkdir -p "$S/$(dirname "$f")"
  cp "../$f" "$S/$f"
  ARGS+=(-a "$f=$f")
done
cd "$S"
vita-mksfoex -s TITLE_ID=RTLCONFIG -s APP_VER=$SFO_VER "Return to Launcher" sce_sys/param.sfo
rm -f ../ReturnToLauncher.vpk
vita-pack-vpk -s sce_sys/param.sfo -b eboot.bin \
  -a return-to-launcher.suprx=return-to-launcher.suprx \
  -a return-to-launcher-hide-livearea.skprx=return-to-launcher-hide-livearea.skprx \
  -a preview_game.png=preview_game.png \
  -a sce_sys/icon0.png=sce_sys/icon0.png \
  -a sce_sys/livearea/contents/bg.png=sce_sys/livearea/contents/bg.png \
  -a sce_sys/livearea/contents/startup.png=sce_sys/livearea/contents/startup.png \
  -a sce_sys/livearea/contents/template.xml=sce_sys/livearea/contents/template.xml \
  "${ARGS[@]}" ../ReturnToLauncher.vpk
echo "built build-vita/ReturnToLauncher.vpk ($V, APP_VER $SFO_VER)"
