#pragma once
#include "bridge.hpp"
#include <algorithm>
#include <array>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

// YTX1 (pack_sky.py). load records on its own pool, never touches the XR queue.
// Submit upload once, before sampling. Call retire after its fence and destroy
// only after all frames referencing these descriptors have finished.
struct Textures {
    VkDescriptorSetLayout layout = VK_NULL_HANDLE;
    VkDescriptorSet sets[1024]{};
    VkCommandBuffer upload = VK_NULL_HANDLE;

    Textures() = default;
    Textures(const Textures&) = delete;
    Textures& operator=(const Textures&) = delete;

    #include "materials.inl"

    void load(const XrGpu& g, const std::string& dir, uint32_t count, uint32_t crc) {
        if (device) throw std::runtime_error("Textures already loaded");
        device = g.device;
        try {
            std::ifstream in(dir + "textures.bin", std::ios::binary | std::ios::ate);
            const auto length = in.tellg();
            if (!in || length < 8) throw std::runtime_error("Missing or empty textures.bin");
            in.seekg(0);
            uint32_t header[2]{};
            read(in, header, sizeof header);
            if (std::memcmp(header, "YTX1", 4) || !header[1] || header[1] > 512)
                throw std::runtime_error("Invalid YTX1 header");
            VkDeviceSize remaining = VkDeviceSize(length) - sizeof header;
            VkPhysicalDeviceProperties properties{};
            vkGetPhysicalDeviceProperties(g.physical, &properties);
            vkGetPhysicalDeviceMemoryProperties(g.physical, &memory);
            const auto alignment = std::max<VkDeviceSize>(4, properties.limits.optimalBufferCopyOffsetAlignment);
            VkFormatProperties fmt{};
            vkGetPhysicalDeviceFormatProperties(g.physical, format, &fmt);
            constexpr VkFormatFeatureFlags required = VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT |
                VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT | VK_FORMAT_FEATURE_BLIT_SRC_BIT |
                VK_FORMAT_FEATURE_BLIT_DST_BIT;
            if ((fmt.optimalTilingFeatures & required) != required)
                throw std::runtime_error("RGBA8 sRGB linear blits unsupported");
            vkGetPhysicalDeviceFormatProperties(g.physical, linearFormat, &fmt);
            if ((fmt.optimalTilingFeatures & required) != required)
                throw std::runtime_error("RGBA8 UNORM linear blits unsupported");
            // Optional offline mip levels for alpha-tested foliage only.
            // A missing/partial sidecar keeps the original GPU blit path.
            std::ifstream alpha(dir + "alpha.bin", std::ios::binary | std::ios::ate);
            std::array<Tail, 400> tails{};
            if (!readTails(alpha, VkDeviceSize(length), tails)) tails.fill({});
            prepare(g.family, header[1]+std::min(512u,count));
            for (uint32_t i = 0; i < header[1]; ++i) {
                uint32_t record[4]{};
                if (remaining < sizeof record) throw std::runtime_error("Short YTX1 record");
                read(in, record, sizeof record);
                remaining -= sizeof record;
                const auto [slot, w, h, wrap] = record;
                if (slot >= 512 || baseViews[slot].imageView || wrap > 3 || !w || !h ||
                    w > properties.limits.maxImageDimension2D || h > properties.limits.maxImageDimension2D ||
                    (slot == 0 && (w != 1 || h != 1)))
                    throw std::runtime_error("Invalid YTX1 dimensions, wrap or slot");
                const VkDeviceSize bytes = VkDeviceSize(w) * h * 4;
                if (bytes > remaining) throw std::runtime_error("Short YTX1 pixel data");
                remaining -= bytes;
                // Stream straight to the mapped upload allocation. One extra
                // 423 MiB heap copy here would compete with world geometry.
                const Tail tail = slot < tails.size() ? tails[slot] : Tail{};
                const auto extra = tail.w == w && tail.h == h ? tail.length : 0u;
                if (staging.empty() || staging.back().used + bytes + extra > staging.back().capacity)
                    stage(std::max<VkDeviceSize>(32ull << 20, bytes + extra));
                auto& s = staging.back();
                auto* dst = static_cast<unsigned char*>(s.mapped) + s.used;
                if (slot == 0) {
                    uint32_t white;
                    read(in, &white, 4);
                    if (white != 0xffffffffu) throw std::runtime_error("Nonwhite YTX1 slot 0");
                    std::memcpy(dst, &white, 4);
                } else {
                    read(in, dst, bytes);
                }
                uint32_t levels = 1;
                if (slot < 400)
                    for (uint32_t n = std::max(w, h); n > 1; n >>= 1) ++levels;
                bool prepared = false;
                if (extra) {
                    alpha.seekg(tail.offset);
                    prepared = bool(alpha.read(reinterpret_cast<char*>(dst + bytes), extra));
                }
                baseViews[slot] = add(w, h, levels, wrap, s, prepared, format, prepared);
                s.used = (s.used + bytes + extra + alignment - 1) & ~(alignment - 1);
            }
            if (remaining || !baseViews[0].imageView) throw std::runtime_error("Unexpected YTX1 tail or missing white");
            loadMaterials(dir,count,crc,properties.limits.maxImageDimension2D,alignment);
            for (auto& s : staging) {
                if (!s.coherent) {
                    VkMappedMemoryRange range{VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE};
                    range.memory = s.mem;
                    range.size = VK_WHOLE_SIZE;
                    check(vkFlushMappedMemoryRanges(device, 1, &range), "flush");
                }
                vkUnmapMemory(device, s.mem);
                s.mapped = nullptr;
            }
            check(vkEndCommandBuffer(upload), "end upload");
        } catch (...) {
            destroy();
            throw;
        }
    }

