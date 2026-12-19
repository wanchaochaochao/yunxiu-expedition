#pragma once
#include <titan/actor.hpp>
#include <titan/mesh.hpp>
#include <vulkan/vulkan.h>
#include <array>

namespace titan {
struct RenderConfig {
    VkPhysicalDevice gpu;
    VkDevice device;
    VkQueue queue; // graphics, externally synchronized during model upload
    uint32_t family;
    VkRenderPass pass; // 1 color attachment and depth, cleared to 1
    VkFormat color;
    uint32_t slots = 2;
    VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT;
    uint32_t subpass = 0;
};

struct View {
    std::array<float,16> worldToClip; // column-major Vulkan clip, positive-height viewport
    std::array<float,3> eye;          // world space in metres
    VkExtent2D extent;
};

// Borrowed Vulkan objects. The owner must finish in-flight work before destruction.
// No per-eye simulation or queue submits in prepare/draw. Upload is synchronous.
class Renderer {
public:
    using Id = uint32_t;
    explicit Renderer(RenderConfig);
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;
    Id upload(const Mesh&);
    // Call after the slot fence has signaled and before the next submit.
    void prepare(Id, uint32_t slot, const Actor&);
    // Record inside a compatible render pass. Scene order: background, opaque, fire.
    // Optional showcase environment. Actors supply ground contact positions.
    void arena(VkCommandBuffer, const View&, const Actor* first=nullptr, const Actor* second=nullptr) const;
    void draw(VkCommandBuffer, const View&, Id, uint32_t slot, bool weapon = true) const;
    void trail(VkCommandBuffer, const View&, Id, uint32_t slot) const;
    void fire(VkCommandBuffer, const View&, Id, uint32_t slot) const;
private:
    struct Impl;
    std::unique_ptr<Impl> p_;
};
}
