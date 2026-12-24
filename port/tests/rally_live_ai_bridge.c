/* Developer-only adapter. The production observer emits native typed state,
 * never original binary offsets or addresses. */
#include "rally_reference_bridge.c"
#include "screamerrally/sr_sim_ai.h"
size_t live_drive_size(void){return sizeof(rally_drive);}
void live_export(const void*data,unsigned char*record,unsigned char*roads)
{rally_drive copy;memcpy(&copy,data,sizeof copy);export_record(&copy,record);export_roads(&copy,roads);}
