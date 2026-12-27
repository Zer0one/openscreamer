#pragma once
/* What draws 3Dfx, by number; independent of graphics and frontend APIs. */
enum { OS_BACKEND_DEFAULT, OS_BACKEND_METAL, OS_BACKEND_OPENGL, OS_BACKEND_CPU, OS_BACKEND_VULKAN };
int os_gpu_backend_available(int backend);
const char *os_gpu_backend_name(int backend);
