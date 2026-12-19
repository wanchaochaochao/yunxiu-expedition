#include "animation/clip.hpp"
#include <algorithm>
#include <cmath>
#include <utility>

namespace character {
namespace {
struct Interval { size_t first; double fraction; };
Interval locate(const std::vector<double>& keys, double t) {
    const auto end = std::upper_bound(keys.begin(), keys.end(), t);
    const size_t k = end == keys.begin() ? 0 : end - keys.begin() - 1;
    if (end == keys.end() || t <= keys[k]) return {k, 0};
    return {k, (t - keys[k]) / (keys[k + 1] - keys[k])};
}
} // namespace

AnimationClip::AnimationClip(CharacterAsset::Ptr asset)
    : asset_(std::move(asset)), channels_(asset_ ? asset_->size() : 0) {}

bool AnimationClip::addTrack(uint32_t joint, uint32_t path, uint32_t interpolation,
                              const double* times, uint32_t keys, const double* values, uint32_t length) {
    if (joint >= channels_.size() || path>CM_SCALE || interpolation>CM_LINEAR ||
        (channels_[joint] & (1u<<path)) || !keys || !values || !times) return false;
    const uint32_t width = path==CM_ROTATION ? 4 : 3;
    if (uint64_t(keys)*width != length) return false;
    for (uint32_t i=0; i<keys; ++i) {
        if (!std::isfinite(times[i]) || times[i]<0 || (i && times[i]<=times[i-1])) return false;
        const auto* v = values+i*width;
        for (uint32_t c=0; c<width; ++c) if (!std::isfinite(v[c])) return false;
        if (width==4 && std::abs(v[0]*v[0]+v[1]*v[1]+v[2]*v[2]+v[3]*v[3]-1)>1e-4) return false;
    }
    const uint32_t offset = path==CM_TRANSLATION ? 0 : path==CM_ROTATION ? 3 : 7;
    // Dense GLB exports typically repeat one timeline for every channel.
    // Only share bit-equivalent times. Sparse / independent tracks keep theirs.
    const bool shared = !tracks_.empty() && tracks_.front().times.size() == keys &&
                        std::equal(times, times + keys, tracks_.front().times.begin());
    Track track{joint*CM_TRS+offset, width, interpolation==CM_LINEAR, {}, {values,values+length}};
    if (!shared) track.times.assign(times, times + keys);
    tracks_.push_back(std::move(track));
    channels_[joint] |= uint8_t(1u<<path);
    duration_ = std::max(duration_,times[keys-1]);
    return true;
}

bool AnimationClip::sample(CharacterInstance& actor, double t, bool loop) const noexcept {
    if (!std::isfinite(t) || t<0 || tracks_.empty() || asset_.get()!=actor.asset()) return false;
    if (loop && duration_>0) t = std::fmod(t,duration_);
    double* local = actor.editLocal();
    // Start from rest on every seek, so sparse clips never inherit stale tracks.
    std::copy_n(asset_->rest(), CM_TRS*actor.size(), local);
    const auto common = locate(tracks_.front().times, t);
    for (const auto& track : tracks_) {
        const auto [k, u] = track.times.empty() || &track == tracks_.data()
            ? common : locate(track.times, t);
        const auto* a = track.values.data() + k*track.width;
        auto* out = local + track.dst;
        if (!track.linear || u == 0) {
            std::copy_n(a,track.width,out);
            continue;
        }
        const auto* b = a + track.width;
        if (track.width==4) math::Quat::load(a).slerp(math::Quat::load(b),u).store(out);
        else math::Vec::load(a).lerp(math::Vec::load(b),u).store(out);
    }
    return true;
}
} // namespace character
