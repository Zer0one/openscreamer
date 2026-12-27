/*
 * vk.c - the frontend's Vulkan device, for 3Dfx drawn by Vulkan (common/glide/glide_vulkan.c).
 *
 * What gl.c is for OpenGL, by the same rules: asked for as a game is loaded, there from then on for every
 * picture of that load, whoever drew it, taken away and made anew when the frontend likes, and one copy's
 * alone.  The device is the one the frontend makes by itself: nothing beyond Vulkan 1.0 is needed of it.
 *
 * THE FINISHED PICTURE is copied into an image and the frontend shown that (set_image).  It may still be at
 * the pictures before, so there is one image for each it can have in hand (its sync index).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common/glide/glide_vk_host.h"
#include "libretro_vulkan.h"
#include "core.h"
#include "common/picture.h"
#include "common/raster.h"

enum { SHOWN = 32 };                        /* the bits of the frontend's sync index mask */

struct shown {
    os_vk_image  image;
    os_vk_buffer from;                      /* the picture on its way there */
    VkCommandBuffer cmd;
    VkFence      done;
    struct retro_vulkan_image told;
    int          width, height;
};
struct core_vk {                            /* (kept memory: core.h) */
    struct retro_hw_render_callback asked;
    const struct retro_hw_render_interface_vulkan *face;
    int           ready;                    /* the device is there, and has all that is needed ... */
    int           failed;                   /* ... or has not */
    char          why[200];                 /* not ready: why */
    os_vk         vk;
    VkCommandPool pool;
    struct shown  shown[SHOWN];
};

static void idle(struct core_vk *g)
{
    g->face->lock_queue(g->face->handle);
    g->vk.QueueWaitIdle(g->vk.queue);
    g->face->unlock_queue(g->face->handle);
}

static void shown_free(struct core_vk *g, struct shown *s)
{
    os_vk_image_free(&g->vk, &s->image);
    os_vk_buffer_free(&g->vk, &s->from);
    s->width = s->height = 0;
}

/* everything of this file's in the device, let go */
static void leave(struct core_vk *g)
{
    if (!g->ready) return;
    idle(g);
    for (int i = 0; i < SHOWN; i++) {
        shown_free(g, &g->shown[i]);
        g->vk.DestroyFence(g->vk.device, g->shown[i].done, NULL);
    }
    g->vk.DestroyCommandPool(g->vk.device, g->pool, NULL);
    g->pool = VK_NULL_HANDLE;
    memset(g->shown, 0, sizeof g->shown);
    g->ready = 0;
}

static void RETRO_CALLCONV context_gone(void)
{
    struct core_vk *g = core_get()->vk;
    if (!g) return;
    glide_context_lost();
    leave(g);
}

static int face_take(struct core_vk *g)
{
    const struct retro_hw_render_interface_vulkan *face = NULL;
    const char *missing = "";
    if (!core_get()->env(RETRO_ENVIRONMENT_GET_HW_RENDER_INTERFACE, &face) || !face || face->interface_type != RETRO_HW_RENDER_INTERFACE_VULKAN ||
        face->interface_version != RETRO_HW_RENDER_INTERFACE_VULKAN_VERSION) {
        snprintf(g->why, sizeof g->why, "the frontend has no Vulkan interface of version %d", RETRO_HW_RENDER_INTERFACE_VULKAN_VERSION);
        return 0;
    }
    g->face = face;
    g->vk = (os_vk){ .gpu = face->gpu, .device = face->device, .queue = face->queue, .family = face->queue_index };
    if (!os_vk_load(&g->vk, face->instance, face->get_instance_proc_addr, face->get_device_proc_addr, &missing)) {
        snprintf(g->why, sizeof g->why, "the frontend's Vulkan has no %s", missing);
        return 0;
    }
    const VkCommandPoolCreateInfo pool = { .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
        .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, .queueFamilyIndex = g->vk.family };
    if (g->vk.CreateCommandPool(g->vk.device, &pool, NULL, &g->pool)) {
        snprintf(g->why, sizeof g->why, "the frontend's Vulkan makes no commands");
        return 0;
    }
    return 1;
}

static void RETRO_CALLCONV context_made(void)
{
    struct core_vk *g = core_get()->vk;
    if (!g) return;
    g->ready = 0;                           /* (one that was there is gone, if nothing was said of it) */
    memset(g->shown, 0, sizeof g->shown);
    glide_context_lost();
    g->ready = face_take(g);
    g->failed = !g->ready;
    if (g->ready) {
        VkPhysicalDeviceProperties about;
        g->vk.GetPhysicalDeviceProperties(g->vk.gpu, &about);
        core_log(RETRO_LOG_INFO, "the frontend's Vulkan %u.%u, %s\n", VK_VERSION_MAJOR(about.apiVersion), VK_VERSION_MINOR(about.apiVersion), about.deviceName);
    } else core_log(RETRO_LOG_ERROR, "%s\n", g->why);
}

