#!/usr/bin/env bash
set -euo pipefail
VRX_ROOT=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
export JAVA_HOME="$VRX_ROOT/.tools/root/usr/lib/jvm/java-21-openjdk-amd64"
mkdir -p "$HOME/.cache"
ln -sfn "$VRX_ROOT/.tools" "$HOME/.cache/ax1672-tools"
export ANDROID_HOME="$HOME/.cache/ax1672-tools/android"
export ANDROID_SDK_ROOT="$ANDROID_HOME"
export GRADLE_USER_HOME="$VRX_ROOT/.tools/gradle-home"
unset CC CXX CFLAGS CXXFLAGS LDFLAGS
printf 'sdk.dir=%s\n' "$ANDROID_HOME" > "$VRX_ROOT/android/local.properties"
"$VRX_ROOT/.tools/gradle-8.13/bin/gradle" --no-daemon -p "$VRX_ROOT/android" assembleDebug
mkdir -p "$VRX_ROOT/artifacts"
cp "$VRX_ROOT/android/app/build/outputs/apk/debug/app-debug.apk" "$VRX_ROOT/artifacts/ax1672-vrx-debug.apk"
(cd "$VRX_ROOT/artifacts" && sha256sum ax1672-vrx-debug.apk > SHA256SUMS)
echo "APK: $VRX_ROOT/artifacts/ax1672-vrx-debug.apk"
