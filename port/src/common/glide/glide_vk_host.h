#pragma once
/* What the Vulkan drawing (glide_vulkan.c) asks of its host: a device, a queue that draws, and Vulkan's
 * functions by name; no library is linked.  The Libretro core has the frontend's (host/libretro/vk.c); the
 * program none yet: on macOS it has Metal, and Vulkan there is Metal again behind MoltenVK, which it
 * would have to bring along.  Nothing here is of the frontend's interface, so that the program on another
 * system can give a device of its own.  Vulkan 1.0, no extension, no optional feature. */
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan_core.h>
#include <stddef.h>
#define OS_VK_INSTANCE_FUNCTIONS(X) X(GetPhysicalDeviceMemoryProperties) X(GetPhysicalDeviceFormatProperties) X(GetPhysicalDeviceProperties)
#define OS_VK_DEVICE_FUNCTIONS(X) \
    X(AllocateCommandBuffers) X(AllocateDescriptorSets) X(AllocateMemory) X(BeginCommandBuffer) X(BindBufferMemory) \
    X(BindImageMemory) X(CmdBeginRenderPass) X(CmdBindDescriptorSets) X(CmdBindPipeline) X(CmdBindVertexBuffers) \
    X(CmdClearAttachments) X(CmdCopyBufferToImage) X(CmdCopyImageToBuffer) X(CmdDraw) X(CmdEndRenderPass) \
    X(CmdPipelineBarrier) X(CmdSetScissor) X(CmdSetStencilReference) X(CmdSetViewport) X(CreateBuffer) \
    X(CreateCommandPool) X(CreateDescriptorPool) X(CreateDescriptorSetLayout) X(CreateFence) X(CreateFramebuffer) \
    X(CreateGraphicsPipelines) X(CreateImage) X(CreateImageView) X(CreatePipelineLayout) X(CreateRenderPass) \
    X(CreateSampler) X(CreateShaderModule) X(DestroyBuffer) X(DestroyCommandPool) X(DestroyDescriptorPool) \
    X(DestroyDescriptorSetLayout) X(DestroyFence) X(DestroyFramebuffer) X(DestroyImage) X(DestroyImageView) \
    X(DestroyPipeline) X(DestroyPipelineLayout) X(DestroyRenderPass) X(DestroySampler) X(DestroyShaderModule) \
    X(EndCommandBuffer) X(FreeMemory) X(GetBufferMemoryRequirements) X(GetImageMemoryRequirements) X(MapMemory) \
    X(QueueSubmit) X(QueueWaitIdle) X(ResetCommandBuffer) X(ResetDescriptorPool) X(ResetFences) X(UnmapMemory) X(UpdateDescriptorSets) \
    X(WaitForFences)
typedef struct {
    VkPhysicalDevice gpu;
    VkDevice device;
    VkQueue queue;
    uint32_t family;
    VkPhysicalDeviceMemoryProperties memory;
#define X(name) PFN_vk##name name;
    OS_VK_INSTANCE_FUNCTIONS(X) OS_VK_DEVICE_FUNCTIONS(X)
#undef X
} os_vk;
/* gpu, device, queue and family are given; the rest is found: 0, one is missing, and `missing` is its name */
int os_vk_load(os_vk *vk, VkInstance instance, PFN_vkGetInstanceProcAddr of_instance, PFN_vkGetDeviceProcAddr of_device, const char **missing);
/* the kind of memory for `bits` with all of `wanted`, and of `liked` too if there is one; -1: none */
int os_vk_memory(const os_vk *vk, uint32_t bits, VkMemoryPropertyFlags wanted, VkMemoryPropertyFlags liked);
/* a buffer the processor writes or reads, mapped; an image with its view: 0 done */
typedef struct { VkBuffer buffer; VkDeviceMemory memory; void *data; } os_vk_buffer;
typedef struct { VkImage image; VkDeviceMemory memory; VkImageView view; VkImageViewCreateInfo view_info; } os_vk_image;
int  os_vk_buffer_make(const os_vk *vk, os_vk_buffer *b, VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags liked);
void os_vk_buffer_free(const os_vk *vk, os_vk_buffer *b);
int  os_vk_image_make(const os_vk *vk, os_vk_image *i, VkFormat format, unsigned width, unsigned height, unsigned levels,
                      VkImageUsageFlags usage, VkImageAspectFlags aspect, VkImageCreateFlags flags);
void os_vk_image_free(const os_vk *vk, os_vk_image *i);
/* the host's: the device for one card, NULL: there is none, and `error` says why ... */
void *os_vk_open(char *error, size_t capacity);
void os_vk_close(void *context);
/* ... for use now, NULL: it is gone, and all that was made with it; and work for the queue, which others use too */
const os_vk *os_vk_take(void *context);
VkResult os_vk_submit(void *context, const VkSubmitInfo *work, VkFence done);
