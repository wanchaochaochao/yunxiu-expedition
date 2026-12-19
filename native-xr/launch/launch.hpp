#pragma once
#include "../game_frame.hpp"
#include <memory>
class Launch {
    struct System;
    std::unique_ptr<System> system;
public:
    Launch(const XrGpu&,VkRenderPass,unsigned subpass);
    ~Launch();
    void overlay(VkCommandBuffer,unsigned slot,const GameFrame&);
    void draw(VkCommandBuffer,unsigned slot,const GameFrame&);
};
