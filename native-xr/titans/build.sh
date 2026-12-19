# Sourced by native-xr/build.sh. Only generated SPIR-V and the selected set
# of GLBs go into the build staging tree. The SDK checkout remains read-only.
titanDir="$here/titans"
titanSdk="${TITAN_SDK:-$here/../../../titan_sdk}"
titanSpv="$stage/titan-spv"
titanTools="$ndk/shader-tools/$host"
if [[ ! -r "$titanSdk/include/titan/actor.hpp" ]]; then
    echo "Cannot find Titan SDK. Set TITAN_SDK to its root directory." >&2
    exit 1
fi
mkdir -p "$titanSpv" "$stage/assets/titans"
case "${TITAN_QUALITY:-hq}" in
    hq) titanBody=XY07-R19-HQ.glb; titanBoss=Jinque.glb ;;
    vr) titanBody=XY07-R19-Study.glb; titanBoss=Jinque-VR.glb ;;
    *) echo 'TITAN_QUALITY must be hq or vr' >&2; exit 1 ;;
esac
cp "$titanSdk/assets/$titanBody" "$stage/assets/titans/r19.glb"
cp "$titanSdk/assets/$titanBoss" "$stage/assets/titans/jinque.glb"
cp "$titanSdk/assets/XY07-R19-RIFT.glb" "$stage/assets/titans/rift.glb"
python3 "$titanDir/battle_events.py" "$stage/assets/titans/jinque.glb" "$titanSpv/battle-events.inc"
for titanShader in actor.vert actor.frag fire.vert fire.frag ribbon.vert ribbon.frag; do
    titanSrc="$titanDir/$titanShader"
    if [[ ! -f "$titanSrc" ]]; then titanSrc="$titanSdk/shaders/$titanShader"; fi
    "$titanTools/glslc" --target-env=vulkan1.1 -O -I"$titanSdk/shaders" \
        -mfmt=num "$titanSrc" -o "$titanSpv/$titanShader.inc"
done
titanFlags=(-I"$titanSpv" -I"$titanSdk/include" -I"$titanSdk" -I"$titanSdk/third_party")
titanFlags+=("-fmacro-prefix-map=$titanSdk/third_party=${YX_THIRD_PARTY_PATH:-titan_sdk/third_party}")
titanSources=("$titanDir/titans.cpp" "$titanSdk/core/character_module.cpp"
              "$titanSdk/skeleton/skeleton.cpp" "$titanSdk/animation/clip.cpp"
              "$titanSdk/animation/r18/"{controller,flourish,heavy,live_arms,pilot,profile,rig,tempest}.cpp
              "$titanSdk/src/"{actor,mesh,cgltf,stb_image}.cpp)
titanLibs=(-lm)
