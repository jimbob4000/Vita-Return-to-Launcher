#!/bin/bash
# Builds a release into dist/: the VPK (app + plugin) and the plugin on its
# own for manual installs, both at the version in VERSION, with SHA-1 sums.
# Runs the host tests first. Needs $VITASDK.
set -e
cd "$(dirname "$0")"
V=$(head -n 1 VERSION)
make -s -C plugin/test
make -s -C companion/test | tail -n 1
make -C plugin clean >/dev/null
companion/build.sh
rm -rf dist
mkdir dist
cp companion/build-vita/ReturnToLauncher.vpk "dist/ReturnToLauncher-$V.vpk"
cp plugin/build/return-to-launcher.suprx dist/return-to-launcher.suprx
cp plugin/config.sample.txt dist/config.sample.txt
cp LICENSE THIRD_PARTY_NOTICES.md dist/
(cd dist && shasum ReturnToLauncher-$V.vpk return-to-launcher.suprx > SHA1SUMS.txt)
echo "dist/ ready for release v$V:"
ls -l dist
