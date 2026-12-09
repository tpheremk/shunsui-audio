#!/usr/bin/env bash
set -euo pipefail

root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)"
build_dir="${1:-"$root/build-macos"}"

if [[ "$(uname -s)" != Darwin ]]; then
    printf 'A Mac with the Xcode command line tools is required to build the installer.\n' >&2
    exit 1
fi

cmake -S "$root" -B "$build_dir" -G 'Unix Makefiles' \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_OSX_ARCHITECTURES='arm64;x86_64' \
    -DCMAKE_OSX_DEPLOYMENT_TARGET=14.0
cmake --build "$build_dir" --config Release --parallel "$(/usr/sbin/sysctl -n hw.logicalcpu)" \
    --target ShunsuiAudio_VST3 ShunsuiAudioFX_VST3 ShunsuiSetup

build_dir="$(cd -- "$build_dir" && pwd -P)"
staging="$(mktemp -d "${TMPDIR:-/tmp}/shunsui-macos.XXXXXXXX")"
trap 'rm -rf -- "$staging"' EXIT

setup="Shunsui Audio Setup"
app="$staging/$setup.app"
/usr/bin/ditto "$build_dir/ShunsuiSetup_artefacts/Release/$setup.app" "$app"
payload="$app/Contents/Resources/VST3"
mkdir -p "$payload"

identity="${SHUNSUI_MAC_SIGN_IDENTITY:--}"
sign_args=(--force --sign "$identity")
if [[ "$identity" != "-" ]]; then
    sign_args+=(--options runtime --timestamp)
fi

package_bundle() {
    local target="$1"
    local name="$2"
    local output="$payload/$name.vst3"
    local contents="$output/Contents"
    /usr/bin/ditto "$build_dir/${target}_artefacts/Release/VST3/$name.vst3" "$output"
    /usr/bin/lipo "$contents/MacOS/$name" -verify_arch arm64 x86_64
    for file in download.mjs analysis.mjs moduleinfo.json OFL.txt Neucha-OFL.txt; do
        test -s "$contents/Resources/$file"
    done
    for file in "$root"/backend/BeatNet/*; do
        test -s "$contents/Resources/BeatNet/${file##*/}"
    done
    /usr/bin/codesign "${sign_args[@]}" "$output"
    /usr/bin/codesign --verify --strict "$output"
}

package_bundle ShunsuiAudio 'Shunsui Audio'
package_bundle ShunsuiAudioFX 'Shunsui Audio FX'
/usr/bin/lipo "$app/Contents/MacOS/$setup" -verify_arch arm64 x86_64
/usr/bin/codesign "${sign_args[@]}" "$app"
/usr/bin/codesign --verify --deep --strict "$app"
"$app/Contents/MacOS/$setup" --verify-payload

version="$(/usr/libexec/PlistBuddy -c 'Print CFBundleShortVersionString' "$app/Contents/Info.plist")"
archive="Shunsui-Audio-Setup-$version-macOS-universal.zip"
mkdir -p "$root/dist"
/usr/bin/ditto -c -k --keepParent "$app" "$staging/$archive"

if [[ -n "${SHUNSUI_MAC_NOTARY_PROFILE:-}" ]]; then
    if [[ "$identity" == "-" ]]; then
        printf 'Notarization requires a Developer ID signing identity.\n' >&2
        exit 1
    fi
    xcrun notarytool submit "$staging/$archive" --keychain-profile "$SHUNSUI_MAC_NOTARY_PROFILE" --wait
    xcrun stapler staple "$app"
    rm -- "$staging/$archive"
    /usr/bin/ditto -c -k --keepParent "$app" "$staging/$archive"
fi

mv -f -- "$staging/$archive" "$root/dist/$archive"
printf 'Created %s\n' "$root/dist/$archive"