int core_vk_ask(core *c)
{
    struct core_vk *g = (calloc)(1, sizeof *g);
    if (!g) return 0;
    snprintf(g->why, sizeof g->why, "the frontend has not made its Vulkan device");
    g->asked.context_type = RETRO_HW_CONTEXT_VULKAN;
    g->asked.version_major = VK_API_VERSION_1_0;
    g->asked.context_reset = context_made;
    g->asked.context_destroy = context_gone;
    c->vk = g;
    if (c->env(RETRO_ENVIRONMENT_SET_HW_RENDER, &g->asked)) return 1;
    core_vk_end(c);
    return 0;
}

void core_vk_end(core *c)
{
    if (c->vk) leave(c->vk);                /* (a frontend takes its device away before this) */
    (free)(c->vk);
    c->vk = NULL;
}

int core_vk_failed(core *c)
{
    if (!c->vk || !c->vk->failed) return 0;
    core_vk_end(c);
    core_context_back(c);
    return 1;
}

static int shown_make(struct core_vk *g, struct shown *s, int w, int h)
{
    const os_vk *vk = &g->vk;
    const VkCommandBufferAllocateInfo one = { .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = g->pool,
        .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, .commandBufferCount = 1 };
    const VkFenceCreateInfo fence = { .sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO };
    if (!s->cmd && vk->AllocateCommandBuffers(vk->device, &one, &s->cmd)) { s->cmd = VK_NULL_HANDLE; return 0; }
    if (!s->done && vk->CreateFence(vk->device, &fence, NULL, &s->done)) { s->done = VK_NULL_HANDLE; return 0; }
    if (s->image.image) idle(g);            /* (another size: a menu may have shown the old one since) */
    shown_free(g, s);
    if (os_vk_image_make(vk, &s->image, VK_FORMAT_B8G8R8A8_UNORM, (unsigned)w, (unsigned)h, 1,
                         VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                         VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT) ||
        os_vk_buffer_make(vk, &s->from, (VkDeviceSize)w * (VkDeviceSize)h * 4, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, 0)) {
        shown_free(g, s);
        return 0;
    }
    s->told = (struct retro_vulkan_image){ s->image.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, s->image.view_info };
    s->width = w; s->height = h;
    return 1;
}

int core_vk_show(core *c)
{
    struct core_vk *g = c->vk;
    if (!g->ready || !c->rgb) return 0;
    const os_vk *vk = &g->vk;
    const int w = c->width, h = c->height;
    g->face->wait_sync_index(g->face->handle);
    struct shown *s = &g->shown[g->face->get_sync_index(g->face->handle) % SHOWN];
    if ((s->width != w || s->height != h) && !shown_make(g, s, w, h)) return 0;
    uint32_t *to = s->from.data;
    for (int i = 0; i < w * h; i++) to[i] = c->rgb[i] | 0xff000000u;    /* (its last use was waited for below) */
    const VkCommandBufferBeginInfo begin = { .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT };
    VkImageMemoryBarrier change = { .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, .dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT,
        .oldLayout = VK_IMAGE_LAYOUT_UNDEFINED, .newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .image = s->image.image, .subresourceRange = s->image.view_info.subresourceRange };
    const VkBufferImageCopy whole = { .imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }, .imageExtent = { (uint32_t)w, (uint32_t)h, 1 } };
    if (vk->ResetCommandBuffer(s->cmd, 0) || vk->BeginCommandBuffer(s->cmd, &begin)) return 0;
    vk->CmdPipelineBarrier(s->cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, NULL, 0, NULL, 1, &change);
    vk->CmdCopyBufferToImage(s->cmd, s->from.buffer, s->image.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &whole);
    change.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT; change.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    change.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL; change.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    vk->CmdPipelineBarrier(s->cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, NULL, 0, NULL, 1, &change);
    const VkSubmitInfo work = { .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &s->cmd };
    if (vk->EndCommandBuffer(s->cmd) || vk->ResetFences(vk->device, 1, &s->done) || os_vk_submit(g, &work, s->done) ||
        vk->WaitForFences(vk->device, 1, &s->done, VK_TRUE, UINT64_MAX)) return 0;
    g->face->set_image(g->face->handle, &s->told, 0, NULL, VK_QUEUE_FAMILY_IGNORED);
    return 1;
}

/* ---- what the drawing asks of its host (glide_vk_host.h): the one device for every card ---- */

void *os_vk_open(char *error, size_t capacity)
{
    struct core_vk *g = core_get()->vk;
    if (g && g->ready) return g;
    if (error && capacity) snprintf(error, capacity, "%s", g ? g->why : "no Vulkan device was asked for");
    return NULL;
}
void os_vk_close(void *context) { (void)context; }
const os_vk *os_vk_take(void *context)
{
    struct core_vk *g = core_get()->vk;     /* (a card may outlive the device it was opened in) */
    return g && g == context && g->ready ? &g->vk : NULL;
}
VkResult os_vk_submit(void *context, const VkSubmitInfo *work, VkFence done)
{
    struct core_vk *g = context;
    g->face->lock_queue(g->face->handle);
    const VkResult r = g->vk.QueueSubmit(g->vk.queue, 1, work, done);
    g->face->unlock_queue(g->face->handle);
    return r;
}
