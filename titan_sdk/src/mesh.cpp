#include <titan/mesh.hpp>

#include "glb.hpp"
#include <stb_image.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <stdexcept>

namespace titan {
namespace {

void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

// Only referenced images are decoded. The blade file also contains a complete
// second copy of the body and its textures, neither of which should be uploaded.
struct Palette {
    Mesh& mesh;
    std::vector<const cgltf_image*> images;
    std::vector<const cgltf_material*> sources;
    size_t remaining = 32u << 20; // decoded RGBA bytes

    explicit Palette(Mesh& mesh) : mesh(mesh) {}

    int32_t texture(const cgltf_texture_view& view, bool srgb) {
        if (!view.texture) return -1;
        const auto* image = view.texture->image;
        require(!view.texcoord && !view.has_transform && image && !image->uri &&
                image->buffer_view && image->mime_type && !std::strcmp(image->mime_type, "image/png"),
                "Expected embedded PNG with TEXCOORD_0");
        for (size_t i = 0; i < images.size(); ++i)
            if (images[i] == image && mesh.textures[i].srgb == srgb)
                return static_cast<int32_t>(i);

        const auto* png = cgltf_buffer_view_data(image->buffer_view);
        const int length = static_cast<int>(image->buffer_view->size);
        int w{}, h{};
        require(png && stbi_info_from_memory(png, length, &w, &h, nullptr) &&
                w > 0 && h > 0 && w <= 4096 && h <= 4096, "Invalid PNG dimensions");
        const auto size = static_cast<size_t>(w) * h * 4;
        require(size <= remaining, "Texture budget exceeded");
        remaining -= size;
        std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> rgba(
            stbi_load_from_memory(png, length, &w, &h, nullptr, STBI_rgb_alpha), &stbi_image_free);
        require(rgba && size == static_cast<size_t>(w) * h * 4, "Invalid embedded PNG");
        auto& result = mesh.textures.emplace_back();
        result.width = static_cast<uint32_t>(w);
        result.height = static_cast<uint32_t>(h);
        result.srgb = srgb;
        result.pixels.assign(rgba.get(), rgba.get() + size);
        images.push_back(image);
        return static_cast<int32_t>(images.size() - 1);
    }

