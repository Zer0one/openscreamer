/*
 * sr_engine.c - Screamer Rally's parts, one after another.  The memory the game asks for and
 * its race tables first; then with no arguments the menu, with a track on the command line or
 * a test switch the race.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "engine/content_profile.h"
#include "engine/render_format.h"
#include "host/host.h"
#include "host/port.h"
#include "common/picture.h"
#include "common/raster.h"
#include "screamerrally/sr_engine.h"
#include "screamerrally/sr_menu.h"
#include "screamerrally/sr_race.h"
#include "screamerrally/sr_race_host.h"

int sr_part(int argc, char **argv)
{
    int megabytes=host_memory_mb();
    uint64_t memory_bytes=megabytes>0 ? (uint64_t)megabytes*1048576 : UINT64_MAX;
    g_rally_memory_profile=os_rally_memory_profile(memory_bytes,g_s==1 && !os_highcolor() && !os_renderer(),os_startup_argument());
    if(g_rally_memory_profile==RALLY_MEMORY_INSUFFICIENT){
        fprintf(stderr,"Screamer Rally requires 10000000 bytes of game memory.\n");
        return 1;
    }
    if(!rally_load_race_tables()){
        fprintf(stderr,"Rally: unable to load GAME race tables\n");
        return 1;
    }
    if(argc<2 && !getenv("OS_NOMENU") && !getenv("OS_RALLY_VIEWER") && !getenv("OS_RALLY_FREE") && !getenv("OS_RALLY_RUN"))return rally_menu();
    return rally_viewer(argc,argv);
}
