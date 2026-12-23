/* DirectInput 7A guest adapter for the two system devices used by 4x4. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "dinput.h"

enum { INVALID = 0x80070057u, NO_INTERFACE = 0x80004002u, NOT_ACQUIRED = 0x8007000cu,
       ALREADY_ACQUIRED = 0x800700aau, NO_AGGREGATION = 0x80040110u };
enum { ROOT, KEYBOARD, MOUSE };
typedef struct {
    uint32_t vtable, refs, kind, backing, size, hwnd, cooperative, acquired;
    uint32_t origin[3];
} Device;
static uint32_t input_table, device_table;
static uint32_t axes[3];
static uint8_t buttons[4];
static const uint32_t input7[] = {0x9a4cb684,0x11d3236d,0xc0009d8e,0xae44684f};
static const uint32_t device7[] = {0x57d7c6bc,0x11d32356,0xc0009d8e,0xae44684f};
static const uint32_t unknown[] = {0,0,0xc0,0x46000000};
static const uint32_t keyboard_guid[] = {0x6f1d2b61,0x11cfd5a0,0x4544c7bf,0x00005453};
static const uint32_t mouse_guid[] = {0x6f1d2b60,0x11cfd5a0,0x4544c7bf,0x00005453};

void s4x4_mouse_motion(int32_t x, int32_t y, int32_t wheel)
{
    axes[0] += (uint32_t)x;
    axes[1] += (uint32_t)y;
    axes[2] += (uint32_t)wheel;
}
void s4x4_mouse_button(unsigned index, int down)
{
    if (index < sizeof buttons) buttons[index] = down ? 0x80 : 0;
}
static int guid(uint32_t p, const uint32_t *value)
{
    return p && !memcmp(hle_ptr(p), value, 16);
}
static void query(void)
{
    Device *d = APTR(0);
    if (!A32(2)) RET(INVALID,3);
    MEM32(A32(2)) = 0;
    if (!guid(A32(1),unknown) && !guid(A32(1), d->kind == ROOT ? input7 : device7))
        RET(NO_INTERFACE,3);
    MEM32(A32(2)) = A32(0);
    d->refs++;
    RET(0,3);
}
static uint32_t method(uint32_t object, unsigned slot)
{
    return MEM32(MEM32(object)+4*slot);
}
static void release(void)
{
    Device *d = APTR(0);
    uint32_t refs = --d->refs;
    if (!refs) {
        if (d->backing) hle_call_guest(method(d->backing,2),1,&d->backing);
        hle_com_free(A32(0));
    }
    RET(refs,1);
}
static void acquire(void)
{
    Device *d = APTR(0);
    if (!d->hwnd || !d->size) RET(INVALID,1);
    if (d->acquired) RET(1,1);
    memcpy(d->origin,axes,sizeof axes);
    d->acquired = 1;
    RET(0,1);
}
static void unacquire(void)
{
    Device *d = APTR(0);
    uint32_t result = d->acquired ? 0 : 1;
    d->acquired = 0;
    RET(result,1);
}
static void cooperative(void)
{
    Device *d = APTR(0);
    if (d->acquired) RET(ALREADY_ACQUIRED,3);
    if (!hle_is_window(A32(1)) || (A32(2)!=5 && A32(2)!=6)) RET(INVALID,3);
    d->hwnd = A32(1);
    d->cooperative = A32(2);
    RET(0,3);
}
static void format(void)
{
    Device *d = APTR(0);
    uint32_t p = A32(1), size = d->kind == KEYBOARD ? 256 : 16;
    uint32_t count = d->kind == KEYBOARD ? 256 : 7;
    if (d->acquired) RET(ALREADY_ACQUIRED,2);
    if (!p || MEM32(p)!=24 || MEM32(p+4)!=16 || MEM32(p+8)!=2 ||
        MEM32(p+12)!=size || MEM32(p+16)!=count || !MEM32(p+20)) RET(INVALID,2);
    for (unsigned i=0; i<count; i++) {
        uint32_t obj = MEM32(p+20)+16*i;
        uint32_t offset = d->kind == KEYBOARD ? i : (i<3 ? 4*i : 9+i);
        uint32_t type = d->kind == KEYBOARD ? 0x8000000cu+(i<<8) :
                        (i<3 ? 0x00ffff03u : 0x00ffff0cu) | ((i==2 || i>=5) ? 0x80000000u : 0);
        /* DIDFT_ANYINSTANCE axis records are distinguished by their GUIDs.
         * Standard mouse button entries use a null GUID and offset order. */
        uint32_t object_guid = MEM32(obj);
        if (d->kind==KEYBOARD || i<3) {
            const uint32_t axis_ids[] = {0xa36d02e0,0xa36d02e1,0xa36d02e2};
            uint32_t expected_guid[] = {d->kind==KEYBOARD ? 0x55728220u : axis_ids[i],
                                        0x11cfd33c,0x4544c7bf,0x00005453};
            if (d->kind==MOUSE) expected_guid[1]=0x11cfc9f3;
            if (!guid(object_guid,expected_guid)) RET(INVALID,2);
        } else if (object_guid) RET(INVALID,2);
        if (MEM32(obj+4)!=offset || MEM32(obj+8)!=type || MEM32(obj+12)) RET(INVALID,2);
    }
    d->size = size;
    RET(0,2);
}
static void get_state(void)
{
    Device *d = APTR(0);
    if (!d->acquired) RET(NOT_ACQUIRED,3);
    if (!A32(2) || A32(1)!=d->size) RET(INVALID,3);
    if (d->kind == KEYBOARD) {
        uint32_t args[] = {d->backing,d->size,A32(2)};
        RET(hle_call_guest(method(d->backing,9),3,args),3);
    }
    for (unsigned i=0; i<3; i++) {
        MEM32(A32(2)+4*i) = axes[i]-d->origin[i];
        d->origin[i] = axes[i];
    }
    memcpy((uint8_t *)APTR(2)+12,buttons,sizeof buttons);
    RET(0,3);
}
static void enum_devices(void)
{
    /* The game requests attached joysticks. POD's diagnostic host exposes none. */
    if (A32(1)!=4 || A32(4)!=1 || !A32(2)) RET(INVALID,5);
    Device *input=APTR(0);
    uint32_t args[]={input->backing,A32(1),A32(2),A32(3),A32(4)};
    RET(hle_call_guest(method(input->backing,4),5,args),5);
}
static void unavailable(void) { hle_fatal("unimplemented DirectInput 7 method in guest %08x",g_cur_func); }
static uint32_t make_device(uint32_t id, uint32_t out, uint32_t outer)
{
    if (!out) return INVALID;
    MEM32(out)=0;
    if (outer) return NO_AGGREGATION;
    int kind = guid(id,keyboard_guid) ? KEYBOARD : guid(id,mouse_guid) ? MOUSE : ROOT;
    if (kind==ROOT) return 0x80070002u;
    uint32_t backing=0;
    if (kind==KEYBOARD) {
        /* Create POD's original guest keyboard and delegate DIK state reads to it. */
        uint32_t mark=hle_scratch_mark(), tmp=hle_scratch(4);
        Device *input=APTR(0);
        uint32_t create[]={input->backing,id,tmp,0};
        uint32_t hr=hle_call_guest(method(input->backing,3),4,create);
        backing=MEM32(tmp);
        hle_scratch_release(mark);
        if (hr) return hr;
    }
    uint32_t obj=hle_com_new(device_table,sizeof(Device));
    Device *d=hle_ptr(obj);
    d->kind=kind;
    d->backing=backing;
    MEM32(out)=obj;
    return 0;
}
static void create_device(void) { RET(make_device(A32(1),A32(2),A32(3)),4); }
static void create_device_ex(void)
{
    if (!A32(3)) RET(INVALID,5);
    MEM32(A32(3))=0;
    if (!guid(A32(2),device7)) RET(NO_INTERFACE,5);
    RET(make_device(A32(1),A32(3),A32(4)),5);
}
static const win32hle_shim methods[] = {
    {"DI7.Query",query},{"DI7.AddRef",hle_com_AddRef},{"DI7.Release",release},
    {"DI7.EnumDevices",enum_devices},{"DI7.CreateDevice",create_device},{"DI7.CreateDeviceEx",create_device_ex},
    {"DI7.SetDataFormat",format},{"DI7.SetCooperativeLevel",cooperative},
    {"DI7.Acquire",acquire},{"DI7.Unacquire",unacquire},{"DI7.GetDeviceState",get_state},
    {"DI7.Unavailable",unavailable},{NULL,NULL}
};
static uint32_t table(unsigned n)
{
    uint32_t p=hle_va(hle_alloc(4*n));
    for (unsigned i=0;i<n;i++) MEM32(p+4*i)=hle_resolve("DI7.Unavailable");
    MEM32(p)=hle_resolve("DI7.Query");
    MEM32(p+4)=hle_resolve("DI7.AddRef");
    MEM32(p+8)=hle_resolve("DI7.Release");
    return p;
}
static void create_input(void)
{
    if (!A32(3)) RET(INVALID,5);
    MEM32(A32(3))=0;
    if (A32(4)) RET(NO_AGGREGATION,5);
    if (A32(1)!=0x700 || !guid(A32(2),input7)) RET(NO_INTERFACE,5);
    if (!input_table) {
        win32hle_register(methods);
        input_table=table(10);
        device_table=table(29);
        MEM32(input_table+12)=hle_resolve("DI7.CreateDevice");
        MEM32(input_table+16)=hle_resolve("DI7.EnumDevices");
        MEM32(input_table+36)=hle_resolve("DI7.CreateDeviceEx");
        MEM32(device_table+28)=hle_resolve("DI7.Acquire");
        MEM32(device_table+32)=hle_resolve("DI7.Unacquire");
        MEM32(device_table+36)=hle_resolve("DI7.GetDeviceState");
        MEM32(device_table+44)=hle_resolve("DI7.SetDataFormat");
        MEM32(device_table+52)=hle_resolve("DI7.SetCooperativeLevel");
    }
    uint32_t mark=hle_scratch_mark(), tmp=hle_scratch(4);
    uint32_t args[]={A32(0),0x300,tmp,0};
    uint32_t hr=hle_call_guest(hle_resolve("DirectInputCreateA"),4,args);
    uint32_t backing=MEM32(tmp);
    hle_scratch_release(mark);
    if (hr) RET(hr,5);
    uint32_t obj=hle_com_new(input_table,sizeof(Device));
    ((Device *)hle_ptr(obj))->backing=backing;
    MEM32(A32(3))=obj;
    RET(0,5);
}
const win32hle_shim s4x4_dinput7_shims[]={{"DirectInputCreateEx",create_input},{NULL,NULL}};
