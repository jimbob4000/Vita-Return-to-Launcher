#!/bin/bash
# Builds a release into dist/: the VPK (app + plugins) and the plugins on
# their own for manual installs, at the version in VERSION.
# Runs the host tests first. Needs $VITASDK.
set -e
cd "$(dirname "$0")"
V=$(head -n 1 VERSION)
make -s -C plugin/test
make -s -C companion/test | tail -n 1
make -C plugin clean >/dev/null
make -C hide-livearea clean >/dev/null
companion/build.sh
rm -rf dist
mkdir dist
cp companion/build-vita/ReturnToLauncher.vpk "dist/ReturnToLauncher-$V.vpk"
cp plugin/build/return-to-launcher.suprx dist/return-to-launcher.suprx
cp hide-livearea/build/return-to-launcher-hide-livearea.skprx dist/return-to-launcher-hide-livearea.skprx
cp plugin/config.sample.txt dist/config.sample.txt
cp LICENSE THIRD_PARTY_NOTICES.md dist/
echo "dist/ ready for release v$V:"
ls -l dist
