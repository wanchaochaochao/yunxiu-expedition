#pragma once

#include <cstddef>

namespace titan {

// A borrowed GLB byte span. Keep it alive and unchanged until the call
// returns. A four-byte aligned buffer (e.g. AAsset_getBuffer) avoids copies.
struct GlbView {
    const void* data{};
    std::size_t size{};
};

} // namespace titan
