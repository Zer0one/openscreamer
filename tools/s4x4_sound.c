#include <stdio.h>
#include <string.h>
#include "win32hle.h"

/* The shared POD buffer implements IUnknown and IDirectSoundBuffer. Returning
 * that vtable for IDirectSound3DListener would give SetPosition the stdcall
 * signature of SetFormat. The game handles E_NOINTERFACE with its 2D path. */
static void buffer_query(void)
{
    static const uint8_t unknown[16]={0,0,0,0,0,0,0,0,0xc0,0,0,0,0,0,0,0x46};
    static const uint8_t buffer[16]={0x85,0xfa,0x9a,0x27,0x81,0x49,0xce,0x11,
                                    0xa5,0x21,0,0x20,0xaf,0x0b,0xe5,0x60};
    if (!A32(2)) RET(0x80004003u,3);
    if (A32(1) && (!memcmp(APTR(1),unknown,16) || !memcmp(APTR(1),buffer,16))) {
        hle_com_QueryInterface();
        return;
    }
    MEM32(A32(2))=0;
    if (win32hle_trace && A32(1)) {
        char iid[39];
        hle_guid_string(APTR(1),iid);
        fprintf(stderr,"DirectSoundBuffer unsupported IID %s\n",iid);
    }
    RET(0x80004002u,3);
}

const win32hle_shim s4x4_sound_shims[]={
    {"IDirectSoundBuffer::QueryInterface",buffer_query},{NULL,NULL}
};
