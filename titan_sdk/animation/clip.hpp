#pragma once
#include "skeleton/skeleton.hpp"

namespace character {

// Bind once to the correct asset. Finish adding channels before sharing a clip.
// Playback time and looping belong to each caller, not the shared asset.
class AnimationClip final {
public:
    explicit AnimationClip(CharacterAsset::Ptr asset);
    bool addTrack(uint32_t joint, uint32_t path, uint32_t interpolation,
                  const double* times, uint32_t keyCount, const double* values, uint32_t length);
    double duration() const noexcept { return duration_; }
    bool sample(CharacterInstance& actor, double seconds, bool loop = false) const noexcept;
private:
    struct Track {
        uint32_t dst, width;
        bool linear;
        std::vector<double> times, values; // Empty times reuse the first track’s timeline.
    };
    CharacterAsset::Ptr asset_;
    std::vector<Track> tracks_;
    std::vector<uint8_t> channels_;
    double duration_ = 0;
};
} // namespace character
