#pragma once

#include <titan/glb.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace titan {

// Vulkan inputs in order: RGB32_SFLOAT, RGB32_SFLOAT, RG32_SFLOAT,
// RGBA32_SFLOAT (linear), RGBA16_UINT, RGBA16_UNORM.
struct Vertex {
    float position[3]{};
    float normal[3]{}; // zero when the shader should use geometric normals
    float uv[2]{};
    float color[4]{1, 1, 1, 1};
    uint16_t joints[4]{};
    uint16_t weights[4]{};
};
static_assert(sizeof(Vertex) == 64, "Vertex input layout changed");

struct Texture {
    uint32_t width{}, height{};
    bool srgb{};
    std::vector<uint8_t> pixels; // RGBA8, glTF row order
};

struct Material {
    std::string name;
    float baseColor[4]{1, 1, 1, 1};
    float emissive[3]{}; // linear, includes KHR_materials_emissive_strength
    float metallic{1}, roughness{1}, normalScale{1};
    float clearcoat{}, clearcoatRoughness{};
    float anisotropy{}, anisotropyRotation{};
    int32_t baseTexture{-1}, mrTexture{-1}, normalTexture{-1}; // indices into Mesh::textures
    bool doubleSided{};
};

struct Primitive {
    uint32_t firstIndex{}, indexCount{}, material{};
    bool weapon{};
};

struct Mesh {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices; // absolute, draw with vertexOffset = 0
    std::vector<Primitive> primitives;
    std::vector<Material> materials;
    std::vector<Texture> textures;
    uint32_t jointCount{};
};

// Load the bundled actor in skin.joints order. With R19, an optional RIFT GLB
// adds only the local-space blade on a final rigid joint, matching Actor.
// Throws std::runtime_error on invalid data. No external URIs are resolved.
Mesh loadMesh(const std::string& glbPath, const std::string& riftPath = {});
Mesh loadMesh(GlbView glb, GlbView rift = {});

} // namespace titan
