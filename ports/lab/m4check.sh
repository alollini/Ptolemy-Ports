#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# m4check.sh SDL2.framework - what a Linux machine can check of the trial for the M4 (ports/m4/build.sh): each C and C++ file of ours compiled
# for Apple silicon, as that script does it; m4.m against a few lines that stand for Cocoa; and the names of ours that nobody defines.
# pip install ziglang; the framework: from SDL2-2.26.5.dmg (7z x). Good: nothing but "checked".
F=$(cd "$1" && pwd); cd "$(dirname "$0")/../.."; O=$(mktemp -d); trap 'rm -rf $O' EXIT; mkdir -p $O/i/sys $O/i/Cocoa $O/o
cat > $O/i/sys/xattr.h <<'E'
/* for the check only: from Apple's manual pages */
#include <sys/types.h>
#define XATTR_FINDERINFO_NAME "com.apple.FinderInfo"
#define XATTR_RESOURCEFORK_NAME "com.apple.ResourceFork"
ssize_t getxattr(const char *path, const char *name, void *value, size_t size, uint32_t position, int options);
int removexattr(const char *path, const char *name, int options);
E
cat > $O/i/sys/disk.h <<'E'
#pragma once
#include <sys/ioctl.h>
#include <stdint.h>
#define DKIOCGETBLOCKSIZE _IOR('d', 24, uint32_t)
#define DKIOCGETBLOCKCOUNT _IOR('d', 25, uint64_t)
E
cat > $O/i/Cocoa/Cocoa.h <<'E'
/* just enough of Cocoa for the syntax and types of ports/m4/m4.m */
#include <stdlib.h>
#include <string.h>
typedef struct dispatch_queue_s *dispatch_queue_t; typedef void (^dispatch_block_t)(void);
extern dispatch_queue_t dispatch_get_main_queue(void); extern void dispatch_async(dispatch_queue_t, dispatch_block_t);
typedef signed char BOOL; typedef unsigned long NSUInteger; typedef long NSInteger;
#define YES ((BOOL)1)
#define NO ((BOOL)0)
#define nil ((id)0)
typedef struct { NSUInteger location, length; } NSRange;
__attribute__((objc_root_class)) @interface NSObject + (instancetype)alloc; - (instancetype)init; @end
@class NSArray;
@interface NSString : NSObject + (instancetype)stringWithUTF8String:(const char *)s; - (NSRange)rangeOfString:(NSString *)s; - (NSString *)substringFromIndex:(NSUInteger)i; - (NSArray *)componentsSeparatedByString:(NSString *)s; @end
@interface NSConstantString : NSString @end
@interface NSArray : NSObject - (id)objectAtIndexedSubscript:(NSUInteger)i; @end
@interface NSPasteboard : NSObject @property(class, readonly) NSPasteboard *generalPasteboard; - (NSInteger)clearContents; - (BOOL)setString:(NSString *)s forType:(NSString *)t; @end
extern NSString *const NSPasteboardTypeString;
@interface NSAlert : NSObject @property(copy) NSString *messageText, *informativeText; - (id)addButtonWithTitle:(NSString *)t; - (NSInteger)runModal; @end
enum { NSAlertFirstButtonReturn = 1000, NSAlertSecondButtonReturn, NSAlertThirdButtonReturn };
@interface NSApplication : NSObject + (NSApplication *)sharedApplication; @property(readonly, getter=isRunning) BOOL running; - (void)activateIgnoringOtherApps:(BOOL)y; @end
extern NSApplication *NSApp;
extern void NSLog(NSString *f, ...);
E
T="-target aarch64-macos.15.0 -w -O1 -DPP_M4 -I$O/i -Iinclude -I$F/Versions/A/Headers -F$(dirname "$F") -F${FW:-/tmp/fw}"; Z="python3 -m ziglang"; C="$Z cc -std=gnu11 -D_DARWIN_C_SOURCE $T"
say() { grep -E 'error|undefined' | sed "s|$O/||" | head -5; }
for f in $(sed -n 's/^for f in \(.*\); do clang \$C.*/\1/p' ports/m4/build.sh); do $C -c ports/$f.c -o $O/o/$f.o 2>&1 | say; done
for f in $(sed -n 's/^for f in \(settings.*\); do$/\1/p' ports/m4/build.sh); do $Z c++ -std=c++17 $T -c ports/$f.cpp -o $O/o/$(basename $f).o 2>&1 | say; done
for f in ports/block ports/net epicycle/interp epicycle/altivec epicycle/mmu epicycle/jit ports/machine; do
	$C -DPT_HVF -DPT_NO_MAIN -Iepicycle -c $f.c -o $O/o/$(basename $f).o 2>&1 | say; done
grep -qF '$S -c ports/m4/m4.m' ports/m4/build.sh || echo "m4.m is compiled without SDL's headers"
$Z cc -x objective-c -fobjc-arc -fobjc-runtime=macosx-15.0 -fblocks $T -c ports/m4/m4.m -o $O/o/m4.o 2>&1 | say
$(which llvm-nm || ls /usr/bin/llvm-nm-* | tail -1) $O/o/*.o 2>/dev/null | awk '$1 == "U" { u[$2] = 1 } $2 ~ /^[TDSBC]$/ { d[$3]++ }
	END { for (s in u) if (!(s in d) && s ~ /^_pp_/) print "defined nowhere: " substr(s, 2); for (s in d) if (d[s] > 1 && s !~ /^_(_|\$)/) print "twice: " substr(s, 2) }'
echo checked
