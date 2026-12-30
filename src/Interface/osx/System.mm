/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "System.h"

#import <sys/stat.h>
#include <unistd.h>
#include <libgen.h>

#import <Cocoa/Cocoa.h>

namespace Nidium {
namespace Interface {

System::System()
{
#if NIDIUM_ENABLE_HIDPI
    m_fBackingStorePixelRatio = [[NSScreen mainScreen] backingScaleFactor];
#else
    m_fBackingStorePixelRatio = 1.0;
#endif
    printf("Canvas Ratio (HIDPI) : %f\n", m_fBackingStorePixelRatio);

    char embedPath[MAXPATHLEN];

    CFURLRef url = CFBundleCopyBundleURL(CFBundleGetMainBundle());
    CFURLRef url2 = CFURLCreateCopyDeletingLastPathComponent(0, url);
    if (CFURLGetFileSystemRepresentation(url2, 1, (UInt8 *)embedPath, MAXPATHLEN)) {
        char *dir = dirname(embedPath);
        snprintf(m_EmbedPath, MAXPATHLEN, "%s/%s", dir, "src/Embed/");
    } else {
        m_EmbedPath[0] = '/';
        m_EmbedPath[1] = '\0';
    }
    CFRelease(url);
    CFRelease(url2);
}

float System::backingStorePixelRatio()
{
    return m_fBackingStorePixelRatio;
}

static NSString *runCommand(NSString *commandToRun)
{
    NSTask *task;
    task = [[NSTask alloc] init];
    [task setLaunchPath: @"/bin/sh"];

    NSArray *arguments = [NSArray arrayWithObjects:
                          @"-c" ,
                          [NSString stringWithFormat:@"%@", commandToRun],
                          nil];
    NSLog(@"run command: %@",commandToRun);
    [task setArguments: arguments];

    NSPipe *pipe;
    pipe = [NSPipe pipe];
    [task setStandardOutput: pipe];

    NSFileHandle *file;
    file = [pipe fileHandleForReading];

    [task launch];

    NSData *data;
    data = [file readDataToEndOfFile];

    NSString *output;
    output = [[NSString alloc] initWithData: data encoding: NSUTF8StringEncoding];
    [task release];

    return [output autorelease];
}

const char *System::execute(const char *cmd)
{
    NSString *ret = runCommand([NSString stringWithCString:cmd encoding:NSUTF8StringEncoding]);

    return [ret UTF8String];
}

void System::openURLInBrowser(const char *url)
{
    if (!SystemInterface::OpensInBrowser(url)) {
        return;
    }

    @autoreleasepool {
        /*
            @() is stringWithUTF8String:. What window.openURL() sends is always valid UTF-8
            -- JSAutoByteString encodes with kReplaceInvalidUtf8, so a lone surrogate of JS
            arrives as U+FFFD -- so @() answers a string for every URL of an application.
            The nil is answered for because this is a virtual that C++ can call with other
            bytes, and because URLWithString: raises on nil instead of answering nil: that is
            what reading the URL as ASCII walked into until 2026-12-30, for any byte over
            0x7f, and nothing catches it -- nidium runs its own loop, not [NSApp run], so the
            exception reaches objc_terminate.
        */
        NSString *str = @(url);
        NSURL *nsurl  = str ? [NSURL URLWithString:str] : nil;

        if (nsurl) {
            [[NSWorkspace sharedWorkspace] openURL:nsurl];
        }
    }
}

const char *System::getEmbedDirectory()
{
    return m_EmbedPath;
}

/*
    The identifier of an application built with "nidium build" (NidiumApplication in its
    Info.plist), null for nidium itself
*/
static NSString *BuiltApplicationIdentifier()
{
    NSBundle *bundle = [NSBundle mainBundle];

    if (![bundle objectForInfoDictionaryKey:@"NidiumApplication"]) {
        return nil;
    }

    NSString *identifier = bundle.bundleIdentifier;

    return identifier.length > 0 ? identifier : nil;
}

/*
    A built application keeps its data where macOS keeps the ones of applications,
    ~/Library/Application Support/<its identifier>/ : the cache (private:// of nidium
    itself) is a place the system can empty
*/
const char *System::getDataDirectory()
{
    static char *dir = nullptr;

    if (dir) {
        return dir;
    }

    NSString *identifier = BuiltApplicationIdentifier();

    if (!identifier) {
        return nullptr;
    }

    NSArray *paths = NSSearchPathForDirectoriesInDomains(NSApplicationSupportDirectory, NSUserDomainMask, YES);
    NSString *base = paths.count ? paths[0] : nil;

    if (!base) {
        return nullptr;
    }

    NSString *path = [NSString stringWithFormat:@"%@/%@/", base, identifier];

    [[NSFileManager defaultManager] createDirectoryAtPath:path
                              withIntermediateDirectories:YES
                                               attributes:nil
                                                    error:nil];

    dir = strdup(path.fileSystemRepresentation);
    /* fileSystemRepresentation has no trailing slash */
    if (dir[strlen(dir) - 1] != '/') {
        char *slashed = nullptr;

        asprintf(&slashed, "%s/", dir);
        free(dir);
        dir = slashed;
    }

    return dir;
}

/* Kept : what asks for a directory may keep it, and a string of Cocoa only lasts until the end of the turn */
const char *System::getCacheDirectory()
{
    static char *dir = nullptr;

    if (dir) {
        return dir;
    }

    NSArray* paths = NSSearchPathForDirectoriesInDomains(NSCachesDirectory, NSUserDomainMask, YES);
    NSString* cacheDir = [paths firstObject];

    if (cacheDir) {
        /* A built application has its own : nidium's is shared by the applications it runs */
        NSString *identifier = BuiltApplicationIdentifier();
        NSString *path = [NSString stringWithFormat:@"%@/%@/", cacheDir, identifier ? identifier : @"nidium"];
        const char *cpath = [path UTF8String];
        if (mkdir(cpath, 0777) == -1 && errno != EEXIST) {
            fprintf(stderr, "Can't create cache directory %s\n", cpath);
            return NULL;
        }
        dir = strdup(cpath);
    }

    return dir;
}

const char *System::getUserDirectory()
{
    static char *dir = nullptr;

    if (!dir) {
        dir = strdup([[NSString stringWithFormat:@"%@/", NSHomeDirectory()] UTF8String]);
    }

    return dir;
}

void System::alert(const char *message, AlertType type)
{
    if (HidesWindow()) {
        fprintf(stderr, "nidium: %s\n", message);
        return;
    }

    NSAlert *alert = [[NSAlert alloc] init];
    /* An application built with "nidium build" speaks in its own name */
    NSString *name = BuiltApplicationIdentifier()
        ? [[NSBundle mainBundle] objectForInfoDictionaryKey:@"CFBundleName"] : nil;

    [alert addButtonWithTitle:@"OK"];
    [alert setMessageText:name.length > 0 ? name : @"nidium"];
    [alert setInformativeText:[NSString stringWithCString:message encoding:NSUTF8StringEncoding]];

    [alert setAlertStyle:(NSAlertStyle)type];

    [alert runModal];

    [alert release];
}


void System::sendNotification(const char *title, const char *content, bool sound)
{
    NSUserNotification *notification = [[NSUserNotification alloc] init];

    notification.title = [NSString stringWithCString:title encoding:NSUTF8StringEncoding];
    notification.informativeText = [NSString stringWithCString:content encoding:NSUTF8StringEncoding];
    if (sound) {
        notification.soundName = NSUserNotificationDefaultSoundName;
    }

    [[NSUserNotificationCenter defaultUserNotificationCenter] deliverNotification:notification];
}

} // namespace Interface
} // namespace Nidium