    void retire() noexcept {
        if (!device) return;
        if (commands) vkDestroyCommandPool(device, commands, nullptr);
        commands = VK_NULL_HANDLE;
        upload = VK_NULL_HANDLE;
        for (auto& s : staging) {
            if (s.mapped) vkUnmapMemory(device, s.mem);
            if (s.buffer) vkDestroyBuffer(device, s.buffer, nullptr);
            if (s.mem) vkFreeMemory(device, s.mem, nullptr);
        }
        staging.clear();
    }

    void destroy() noexcept {
        if (!device) return;
        retire();
        if (pool) vkDestroyDescriptorPool(device, pool, nullptr);
        if (layout) vkDestroyDescriptorSetLayout(device, layout, nullptr);
        pool = VK_NULL_HANDLE;
        layout = VK_NULL_HANDLE;
        for (auto& set : sets) set = VK_NULL_HANDLE;
        for (auto& sampler : samplers) {
            if (sampler) vkDestroySampler(device, sampler, nullptr);
            sampler = VK_NULL_HANDLE;
        }
        for (auto& t : images) {
            if (t.view) vkDestroyImageView(device, t.view, nullptr);
            if (t.image) vkDestroyImage(device, t.image, nullptr);
            if (t.mem) vkFreeMemory(device, t.mem, nullptr);
        }
        images.clear();baseViews.fill({});materials.clear();slots.clear();secondary.clear();
        device = VK_NULL_HANDLE;
    }

private:
    static constexpr VkFormat format = VK_FORMAT_R8G8B8A8_SRGB;
    static constexpr VkDescriptorType type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    struct Tail {
        uint32_t w{}, h{}, length{};
        std::streamoff offset{};
    };
    static bool readTails(std::ifstream& file, VkDeviceSize sourceSize, std::array<Tail, 400>& table) {
        if (!file) return false;
        const std::streamoff end = file.tellg();
        if (end < 16) return false;
        file.seekg(0);
        uint32_t head[2]{};
        uint64_t expectedSize{};
        if (!file.read(reinterpret_cast<char*>(head), sizeof head) ||
            !file.read(reinterpret_cast<char*>(&expectedSize), sizeof expectedSize) ||
            std::memcmp(head, "YAM1", 4) || expectedSize != sourceSize ||
            head[1] == 0 || head[1] >= table.size()) return false;
        std::streamoff pos = 16;
        for (uint32_t i = 0; i < head[1]; ++i) {
            uint32_t fields[4]{};
            if (!file.read(reinterpret_cast<char*>(fields), sizeof fields)) return false;
            const auto [slot, w, h, bytes] = fields;
            pos += sizeof fields;
            if (!slot || slot >= table.size() || table[slot].length || !w || !h ||
                w > 65536 || h > 65536 || !bytes || pos + bytes > end) return false;
            uint64_t required = 0;
            for (uint32_t x = w, y = h; x > 1 || y > 1;) {
                x = std::max(x / 2, 1u);
                y = std::max(y / 2, 1u);
                required += uint64_t(x) * y * 4;
            }
            if (required != bytes) return false;
            table[slot] = {w, h, bytes, pos};
            pos += bytes;
            file.seekg(pos);
        }
        return pos == end && file.good();
    }
    struct Stage {
        VkBuffer buffer{};
        VkDeviceMemory mem{};
        VkDeviceSize used{}, capacity{};
        void* mapped{};
        bool coherent{};
    };
    struct Image {
        VkImage image{};
        VkDeviceMemory mem{};
        VkImageView view{};
    };
    VkDevice device{};
    VkPhysicalDeviceMemoryProperties memory{};
    VkCommandPool commands{};
    VkDescriptorPool pool{};
    VkSampler samplers[4]{};
    std::vector<Stage> staging;
    std::vector<Image> images;

