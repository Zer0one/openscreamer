/* Native offscreen Vulkan 1.0 adapter: what glide_opengl.c does, with the same shaders (glide.vert, glide.frag,
 * made into SPIR-V by tools/glide_spirv.py) and the same order of draws.  The device is the host's
 * (glide_vk_host.h).  Work is written into one command buffer and handed to the queue when a picture is read
 * back or a store is full, and waited for there: nothing is in flight between two calls that read.
 *
 * A draw that needs the pixel it writes over reads it as the pass's input attachment, after a barrier
 * wherever triangles may lie on one another: the texture barrier of OpenGL. */
#include "common/glide/glide_vk_host.h"
#include "common/maths.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "common/glide/glide_footprint.h"
#include "common/glide/glide_gpu_internal.h"
#include "host/message.h"
#include "common/glide/glide_vk_shaders.h"
_Static_assert(sizeof(os_glide_state)==448,"Glide state ABI");
_Static_assert(sizeof(os_glide_vertex)==48,"Glide vertex ABI");
enum { TEX_SLOTS=128, BATCH_VERTICES=4096, MAX_PENDING=128, MAX_SETS=2048, MAX_PIPELINES=256, STORE=8<<20 };
#define COLOR_FORMAT VK_FORMAT_B8G8R8A8_UNORM

