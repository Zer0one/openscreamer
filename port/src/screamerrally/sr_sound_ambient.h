#ifndef OS_RALLY_AMBIENT_H
#define OS_RALLY_AMBIENT_H
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
enum {SR_AMBIENT_MAX=40};
typedef struct {int position[3],sample,lap,active;} sr_ambient_source;
typedef struct {int count;sr_ambient_source source[SR_AMBIENT_MAX];} sr_ambient;
/* Supplied Rally ANIMATIONS entries are sound-only @ emitters. Unsupported
 * moving-mesh entries are rejected, never silently presented as stationary. */
int sr_ambient_read(sr_ambient *,const char *dtr,size_t,const unsigned char *pth,size_t);
/* Original 0x24e38 @ branch: square 52000-unit activation gate and lap filter. */
int sr_ambient_step(sr_ambient *,const int player[3],int lap,int detail);
#ifdef __cplusplus
}
#endif
#endif
