#include "skeleton/skeleton.hpp"
#include <cmath>
#include <cstring>
#include <utility>

namespace character {
namespace {
using namespace math;
bool validTrs(const double* p) {
    for (int k = 0; k < CM_TRS; ++k) if (!std::isfinite(p[k])) return false;
    const auto q = Quat::load(p+3);
    return std::abs(q.x*q.x + q.y*q.y + q.z*q.z + q.w*q.w - 1.) < 1e-4;
}
bool affine(const double* p) {
    for (int k = 0; k < 16; ++k) if (!std::isfinite(p[k])) return false;
    return std::abs(p[3]) < 1e-7 && std::abs(p[7]) < 1e-7 &&
           std::abs(p[11]) < 1e-7 && std::abs(p[15] - 1) < 1e-7;
}
Affine matrix(const double* p) {
    return {Vec::load(p), Vec::load(p+4), Vec::load(p+8), Vec::load(p+12)};
}
Affine trs(const double* p) {
    return Affine::local(Vec::load(p), Quat::load(p+3), Vec::load(p+7));
}
void store(const Affine& m, float* dst) {
    auto column = [](Vec c, float w, float* p) {
        p[0]=float(c.x); p[1]=float(c.y); p[2]=float(c.z); p[3]=w;
    };
    column(m.x,0,dst); column(m.y,0,dst+4); column(m.z,0,dst+8); column(m.p,1,dst+12);
}
} // namespace

CharacterAsset::Ptr CharacterAsset::create(const int32_t* parents, uint32_t count,
                                          const double* rows, uint32_t length) {
    if (!count || count>CM_MAX_JOINTS || !parents || !rows || length!=count*CM_ROW) return {};
    for (uint32_t i=0; i<count; ++i) {
        const auto* r = rows + i*CM_ROW;
        if (parents[i]<-1 || parents[i]>=int32_t(count) || !validTrs(r) ||
            !affine(r+10) || !affine(r+26)) return {};
    }
    auto asset = std::shared_ptr<CharacterAsset>(new CharacterAsset);
    asset->rest_.resize(count * CM_TRS);
    auto& order = asset->order_;
    order.reserve(count);
    // Iterative ancestry walk also handles a 65k-deep chain without recursion.
    std::vector<unsigned char> state(count);
    for (int32_t i=0; i<int32_t(count); ++i) {
        if (state[i]==2) continue;
        const auto start = order.size();
        int32_t j = i;
        while (j>=0 && !state[j]) {
            state[j] = 1;
            const double* r = rows + j*CM_ROW;
            std::copy_n(r, CM_TRS, asset->rest_.data()+j*CM_TRS);
            order.push_back({j,parents[j],matrix(r+10),matrix(r+26)});
            j = parents[j];
        }
        if (j>=0 && state[j]==1) return {};
        std::reverse(order.begin()+start,order.end());
        for (auto k=start; k<order.size(); ++k) state[order[k].index]=2;
    }
    return asset;
}

bool CharacterAsset::matchesDirectRig(const int32_t* parents, uint32_t count) const noexcept {
    if (!parents || count != size()) return false;
    for (const auto& joint : order_) {
        const auto& m = joint.prefix;
        if (parents[joint.index] != joint.parent || m.p.length2() > 1e-16 ||
            (m.x - Vec{1,0,0}).length2() > 1e-16 || (m.y - Vec{0,1,0}).length2() > 1e-16 ||
            (m.z - Vec{0,0,1}).length2() > 1e-16) return false;
    }
    return true;
}

CharacterInstance::CharacterInstance(CharacterAsset::Ptr asset)
    : asset_(std::move(asset)), local_(size()*CM_TRS), world_(size()), palette_(size()*16) {
    reset();
}
void CharacterInstance::reset() noexcept {
    root_={0,0,0,0,0,0,1,1,1,1};
    if (asset_) std::copy_n(asset_->rest(),local_.size(),local_.data());
    dirty_ = true;
}
bool CharacterInstance::setPose(PoseFrame pose) noexcept {
    if (!asset_ || !pose.root || !pose.local || pose.count!=size() || !validTrs(pose.root)) return false;
    for (uint32_t i=0; i<size(); ++i) if (!validTrs(pose.local+i*CM_TRS)) return false;
    std::memmove(root_.data(),pose.root,sizeof(double)*CM_TRS);
    std::memmove(local_.data(),pose.local,sizeof(double)*local_.size());
    dirty_ = true;
    return true;
}
const float* CharacterInstance::matrices() noexcept {
    if (!asset_) return nullptr;
    if (dirty_) {
        const auto root = trs(root_.data());
        for (const auto& j : asset_->order_) {
            const auto& parent = j.parent<0 ? root : world_[j.parent];
            auto& world = world_[j.index];
            world = parent * j.prefix * trs(local_.data()+j.index*CM_TRS);
            store(world*j.inverseBind, palette_.data()+j.index*16);
        }
        dirty_ = false;
    }
    return palette_.data();
}
} // namespace character
