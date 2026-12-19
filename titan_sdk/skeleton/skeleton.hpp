#pragma once
#include "core/character_module.h"
#include "skeleton/math.hpp"
#include <array>
#include <memory>
#include <vector>

namespace character {

// Skeleton order stays identical to the renderer's joint palette. Intermediate
// non-joint nodes are folded into prefix, not into the animated local TRS.
class CharacterAsset final {
public:
    using Ptr = std::shared_ptr<const CharacterAsset>;
    static Ptr create(const int32_t* parents, uint32_t count, const double* rows,
                      uint32_t rowDoubles);
    uint32_t size() const noexcept { return static_cast<uint32_t>(order_.size()); }
    // A rigid IK profile needs the exact direct hierarchy, with no hidden transforms.
    bool matchesDirectRig(const int32_t* parents, uint32_t count) const noexcept;
    const double* rest() const noexcept { return rest_.data(); }

private:
    CharacterAsset() = default;
    struct Joint {
        int32_t index, parent;
        math::Affine prefix, inverseBind;
    };
    std::vector<Joint> order_;
    std::vector<double> rest_;
    friend class CharacterInstance;
};

struct PoseFrame {
    const double* root;       // 10 values, independent scene transform
    const double* local;      // 10 * count, parent local
    uint32_t count;
};

class CharacterInstance final {
public:
    // A null asset yields an inert instance. No allocations after construction.
    explicit CharacterInstance(CharacterAsset::Ptr asset);
    CharacterInstance(const CharacterInstance&) = delete;
    CharacterInstance& operator=(const CharacterInstance&) = delete;
    const CharacterAsset* asset() const noexcept { return asset_.get(); }
    uint32_t size() const noexcept { return asset_ ? asset_->size() : 0; }
    void reset() noexcept;
    bool setPose(PoseFrame pose) noexcept;
    PoseFrame frame() const noexcept { return {root_.data(), local_.data(), size()}; }
    // Trusted animation producers only. Do not retain writable pointers across
    // a call to matrices(). External input must use setPose() instead.
    double* editLocal() noexcept { dirty_ = true; return local_.data(); }
    double* editRoot() noexcept { dirty_ = true; return root_.data(); }
    // Lazy world-space joint * inverseBind. A second eye reuses the same frame.
    const float* matrices() noexcept;
    const math::Affine* world() noexcept { matrices(); return world_.data(); }

private:
    CharacterAsset::Ptr asset_;
    std::array<double, CM_TRS> root_{};
    std::vector<double> local_;
    std::vector<math::Affine> world_;
    std::vector<float> palette_;
    bool dirty_ = true;
};
} // namespace character
