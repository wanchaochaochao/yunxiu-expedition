#pragma once
#include <android/native_activity.h>
#include <vulkan/vulkan.h>
#include <openxr/openxr.h>
#include <cstdint>

// Vulkan handles belong to the XR thread. The scene may only submit to queue.
struct XrGpu {
    ANativeActivity* activity;
    VkPhysicalDevice physical;
    VkDevice device;
    VkQueue queue;
    uint32_t family;
    VkFormat format;
    uint32_t width,height,count;
    const VkImage* images; // each is a 2-layer array, left then right
    bool canCopy;
    bool play=false;
    bool useRate=false;
    bool peripheral=false;
    unsigned grove=0;
    bool clusters=true;
    bool occlusion=false;
    bool fastClouds=false;
    bool edgeAA=false;
    unsigned msaa=1; // scene rasterization only, swapchain images stay single-sampled
    // Borrowed OpenXR foveation images, in the same order as images.
    // Each is a 2-layer R8G8_UNORM density map, not a color texture.
    const VkImage* runtimeDensity=nullptr;
    uint32_t densityWidth=0,densityHeight=0;
    bool qaStairs=false;
    unsigned qaIntro=0; // 1 intro, 2 scripted intro, 3 gate flight, 4 stereo metrics, 5 landing, 6 blade ride, 7 shrine + tour, 8 ice lake approach
    bool introSnapshots() const { return qaIntro==1 || qaIntro==2; }
};
struct FlightInput {
    float lx=0,ly=0,rx=0,ry=0; // up positive, right positive, before deadzone
    bool next=false; // rising edge of A cycles pose
    bool quality=false; // rising edge of B toggles quality
    bool trackedFocus=false;
    XrVector2f focus[2]{}; // Normalized image coordinates, origin top left
    bool focused=true, click=false, pinch=false, pause=false;
    bool firing=false, shield=false, coupled=false;
    bool hasAim=false;
    XrPosef aim{},grips[2]{};
    uint32_t gripMask=0;
    uint32_t squeezeMask=0;
    bool stickClick=false;
};
struct Scene;
bool exitRequested(Scene*);
Scene* createScene(const XrGpu&);
bool runtimeDensityReady(const Scene*);
// XR thread only. Set after the runtime's update and before drawScene.
void setRuntimeDensity(Scene*,bool enabled);
void prepareSceneSlot(Scene*,uint32_t index);
void drawScene(Scene*,uint32_t index,const XrView* views,XrTime predicted,const FlightInput& input);
// The OpenXR sub-image and both multiview layers always use this same rect.
VkExtent2D renderExtent(const Scene*);
void destroyScene(Scene*);