    static void read(std::ifstream& in, void* data, VkDeviceSize size) {
        if (!in.read(static_cast<char*>(data), static_cast<std::streamsize>(size)))
            throw std::runtime_error("Missing or truncated texture data");
    }
    static void check(VkResult result, const char* where) {
        if (result != VK_SUCCESS)
            throw std::runtime_error(std::string("Texture ") + where + ": " + std::to_string(result));
    }
    uint32_t memoryType(uint32_t bits, VkMemoryPropertyFlags flags, VkMemoryPropertyFlags prefer = 0) {
        uint32_t fallback = UINT32_MAX;
        for (uint32_t i = 0; i < memory.memoryTypeCount; ++i) {
            const auto f = memory.memoryTypes[i].propertyFlags;
            if (!(bits & (1u << i)) || (f & flags) != flags) continue;
            if ((f & prefer) == prefer) return i;
            fallback = i;
        }
        if (fallback == UINT32_MAX) throw std::runtime_error("No compatible texture memory type");
        return fallback;
    }
    void prepare(uint32_t family, uint32_t count) {
        VkCommandPoolCreateInfo cp{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        cp.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
        cp.queueFamilyIndex = family;
        check(vkCreateCommandPool(device, &cp, nullptr, &commands), "command pool");
        VkCommandBufferAllocateInfo ca{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        ca.commandPool = commands;
        ca.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        ca.commandBufferCount = 1;
        check(vkAllocateCommandBuffers(device, &ca, &upload), "command buffer");
        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        check(vkBeginCommandBuffer(upload, &begin), "begin upload");
        VkDescriptorSetLayoutBinding bind[bindings]{};
        for(unsigned i=0;i<bindings;i++)bind[i]={i,type,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr};
        VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        li.bindingCount = bindings;
        li.pBindings = bind;
        check(vkCreateDescriptorSetLayout(device, &li, nullptr, &layout), "layout");
        VkDescriptorPoolSize ps{type, count*bindings};
        VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        pi.maxSets = count;
        pi.poolSizeCount = 1;
        pi.pPoolSizes = &ps;
        check(vkCreateDescriptorPool(device, &pi, nullptr, &pool), "descriptor pool");
        for (unsigned i = 0; i < 4; ++i) {
            VkSamplerCreateInfo ci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
            ci.magFilter = ci.minFilter = VK_FILTER_LINEAR;
            ci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
            ci.addressModeU = (i & 1) ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE : VK_SAMPLER_ADDRESS_MODE_REPEAT;
            ci.addressModeV = (i & 2) ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE : VK_SAMPLER_ADDRESS_MODE_REPEAT;
            ci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
            ci.maxLod = VK_LOD_CLAMP_NONE;
            check(vkCreateSampler(device, &ci, nullptr, &samplers[i]), "sampler");
        }
        images.reserve(count);
    }
    void stage(VkDeviceSize capacity) {
        auto& s = staging.emplace_back();
        s.capacity = capacity;
        VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        bi.size = capacity;
        bi.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
        check(vkCreateBuffer(device, &bi, nullptr, &s.buffer), "staging buffer");
        VkMemoryRequirements req;
        vkGetBufferMemoryRequirements(device, s.buffer, &req);
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ai.allocationSize = req.size;
        ai.memoryTypeIndex = memoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT,
                                       VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        s.coherent = (memory.memoryTypes[ai.memoryTypeIndex].propertyFlags & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT) != 0;
        check(vkAllocateMemory(device, &ai, nullptr, &s.mem), "staging memory");
        check(vkBindBufferMemory(device, s.buffer, s.mem, 0), "bind staging");
        check(vkMapMemory(device, s.mem, 0, VK_WHOLE_SIZE, 0, &s.mapped), "map staging");
    }

    Info add(uint32_t w, uint32_t h, uint32_t levels, uint32_t wrap, const Stage& s, bool prepared, VkFormat pixelFormat, bool alphaTail, bool cube=false) {
        auto& t = images.emplace_back();
        VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        const uint32_t layers=cube?6:1;
        if(cube)ci.flags=VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT;
        ci.imageType = VK_IMAGE_TYPE_2D;
        ci.format = pixelFormat;
        ci.extent = {w, h, 1};
        ci.mipLevels = levels;
        ci.arrayLayers = layers;
        ci.samples = VK_SAMPLE_COUNT_1_BIT;
        ci.tiling = VK_IMAGE_TILING_OPTIMAL;
        ci.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        if (!prepared && levels > 1) ci.usage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
        check(vkCreateImage(device, &ci, nullptr, &t.image), "image");
        VkMemoryRequirements req;
        vkGetImageMemoryRequirements(device, t.image, &req);
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ai.allocationSize = req.size;
        ai.memoryTypeIndex = memoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        check(vkAllocateMemory(device, &ai, nullptr, &t.mem), "image memory");
        check(vkBindImageMemory(device, t.image, t.mem, 0), "bind image");
        VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vi.image = t.image;
        vi.viewType = cube ? VK_IMAGE_VIEW_TYPE_CUBE : VK_IMAGE_VIEW_TYPE_2D;
        vi.format = pixelFormat;
        // A 1x1 alpha test is binary and a nearly flat 2x2 mip can quantize
        // the entire canopy away. Keep the last resolvable 3x3/4x4 silhouette.
        uint32_t sampleLevels = levels;
        if (alphaTail)
            while (sampleLevels > 1 && (std::min(w, h) >> (sampleLevels - 1)) < 3) --sampleLevels;
        vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, sampleLevels, 0, layers};
        check(vkCreateImageView(device, &vi, nullptr, &t.view), "view");
        auto transition = [&](uint32_t first, uint32_t n, VkImageLayout oldLayout, VkImageLayout newLayout,
                              VkAccessFlags src, VkAccessFlags dst, VkPipelineStageFlags from,
                              VkPipelineStageFlags to) {
            VkImageMemoryBarrier barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
            barrier.srcAccessMask = src;
            barrier.dstAccessMask = dst;
            barrier.oldLayout = oldLayout;
            barrier.newLayout = newLayout;
            barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barrier.image = t.image;
            barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, first, n, 0, layers};
            vkCmdPipelineBarrier(upload, from, to, 0, 0, nullptr, 0, nullptr, 1, &barrier);
        };
        constexpr auto dst = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        constexpr auto src = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        constexpr auto readOnly = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        constexpr auto transfer = VK_PIPELINE_STAGE_TRANSFER_BIT;
        transition(0, levels, VK_IMAGE_LAYOUT_UNDEFINED, dst, 0, VK_ACCESS_TRANSFER_WRITE_BIT,
                   VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, transfer);
        // All YAM1 offsets are RGBA8 block-aligned. One copy command per image.
        VkBufferImageCopy regions[32]{};
        const uint32_t copies = prepared ? levels : 1;
        VkDeviceSize offset = s.used;
        for (uint32_t i = 0; i < copies; ++i) {
            const uint32_t mw = std::max(1u, w >> i), mh = std::max(1u, h >> i);
            regions[i].bufferOffset = offset;
            regions[i].imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, i, 0, layers};
            regions[i].imageExtent = {mw, mh, 1};
            offset += VkDeviceSize(mw) * mh * 4 * layers;
        }
        vkCmdCopyBufferToImage(upload, s.buffer, t.image, dst, copies, regions);
        for (uint32_t i = copies; i < levels; ++i) {
            transition(i - 1, 1, dst, src, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT,
                       transfer, transfer);
            VkImageBlit blit{};
            blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, i - 1, 0, 1};
            blit.srcOffsets[1] = {int32_t(w), int32_t(h), 1};
            w = std::max(1u, w / 2);
            h = std::max(1u, h / 2);
            blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, i, 0, layers};
            blit.dstOffsets[1] = {int32_t(w), int32_t(h), 1};
            vkCmdBlitImage(upload, t.image, src, t.image, dst, 1, &blit, VK_FILTER_LINEAR);
        }
        if (!prepared && levels > 1)
            transition(0, levels - 1, src, readOnly, VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT,
                       VK_ACCESS_SHADER_READ_BIT, transfer, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
        transition(levels - copies, copies, dst, readOnly, VK_ACCESS_TRANSFER_WRITE_BIT,
                   VK_ACCESS_SHADER_READ_BIT, transfer, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
        return {samplers[wrap], t.view, readOnly};
    }
};
