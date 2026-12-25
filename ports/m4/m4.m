/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ptolemy-Ports: the trial for Apple silicon (build.sh): the window is upstream's, in Cocoa; here is what host_sdl.c does elsewhere,
 * as far as it is needed. SDL only shows the settings, before the start: its hold on the application would take the Quit command. */
#import <Cocoa/Cocoa.h>
#include "../m4.h"
#include "../settings.h"
#include "../tools.h"

static void show(const char *text) {
    NSString *all = @(text);
    NSRange at = [all rangeOfString:@"\n$ "];
    NSString *command = at.length ? [[all substringFromIndex:at.location + 3] componentsSeparatedByString:@"\n"][0] : nil;
    NSAlert *box = [[NSAlert alloc] init];
    box.messageText = @"Ptolemy-Ports M4";
    box.informativeText = all;
    if (command)
        [box addButtonWithTitle:@"Copy the command"];
    [box addButtonWithTitle:@"OK"];
    [NSApp activateIgnoringOtherApps:YES];
    if ([box runModal] == NSAlertFirstButtonReturn && command) {
        [NSPasteboard.generalPasteboard clearContents];
        [NSPasteboard.generalPasteboard setString:command forType:NSPasteboardTypeString];
    }
}
void pp_m4_say(const char *text) { /* before the engine; the main thread */
    [NSApplication sharedApplication];
    show(text);
}
int pp_tell(const char *text, int box) { /* tools.h */
    if (!NSApp.running)
        return 0;
    if (box && text) {
        char *copy = strdup(text);
        dispatch_async(dispatch_get_main_queue(), ^{
            show(copy);
            free(copy);
        });
    } else if (text)
        NSLog(@"%s", text);
    return 1;
}
const char *pp_modkeys(void) { return "com"; } /* settings.h: an Apple keyboard */
void pp_mac_start(char **argv) { (void)argv; }
