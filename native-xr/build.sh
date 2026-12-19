#!/usr/bin/env bash
# Build a standalone, debug-signed arm64 NativeActivity. No Gradle or device access.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
tools="$here/../../.tools"
out="${XR_BUILD_DIR:-$here/../build/native-xr}"
mkdir -p "$out/deps"
out=$(cd "$out" && pwd)
deps="$out/deps"
stage=$(mktemp -d "$out/.apk-build.XXXXXXXX")
trap 'rm -rf "$stage"' EXIT

# Maven Central's Khronos AAR includes matching headers, license and arm64 loader.
version=1.1.65
aar="openxr_loader_for_android-$version.aar"
sha=a298c326085b09181c85235fb04d37510939bd30938ed4322c093c09780e8643
check_digest() { [[ "$(shasum -a 256 "$1" | awk '{print $1}')" == "$sha" ]]; }
if [[ ! -f "$deps/$aar" ]] || ! check_digest "$deps/$aar"; then
    curl -fsSL --retry 2 --connect-timeout 10 --max-time 120 \
        "https://repo.maven.apache.org/maven2/org/khronos/openxr/openxr_loader_for_android/$version/$aar" \
        -o "$stage/$aar"
    check_digest "$stage/$aar" || { echo 'OpenXR loader checksum mismatch' >&2; exit 1; }
    mv "$stage/$aar" "$deps/$aar"
fi
unzip -oq "$deps/$aar" 'prefab/modules/headers/include/openxr/*.h' \
    'jni/arm64-v8a/libopenxr_loader.so' META-INF/LICENSE -d "$deps"
if [[ "${1:-}" == --deps-only ]]; then echo "$deps"; exit 0; fi

sdk="${ANDROID_HOME:-${ANDROID_SDK_ROOT:-$tools/android-sdk}}"
ndk="${ANDROID_NDK_HOME:-${ANDROID_NDK_ROOT:-$sdk/ndk/29.0.14206865}}"
bt="$sdk/build-tools/${ANDROID_BUILD_TOOLS:-35.0.0}"
platform="$sdk/platforms/android-35/android.jar"
if [[ -z "${JAVA_HOME:-}" && -d "$tools/jdk21/Contents/Home" ]]; then
    export JAVA_HOME="$tools/jdk21/Contents/Home"
fi
if [[ -n "${JAVA_HOME:-}" ]]; then export PATH="$JAVA_HOME/bin:$PATH"; fi
case "$(uname -s)" in
    Darwin) host=darwin-x86_64 ;;
    Linux) host=linux-x86_64 ;;
    *) echo "Build requires the macOS or Linux Android NDK" >&2; exit 1 ;;
esac
bin="$ndk/toolchains/llvm/prebuilt/$host/bin"
compiler="$bin/aarch64-linux-android31-clang++"
for f in "$compiler" "$platform" "$bt/aapt2" "$bt/zipalign" "$bt/apksigner"; do
    [[ -f "$f" ]] || { echo "Missing build dependency: $f" >&2; exit 1; }
done
case "${YX_LAZY_DEPTH:-0}" in
    0|1) ;;
    *) echo 'YX_LAZY_DEPTH must be 0 or 1' >&2; exit 1 ;;
