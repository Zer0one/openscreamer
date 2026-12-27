/* Glide shader math adapted from the POD native port, MIT;
 * see third_party/pod_glide/LICENSE. */
in vec4 position_depth;
in vec4 color;
in vec4 texture_q;
#ifdef VULKAN
layout(std430, set=0, binding=0) readonly buffer State { uint p[GS_PARAMETER_COUNT]; float f[GS_FLOAT_COUNT]; };
#else
uniform uint p[GS_PARAMETER_COUNT];
#endif
out vec4 iterated;
out vec3 uvq;
out vec2 depth;
void main() {
    // Logical row zero is stored in FBO row zero; uploads/readback need no flip.
    gl_Position=vec4(position_depth.x/float(p[GS_WIDTH])*2.0-1.0,
                     position_depth.y/float(p[GS_HEIGHT])*2.0-1.0,0.0,1.0);
    iterated=color/255.0;
    uvq=texture_q.xyz;
    depth=position_depth.zw;
}
