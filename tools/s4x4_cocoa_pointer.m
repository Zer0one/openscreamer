/* SDL2 derives a button event's coordinates from the most recent motion.
 * Capture the AppKit press/release position before SDL dispatches the click. */
#import <Cocoa/Cocoa.h>
#include <SDL2/SDL.h>
#include <SDL2/SDL_syswm.h>
#include <math.h>
#include <stdlib.h>
#include <stdio.h>

static SDL_Window *target;
static id monitor;
typedef struct { unsigned button,type; int x,y; } Click;
static Click clicks[64];
static size_t count;

static NSEvent *observe_click(NSEvent *event)
{
    SDL_SysWMinfo info;
    SDL_VERSION(&info.version);
    if (!target || !SDL_GetWindowWMInfo(target,&info) || info.subsystem!=SDL_SYSWM_COCOA)
        return event;
    NSWindow *window=info.info.cocoa.window;
    if (event.window!=window) return event;
    NSView *view=window.contentView;
    NSPoint pos=[view convertPoint:event.locationInWindow fromView:nil];
    NSRect bounds=view.bounds;
    int w,h;
    SDL_GetWindowSize(target,&w,&h);
    NSInteger button=event.buttonNumber;
    if (button<0 || button>=5 || bounds.size.width<=0 || bounds.size.height<=0) return event;
    static const unsigned map[]={SDL_BUTTON_LEFT,SDL_BUTTON_RIGHT,SDL_BUTTON_MIDDLE,SDL_BUTTON_X1,SDL_BUTTON_X2};
    int down=event.type==NSEventTypeLeftMouseDown || event.type==NSEventTypeRightMouseDown ||
             event.type==NSEventTypeOtherMouseDown;
    CGFloat y=view.isFlipped ? pos.y-NSMinY(bounds) : NSMaxY(bounds)-pos.y;
    Click click={map[button],down?SDL_MOUSEBUTTONDOWN:SDL_MOUSEBUTTONUP,
        (int)floor((pos.x-NSMinX(bounds))*w/bounds.size.width),(int)floor(y*h/bounds.size.height)};
    if (count==sizeof clicks/sizeof clicks[0]) {
        --count;
        memmove(clicks,clicks+1,count*sizeof clicks[0]);
    }
    clicks[count++]=click;
    return event;
}

void s4x4_cocoa_click(const SDL_MouseButtonEvent *event,int *x,int *y)
{
    *x=event->x;
    *y=event->y;
    for (size_t i=0;i<count;++i) {
        if (clicks[i].button!=event->button || clicks[i].type!=event->type) continue;
        *x=clicks[i].x;
        *y=clicks[i].y;
        --count;
        memmove(clicks+i,clicks+i+1,(count-i)*sizeof clicks[0]);
        break;
    }
}

void s4x4_cocoa_pointer_window(SDL_Window *window)
{
    if (monitor) { [NSEvent removeMonitor:monitor]; monitor=nil; }
    target=window;
    count=0;
    if (window) {
        [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
        [NSApp activateIgnoringOtherApps:YES];
        NSEventMask mask=NSEventMaskLeftMouseDown | NSEventMaskLeftMouseUp | NSEventMaskRightMouseDown |
            NSEventMaskRightMouseUp | NSEventMaskOtherMouseDown | NSEventMaskOtherMouseUp;
        monitor=[NSEvent addLocalMonitorForEventsMatchingMask:mask handler:^NSEvent *(NSEvent *event) {
            return observe_click(event);
        }];
    }
}
