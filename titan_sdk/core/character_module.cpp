#include "core/character_module.h"
#include "core/instance.hpp"
#include "animation/clip.hpp"
#include <new>
#include <utility>

struct cm_asset { character::CharacterAsset::Ptr data; };

namespace {
// Native allocation failures stop at the ABI boundary.
template<class F> auto createHandle(F f) noexcept -> decltype(f()) {
#ifdef __cpp_exceptions
    try { return f(); } catch (...) { return nullptr; }
#else
    return f();
#endif
}
}
uint32_t cm_abi() { return CM_ABI; }
cm_asset* cm_asset_create(const int32_t* parents, uint32_t n, const double* rows, uint32_t length) {
    return createHandle([&]() -> cm_asset* {
        auto asset = character::CharacterAsset::create(parents,n,rows,length);
        return asset ? new cm_asset{std::move(asset)} : nullptr;
    });
}
void cm_asset_destroy(cm_asset* asset) { delete asset; }
cm_instance* cm_instance_create(const cm_asset* asset) {
    return createHandle([&]() -> cm_instance* {
        return asset ? new cm_instance{character::CharacterInstance(asset->data)} : nullptr;
    });
}
void cm_instance_destroy(cm_instance* actor) { delete actor; }
uint32_t cm_joint_count(const cm_instance* actor) { return actor ? actor->actor.size() : 0; }
int cm_set_pose(cm_instance* actor, const double* root, uint32_t rootLen,
                const double* local, uint32_t length) {
    return actor && rootLen==CM_TRS && length==actor->actor.size()*CM_TRS &&
           actor->actor.setPose({root,local,actor->actor.size()});
}
void cm_reset(cm_instance* actor) { if (actor) actor->actor.reset(); }
const double* cm_root(const cm_instance* actor) { return actor ? actor->actor.frame().root : nullptr; }
const double* cm_local(const cm_instance* actor) { return actor ? actor->actor.frame().local : nullptr; }
const float* cm_matrices(cm_instance* actor) { return actor ? actor->actor.matrices() : nullptr; }

struct cm_clip { character::AnimationClip data; };
cm_clip* cm_clip_create(const cm_asset* asset) {
    return createHandle([&]() -> cm_clip* {
        return asset ? new cm_clip{character::AnimationClip(asset->data)} : nullptr;
    });
}
void cm_clip_destroy(cm_clip* clip) { delete clip; }
int cm_clip_add(cm_clip* clip, uint32_t joint, uint32_t path, uint32_t interpolation,
                const double* times, uint32_t keys, const double* values, uint32_t length) {
#ifdef __cpp_exceptions
    try {
#endif
        return clip && clip->data.addTrack(joint,path,interpolation,times,keys,values,length);
#ifdef __cpp_exceptions
    } catch (...) { return 0; }
#endif
}
double cm_clip_duration(const cm_clip* clip) { return clip ? clip->data.duration() : 0.; }
int cm_clip_sample(const cm_clip* clip, cm_instance* actor, double seconds, int loop) {
    return clip && actor && clip->data.sample(actor->actor,seconds,loop!=0);
}
