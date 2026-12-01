#!/bin/bash
# Installs the built Liberty Pro Max with its game-logo icon and FusionFix 5.1.2 data.
# After an update: cd ~/Games/liberty-pro-max && git pull && ./install.sh && ~/Games/tools/install-app.sh
set -euo pipefail
repo=~/Games/liberty-pro-max
app="/Applications/Liberty Pro Max.app"

rm -rf "$app"
ditto "$repo/out/build/release/Liberty Pro Max.app" "$app"
# The runtime's dylibs as built: the bundle's copies are refreshed only when
# the game binary relinks (a change to a dylib alone does not relink it).
cp -f "$repo"/out/build/release/x86recomp/*.dylib "$app/Contents/Frameworks/"
mkdir -p "$app/Contents/Resources"
cp -f "$repo/out/icons/AppIcon.icns" "$app/Contents/Resources/AppIcon.icns"
plutil -replace CFBundleIconFile -string AppIcon "$app/Contents/Info.plist"
ditto ~/Games/tools/ff/update "$app/Contents/Resources/fusionfix/update"
find "$app" -name '._*' -delete
xattr -cr "$app"
codesign --force --deep --sign - "$app"
codesign --verify --deep "$app"
touch "$app"
/System/Library/Frameworks/CoreServices.framework/Frameworks/LaunchServices.framework/Support/lsregister -f "$app"
echo "Installed $app"
