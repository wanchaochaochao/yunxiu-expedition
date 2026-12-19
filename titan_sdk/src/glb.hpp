#pragma once

#include <titan/glb.hpp>
#include <cgltf.h>

#include <cstdint>
#include <cstring>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <string>

namespace titan::detail {

// Owns the input for file loads. In-memory GLBs can point directly into the
// caller's buffer, so this parser is intentionally scoped to the loading call.
struct Glb {
    std::unique_ptr<uint8_t[]> bytes;
    std::unique_ptr<cgltf_data, decltype(&cgltf_free)> data{nullptr, &cgltf_free};

    explicit Glb(const std::string& path) {
        std::ifstream file(path, std::ios::binary | std::ios::ate);
        const auto length = static_cast<std::streamoff>(file.tellg());
        if (length < 20 || length > static_cast<std::streamoff>(maxSize))
            throw std::runtime_error("Cannot open GLB or invalid file size: " + path);
        bytes.reset(new uint8_t[length]);
        if (!file.seekg(0).read(reinterpret_cast<char*>(bytes.get()), length))
            throw std::runtime_error("Incomplete GLB read: " + path);
        parse({bytes.get(), static_cast<std::size_t>(length)});
    }

    explicit Glb(GlbView view) {
        if (!view.data || view.size < 20 || view.size > maxSize)
            throw std::runtime_error("Invalid GLB byte span");
        if (reinterpret_cast<std::uintptr_t>(view.data) % 4) {
            bytes.reset(new uint8_t[view.size]);
            std::memcpy(bytes.get(), view.data, view.size);
            view.data = bytes.get();
        }
        parse(view);
    }

private:
    static constexpr std::size_t maxSize = 96u << 20;

    void parse(GlbView view) {
        cgltf_options options{};
        options.type = cgltf_file_type_glb;
        cgltf_data* raw{};
        if (cgltf_parse(&options, view.data, view.size, &raw) != cgltf_result_success)
            throw std::runtime_error("Invalid GLB container");
        data.reset(raw);
        if (raw->buffers_count != 1 || raw->buffers[0].uri || !raw->bin ||
            raw->buffers[0].size > raw->bin_size ||
            cgltf_load_buffers(&options, raw, nullptr) != cgltf_result_success)
            throw std::runtime_error("Expected one embedded GLB buffer");

        // Check ranges before cgltf_validate traverses triangle indices.
        for (std::size_t i = 0; i < raw->buffer_views_count; ++i) {
            const auto& v = raw->buffer_views[i];
            if (!v.buffer || v.has_meshopt_compression || v.offset > v.buffer->size ||
                v.size > v.buffer->size - v.offset)
                throw std::runtime_error("Invalid GLB buffer view");
        }
        for (std::size_t i = 0; i < raw->accessors_count; ++i) {
            const auto& a = raw->accessors[i];
            const auto* v = a.buffer_view;
            const auto unit = cgltf_component_size(a.component_type);
            const auto width = cgltf_calc_size(a.type, a.component_type);
            if (!v || a.is_sparse || !unit || !width || !a.count || a.stride < width ||
                a.offset > v->size || width > v->size - a.offset ||
                (v->offset + a.offset) % unit || a.stride % unit ||
                a.count - 1 > (v->size - a.offset - width) / a.stride)
                throw std::runtime_error("Invalid GLB accessor");
        }
        if (cgltf_validate(raw) != cgltf_result_success)
            throw std::runtime_error("GLB validation failed");
    }
};

} // namespace titan::detail
