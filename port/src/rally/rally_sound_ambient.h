#ifndef OS_RALLY_AMBIENT_H
#define OS_RALLY_AMBIENT_H
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
enum {RALLY_AMBIENT_MAX=40};
typedef struct {int position[3],sample,lap,active;} rally_ambient_source;
typedef struct {int count;rally_ambient_source source[RALLY_AMBIENT_MAX];} rally_ambient;
/* Supplied Rally ANIMATIONS entries are sound-only @ emitters. Unsupported
 * moving-mesh entries are rejected, never silently presented as stationary. */
int rally_ambient_read(rally_ambient *,const char *dtr,size_t,const unsigned char *pth,size_t);
/* Original 0x24e38 @ branch: square 52000-unit activation gate and lap filter. */
int rally_ambient_step(rally_ambient *,const int player[3],int lap,int detail);
#ifdef __cplusplus
}
#endif
#endif
