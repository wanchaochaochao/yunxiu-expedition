#pragma once
#include "../game_frame.hpp"
#include <memory>

// Owns the two Titan SDK actors and their per-swapchain-image GPU data.
// All calls, including creation and destruction, belong on the XR thread.
class Titans {
public:
    Titans(const XrGpu&, VkRenderPass, unsigned subpass);
    ~Titans();
    void prepare(unsigned slot, GameFrame&);
    void draw(VkCommandBuffer, unsigned slot, const GameFrame&);
private:
    struct State;
    std::unique_ptr<State> state;
};
