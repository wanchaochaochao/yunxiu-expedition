#pragma once
#include "layout.hpp"
#include <memory>

namespace yxui {
// Build on the loader thread, upload once in the first active frame before
// beginning the scene pass, draw last in its forward subpass.
class Panel {
public:
    Panel();
    ~Panel();
    Panel(const Panel&)=delete;
    Panel& operator=(const Panel&)=delete;
    void init(const XrGpu&,VkRenderPass,unsigned subpass,
              VkSampleCountFlagBits samples=VK_SAMPLE_COUNT_1_BIT);
    void upload(VkCommandBuffer);
    void draw(VkCommandBuffer,unsigned slot,const GameFrame&);
    void destroy();
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
}