    uint32_t material(const cgltf_material* source) {
        const auto it = std::find(sources.begin(), sources.end(), source);
        if (it != sources.end()) return static_cast<uint32_t>(it - sources.begin());
        sources.push_back(source);
        auto& m = mesh.materials.emplace_back();
        if (source) {
            const auto& s = *source;
            require(s.alpha_mode == cgltf_alpha_mode_opaque && !s.unlit &&
                    !s.occlusion_texture.texture && !s.emissive_texture.texture &&
                    !s.clearcoat.clearcoat_texture.texture && !s.clearcoat.clearcoat_normal_texture.texture &&
                    !s.clearcoat.clearcoat_roughness_texture.texture && !s.anisotropy.anisotropy_texture.texture,
                    "Unsupported material layer");
            const auto& p = s.pbr_metallic_roughness;
            if (s.name) m.name = s.name;
            m.doubleSided = s.double_sided;
            std::copy_n(p.base_color_factor, 4, m.baseColor);
            m.metallic = p.metallic_factor;
            m.roughness = p.roughness_factor;
            m.baseTexture = texture(p.base_color_texture, true);
            m.mrTexture = texture(p.metallic_roughness_texture, false);
            m.normalTexture = texture(s.normal_texture, false);
            if (m.normalTexture >= 0) m.normalScale = s.normal_texture.scale;
            m.clearcoat = s.clearcoat.clearcoat_factor;
            m.clearcoatRoughness = s.clearcoat.clearcoat_roughness_factor;
            m.anisotropy = s.anisotropy.anisotropy_strength;
            m.anisotropyRotation = s.anisotropy.anisotropy_rotation;
            const float strength = s.has_emissive_strength ? s.emissive_strength.emissive_strength : 1.f;
            for (int i = 0; i < 3; ++i) m.emissive[i] = strength * s.emissive_factor[i];
            for (float v : m.baseColor) require(v >= 0 && v <= 1, "Invalid base color");
            for (float v : m.emissive) require(v >= 0 && std::isfinite(v), "Invalid emissive factor");
            for (float v : {m.metallic, m.roughness, m.clearcoat, m.clearcoatRoughness, m.anisotropy})
                require(v >= 0 && v <= 1, "Invalid PBR factor");
            require(std::isfinite(m.normalScale) && std::isfinite(m.anisotropyRotation), "Invalid PBR scale");
        }
        return static_cast<uint32_t>(sources.size() - 1);
    }
};

template<size_t N>
void readAttribute(const cgltf_accessor* a, size_t i, float (&values)[N]) {
    if (!a) return;
    require(cgltf_accessor_read_float(a, i, values, N), "Cannot read vertex attribute");
    for (float v : values) require(std::isfinite(v), "Non-finite vertex attribute");
}

bool smallUint(const cgltf_accessor* a) {
    return a->component_type == cgltf_component_type_r_8u ||
           a->component_type == cgltf_component_type_r_16u;
}

void append(Palette& palette, const cgltf_primitive& p, bool weapon) {
    auto& out = palette.mesh;
    const auto* position = cgltf_find_accessor(&p, cgltf_attribute_type_position, 0);
    const auto* normal = cgltf_find_accessor(&p, cgltf_attribute_type_normal, 0);
    const auto* uv = cgltf_find_accessor(&p, cgltf_attribute_type_texcoord, 0);
    const auto* color = cgltf_find_accessor(&p, cgltf_attribute_type_color, 0);
    const auto* joints = cgltf_find_accessor(&p, cgltf_attribute_type_joints, 0);
    const auto* weights = cgltf_find_accessor(&p, cgltf_attribute_type_weights, 0);
    const auto material = palette.material(p.material);
    const auto& m = out.materials[material];
    require(position && position->type == cgltf_type_vec3 &&
            (!normal || normal->type == cgltf_type_vec3) &&
            (!uv || uv->type == cgltf_type_vec2) &&
            (!color || color->type == cgltf_type_vec4 || color->type == cgltf_type_vec3),
            "Invalid vertex attribute layout");
    require(uv || (m.baseTexture < 0 && m.mrTexture < 0 && m.normalTexture < 0),
            "Missing UVs on textured primitive");
    require(weapon || (joints && weights && joints->type == cgltf_type_vec4 &&
            weights->type == cgltf_type_vec4 && smallUint(joints) && !joints->normalized &&
            smallUint(weights) && weights->normalized &&
            !cgltf_find_accessor(&p, cgltf_attribute_type_joints, 1)), "Expected four packed skin weights");

    const auto first = static_cast<uint32_t>(out.indices.size());
    const auto count = static_cast<uint32_t>(p.indices->count);
    const auto base = static_cast<uint32_t>(out.vertices.size());
    out.primitives.push_back({first, count, material, weapon});
    out.indices.resize(first + count);
    auto* indices = out.indices.data() + first;
    require(cgltf_accessor_unpack_indices(p.indices, indices, sizeof(uint32_t), count) == count,
            "Cannot decode indices");
    for (uint32_t i = 0; i < count; ++i) {
        require(indices[i] < position->count, "Invalid triangle index");
        indices[i] += base;
    }
    // The left-hand mount mirrors the rigid prop in Actor's last matrix.
    if (weapon)
        for (uint32_t i = 0; i < count; i += 3) std::swap(indices[i+1], indices[i+2]);

    for (size_t i = 0; i < position->count; ++i) {
        auto& vertex = out.vertices.emplace_back();
        readAttribute(position, i, vertex.position);
        readAttribute(normal, i, vertex.normal);
        readAttribute(uv, i, vertex.uv);
        readAttribute(color, i, vertex.color);
        if (weapon) {
            vertex.joints[0] = static_cast<uint16_t>(out.jointCount);
            vertex.weights[0] = 65535;
            continue;
        }
        cgltf_uint j[4], w[4];
        require(cgltf_accessor_read_uint(joints, i, j, 4) &&
                cgltf_accessor_read_uint(weights, i, w, 4), "Cannot decode skin");
        // Expand UNORM8 to UNORM16 exactly, without a floating-point round trip.
        const unsigned scale = weights->component_type == cgltf_component_type_r_8u ? 257u : 1u;
        unsigned sum = 0;
        for (int k = 0; k < 4; ++k) {
            require(j[k] < out.jointCount, "Skin joint outside palette");
            vertex.joints[k] = static_cast<uint16_t>(j[k]);
            vertex.weights[k] = static_cast<uint16_t>(w[k] * scale);
            sum += vertex.weights[k];
        }
        require(sum == 65535, "Skin weights do not sum to one");
    }
}

const cgltf_mesh& select(const cgltf_data& file, bool weapon) {
    const cgltf_mesh* mesh = nullptr;
    for (size_t i = 0; i < file.nodes_count; ++i) {
        const auto& node = file.nodes[i];
        if (!node.mesh) continue;
        if (weapon ? (!node.name || std::strcmp(node.name, "Rift_32") || node.skin)
                   : (node.skin != file.skins)) continue;
        require(!mesh, "Ambiguous mesh selection");
        mesh = node.mesh;
    }
    require(mesh && mesh->primitives_count, weapon ? "Missing Rift_32" : "Missing skinned actor");
    return *mesh;
}

Mesh build(const detail::Glb& body, const detail::Glb* rift = nullptr) {
    const auto& data = *body.data;
    require(data.skins_count == 1, "Expected one actor skin");
    const auto joints = data.skins[0].joints_count;
    require(joints == 72 || (joints == 127 && !rift), "Unexpected skeleton or weapon pairing");
    const auto& actor = select(data, false);
    const auto* blade = rift ? &select(*rift->data, true) : nullptr;

    // Reserve before decoding both files, including the HQ actor. This avoids
    // transient copies of the large skinned vertex buffer during vector growth.
    size_t vertices = 0, indices = 0;
    for (const auto* source : {&actor, blade}) {
        if (!source) continue;
        require(source->primitives_count <= 64, "Too many draw calls");
        for (size_t i = 0; i < source->primitives_count; ++i) {
            const auto& p = source->primitives[i];
            require(p.type == cgltf_primitive_type_triangles && p.indices &&
                    p.indices->count % 3 == 0 && !p.targets_count, "Expected indexed triangles");
            vertices += p.attributes[0].data->count;
            indices += p.indices->count;
            require(vertices <= 1200000 && indices <= 5000000, "Geometry budget exceeded");
        }
    }

    Mesh mesh;
    mesh.jointCount = static_cast<uint32_t>(joints);
    mesh.vertices.reserve(vertices);
    mesh.indices.reserve(indices);
    Palette palette(mesh);
    for (size_t i = 0; i < actor.primitives_count; ++i) append(palette, actor.primitives[i], false);
    if (blade) {
        for (size_t i = 0; i < blade->primitives_count; ++i) append(palette, blade->primitives[i], true);
        ++mesh.jointCount;
    }
    return mesh;
}

} // namespace

Mesh loadMesh(const std::string& glbPath, const std::string& riftPath) {
    detail::Glb body(glbPath);
    if (riftPath.empty()) return build(body);
    detail::Glb rift(riftPath);
    return build(body, &rift);
}

Mesh loadMesh(GlbView glb, GlbView rift) {
    detail::Glb body(glb);
    if (!rift.data && !rift.size) return build(body);
    detail::Glb blade(rift);
    return build(body, &blade);
}

} // namespace titan
