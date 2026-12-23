#include <stdio.h>
#include <string.h>
#include "win32hle.h"

/* This digital edition supplies MP3 files and no MCI optical device. */
static void cd_command(void)
{
    enum { MCI_OPEN=0x803, INVALID_DEVICE_ID=257, DEVICE_NOT_INSTALLED=306 };
    RET(A32(1)==MCI_OPEN ? DEVICE_NOT_INSTALLED : INVALID_DEVICE_ID,4);
}

static void socket_ex(void)
{
    enum { WSAEINVAL=10022, WSAESOCKTNOSUPPORT=10044 };
    uint32_t error=0;
    if (A32(3) || A32(4) || A32(5)) error=WSAEINVAL;
    else if (A32(1)!=1 && A32(1)!=2) error=WSAESOCKTNOSUPPORT;
    if (error) {
        hle_call_guest(hle_resolve("WSASetLastError"),1,&error);
        RET(UINT32_MAX,6);
    }
    uint32_t args[]={A32(0),A32(1),A32(2)};
    RET(hle_call_guest(hle_resolve("socket"),3,args),6);
}

void s4x4_register_services(void)
{
    static const win32hle_shim named[]={
        {"mciSendCommandA",cd_command},{"WSASocketA",socket_ex},{NULL,NULL}
    };
    win32hle_register(named);
    /* WS2_32 retains these 14 Winsock 1.1 ordinals. Reuse POD's methods,
     * descriptor namespace and last-error state for the game and its CRT. */
    static const struct {const char *symbol,*existing;} imports[]={
        {"ws2_32.dll#111","WSAGetLastError"},{"ws2_32.dll#21","setsockopt"},
        {"ws2_32.dll#2","bind"},{"ws2_32.dll#9","htons"},{"ws2_32.dll#8","htonl"},
        {"ws2_32.dll#115","WSAStartup"},{"ws2_32.dll#12","ioctlsocket"},
        {"ws2_32.dll#57","gethostname"},{"ws2_32.dll#17","recvfrom"},
        {"ws2_32.dll#11","inet_ntoa"},{"ws2_32.dll#20","sendto"},
        {"ws2_32.dll#3","closesocket"},{"ws2_32.dll#116","WSACleanup"},{"ws2_32.dll#23","socket"}
    };
    for (size_t i=0;i<sizeof imports/sizeof *imports;i++) {
        for (const win32hle_shim *s=win32hle_wsock32;s->name;s++) {
            if (!strcmp(s->name,imports[i].existing)) {
                const win32hle_shim alias[]={{imports[i].symbol,s->fn},{NULL,NULL}};
                win32hle_register(alias);
                break;
            }
        }
    }
}

int s4x4_check_services(void)
{
    uint32_t data=hle_va(hle_alloc(400)),start[]={0x101,data};
    int ok=data && !hle_call_guest(hle_resolve("ws2_32.dll#115"),2,start) && MEM16(data)==0x101;
    uint32_t args[]={2,2,17,0,0,0};
    uint32_t sock=hle_call_guest(hle_resolve("WSASocketA"),6,args);
    ok=ok && sock!=UINT32_MAX && !hle_call_guest(hle_resolve("ws2_32.dll#3"),1,&sock);
    args[1]=3; args[2]=1; /* optional raw ICMP probe at 0046dbac */
    ok=ok && hle_call_guest(hle_resolve("WSASocketA"),6,args)==UINT32_MAX &&
       hle_call_guest(hle_resolve("ws2_32.dll#111"),0,NULL)==10044;
    hle_call_guest(hle_resolve("ws2_32.dll#116"),0,NULL);
    uint32_t cd[]={0,0x803,0x3000,data};
    ok=ok && hle_call_guest(hle_resolve("mciSendCommandA"),4,cd)==306;
    hle_heap_free(hle_ptr(data));
    fprintf(stderr,"Winsock 1.1, UDP socket lifetime, unavailable raw ICMP and GOG CD device %s\n",ok?"PASS":"FAIL");
    return ok?0:1;
}
