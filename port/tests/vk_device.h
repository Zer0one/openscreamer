#pragma once
/* A Vulkan device for the checks (tests/gpu_backends_vulkan.c, tools/state/front.c), from the library this
 * computer has: OS_VULKAN_LIBRARY, or the usual names.  None is brought along. */
#include "common/glide/glide_vk_host.h"
#include <dlfcn.h>
#include <stdlib.h>
#include <string.h>
typedef struct {
    void *library;
    PFN_vkGetInstanceProcAddr of_instance; PFN_vkGetDeviceProcAddr of_device;
    VkInstance instance; VkPhysicalDevice gpu; VkDevice device; VkQueue queue; uint32_t family;
} vk_device;
static void vk_device_end(vk_device *d)
{
    if (d->device) ((PFN_vkDestroyDevice)d->of_device(d->device, "vkDestroyDevice"))(d->device, NULL);
    if (d->instance) ((PFN_vkDestroyInstance)d->of_instance(d->instance, "vkDestroyInstance"))(d->instance, NULL);
    memset(d, 0, sizeof *d);                /* (the library stays: some do not like to go) */
}
static int vk_device_make(vk_device *d)
{
    const char *names[] = { getenv("OS_VULKAN_LIBRARY"), "libMoltenVK.dylib", "/opt/homebrew/lib/libMoltenVK.dylib", "/usr/local/lib/libMoltenVK.dylib", "libvulkan.so.1" };
    memset(d, 0, sizeof *d);
    for (unsigned i = 0; !d->library && i < sizeof names / sizeof *names; i++) if (names[i]) d->library = dlopen(names[i], RTLD_NOW | RTLD_LOCAL);
    if (!d->library || !(d->of_instance = (PFN_vkGetInstanceProcAddr)dlsym(d->library, "vkGetInstanceProcAddr"))) return 0;
    const VkApplicationInfo app = { .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO, .apiVersion = VK_API_VERSION_1_0 };
    const VkInstanceCreateInfo instance = { .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &app };
    uint32_t n = 1, families = 16;
    VkQueueFamilyProperties family[16];
    if (((PFN_vkCreateInstance)d->of_instance(NULL, "vkCreateInstance"))(&instance, NULL, &d->instance)) return 0;
    ((PFN_vkEnumeratePhysicalDevices)d->of_instance(d->instance, "vkEnumeratePhysicalDevices"))(d->instance, &n, &d->gpu);
    if (!n) { vk_device_end(d); return 0; }
    ((PFN_vkGetPhysicalDeviceQueueFamilyProperties)d->of_instance(d->instance, "vkGetPhysicalDeviceQueueFamilyProperties"))(d->gpu, &families, family);
    while (d->family < families && !(family[d->family].queueFlags & VK_QUEUE_GRAPHICS_BIT)) d->family++;
    const float one = 1;
    const VkDeviceQueueCreateInfo queue = { .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueFamilyIndex = d->family, .queueCount = 1, .pQueuePriorities = &one };
    const VkDeviceCreateInfo device = { .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .queueCreateInfoCount = 1, .pQueueCreateInfos = &queue };
    if (d->family == families || ((PFN_vkCreateDevice)d->of_instance(d->instance, "vkCreateDevice"))(d->gpu, &device, NULL, &d->device)) { d->device = NULL; vk_device_end(d); return 0; }
    d->of_device = (PFN_vkGetDeviceProcAddr)d->of_instance(d->instance, "vkGetDeviceProcAddr");
    ((PFN_vkGetDeviceQueue)d->of_device(d->device, "vkGetDeviceQueue"))(d->device, d->family, 0, &d->queue);
    return 1;
}