struct vk_texture { os_vk_image image; unsigned refs; struct vk_texture *next; };
struct deferred_vk {
    struct deferred_vk *next;
    os_glide_state state;
    unsigned count; int lines; struct vk_texture *texture;
    os_glide_vertex vertices[];
};
/* what of a draw's state Vulkan wants fixed beforehand */
struct vk_kind { uint8_t lines, plain, blend[4], depth, compare, write, owner; };
struct vk_pipeline { struct vk_kind kind; VkPipeline pipeline; };
struct os_glide_vk {
    void *context;
    const os_vk *vk;                        /* the device, for this use alone */
    unsigned width,height;
    os_vk_image color[2],depth; VkFramebuffer frame[2]; VkFormat depth_format;
    os_vk_buffer store,back; VkDeviceSize used;
    VkCommandPool commands; VkCommandBuffer cmd; VkFence fence;
    int writing,drawing;                    /* the command buffer is begun; the pass is */
    VkRenderPass pass; VkDescriptorSetLayout set_layout; VkPipelineLayout layout; VkDescriptorPool sets; unsigned sets_used;
    VkShaderModule vertex,fragment; VkSampler samplers[32];
    struct vk_pipeline pipelines[MAX_PIPELINES]; unsigned pipeline_count;
    struct vk_texture *textures[TEX_SLOTS],*white,*gone;      /* gone: let go, but perhaps in the commands */
    unsigned pending_count; struct footprint pending[MAX_PENDING]; int dirty;
    os_glide_state state; os_glide_vertex vertices[BATCH_VERTICES];
    unsigned count; int lines,recording;
    struct vk_texture *replay_texture;
    size_t deferred_bytes; struct deferred_vk *first,*last;
};
static int enter(os_glide_vk *g){ return g&&(g->vk=os_vk_take(g->context))?0:-1; }
static void texture_release(os_glide_vk *g,struct vk_texture *t) {
    if(t && !--t->refs){t->next=g->gone;g->gone=t;}
}
static void sweep(os_glide_vk *g) {
    while(g->gone){struct vk_texture *t=g->gone;g->gone=t->next;if(g->vk)os_vk_image_free(g->vk,&t->image);free(t);}
}
static int begin(os_glide_vk *g) {
    if(g->writing)return 0;
    const VkCommandBufferBeginInfo info={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
    if(g->vk->ResetCommandBuffer(g->cmd,0)||g->vk->BeginCommandBuffer(g->cmd,&info))return -1;
    g->writing=1;return 0;
}
static void pass_end(os_glide_vk *g){ if(g->drawing){g->vk->CmdEndRenderPass(g->cmd);g->drawing=0;} }
static int pass_begin(os_glide_vk *g) {
    if(g->drawing)return 0;
    if(begin(g))return -1;
    const VkRenderPassBeginInfo info={.sType=VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,.renderPass=g->pass,.framebuffer=g->frame[1],.renderArea={{0,0},{g->width,g->height}}};
    const VkViewport view={0,0,(float)g->width,(float)g->height,0,1};
    g->vk->CmdBeginRenderPass(g->cmd,&info,VK_SUBPASS_CONTENTS_INLINE);
    g->vk->CmdSetViewport(g->cmd,0,1,&view);
    g->drawing=1;return 0;
}
/* All that is written, done. */
static int finish(os_glide_vk *g) {
    const os_vk *vk=g->vk;
    int bad=0;
    if(g->writing) {
        pass_end(g);g->writing=0;
        const VkSubmitInfo work={.sType=VK_STRUCTURE_TYPE_SUBMIT_INFO,.commandBufferCount=1,.pCommandBuffers=&g->cmd};
        bad=vk->EndCommandBuffer(g->cmd)||vk->ResetFences(vk->device,1,&g->fence)||os_vk_submit(g->context,&work,g->fence)||
            vk->WaitForFences(vk->device,1,&g->fence,VK_TRUE,UINT64_MAX);
        if(bad)fprintf(stderr,"[glide-vulkan] the work was not done\n");
    }
    if(g->sets)vk->ResetDescriptorPool(vk->device,g->sets,0);
    g->sets_used=0;g->used=0;
    sweep(g);
    return bad?-1:0;
}
/* n bytes of the store for this command buffer; none is left: what is written is done first */
static int room(os_glide_vk *g,VkDeviceSize n,VkDeviceSize *at) {
    if(n>STORE)return -1;
    if(g->used+n>STORE && finish(g))return -1;
    *at=g->used;g->used=(g->used+n+255)&~(VkDeviceSize)255;
    return 0;
}
/* the images stay in one layout, GENERAL; what is written before is seen by what comes after */
static void barrier(os_glide_vk *g) {
    const VkMemoryBarrier all={.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER,.srcAccessMask=VK_ACCESS_MEMORY_WRITE_BIT,.dstAccessMask=VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT};
    g->vk->CmdPipelineBarrier(g->cmd,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,1,&all,0,NULL,0,NULL);
}
static void layout(os_glide_vk *g,const os_vk_image *i,VkImageAspectFlags aspect,unsigned levels) {
    const VkImageMemoryBarrier change={.sType=VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,.dstAccessMask=VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT,
        .oldLayout=VK_IMAGE_LAYOUT_UNDEFINED,.newLayout=VK_IMAGE_LAYOUT_GENERAL,.srcQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,
        .image=i->image,.subresourceRange={aspect,0,levels,0,1}};
    g->vk->CmdPipelineBarrier(g->cmd,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,0,NULL,0,NULL,1,&change);
}
static VkBlendFactor blend(unsigned n,int src) {
    switch(n) {
    case 0:return VK_BLEND_FACTOR_ZERO;case 1:return VK_BLEND_FACTOR_SRC_ALPHA;
    case 2:return src?VK_BLEND_FACTOR_DST_COLOR:VK_BLEND_FACTOR_SRC_COLOR;case 3:return VK_BLEND_FACTOR_DST_ALPHA;
    case 4:return VK_BLEND_FACTOR_ONE;case 5:return VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    case 6:return src?VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR:VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR;
    case 7:return VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA;default:return VK_BLEND_FACTOR_SRC_ALPHA_SATURATE;
    }
}
/* owner: 0 an ordinary draw, 1 and 2 the two turns of a surface's own (os_glide_gl's batch) */
static VkPipeline pipeline(os_glide_vk *g,unsigned owner) {
    const os_vk *vk=g->vk;
    const os_glide_state *s=&g->state;
    struct vk_kind k;
    memset(&k,0,sizeof k);
    k.lines=g->lines!=0;k.plain=s->f[GS_SST1_WRITE]!=0;k.depth=s->p[GS_DEPTH_MODE]!=0;k.owner=(uint8_t)owner;
    k.compare=owner==1?VK_COMPARE_OP_ALWAYS:(uint8_t)s->p[GS_DEPTH_CMP];      /* (Glide's and Vulkan's numbers are the same) */
    k.write=k.depth&&s->p[GS_DEPTH_WRITE];
    if(!k.plain)for(unsigned i=0;i<4;i++)k.blend[i]=(uint8_t)s->p[GS_SRC_RGB+i];
    for(unsigned i=0;i<g->pipeline_count;i++)if(!memcmp(&g->pipelines[i].kind,&k,sizeof k))return g->pipelines[i].pipeline;
    if(g->pipeline_count==MAX_PIPELINES) {              /* (never seen: all are made again as they are needed) */
        if(finish(g))return VK_NULL_HANDLE;
        while(g->pipeline_count)vk->DestroyPipeline(vk->device,g->pipelines[--g->pipeline_count].pipeline,NULL);
    }
    const VkPipelineShaderStageCreateInfo stages[2]={
        {.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=VK_SHADER_STAGE_VERTEX_BIT,.module=g->vertex,.pName="main"},
        {.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=VK_SHADER_STAGE_FRAGMENT_BIT,.module=g->fragment,.pName="main"}};
    const VkVertexInputBindingDescription binding={0,sizeof(os_glide_vertex),VK_VERTEX_INPUT_RATE_VERTEX};
    const VkVertexInputAttributeDescription at[3]={{0,0,VK_FORMAT_R32G32B32A32_SFLOAT,0},{1,0,VK_FORMAT_R32G32B32A32_SFLOAT,16},{2,0,VK_FORMAT_R32G32B32A32_SFLOAT,32}};
    const VkPipelineVertexInputStateCreateInfo input={.sType=VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,.vertexBindingDescriptionCount=1,.pVertexBindingDescriptions=&binding,
        .vertexAttributeDescriptionCount=3,.pVertexAttributeDescriptions=at};
    const VkPipelineInputAssemblyStateCreateInfo assembly={.sType=VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,.topology=k.lines?VK_PRIMITIVE_TOPOLOGY_LINE_LIST:VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
    const VkPipelineViewportStateCreateInfo view={.sType=VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,.viewportCount=1,.scissorCount=1};
    const VkPipelineRasterizationStateCreateInfo raster={.sType=VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,.lineWidth=1};
    const VkPipelineMultisampleStateCreateInfo samples={.sType=VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,.rasterizationSamples=VK_SAMPLE_COUNT_1_BIT};
    const VkStencilOpState stencil={VK_STENCIL_OP_KEEP,VK_STENCIL_OP_REPLACE,VK_STENCIL_OP_KEEP,owner==1?VK_COMPARE_OP_EQUAL:owner==2?VK_COMPARE_OP_NOT_EQUAL:VK_COMPARE_OP_ALWAYS,255,255,0};
    const VkPipelineDepthStencilStateCreateInfo depth={.sType=VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO,.depthTestEnable=k.depth,.depthWriteEnable=k.write,
        .depthCompareOp=(VkCompareOp)k.compare,.stencilTestEnable=VK_TRUE,.front=stencil,.back=stencil,.maxDepthBounds=1};
    const VkPipelineColorBlendAttachmentState mix={!k.plain,blend(k.blend[0],1),blend(k.blend[1],0),VK_BLEND_OP_ADD,blend(k.blend[2],1),blend(k.blend[3],0),VK_BLEND_OP_ADD,15};
    const VkPipelineColorBlendStateCreateInfo color={.sType=VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,.attachmentCount=1,.pAttachments=&mix};
    static const VkDynamicState moving[]={VK_DYNAMIC_STATE_VIEWPORT,VK_DYNAMIC_STATE_SCISSOR,VK_DYNAMIC_STATE_STENCIL_REFERENCE};
    const VkPipelineDynamicStateCreateInfo dynamic={.sType=VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,.dynamicStateCount=3,.pDynamicStates=moving};
    const VkGraphicsPipelineCreateInfo info={.sType=VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,.stageCount=2,.pStages=stages,.pVertexInputState=&input,.pInputAssemblyState=&assembly,
        .pViewportState=&view,.pRasterizationState=&raster,.pMultisampleState=&samples,.pDepthStencilState=&depth,.pColorBlendState=&color,.pDynamicState=&dynamic,
        .layout=g->layout,.renderPass=g->pass};
    VkPipeline made=VK_NULL_HANDLE;
    if(vk->CreateGraphicsPipelines(vk->device,VK_NULL_HANDLE,1,&info,NULL,&made))return VK_NULL_HANDLE;
    g->pipelines[g->pipeline_count].kind=k;g->pipelines[g->pipeline_count++].pipeline=made;
    return made;
}
/* the sampler of a state: its five yes or no, one bit each */
static VkSampler sampler(os_glide_vk *g,const os_glide_state *s) {
    const unsigned n=s->p[GS_MIN_FILTER]|s->p[GS_MAG_FILTER]<<1|s->p[GS_CLAMP_S]<<2|s->p[GS_CLAMP_T]<<3|(s->p[GS_MIPMAP]!=0)<<4;
    if(g->samplers[n])return g->samplers[n];
    const VkSamplerCreateInfo info={.sType=VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,.magFilter=n&2?VK_FILTER_LINEAR:VK_FILTER_NEAREST,.minFilter=n&1?VK_FILTER_LINEAR:VK_FILTER_NEAREST,
        .mipmapMode=VK_SAMPLER_MIPMAP_MODE_NEAREST,.addressModeU=n&4?VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE:VK_SAMPLER_ADDRESS_MODE_REPEAT,
        .addressModeV=n&8?VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE:VK_SAMPLER_ADDRESS_MODE_REPEAT,.maxLod=n&16?VK_LOD_CLAMP_NONE:0};
    return g->vk->CreateSampler(g->vk->device,&info,NULL,&g->samplers[n])?VK_NULL_HANDLE:g->samplers[n];
}
/* before a draw that reads the pixel it writes over: what was drawn so far in this pass is there to read */
static void drawn_so_far(os_glide_vk *g) {
    const VkMemoryBarrier here={.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER,.srcAccessMask=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,.dstAccessMask=VK_ACCESS_INPUT_ATTACHMENT_READ_BIT};
    g->vk->CmdPipelineBarrier(g->cmd,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,VK_DEPENDENCY_BY_REGION_BIT,1,&here,0,NULL,0,NULL);
}
static void draw_with_destination(os_glide_vk *g) {
    unsigned step=g->lines?2:3,first=0;
    for(unsigned i=0;i<g->count;i+=step) {
        struct footprint triangle;
        int sync=g->dirty||g->lines||g->pending_count==MAX_PENDING;
        if(!g->lines) {
            for(unsigned k=0;k<3;++k){triangle.x[k]=g->vertices[i+k].x;triangle.y[k]=g->vertices[i+k].y;}
            for(unsigned k=0;!sync&&k<g->pending_count;++k)
                sync=!separates_triangles(&triangle,&g->pending[k])&&!separates_triangles(&g->pending[k],&triangle);
        }
        if(sync) {
            if(i>first)g->vk->CmdDraw(g->cmd,i-first,1,first,0);
            drawn_so_far(g);
            first=i;g->pending_count=0;g->dirty=g->lines;
        }
        if(!g->lines)g->pending[g->pending_count++]=triangle;
    }
    g->vk->CmdDraw(g->cmd,g->count-first,1,first,0);
}
static int batch(os_glide_vk *g) {
    if(!g->count)return 0;
    const os_vk *vk=g->vk;
    const os_glide_state *s=&g->state;
    const unsigned n=g->count;
    if(s->p[GS_RIGHT]<=s->p[GS_LEFT]||s->p[GS_BOTTOM]<=s->p[GS_TOP]){g->count=0;return 0;}
    const unsigned owner=s->p[GS_DEPTH_MODE]?(unsigned)s->f[GS_SURFACE_OWNER]:0;
    const int destination=s->f[GS_SST1_WRITE]!=0&&(s->p[GS_SRC_RGB]!=4||s->p[GS_DST_RGB]!=0);
    struct vk_texture *bound=g->replay_texture?g->replay_texture:s->p[GS_TEXTURE]?g->textures[s->p[GS_TEXTURE]-1]:g->white;
    VkSampler how=sampler(g,s);
    VkPipeline first=pipeline(g,owner?1:0),second=owner?pipeline(g,2):first;
    VkDeviceSize at;
    if(!bound||!how||!first||!second)return -1;
    if(g->sets_used==MAX_SETS&&finish(g))return -1;
    if(room(g,sizeof *s+64+n*sizeof *g->vertices,&at))return -1;      /* (the state's 448 bytes, then the corners at 512) */
    memcpy((char *)g->store.data+at,s,sizeof *s);memcpy((char *)g->store.data+at+512,g->vertices,n*sizeof *g->vertices);
    VkDescriptorSet set;
    const VkDescriptorSetAllocateInfo one={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,.descriptorPool=g->sets,.descriptorSetCount=1,.pSetLayouts=&g->set_layout};
    if(vk->AllocateDescriptorSets(vk->device,&one,&set))return -1;
    g->sets_used++;
    const VkDescriptorBufferInfo state={g->store.buffer,0,sizeof *s};
    const VkDescriptorImageInfo tex={how,bound->image.view,VK_IMAGE_LAYOUT_GENERAL},last={VK_NULL_HANDLE,g->color[1].view,VK_IMAGE_LAYOUT_GENERAL};
    const VkWriteDescriptorSet fill[3]={
        {.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,.dstSet=set,.dstBinding=0,.descriptorCount=1,.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC,.pBufferInfo=&state},
        {.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,.dstSet=set,.dstBinding=1,.descriptorCount=1,.descriptorType=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,.pImageInfo=&tex},
        {.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,.dstSet=set,.dstBinding=2,.descriptorCount=1,.descriptorType=VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT,.pImageInfo=&last}};
    vk->UpdateDescriptorSets(vk->device,3,fill,0,NULL);
    if(pass_begin(g))return -1;
    const VkRect2D scissor={{(int32_t)s->p[GS_LEFT],(int32_t)s->p[GS_TOP]},{s->p[GS_RIGHT]-s->p[GS_LEFT],s->p[GS_BOTTOM]-s->p[GS_TOP]}};
    const uint32_t offset=(uint32_t)at;const VkDeviceSize corners=at+512;
    vk->CmdSetScissor(g->cmd,0,1,&scissor);
    vk->CmdSetStencilReference(g->cmd,VK_STENCIL_FACE_FRONT_AND_BACK,owner);
    vk->CmdBindDescriptorSets(g->cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,g->layout,0,1,&set,1,&offset);
    vk->CmdBindVertexBuffers(g->cmd,0,1,&g->store.buffer,&corners);
    vk->CmdBindPipeline(g->cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,first);
    if(owner) {
        const unsigned step=g->lines?2:3;
        for(unsigned i=0;i<n;i+=step)for(unsigned turn=0;turn<2;turn++) {
            if(destination)drawn_so_far(g);
            vk->CmdBindPipeline(g->cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,turn?second:first);
            vk->CmdDraw(g->cmd,step,1,i,0);
        }
        g->pending_count=0;g->dirty=1;
    } else if(destination)draw_with_destination(g);
    else {vk->CmdDraw(g->cmd,n,1,0,0);g->dirty=1;}
    g->count=0;
    return 0;
}
static void discard(os_glide_vk *g) {
    while(g->first){struct deferred_vk *d=g->first;g->first=d->next;texture_release(g,d->texture);free(d);}
    g->last=NULL;g->recording=0;g->deferred_bytes=0;
}
void os_glide_vk_close(os_glide_vk *g) {
    if(!g)return;
    const int taken=g->context&&!enter(g);      /* (not: the device is gone, and all that was made with it) */
    if(!taken)g->vk=NULL;
    discard(g);
    for(unsigned i=0;i<TEX_SLOTS;i++)texture_release(g,g->textures[i]);
    texture_release(g,g->white);
    if(taken) {
        const os_vk *vk=g->vk;
        if(g->fence)finish(g);
        while(g->pipeline_count)vk->DestroyPipeline(vk->device,g->pipelines[--g->pipeline_count].pipeline,NULL);
        for(unsigned i=0;i<32;i++)vk->DestroySampler(vk->device,g->samplers[i],NULL);
        vk->DestroyShaderModule(vk->device,g->vertex,NULL);vk->DestroyShaderModule(vk->device,g->fragment,NULL);
        vk->DestroyDescriptorPool(vk->device,g->sets,NULL);vk->DestroyPipelineLayout(vk->device,g->layout,NULL);
        vk->DestroyDescriptorSetLayout(vk->device,g->set_layout,NULL);
        for(unsigned b=0;b<2;b++){vk->DestroyFramebuffer(vk->device,g->frame[b],NULL);os_vk_image_free(vk,&g->color[b]);}
        os_vk_image_free(vk,&g->depth);vk->DestroyRenderPass(vk->device,g->pass,NULL);
        os_vk_buffer_free(vk,&g->store);os_vk_buffer_free(vk,&g->back);
        vk->DestroyFence(vk->device,g->fence,NULL);vk->DestroyCommandPool(vk->device,g->commands,NULL);
    }
    sweep(g);
    if(g->context)os_vk_close(g->context);
    free(g);
}
static struct vk_texture *texture_make(os_glide_vk *g,unsigned w,unsigned h,unsigned levels,const uint32_t *pixels,size_t bytes) {
    VkDeviceSize at;
    struct vk_texture *t=calloc(1,sizeof *t);
    if(!t)return NULL;
    t->refs=1;
    if(room(g,bytes,&at)||begin(g)||os_vk_image_make(g->vk,&t->image,COLOR_FORMAT,w,h,levels,VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT,VK_IMAGE_ASPECT_COLOR_BIT,0)) {
        texture_release(g,t);return NULL;
    }
    memcpy((char *)g->store.data+at,pixels,bytes);
    pass_end(g);
    layout(g,&t->image,VK_IMAGE_ASPECT_COLOR_BIT,levels);
    for(unsigned i=0;i<levels;i++) {
        const VkBufferImageCopy part={.bufferOffset=at,.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,i,0,1},.imageExtent={w,h,1}};
        g->vk->CmdCopyBufferToImage(g->cmd,g->store.buffer,t->image.image,VK_IMAGE_LAYOUT_GENERAL,1,&part);
        at+=(VkDeviceSize)w*h*4;w=w>1?w/2:1;h=h>1?h/2:1;
    }
    barrier(g);
    return t;
}
static int make(os_glide_vk *g) {
    const os_vk *vk=g->vk;
    const VkFormat depths[]={VK_FORMAT_D32_SFLOAT_S8_UINT,VK_FORMAT_D24_UNORM_S8_UINT};
    for(unsigned i=0;i<2&&!g->depth_format;i++) {
        VkFormatProperties has;vk->GetPhysicalDeviceFormatProperties(vk->gpu,depths[i],&has);
        if(has.optimalTilingFeatures&VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT)g->depth_format=depths[i];
    }
    const VkCommandPoolCreateInfo pool={.sType=VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,.flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,.queueFamilyIndex=vk->family};
    const VkFenceCreateInfo fence={.sType=VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    if(!g->depth_format||vk->CreateCommandPool(vk->device,&pool,NULL,&g->commands)||vk->CreateFence(vk->device,&fence,NULL,&g->fence))return -1;
    const VkCommandBufferAllocateInfo one={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,.commandPool=g->commands,.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY,.commandBufferCount=1};
    if(vk->AllocateCommandBuffers(vk->device,&one,&g->cmd)||
       os_vk_buffer_make(vk,&g->store,STORE,VK_BUFFER_USAGE_VERTEX_BUFFER_BIT|VK_BUFFER_USAGE_STORAGE_BUFFER_BIT|VK_BUFFER_USAGE_TRANSFER_SRC_BIT,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)||
       os_vk_buffer_make(vk,&g->back,(VkDeviceSize)g->width*g->height*4,VK_BUFFER_USAGE_TRANSFER_DST_BIT,VK_MEMORY_PROPERTY_HOST_CACHED_BIT))return -1;
    /* the pass: what is there is kept, and may be read while it is drawn on */
    const VkAttachmentDescription parts[2]={
        {0,COLOR_FORMAT,VK_SAMPLE_COUNT_1_BIT,VK_ATTACHMENT_LOAD_OP_LOAD,VK_ATTACHMENT_STORE_OP_STORE,VK_ATTACHMENT_LOAD_OP_DONT_CARE,VK_ATTACHMENT_STORE_OP_DONT_CARE,VK_IMAGE_LAYOUT_GENERAL,VK_IMAGE_LAYOUT_GENERAL},
        {0,g->depth_format,VK_SAMPLE_COUNT_1_BIT,VK_ATTACHMENT_LOAD_OP_LOAD,VK_ATTACHMENT_STORE_OP_STORE,VK_ATTACHMENT_LOAD_OP_LOAD,VK_ATTACHMENT_STORE_OP_STORE,VK_IMAGE_LAYOUT_GENERAL,VK_IMAGE_LAYOUT_GENERAL}};
    const VkAttachmentReference color={0,VK_IMAGE_LAYOUT_GENERAL},depth={1,VK_IMAGE_LAYOUT_GENERAL};
    const VkSubpassDescription sub={.pipelineBindPoint=VK_PIPELINE_BIND_POINT_GRAPHICS,.inputAttachmentCount=1,.pInputAttachments=&color,.colorAttachmentCount=1,.pColorAttachments=&color,.pDepthStencilAttachment=&depth};
    const VkPipelineStageFlags all=VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;const VkAccessFlags any=VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT;
    const VkSubpassDependency order[3]={
        {VK_SUBPASS_EXTERNAL,0,all,VK_PIPELINE_STAGE_ALL_GRAPHICS_BIT,VK_ACCESS_MEMORY_WRITE_BIT,any,0},
        {0,0,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,VK_ACCESS_INPUT_ATTACHMENT_READ_BIT,VK_DEPENDENCY_BY_REGION_BIT},
        {0,VK_SUBPASS_EXTERNAL,VK_PIPELINE_STAGE_ALL_GRAPHICS_BIT,all,VK_ACCESS_MEMORY_WRITE_BIT,any,0}};
    const VkRenderPassCreateInfo pass={.sType=VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO,.attachmentCount=2,.pAttachments=parts,.subpassCount=1,.pSubpasses=&sub,.dependencyCount=3,.pDependencies=order};
    if(vk->CreateRenderPass(vk->device,&pass,NULL,&g->pass)||
       os_vk_image_make(vk,&g->depth,g->depth_format,g->width,g->height,1,VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,VK_IMAGE_ASPECT_DEPTH_BIT|VK_IMAGE_ASPECT_STENCIL_BIT,0)||begin(g))return -1;
    layout(g,&g->depth,VK_IMAGE_ASPECT_DEPTH_BIT|VK_IMAGE_ASPECT_STENCIL_BIT,1);
    for(unsigned b=0;b<2;b++) {
        if(os_vk_image_make(vk,&g->color[b],COLOR_FORMAT,g->width,g->height,1,VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_INPUT_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT,VK_IMAGE_ASPECT_COLOR_BIT,0))return -1;
        const VkImageView views[2]={g->color[b].view,g->depth.view};
        const VkFramebufferCreateInfo frame={.sType=VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO,.renderPass=g->pass,.attachmentCount=2,.pAttachments=views,.width=g->width,.height=g->height,.layers=1};
        if(vk->CreateFramebuffer(vk->device,&frame,NULL,&g->frame[b]))return -1;
        layout(g,&g->color[b],VK_IMAGE_ASPECT_COLOR_BIT,1);
    }
    const VkDescriptorSetLayoutBinding bindings[3]={{0,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC,1,VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,NULL},
        {1,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_FRAGMENT_BIT,NULL},{2,VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT,1,VK_SHADER_STAGE_FRAGMENT_BIT,NULL}};
    const VkDescriptorSetLayoutCreateInfo set={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,.bindingCount=3,.pBindings=bindings};
    const VkDescriptorPoolSize sizes[3]={{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC,MAX_SETS},{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,MAX_SETS},{VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT,MAX_SETS}};
    const VkDescriptorPoolCreateInfo sets={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,.maxSets=MAX_SETS,.poolSizeCount=3,.pPoolSizes=sizes};
    const VkShaderModuleCreateInfo vertex={.sType=VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,.codeSize=sizeof os_glide_vk_vertex,.pCode=os_glide_vk_vertex};
    const VkShaderModuleCreateInfo fragment={.sType=VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,.codeSize=sizeof os_glide_vk_fragment,.pCode=os_glide_vk_fragment};
    if(vk->CreateDescriptorSetLayout(vk->device,&set,NULL,&g->set_layout)||vk->CreateDescriptorPool(vk->device,&sets,NULL,&g->sets)||
       vk->CreateShaderModule(vk->device,&vertex,NULL,&g->vertex)||vk->CreateShaderModule(vk->device,&fragment,NULL,&g->fragment))return -1;
    const VkPipelineLayoutCreateInfo whole={.sType=VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,.setLayoutCount=1,.pSetLayouts=&g->set_layout};
    static const uint32_t white=0xffffffff;
    return vk->CreatePipelineLayout(vk->device,&whole,NULL,&g->layout)||!(g->white=texture_make(g,1,1,1,&white,4))?-1:0;
}
os_glide_vk *os_glide_vk_open(unsigned w,unsigned h,char *error,size_t cap) {
    if(error&&cap)error[0]=0;
    if(!w||!h||w>4096||h>4096){if(error&&cap)snprintf(error,cap,"invalid dimensions");return NULL;}
    os_glide_vk *g=calloc(1,sizeof *g);if(!g)return NULL;
    g->context=os_vk_open(error,cap);if(!g->context){free(g);return NULL;}
    g->width=w;g->height=h;
    if(enter(g)||make(g)){if(error&&cap)snprintf(error,cap,"Vulkan initialization failed");os_glide_vk_close(g);return NULL;}
    VkPhysicalDeviceProperties about;g->vk->GetPhysicalDeviceProperties(g->vk->gpu,&about);
    fprintf(stderr,"[glide-vulkan] %ux%u, %s, Vulkan %u.%u\n",w,h,about.deviceName,VK_VERSION_MAJOR(about.apiVersion),VK_VERSION_MINOR(about.apiVersion));
    if(os_glide_vk_clear(g,0xff000000)||os_glide_vk_swap(g)||os_glide_vk_clear(g,0xff000000)){if(error&&cap)snprintf(error,cap,"Vulkan clear failed");os_glide_vk_close(g);return NULL;}
    return g;
}
int os_glide_vk_clear_depth(os_glide_vk *g,uint32_t c,float z) {
    if(!g||g->recording||!isfinite(z)||z<0||z>1||enter(g)||batch(g)||pass_begin(g))return -1;
    const VkClearAttachment all[2]={
        {VK_IMAGE_ASPECT_COLOR_BIT,0,{.color={.float32={(c>>16&255)/255.f,(c>>8&255)/255.f,(c&255)/255.f,(c>>24)/255.f}}}},
        {VK_IMAGE_ASPECT_DEPTH_BIT|VK_IMAGE_ASPECT_STENCIL_BIT,0,{.depthStencil={z,0}}}};
    const VkClearRect whole={{{0,0},{g->width,g->height}},0,1};
    g->vk->CmdClearAttachments(g->cmd,2,all,1,&whole);
    g->dirty=1;
    return 0;
}
int os_glide_vk_clear(os_glide_vk *g,uint32_t c){return os_glide_vk_clear_depth(g,c,1);}
int os_glide_vk_read_buffer(os_glide_vk *g,unsigned b,void *p,size_t n) {
    if(!g||g->recording||b>1||!p||n<(size_t)g->width*g->height*4||enter(g)||batch(g)||begin(g))return -1;
    const VkBufferImageCopy whole={.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1},.imageExtent={g->width,g->height,1}};
    const VkMemoryBarrier host={.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER,.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT,.dstAccessMask=VK_ACCESS_HOST_READ_BIT};
    pass_end(g);barrier(g);
    g->vk->CmdCopyImageToBuffer(g->cmd,g->color[b].image,VK_IMAGE_LAYOUT_GENERAL,g->back.buffer,1,&whole);
    g->vk->CmdPipelineBarrier(g->cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,1,&host,0,NULL,0,NULL);
    if(finish(g))return -1;
    memcpy(p,g->back.data,(size_t)g->width*g->height*4);
    return 0;
}
int os_glide_vk_read(os_glide_vk *g,void *p,size_t n){return os_glide_vk_read_buffer(g,1,p,n);}
int os_glide_vk_write_buffer(os_glide_vk *g,unsigned b,const void *p,size_t n) {
    VkDeviceSize at;
    if(!g||g->recording||b>1||!p||n<(size_t)g->width*g->height*4||enter(g)||batch(g)||room(g,(VkDeviceSize)g->width*g->height*4,&at)||begin(g))return -1;
    memcpy((char *)g->store.data+at,p,(size_t)g->width*g->height*4);
    const VkBufferImageCopy whole={.bufferOffset=at,.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1},.imageExtent={g->width,g->height,1}};
    pass_end(g);barrier(g);
    g->vk->CmdCopyBufferToImage(g->cmd,g->store.buffer,g->color[b].image,VK_IMAGE_LAYOUT_GENERAL,1,&whole);
    barrier(g);
    if(b==1)g->dirty=1;
    return 0;
}
int os_glide_vk_swap(os_glide_vk *g) {
    if(!g||g->recording||enter(g)||batch(g))return -1;
    pass_end(g);g->dirty=1;
    const os_vk_image i=g->color[0];g->color[0]=g->color[1];g->color[1]=i;
    const VkFramebuffer f=g->frame[0];g->frame[0]=g->frame[1];g->frame[1]=f;
    return 0;
}
int os_glide_vk_texture(os_glide_vk *g,unsigned slot,unsigned w,unsigned h,unsigned levels,const uint32_t *pixels,size_t bytes) {
    if(!g||slot>=TEX_SLOTS||!pixels||!w||!h||w>256||h>256||!levels||levels>9)return -1;
    unsigned maximum=1;for(unsigned edge=w>h?w:h;edge>1;edge/=2)maximum++;
    if(levels>maximum)return -1;
    size_t need=0;unsigned x=w,y=h;for(unsigned i=0;i<levels;i++){need+=(size_t)x*y*4;x=x>1?x/2:1;y=y>1?y/2:1;}
    if(bytes<need||enter(g)||batch(g))return -1;
    struct vk_texture *t=texture_make(g,w,h,levels,pixels,need);
    if(!t)return -1;
    texture_release(g,g->textures[slot]);g->textures[slot]=t;
    return 0;
}
/* One draw more: kept for the batch. */
int os_glide_vk_draw(os_glide_vk *g,const os_glide_state *s,const os_glide_vertex *v,unsigned n,int lines) {
    if(!g||!s||!v||!n||n>BATCH_VERTICES||n%(lines?2:3)||s->p[0]!=g->width||s->p[1]!=g->height||
       s->p[20]>g->width||s->p[21]>g->height||s->p[22]>g->width||s->p[23]>g->height||s->p[3]>7||s->p[15]>TEX_SLOTS||
       s->p[24]>1||s->p[25]>1||s->p[26]>1||s->p[27]>1)return -1;
    if(!isfinite(s->f[GS_SURFACE_OWNER]) || s->f[GS_SURFACE_OWNER]<0 || s->f[GS_SURFACE_OWNER]>255 || floorf(s->f[GS_SURFACE_OWNER])!=s->f[GS_SURFACE_OWNER])return -1;
    if(s->p[GS_TEXTURE]&&!g->textures[s->p[GS_TEXTURE]-1]&&!g->replay_texture)return -1;
    for(unsigned i=16;i<20;i++)if(s->p[i]>7&&s->p[i]!=15)return -1;
    if(g->recording) {
        const size_t size=sizeof(struct deferred_vk)+n*sizeof *v;
        struct deferred_vk *d=size>32u*1024u*1024u-g->deferred_bytes?NULL:calloc(1,size);
        if(!d)return -1;
        d->state=*s;d->count=n;d->lines=lines;memcpy(d->vertices,v,n*sizeof *v);
        if(s->p[GS_TEXTURE]){d->texture=g->textures[s->p[GS_TEXTURE]-1];++d->texture->refs;}     /* (this version of it) */
        if(g->last)g->last->next=d;else g->first=d;
        g->last=d;g->deferred_bytes+=size;
        return 0;
    }
    if(g->count&&(g->lines!=lines||memcmp(&g->state,s,sizeof *s)||g->count+n>BATCH_VERTICES)&&(enter(g)||batch(g)))return -1;
    g->state=*s;g->lines=lines;memcpy(g->vertices+g->count,v,n*sizeof *v);g->count+=n;
    return 0;
}
int os_glide_vk_defer_begin(os_glide_vk *g) {
    if(!g||g->recording||g->first||enter(g)||batch(g))return -1;
    g->recording=1;return 0;
}
int os_glide_vk_defer_cancel(os_glide_vk *g) {
    if(!g||!g->recording)return -1;
    discard(g);return 0;
}
int os_glide_vk_defer_submit(os_glide_vk *g,const void *p,size_t n) {
    if(!g||!g->recording||!p||n<(size_t)g->width*g->height*4||enter(g))return -1;
    g->recording=0;int bad=os_glide_vk_clear_depth(g,0,1)||os_glide_vk_write_buffer(g,1,p,n);
    for(struct deferred_vk *d=g->first;!bad&&d;d=d->next) {
        if(g->count&&g->replay_texture!=d->texture)bad=batch(g);
        if(bad)break;
        g->replay_texture=d->texture;
        bad=os_glide_vk_draw(g,&d->state,d->vertices,d->count,d->lines);
    }
    if(!bad)bad=batch(g);
    g->count=0;g->replay_texture=NULL;discard(g);
    return bad?-1:0;
}
