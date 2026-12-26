/*
 * file_window_macos.m - macOS's window for picking a file (file_window.c).  It is shown over the
 * program's window and holds the program until it is answered.
 */
#import <AppKit/AppKit.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

#include <stdio.h>
#include <string.h>

int os_macos_file_pick(const char *title, const char *const *endings, const char *folder, char *out, size_t size)
{
    @autoreleasepool {
        NSOpenPanel *panel = [NSOpenPanel openPanel];
        panel.canChooseFiles = YES;
        panel.canChooseDirectories = NO;
        panel.allowsMultipleSelection = NO;
        if (title) panel.message = [NSString stringWithUTF8String:title];
        NSMutableArray<UTType *> *types = [NSMutableArray array];
        for (int i = 0; endings && endings[i]; i++) {
            UTType *type = [UTType typeWithFilenameExtension:[NSString stringWithUTF8String:endings[i]]];
            if (type) [types addObject:type];
        }
        if (types.count) panel.allowedContentTypes = types;
        if (folder && folder[0]) panel.directoryURL = [NSURL fileURLWithPath:[NSString stringWithUTF8String:folder] isDirectory:YES];
        if ([panel runModal] != NSModalResponseOK || !panel.URL) return 0;
        const char *path = panel.URL.fileSystemRepresentation;
        if (!path || strlen(path) >= size) return 0;
        snprintf(out, size, "%s", path);
        return 1;
    }
}
