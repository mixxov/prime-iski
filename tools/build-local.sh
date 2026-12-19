#!/usr/bin/env bash
# Local build + install + run helper for the reVC Android launcher.
#
# CI (GitHub Actions) stays the source of truth for release builds, but the
# debug cycle was ~3 minutes of waiting per iteration. This does the same
# thing locally in one step:
#
#   ./tools/build-local.sh          # build the release APK
#   ./tools/build-local.sh --install # build, install and launch it
#
# The native library is the slow part (~20 min cold), so the CMake build
# directory is kept between runs -- an incremental build after touching a
# .cpp only relinks the changed objects.

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
LAUNCHER="$ROOT/android/launcher"

export JAVA_HOME="${JAVA_HOME:-C:/Program Files/Eclipse Adoptium/jdk-21.0.13.10002-hotspot}"
export ANDROID_HOME="${ANDROID_HOME:-C:/Users/mixov/AppData/Local/Android/Sdk}"
export ANDROID_SDK_ROOT="$ANDROID_HOME"

VARIANT="${VARIANT:-release}"
TASK="assemble${VARIANT^}"

echo "==> Building $VARIANT ($TASK)"
cd "$LAUNCHER"
./gradlew.bat "$TASK" --no-daemon --stacktrace "${GRADLE_EXTRA_ARGS:-}"

APK="$LAUNCHER/app/build/outputs/apk/$VARIANT/app-$VARIANT.apk"
if [ ! -f "$APK" ]; then
	echo "!! APK not found at $APK" >&2
	exit 1
fi
echo "==> APK: $APK"

if [ "${1:-}" = "--install" ]; then
	echo "==> Installing"
	adb install -r "$APK"

	# adb uninstall resets the appop, and MANAGE_EXTERNAL_STORAGE is what
	# lets the game read /sdcard/files (the BR cache lives there).
	echo "==> Granting MANAGE_EXTERNAL_STORAGE"
	adb shell appops set com.revc.game MANAGE_EXTERNAL_STORAGE allow

	echo "==> Launching"
	adb logcat -c || true
	adb shell am force-stop com.revc.game
	sleep 2
	adb shell am start -n com.revc.game/.GameActivity

	echo "==> Log:"
	adb logcat -v brief -s BRTRACE BRWORLD BRCACHE reVC-ERROR "CRASH LOG"
fi