esac
sources=("$here"/*.cpp)
[[ -f "${sources[0]}" ]] || { echo 'No native-xr/*.cpp sources' >&2; exit 1; }
libs="$stage/lib/arm64-v8a"
mkdir -p "$libs" "$stage/assets/licenses" "$stage/assets/game"
cp "$here/game/guidance.pcm" "$here/game/duel.pcm" "$stage/assets/game/"
cp "$here/game/MeloTTS-LICENSE.txt" "$stage/assets/licenses/"
glslc="$ndk/shader-tools/$host/glslc"
source "$here/titans/build.sh"
"$here/ui/build.sh" "$stage/assets" "$glslc"
"$here/launch/build.sh" "$stage/assets" "$glslc"
sources+=("$here"/launch/*.cpp "$here"/ui/*.cpp)
if [[ "${YX_BUNDLE_MAP:-1}" == 1 ]]; then
    "$here/shaders.sh"
    "$here/game/pack.sh" "$out" "$stage/assets"
fi
cp "$deps/jni/arm64-v8a/libopenxr_loader.so" "$libs/"
cp "$deps/META-INF/LICENSE" "$stage/assets/licenses/openxr-loader.txt"
"$compiler" -std=c++17 -O3 -fexceptions -frtti -fPIC -static-libstdc++ -shared \
    -DYX_LAZY_DEPTH="${YX_LAZY_DEPTH:-0}" -DXR_USE_PLATFORM_ANDROID -DXR_USE_GRAPHICS_API_VULKAN -DVK_USE_PLATFORM_ANDROID_KHR \
    -I"$deps/prefab/modules/headers/include" -I"$here" "${titanFlags[@]}" "${sources[@]}" "${titanSources[@]}" "${titanLibs[@]}" \
    -Wl,-soname,libyunxiu_vk.so -Wl,-z,defs,-z,max-page-size=16384 -Wl,--build-id=sha1 \
    -L"$libs" -lopenxr_loader -landroid -lz -llog -laaudio -lvulkan -ldl -lEGL -lm \
    -o "$libs/libyunxiu_vk.so"
"$bin/llvm-nm" -D --defined-only "$libs/libyunxiu_vk.so" > "$stage/exports.txt"
grep -Eq ' [TW] ANativeActivity_onCreate$' "$stage/exports.txt" || {
    echo 'Missing exported ANativeActivity_onCreate' >&2; exit 1;
}
"$bin/llvm-readelf" -d "$libs/libyunxiu_vk.so" > "$stage/linkage.txt"
grep -Fq '[libopenxr_loader.so]' "$stage/linkage.txt" || {
    echo 'The application was not linked to the OpenXR loader' >&2; exit 1;
}
if grep -Fq '[libc++_shared.so]' "$stage/linkage.txt"; then
    echo 'Unexpected shared C++ runtime' >&2; exit 1
fi
bash "$here/ui/icon.sh" "$bt/aapt2" "$stage/icon.zip"
"$bt/aapt2" link -I "$platform" --manifest "$here/AndroidManifest.xml" -o "$stage/raw.apk" "$stage/icon.zip"
(cd "$stage" && zip -qr -0 raw.apk lib/arm64-v8a/*.so assets)
# Release staging copies before making a second full-size APK.
rm -rf "$stage/assets"
"$bt/zipalign" -P 16 -f 4 "$stage/raw.apk" "$stage/aligned.apk"
rm -f "$stage/raw.apk"
key="${XR_DEBUG_KEYSTORE:-$HOME/.android/debug.keystore}"
if [[ ! -s "$key" ]]; then
    mkdir -p "$(dirname "$key")"
    keytool -genkeypair -keystore "$key" -storepass android -keypass android \
        -alias androiddebugkey -keyalg RSA -keysize 2048 -validity 10000 \
        -dname 'CN=Android Debug,O=Android,C=US' -noprompt
fi
"$bt/apksigner" sign --ks "$key" --ks-key-alias androiddebugkey --ks-pass pass:android \
    --key-pass pass:android --v4-signing-enabled false --out "$stage/yunxiu-vk.apk" "$stage/aligned.apk"
"$bt/apksigner" verify --verbose "$stage/yunxiu-vk.apk"
"$bt/zipalign" -c -P 16 4 "$stage/yunxiu-vk.apk"
name=yunxiu-vk
if [[ "${YX_BUNDLE_MAP:-1}" == 1 ]]; then name=yunxiu-expedition; fi
mv "$stage/yunxiu-vk.apk" "$out/$name.apk"
echo "$out/$name.apk"
