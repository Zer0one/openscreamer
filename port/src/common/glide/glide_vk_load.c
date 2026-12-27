/* Vulkan's functions by name, and the two things every use of it makes the same way (glide_vk_host.h). */
#include "common/glide/glide_vk_host.h"
#include <string.h>
int os_vk_load(os_vk *vk, VkInstance instance, PFN_vkGetInstanceProcAddr of_instance, PFN_vkGetDeviceProcAddr of_device, const char **missing)
{
#define X(name) if (!(vk->name = (PFN_vk##name)of_instance(instance, "vk" #name))) { *missing = "vk" #name; return 0; }
    OS_VK_INSTANCE_FUNCTIONS(X)
#undef X
#define X(name) if (!(vk->name = (PFN_vk##name)of_device(vk->device, "vk" #name))) { *missing = "vk" #name; return 0; }
    OS_VK_DEVICE_FUNCTIONS(X)
#undef X
    vk->GetPhysicalDeviceMemoryProperties(vk->gpu, &vk->memory);
    return 1;
}
int os_vk_memory(const os_vk *vk, uint32_t bits, VkMemoryPropertyFlags wanted, VkMemoryPropertyFlags liked)
{
    int found = -1;
    for (uint32_t i = vk->memory.memoryTypeCount; i-- > 0;) {
        const VkMemoryPropertyFlags has = vk->memory.memoryTypes[i].propertyFlags;
        if (!(bits >> i & 1) || (has & wanted) != wanted) continue;
        if ((has & liked) == liked) return (int)i;
        found = (int)i;
    }
    return found;
}
static int allot(const os_vk *vk, const VkMemoryRequirements *needs, VkMemoryPropertyFlags wanted, VkMemoryPropertyFlags liked, VkDeviceMemory *memory)
{
    const int kind = os_vk_memory(vk, needs->memoryTypeBits, wanted, liked);
    const VkMemoryAllocateInfo info = { .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = needs->size, .memoryTypeIndex = (uint32_t)kind };
    return kind < 0 || vk->AllocateMemory(vk->device, &info, NULL, memory) ? -1 : 0;
}
int os_vk_buffer_make(const os_vk *vk, os_vk_buffer *b, VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags liked)
{
    const VkBufferCreateInfo info = { .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = size, .usage = usage };
    VkMemoryRequirements needs;
    memset(b, 0, sizeof *b);
    if (vk->CreateBuffer(vk->device, &info, NULL, &b->buffer)) return -1;
    vk->GetBufferMemoryRequirements(vk->device, b->buffer, &needs);
    if (allot(vk, &needs, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, liked, &b->memory) ||
        vk->BindBufferMemory(vk->device, b->buffer, b->memory, 0) || vk->MapMemory(vk->device, b->memory, 0, VK_WHOLE_SIZE, 0, &b->data)) {
        os_vk_buffer_free(vk, b);
        return -1;
    }
    return 0;
}
void os_vk_buffer_free(const os_vk *vk, os_vk_buffer *b)
{
    if (b->data) vk->UnmapMemory(vk->device, b->memory);
    vk->DestroyBuffer(vk->device, b->buffer, NULL);
    vk->FreeMemory(vk->device, b->memory, NULL);
    memset(b, 0, sizeof *b);
}
int os_vk_image_make(const os_vk *vk, os_vk_image *i, VkFormat format, unsigned width, unsigned height, unsigned levels,
                     VkImageUsageFlags usage, VkImageAspectFlags aspect, VkImageCreateFlags flags)
{
    const VkImageCreateInfo info = { .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .flags = flags, .imageType = VK_IMAGE_TYPE_2D, .format = format,
        .extent = { width, height, 1 }, .mipLevels = levels, .arrayLayers = 1, .samples = VK_SAMPLE_COUNT_1_BIT,
        .tiling = VK_IMAGE_TILING_OPTIMAL, .usage = usage, .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED };
    VkMemoryRequirements needs;
    memset(i, 0, sizeof *i);
    if (vk->CreateImage(vk->device, &info, NULL, &i->image)) return -1;
    vk->GetImageMemoryRequirements(vk->device, i->image, &needs);
    i->view_info = (VkImageViewCreateInfo){ .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = i->image, .viewType = VK_IMAGE_VIEW_TYPE_2D,
        .format = format, .subresourceRange = { aspect, 0, levels, 0, 1 } };
    if (allot(vk, &needs, 0, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, &i->memory) || vk->BindImageMemory(vk->device, i->image, i->memory, 0) ||
        vk->CreateImageView(vk->device, &i->view_info, NULL, &i->view)) {
        os_vk_image_free(vk, i);
        return -1;
    }
    return 0;
}
void os_vk_image_free(const os_vk *vk, os_vk_image *i)
{
    vk->DestroyImageView(vk->device, i->view, NULL);
    vk->DestroyImage(vk->device, i->image, NULL);
    vk->FreeMemory(vk->device, i->memory, NULL);
    memset(i, 0, sizeof *i);
}
