#pragma once

#define VK_NO_PROTOTYPES
#ifdef _WIN32
#define VK_USE_PLATFORM_WIN32_KHR
#endif
#include <vulkan/vulkan.h>

#define XGPU_VK_GLOBAL(X)                      \
    X(vkCreateInstance)                        \
    X(vkEnumerateInstanceExtensionProperties)  \
    X(vkEnumerateInstanceLayerProperties)      \
    X(vkEnumerateInstanceVersion)

#define XGPU_VK_INSTANCE_BASE(X)                    \
    X(vkDestroyInstance)                            \
    X(vkEnumeratePhysicalDevices)                   \
    X(vkGetPhysicalDeviceProperties)                \
    X(vkGetPhysicalDeviceQueueFamilyProperties)     \
    X(vkGetPhysicalDeviceMemoryProperties)          \
    X(vkGetPhysicalDeviceFormatProperties)          \
    X(vkGetPhysicalDeviceImageFormatProperties)     \
    X(vkGetPhysicalDeviceFeatures2)                 \
    X(vkGetPhysicalDeviceProperties2)               \
    X(vkGetPhysicalDeviceMemoryProperties2)         \
    X(vkEnumerateDeviceExtensionProperties)         \
    X(vkCreateDevice)                               \
    X(vkGetDeviceProcAddr)                          \
    X(vkDestroySurfaceKHR)                          \
    X(vkGetPhysicalDeviceSurfaceSupportKHR)         \
    X(vkGetPhysicalDeviceSurfaceCapabilitiesKHR)    \
    X(vkGetPhysicalDeviceSurfaceFormatsKHR)         \
    X(vkGetPhysicalDeviceSurfacePresentModesKHR)    \
    X(vkCreateDebugUtilsMessengerEXT)               \
    X(vkDestroyDebugUtilsMessengerEXT)

#ifdef _WIN32
#define XGPU_VK_INSTANCE(X) XGPU_VK_INSTANCE_BASE(X) X(vkCreateWin32SurfaceKHR)
#else
#define XGPU_VK_INSTANCE(X) XGPU_VK_INSTANCE_BASE(X)
#endif

#define XGPU_VK_DEVICE(X)               \
    X(vkDestroyDevice)                  \
    X(vkGetDeviceQueue)                 \
    X(vkDeviceWaitIdle)                 \
    X(vkCreateCommandPool)              \
    X(vkDestroyCommandPool)             \
    X(vkResetCommandPool)               \
    X(vkAllocateCommandBuffers)         \
    X(vkBeginCommandBuffer)             \
    X(vkEndCommandBuffer)               \
    X(vkQueueSubmit2)                   \
    X(vkCreateFence)                    \
    X(vkDestroyFence)                   \
    X(vkWaitForFences)                  \
    X(vkResetFences)                    \
    X(vkCreateSemaphore)                \
    X(vkDestroySemaphore)               \
    X(vkCreateImage)                    \
    X(vkDestroyImage)                   \
    X(vkGetImageMemoryRequirements)     \
    X(vkBindImageMemory)                \
    X(vkCreateImageView)                \
    X(vkDestroyImageView)               \
    X(vkCreateBuffer)                   \
    X(vkDestroyBuffer)                  \
    X(vkGetBufferMemoryRequirements)    \
    X(vkBindBufferMemory)               \
    X(vkAllocateMemory)                 \
    X(vkFreeMemory)                     \
    X(vkMapMemory)                      \
    X(vkUnmapMemory)                    \
    X(vkCmdPipelineBarrier2)            \
    X(vkCmdBeginRendering)              \
    X(vkCmdEndRendering)                \
    X(vkCmdClearAttachments)            \
    X(vkCmdClearColorImage)             \
    X(vkCmdBlitImage)                   \
    X(vkCmdCopyImageToBuffer)           \
    X(vkCmdCopyBufferToImage)           \
    X(vkCmdCopyImage)                   \
    X(vkCreateDescriptorSetLayout)      \
    X(vkDestroyDescriptorSetLayout)     \
    X(vkCreatePipelineLayout)           \
    X(vkDestroyPipelineLayout)          \
    X(vkCreateDescriptorPool)           \
    X(vkDestroyDescriptorPool)          \
    X(vkResetDescriptorPool)            \
    X(vkAllocateDescriptorSets)         \
    X(vkUpdateDescriptorSets)           \
    X(vkCreateShaderModule)             \
    X(vkDestroyShaderModule)            \
    X(vkCreatePipelineCache)            \
    X(vkDestroyPipelineCache)           \
    X(vkGetPipelineCacheData)           \
    X(vkCmdSetColorBlendEnableEXT)      \
    X(vkCmdSetColorBlendEquationEXT)    \
    X(vkCmdSetColorWriteMaskEXT)        \
    X(vkCmdSetDepthClampEnableEXT)      \
    X(vkCreateGraphicsPipelines)        \
    X(vkDestroyPipeline)                \
    X(vkCreateSampler)                  \
    X(vkDestroySampler)                 \
    X(vkCmdBindPipeline)                \
    X(vkCmdBindDescriptorSets)          \
    X(vkCmdPushConstants)               \
    X(vkCmdBindVertexBuffers)           \
    X(vkCmdBindIndexBuffer)             \
    X(vkCmdDrawIndexed)                 \
    X(vkCmdDraw)                        \
    X(vkCmdSetViewport)                 \
    X(vkCmdSetScissor)                  \
    X(vkCmdSetCullMode)                 \
    X(vkCmdSetFrontFace)                \
    X(vkCmdSetPrimitiveTopology)        \
    X(vkCmdSetDepthTestEnable)          \
    X(vkCmdSetDepthWriteEnable)         \
    X(vkCmdSetDepthCompareOp)           \
    X(vkCmdSetStencilTestEnable)        \
    X(vkCmdSetStencilOp)                \
    X(vkCmdSetStencilCompareMask)       \
    X(vkCmdSetStencilWriteMask)         \
    X(vkCmdSetStencilReference)         \
    X(vkCmdSetDepthBias)                \
    X(vkCmdSetDepthBiasEnable)          \
    X(vkCmdSetBlendConstants)           \
    X(vkCmdSetLineWidth)                \
    X(vkCreateQueryPool)                \
    X(vkDestroyQueryPool)               \
    X(vkCmdResetQueryPool)              \
    X(vkCmdWriteTimestamp2)             \
    X(vkGetQueryPoolResults)            \
    X(vkCreateSwapchainKHR)             \
    X(vkDestroySwapchainKHR)            \
    X(vkGetSwapchainImagesKHR)          \
    X(vkAcquireNextImageKHR)            \
    X(vkQueuePresentKHR)

#define XGPU_VK_DECLARE(name) extern PFN_##name name;
XGPU_VK_GLOBAL(XGPU_VK_DECLARE)
XGPU_VK_INSTANCE(XGPU_VK_DECLARE)
XGPU_VK_DEVICE(XGPU_VK_DECLARE)
#undef XGPU_VK_DECLARE

namespace xgpu::vkfn {

bool LoadGlobal();
void LoadInstance(VkInstance inst);
void LoadDevice(VkDevice dev);
PFN_vkGetInstanceProcAddr InstanceProc();
void Unload();

}
