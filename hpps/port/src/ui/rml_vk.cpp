#include "ui/rml_vk.h"

#ifndef VK_NO_PROTOTYPES
#define VK_NO_PROTOTYPES
#endif
#include <vulkan/vulkan.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <deque>
#include <memory>

#include "rml_vs.h"
#include "rml_ps.h"

namespace ui {
namespace {

constexpr int kSlots = 4;
constexpr VkDeviceSize kVertexBytes = 4u << 20, kIndexBytes = 1u << 20;

#define VKFN(X)                                                                                                       \
    X(vkGetPhysicalDeviceMemoryProperties) X(vkCreateBuffer) X(vkDestroyBuffer) X(vkGetBufferMemoryRequirements)      \
    X(vkAllocateMemory) X(vkFreeMemory) X(vkBindBufferMemory) X(vkMapMemory) X(vkCreateImage) X(vkDestroyImage)       \
    X(vkGetImageMemoryRequirements) X(vkBindImageMemory) X(vkCreateImageView) X(vkDestroyImageView)                   \
    X(vkCreateSampler) X(vkCreateDescriptorSetLayout) X(vkCreatePipelineLayout) X(vkCreateShaderModule)               \
    X(vkDestroyShaderModule) X(vkCreateGraphicsPipelines) X(vkCreateDescriptorPool) X(vkAllocateDescriptorSets)       \
    X(vkFreeDescriptorSets) X(vkUpdateDescriptorSets) X(vkCreateCommandPool) X(vkAllocateCommandBuffers)              \
    X(vkFreeCommandBuffers) X(vkBeginCommandBuffer) X(vkEndCommandBuffer) X(vkCmdPipelineBarrier)                     \
    X(vkCmdCopyBufferToImage) X(vkQueueSubmit) X(vkQueueWaitIdle) X(vkCmdBindPipeline) X(vkCmdBindVertexBuffers)       \
    X(vkCmdBindIndexBuffer) X(vkCmdBindDescriptorSets) X(vkCmdPushConstants) X(vkCmdSetViewport) X(vkCmdSetScissor)   \
    X(vkCmdDrawIndexed)
#define DECLARE(f) PFN_##f f;
struct Fn {
    VKFN(DECLARE)
} vk;
#undef DECLARE

struct Geometry {
    std::vector<Rml::Vertex> vertices;
    std::vector<int> indices;
};

struct Texture {
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VkDescriptorSet set = VK_NULL_HANDLE;
};

struct Push {
    float c[4][4];
    float translate[2];
};

struct Slot {
    VkBuffer vb = VK_NULL_HANDLE, ib = VK_NULL_HANDLE;
    VkDeviceMemory vm = VK_NULL_HANDLE, im = VK_NULL_HANDLE;
    char *vp = nullptr, *ip = nullptr;
    VkDeviceSize vused = 0, iused = 0;
};

struct State {
    XgpuVkInfo vi{};
    VkDevice dev = VK_NULL_HANDLE;
    VkPhysicalDeviceMemoryProperties mem{};
    VkDescriptorSetLayout set_layout = VK_NULL_HANDLE;
    VkPipelineLayout layout = VK_NULL_HANDLE;
    VkPipeline pipeline = VK_NULL_HANDLE;
    VkSampler sampler = VK_NULL_HANDLE;
    VkDescriptorPool pool = VK_NULL_HANDLE;
    VkCommandPool cmd_pool = VK_NULL_HANDLE;
    Slot slots[kSlots];
    uint64_t frame = 0;
    Texture* white = nullptr;
    std::deque<std::pair<uint64_t, Texture*>> dead;
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    int width = 1, height = 1;
    bool scissor = false;
    VkRect2D scissor_rect{};
    float matrix[4][4]{};
    bool full = false;
} st;

int MemoryType(uint32_t bits, VkMemoryPropertyFlags want) {
    for (uint32_t i = 0; i < st.mem.memoryTypeCount; i++)
        if ((bits & (1u << i)) && (st.mem.memoryTypes[i].propertyFlags & want) == want) return int(i);
    return -1;
}

bool MakeBuffer(VkDeviceSize size, VkBufferUsageFlags usage, VkBuffer* buf, VkDeviceMemory* mem, char** mapped) {
    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bi.size = size;
    bi.usage = usage;
    if (vk.vkCreateBuffer(st.dev, &bi, nullptr, buf) != VK_SUCCESS) return false;
    VkMemoryRequirements req;
    vk.vkGetBufferMemoryRequirements(st.dev, *buf, &req);
    int type = MemoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize = req.size;
    ai.memoryTypeIndex = uint32_t(type);
    if (type < 0 || vk.vkAllocateMemory(st.dev, &ai, nullptr, mem) != VK_SUCCESS) return false;
    vk.vkBindBufferMemory(st.dev, *buf, *mem, 0);
    return vk.vkMapMemory(st.dev, *mem, 0, size, 0, reinterpret_cast<void**>(mapped)) == VK_SUCCESS;
}

VkShaderModule Shader(const void* code, size_t size) {
    VkShaderModuleCreateInfo si{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    si.codeSize = size;
    si.pCode = static_cast<const uint32_t*>(code);
    VkShaderModule m = VK_NULL_HANDLE;
    vk.vkCreateShaderModule(st.dev, &si, nullptr, &m);
    return m;
}

bool MakePipeline() {
    VkDescriptorSetLayoutBinding b{};
    b.binding = 0;
    b.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    b.descriptorCount = 1;
    b.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    li.bindingCount = 1;
    li.pBindings = &b;
    if (vk.vkCreateDescriptorSetLayout(st.dev, &li, nullptr, &st.set_layout) != VK_SUCCESS) return false;
    VkPushConstantRange pr{VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(Push)};
    VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pl.setLayoutCount = 1;
    pl.pSetLayouts = &st.set_layout;
    pl.pushConstantRangeCount = 1;
    pl.pPushConstantRanges = &pr;
    if (vk.vkCreatePipelineLayout(st.dev, &pl, nullptr, &st.layout) != VK_SUCCESS) return false;

    VkShaderModule vs = Shader(k_rml_vs, sizeof k_rml_vs), ps = Shader(k_rml_ps, sizeof k_rml_ps);
    VkPipelineShaderStageCreateInfo stages[2] = {{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO},
                                                 {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}};
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT, stages[0].module = vs, stages[0].pName = "vs_main";
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT, stages[1].module = ps, stages[1].pName = "ps_main";

    VkVertexInputBindingDescription vb{0, sizeof(Rml::Vertex), VK_VERTEX_INPUT_RATE_VERTEX};
    VkVertexInputAttributeDescription va[3] = {
        {0, 0, VK_FORMAT_R32G32_SFLOAT, uint32_t(offsetof(Rml::Vertex, position))},
        {1, 0, VK_FORMAT_R8G8B8A8_UNORM, uint32_t(offsetof(Rml::Vertex, colour))},
        {2, 0, VK_FORMAT_R32G32_SFLOAT, uint32_t(offsetof(Rml::Vertex, tex_coord))}};
    VkPipelineVertexInputStateCreateInfo vin{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    vin.vertexBindingDescriptionCount = 1;
    vin.pVertexBindingDescriptions = &vb;
    vin.vertexAttributeDescriptionCount = 3;
    vin.pVertexAttributeDescriptions = va;
    VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    vp.viewportCount = vp.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    rs.polygonMode = VK_POLYGON_MODE_FILL;
    rs.cullMode = VK_CULL_MODE_NONE;
    rs.lineWidth = 1.0f;
    VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineColorBlendAttachmentState ba{};
    ba.blendEnable = VK_TRUE;
    ba.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
    ba.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    ba.colorBlendOp = VK_BLEND_OP_ADD;
    ba.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    ba.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    ba.alphaBlendOp = VK_BLEND_OP_ADD;
    ba.colorWriteMask = 0xF;
    VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    cb.attachmentCount = 1;
    cb.pAttachments = &ba;
    VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    VkDynamicState dyn[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dy{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dy.dynamicStateCount = 2;
    dy.pDynamicStates = dyn;
    VkFormat format = VkFormat(st.vi.window_format);
    VkPipelineRenderingCreateInfo ri{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    ri.colorAttachmentCount = 1;
    ri.pColorAttachmentFormats = &format;
    VkGraphicsPipelineCreateInfo gi{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    gi.pNext = &ri;
    gi.stageCount = 2;
    gi.pStages = stages;
    gi.pVertexInputState = &vin;
    gi.pInputAssemblyState = &ia;
    gi.pViewportState = &vp;
    gi.pRasterizationState = &rs;
    gi.pMultisampleState = &ms;
    gi.pDepthStencilState = &ds;
    gi.pColorBlendState = &cb;
    gi.pDynamicState = &dy;
    gi.layout = st.layout;
    VkResult r = vk.vkCreateGraphicsPipelines(st.dev, VK_NULL_HANDLE, 1, &gi, nullptr, &st.pipeline);
    vk.vkDestroyShaderModule(st.dev, vs, nullptr);
    vk.vkDestroyShaderModule(st.dev, ps, nullptr);
    return r == VK_SUCCESS;
}

void FreeTexture(Texture* t) {
    if (t->set) vk.vkFreeDescriptorSets(st.dev, st.pool, 1, &t->set);
    if (t->view) vk.vkDestroyImageView(st.dev, t->view, nullptr);
    if (t->image) vk.vkDestroyImage(st.dev, t->image, nullptr);
    if (t->memory) vk.vkFreeMemory(st.dev, t->memory, nullptr);
    delete t;
}

Texture* Upload(const void* pixels, uint32_t w, uint32_t h) {
    auto t = std::make_unique<Texture>();
    const VkDeviceSize bytes = VkDeviceSize(w) * h * 4;
    VkBuffer staging = VK_NULL_HANDLE;
    VkDeviceMemory staging_mem = VK_NULL_HANDLE;
    char* p = nullptr;
    if (!MakeBuffer(bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, &staging, &staging_mem, &p)) return nullptr;
    std::memcpy(p, pixels, size_t(bytes));

    VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ii.imageType = VK_IMAGE_TYPE_2D;
    ii.format = VK_FORMAT_R8G8B8A8_UNORM;
    ii.extent = {w, h, 1};
    ii.mipLevels = ii.arrayLayers = 1;
    ii.samples = VK_SAMPLE_COUNT_1_BIT;
    ii.tiling = VK_IMAGE_TILING_OPTIMAL;
    ii.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    bool ok = vk.vkCreateImage(st.dev, &ii, nullptr, &t->image) == VK_SUCCESS;
    if (ok) {
        VkMemoryRequirements req;
        vk.vkGetImageMemoryRequirements(st.dev, t->image, &req);
        int type = MemoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ai.allocationSize = req.size;
        ai.memoryTypeIndex = uint32_t(type);
        ok = type >= 0 && vk.vkAllocateMemory(st.dev, &ai, nullptr, &t->memory) == VK_SUCCESS &&
             vk.vkBindImageMemory(st.dev, t->image, t->memory, 0) == VK_SUCCESS;
    }
    if (ok) {
        VkCommandBufferAllocateInfo ci{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        ci.commandPool = st.cmd_pool;
        ci.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        ci.commandBufferCount = 1;
        VkCommandBuffer c = VK_NULL_HANDLE;
        ok = vk.vkAllocateCommandBuffers(st.dev, &ci, &c) == VK_SUCCESS;
        if (ok) {
            VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
            bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
            vk.vkBeginCommandBuffer(c, &bi);
            VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
            b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            b.image = t->image;
            b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            b.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            b.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            vk.vkCmdPipelineBarrier(c, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0,
                                    nullptr, 1, &b);
            VkBufferImageCopy region{};
            region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
            region.imageExtent = {w, h, 1};
            vk.vkCmdCopyBufferToImage(c, staging, t->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
            b.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            b.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            b.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
            vk.vkCmdPipelineBarrier(c, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0,
                                    nullptr, 0, nullptr, 1, &b);
            vk.vkEndCommandBuffer(c);
            VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
            si.commandBufferCount = 1;
            si.pCommandBuffers = &c;
            VkQueue q = static_cast<VkQueue>(st.vi.queue);
            ok = vk.vkQueueSubmit(q, 1, &si, VK_NULL_HANDLE) == VK_SUCCESS && vk.vkQueueWaitIdle(q) == VK_SUCCESS;
            vk.vkFreeCommandBuffers(st.dev, st.cmd_pool, 1, &c);
        }
    }
    vk.vkDestroyBuffer(st.dev, staging, nullptr);
    vk.vkFreeMemory(st.dev, staging_mem, nullptr);
    if (ok) {
        VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vi.image = t->image;
        vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vi.format = VK_FORMAT_R8G8B8A8_UNORM;
        vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        ok = vk.vkCreateImageView(st.dev, &vi, nullptr, &t->view) == VK_SUCCESS;
    }
    if (ok) {
        VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        ai.descriptorPool = st.pool;
        ai.descriptorSetCount = 1;
        ai.pSetLayouts = &st.set_layout;
        ok = vk.vkAllocateDescriptorSets(st.dev, &ai, &t->set) == VK_SUCCESS;
    }
    if (ok) {
        VkDescriptorImageInfo di{st.sampler, t->view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        w.dstSet = t->set;
        w.descriptorCount = 1;
        w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        w.pImageInfo = &di;
        vk.vkUpdateDescriptorSets(st.dev, 1, &w, 0, nullptr);
    }
    if (!ok) {
        std::fprintf(stderr, "[UI] a %ux%u texture could not be made\n", w, h);
        FreeTexture(t.release());
        return nullptr;
    }
    return t.release();
}

}

bool RmlVk::Init(const XgpuVkInfo& vi) {
    st.vi = vi;
    st.dev = static_cast<VkDevice>(vi.device);
#define LOAD(f)                                                                    \
    if (!(vk.f = reinterpret_cast<PFN_##f>(vi.proc(#f)))) {                        \
        std::fprintf(stderr, "[UI] Vulkan: no %s\n", #f);                          \
        return false;                                                              \
    }
    VKFN(LOAD)
#undef LOAD
    vk.vkGetPhysicalDeviceMemoryProperties(static_cast<VkPhysicalDevice>(vi.physical_device), &st.mem);

    VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    si.magFilter = si.minFilter = VK_FILTER_LINEAR;
    si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    si.maxLod = 0.0f;
    VkDescriptorPoolSize ps{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 512};
    VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pi.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
    pi.maxSets = 512;
    pi.poolSizeCount = 1;
    pi.pPoolSizes = &ps;
    VkCommandPoolCreateInfo ci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    ci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    ci.queueFamilyIndex = vi.queue_family;
    if (vk.vkCreateSampler(st.dev, &si, nullptr, &st.sampler) != VK_SUCCESS ||
        vk.vkCreateDescriptorPool(st.dev, &pi, nullptr, &st.pool) != VK_SUCCESS ||
        vk.vkCreateCommandPool(st.dev, &ci, nullptr, &st.cmd_pool) != VK_SUCCESS || !MakePipeline()) {
        std::fprintf(stderr, "[UI] Vulkan: the RmlUi pipeline could not be made\n");
        return false;
    }
    for (Slot& s : st.slots)
        if (!MakeBuffer(kVertexBytes, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, &s.vb, &s.vm, &s.vp) ||
            !MakeBuffer(kIndexBytes, VK_BUFFER_USAGE_INDEX_BUFFER_BIT, &s.ib, &s.im, &s.ip)) {
            std::fprintf(stderr, "[UI] Vulkan: no memory for the UI's vertices\n");
            return false;
        }
    const uint32_t white = 0xFFFFFFFFu;
    st.white = Upload(&white, 1, 1);
    return st.white != nullptr;
}

void RmlVk::Begin(void* cmd, int w, int h) {
    st.cmd = static_cast<VkCommandBuffer>(cmd);
    st.width = std::max(w, 1);
    st.height = std::max(h, 1);
    st.frame++;
    Slot& s = st.slots[st.frame % kSlots];
    s.vused = s.iused = 0;
    st.full = false;
    while (!st.dead.empty() && st.dead.front().first <= st.frame) {
        FreeTexture(st.dead.front().second);
        st.dead.pop_front();
    }
    vk.vkCmdBindPipeline(st.cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, st.pipeline);
    VkViewport vp{0, 0, float(st.width), float(st.height), 0, 1};
    vk.vkCmdSetViewport(st.cmd, 0, 1, &vp);
    st.scissor = false;
    SetTransform(nullptr);
}

void RmlVk::End() { st.cmd = VK_NULL_HANDLE; }

Rml::CompiledGeometryHandle RmlVk::CompileGeometry(Rml::Span<const Rml::Vertex> vertices, Rml::Span<const int> indices) {
    auto* g = new Geometry;
    g->vertices.assign(vertices.begin(), vertices.end());
    g->indices.assign(indices.begin(), indices.end());
    return Rml::CompiledGeometryHandle(g);
}

void RmlVk::RenderGeometry(Rml::CompiledGeometryHandle handle, Rml::Vector2f translation, Rml::TextureHandle texture) {
    const auto* g = reinterpret_cast<const Geometry*>(handle);
    if (!st.cmd || !g || g->indices.empty()) return;
    Slot& s = st.slots[st.frame % kSlots];
    const VkDeviceSize vb = g->vertices.size() * sizeof(Rml::Vertex), ib = g->indices.size() * sizeof(int);
    if (s.vused + vb > kVertexBytes || s.iused + ib > kIndexBytes) {
        if (!st.full) std::fprintf(stderr, "[UI] too much to draw in one frame: some of the panel left out\n");
        st.full = true;
        return;
    }
    std::memcpy(s.vp + s.vused, g->vertices.data(), size_t(vb));
    std::memcpy(s.ip + s.iused, g->indices.data(), size_t(ib));

    const auto* t = texture ? reinterpret_cast<const Texture*>(texture) : st.white;
    VkRect2D sc = st.scissor ? st.scissor_rect : VkRect2D{{0, 0}, {uint32_t(st.width), uint32_t(st.height)}};
    vk.vkCmdSetScissor(st.cmd, 0, 1, &sc);
    Push p{};
    std::memcpy(p.c, st.matrix, sizeof p.c);
    p.translate[0] = translation.x;
    p.translate[1] = translation.y;
    vk.vkCmdPushConstants(st.cmd, st.layout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof p, &p);
    vk.vkCmdBindDescriptorSets(st.cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, st.layout, 0, 1, &t->set, 0, nullptr);
    VkDeviceSize off = s.vused;
    vk.vkCmdBindVertexBuffers(st.cmd, 0, 1, &s.vb, &off);
    vk.vkCmdBindIndexBuffer(st.cmd, s.ib, s.iused, VK_INDEX_TYPE_UINT32);
    vk.vkCmdDrawIndexed(st.cmd, uint32_t(g->indices.size()), 1, 0, 0, 0);
    s.vused += (vb + 15) & ~VkDeviceSize(15);
    s.iused += (ib + 15) & ~VkDeviceSize(15);
}

void RmlVk::ReleaseGeometry(Rml::CompiledGeometryHandle handle) { delete reinterpret_cast<Geometry*>(handle); }

Rml::TextureHandle RmlVk::LoadTexture(Rml::Vector2i& dimensions, const Rml::String& source) {
    std::fprintf(stderr, "[UI] image %s not loaded (the panel has no image files)\n", source.c_str());
    dimensions = {0, 0};
    return 0;
}

Rml::TextureHandle RmlVk::GenerateTexture(Rml::Span<const Rml::byte> source, Rml::Vector2i dimensions) {
    if (dimensions.x <= 0 || dimensions.y <= 0 || source.size() < size_t(dimensions.x) * size_t(dimensions.y) * 4)
        return 0;
    return Rml::TextureHandle(Upload(source.data(), uint32_t(dimensions.x), uint32_t(dimensions.y)));
}

void RmlVk::ReleaseTexture(Rml::TextureHandle texture) {
    if (texture) st.dead.emplace_back(st.frame + kSlots, reinterpret_cast<Texture*>(texture));
}

void RmlVk::EnableScissorRegion(bool enable) { st.scissor = enable; }

void RmlVk::SetScissorRegion(Rml::Rectanglei r) {
    const int x0 = std::clamp(r.Left(), 0, st.width), y0 = std::clamp(r.Top(), 0, st.height);
    const int x1 = std::clamp(r.Right(), x0, st.width), y1 = std::clamp(r.Bottom(), y0, st.height);
    st.scissor_rect = {{x0, y0}, {uint32_t(x1 - x0), uint32_t(y1 - y0)}};
}

void RmlVk::SetTransform(const Rml::Matrix4f* transform) {
    const Rml::Matrix4f proj = Rml::Matrix4f::FromColumns({2.0f / float(st.width), 0, 0, 0},
                                                          {0, 2.0f / float(st.height), 0, 0}, {0, 0, 1, 0},
                                                          {-1, -1, 0, 1});
    const Rml::Matrix4f m = transform ? proj * *transform : proj;
    for (int c = 0; c < 4; c++)
        for (int r = 0; r < 4; r++) st.matrix[c][r] = m.GetColumn(c)[r];
}

}
