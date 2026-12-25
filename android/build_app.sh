#!/usr/bin/env bash
# The app with its unit tests, from Git Bash on Windows:  bash android/build_app.sh
cd "$(dirname "$0")" || exit 1
# Gradle 8.11 takes Java 17 to 23, which a newer JAVA_HOME is not: Android Studio's own, or EVOLVED_JAVA.
export JAVA_HOME="${EVOLVED_JAVA:-/c/Program Files/Android/Android Studio/jbr}"
export CMAKE_BUILD_PARALLEL_LEVEL="${JOBS:-4}"
mkdir -p ../out
./gradlew --no-daemon -Dorg.gradle.jvmargs=-Xmx1536m "${@:-:app:assembleAwTu0Release}" > ../out/app.log 2>&1; rc=$?
grep -n "error:\|^e: \|FAILED\|^BUILD\|AAPT" ../out/app.log | cut -c1-260 | head -30
exit $rc
