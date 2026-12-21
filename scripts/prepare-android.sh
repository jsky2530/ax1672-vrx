#!/usr/bin/env bash
# Prepare the exact local tool versions used for this APK; no system Java/SDK changes.
set -euo pipefail
VRX_ROOT=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
cd "$VRX_ROOT"
mkdir -p .tools/debs .tools/root .tools/downloads .tools/android "$HOME/.cache"
ln -sfn "$VRX_ROOT/.tools" "$HOME/.cache/ax1672-tools"
if [[ ! -x .tools/root/usr/lib/jvm/java-21-openjdk-amd64/bin/java ]]; then
 (cd .tools/debs; apt-get download openjdk-21-jdk-headless openjdk-21-jre-headless; for p in openjdk*.deb; do dpkg-deb -x "$p" ../root; done)
fi
export JAVA_HOME="$VRX_ROOT/.tools/root/usr/lib/jvm/java-21-openjdk-amd64"
export ANDROID_HOME="$HOME/.cache/ax1672-tools/android"
export GRADLE_USER_HOME="$VRX_ROOT/.tools/gradle-home"
python3 - <<'PY'
from pathlib import Path
root=Path('.tools/root').resolve()
for p in (root/'usr/lib/jvm').rglob('*'):
 if p.is_symlink():
  target=p.readlink()
  if str(target).startswith('/etc/') and (root/str(target).lstrip('/')).exists():
   p.unlink();p.symlink_to(root/str(target).lstrip('/'))
PY
if [[ ! -f "$JAVA_HOME/lib/security/cacerts" ]]; then
 rm -f "$JAVA_HOME/lib/security/cacerts"
 "$JAVA_HOME/bin/java" scripts/ImportTrust.java "$JAVA_HOME/lib/security/cacerts"
fi
if [[ ! -f "$ANDROID_HOME/cmdline-tools/latest/lib/sdkmanager-classpath.jar" ]]; then
 curl -fLsS --retry 3 -o .tools/downloads/cmdline.zip https://dl.google.com/android/repository/commandlinetools-linux-13114758_latest.zip
 unzip -qo .tools/downloads/cmdline.zip -d .tools/android
 mkdir -p .tools/android/cmdline-tools/latest
 mv .tools/android/cmdline-tools/{bin,lib,NOTICE.txt,source.properties} .tools/android/cmdline-tools/latest/
fi
# Invoke Java directly: the upstream shell wrapper mishandles spaces in the workspace path.
SDK=("$JAVA_HOME/bin/java" "-Dcom.android.sdklib.toolsdir=$ANDROID_HOME/cmdline-tools/latest" -cp "$ANDROID_HOME/cmdline-tools/latest/lib/sdkmanager-classpath.jar" com.android.sdklib.tool.sdkmanager.SdkManagerCli "--sdk_root=$ANDROID_HOME")
"${SDK[@]}" --licenses
"${SDK[@]}" 'platforms;android-35' 'build-tools;35.0.1' 'ndk;28.2.13676358' 'cmake;3.22.1'
if [[ ! -x .tools/gradle-8.13/bin/gradle ]]; then
 curl -fLsS --retry 3 -o .tools/downloads/gradle.zip https://services.gradle.org/distributions/gradle-8.13-bin.zip
 curl -fLsS --retry 3 -o .tools/downloads/gradle.zip.sha256 https://services.gradle.org/distributions/gradle-8.13-bin.zip.sha256
 (cd .tools/downloads; printf '%s  gradle.zip\n' "$(cat gradle.zip.sha256)" | sha256sum -c -)
 unzip -qo .tools/downloads/gradle.zip -d .tools
fi
scripts/build-apk.sh
