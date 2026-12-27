/* THE VULKAN DEVICE of a core that asks for one (front.c), on this computer's Vulkan (port/tests/vk_device.h): the
 * interface a frontend gives, the picture read back from the image the core shows.  --no-vk refuses it. */
#include "libretro_vulkan.h"
#include "vk_device.h"
#include "common/glide/glide_vk_load.c"
static struct {
    vk_device made; os_vk vk; struct retro_hw_render_interface_vulkan face;
    VkCommandPool pool; VkCommandBuffer cmd; VkFence done; os_vk_buffer back;
    const struct retro_vulkan_image *image; uint32_t index; int locked, there;
} held;
static void vk_image(void *h, const struct retro_vulkan_image *image, uint32_t n, const VkSemaphore *s, uint32_t family) { (void)h; (void)s; (void)family; held.image = image; if (n) printf("picture %d: Vulkan: semaphores are not waited for here\n", F.frame); }
static uint32_t vk_index(void *h) { (void)h; return held.index; }
static uint32_t vk_mask(void *h) { (void)h; return 7; }
static void vk_commands(void *h, uint32_t n, const VkCommandBuffer *c) { (void)h; (void)c; if (n) printf("picture %d: Vulkan: commands are not taken here\n", F.frame); }
static void vk_wait(void *h) { (void)h; }
static void vk_lock(void *h) { (void)h; if (held.locked++) printf("picture %d: Vulkan: the queue is locked twice\n", F.frame); }
static void vk_unlock(void *h) { (void)h; held.locked--; }
static void vk_signal(void *h, VkSemaphore s) { (void)h; (void)s; }
static void vk_give(void)
{
    const char *missing = "";
    if (!F.hw.context_reset || !vk_device_make(&held.made)) return;
    held.vk = (os_vk){ .gpu = held.made.gpu, .device = held.made.device, .queue = held.made.queue, .family = held.made.family };
    if (!os_vk_load(&held.vk, held.made.instance, held.made.of_instance, held.made.of_device, &missing)) { printf("Vulkan has no %s\n", missing); return; }
    const VkCommandPoolCreateInfo pool = { .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, .queueFamilyIndex = held.made.family };
    const VkFenceCreateInfo fence = { .sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO };
    held.vk.CreateCommandPool(held.vk.device, &pool, NULL, &held.pool);
    const VkCommandBufferAllocateInfo one = { .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = held.pool, .commandBufferCount = 1 };
    held.vk.AllocateCommandBuffers(held.vk.device, &one, &held.cmd);
    held.vk.CreateFence(held.vk.device, &fence, NULL, &held.done);
    os_vk_buffer_make(&held.vk, &held.back, 640 * 520 * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_MEMORY_PROPERTY_HOST_CACHED_BIT);
    held.face = (struct retro_hw_render_interface_vulkan){ RETRO_HW_RENDER_INTERFACE_VULKAN, RETRO_HW_RENDER_INTERFACE_VULKAN_VERSION, &held, held.made.instance, held.made.gpu,
        held.made.device, held.made.of_device, held.made.of_instance, held.made.queue, held.made.family, vk_image, vk_index, vk_mask, vk_commands, vk_wait, vk_lock, vk_unlock, vk_signal };
    held.there = 1;
    F.hw.context_reset();
}
static void vk_take(void)
{
    if (!held.there) return;
    if (F.hw.context_destroy) F.hw.context_destroy();
    os_vk_buffer_free(&held.vk, &held.back);
    held.vk.DestroyFence(held.vk.device, held.done, NULL);
    held.vk.DestroyCommandPool(held.vk.device, held.pool, NULL);
    vk_device_end(&held.made);
    memset(&held, 0, sizeof held);
}
static void vk_read(unsigned width, unsigned height)
{
    if (!held.image) { printf("picture %d: Vulkan: no image was set\n", F.frame); return; }
    const VkCommandBufferBeginInfo begin = { .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
    const VkImage image = held.image->create_info.image;
    const VkBufferImageCopy whole = { .imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }, .imageExtent = { width, height, 1 } };
    VkImageMemoryBarrier turn = { .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT, .dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT,
        .oldLayout = held.image->image_layout, .newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .image = image, .subresourceRange = held.image->create_info.subresourceRange };
    const VkMemoryBarrier host = { .sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, .dstAccessMask = VK_ACCESS_HOST_READ_BIT };
    const VkSubmitInfo work = { .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &held.cmd };
    held.vk.ResetCommandBuffer(held.cmd, 0); held.vk.BeginCommandBuffer(held.cmd, &begin);
    held.vk.CmdPipelineBarrier(held.cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, NULL, 0, NULL, 1, &turn);
    held.vk.CmdCopyImageToBuffer(held.cmd, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, held.back.buffer, 1, &whole);
    turn.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL; turn.newLayout = held.image->image_layout; turn.srcAccessMask = 0; turn.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT;
    held.vk.CmdPipelineBarrier(held.cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT | VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &host, 0, NULL, 1, &turn);
    held.vk.EndCommandBuffer(held.cmd);
    if (held.vk.ResetFences(held.vk.device, 1, &held.done) || held.vk.QueueSubmit(held.vk.queue, 1, &work, held.done) || held.vk.WaitForFences(held.vk.device, 1, &held.done, VK_TRUE, UINT64_MAX))
        printf("picture %d: Vulkan: the picture was not read\n", F.frame);
    memcpy(F.last, held.back.data, (size_t)width * height * 4);
    held.index = (held.index + 1) % 3;
}
