/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "System.h"

#include <errno.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

#import <UIKit/UIKit.h>

#include "Core/Utils.h"

namespace Nidium {
namespace Interface {

static void CopyPath(NSString *path, char *out, const char *suffix)
{
    snprintf(out, MAXPATHLEN, "%s%s", path ? path.fileSystemRepresentation : "", suffix);
}

System::System()
{
    /* Until the shell knows the screen of its window */
    m_fBackingStorePixelRatio = 2.0;

    @autoreleasepool {
        /* With NIDIUM_EMBED (always on iOS) src/Embed is in the executable : this isn't read */
        CopyPath([NSBundle mainBundle].resourcePath, m_EmbedPath, "/Embed/");

        NSString *caches = NSSearchPathForDirectoriesInDomains(NSCachesDirectory, NSUserDomainMask, YES).firstObject;
        CopyPath(caches, m_CachePath, "/nidium/");

        if (mkdir(m_CachePath, 0777) == -1 && errno != EEXIST) {
            fprintf(stderr, "Can't create the cache directory %s\n", m_CachePath);
        }

        NSString *documents
            = NSSearchPathForDirectoriesInDomains(NSDocumentDirectory, NSUserDomainMask, YES).firstObject;
        CopyPath(documents, m_UserPath, "/");

        NSString *language = [NSLocale preferredLanguages].firstObject;
        snprintf(m_Language, sizeof(m_Language), "%s", language ? language.UTF8String : "en");
    }
}

float System::backingStorePixelRatio()
{
    return m_fBackingStorePixelRatio;
}

const char *System::getEmbedDirectory()
{
    return m_EmbedPath;
}

const char *System::getCacheDirectory()
{
    return m_CachePath;
}

const char *System::getUserDirectory()
{
    return m_UserPath;
}

void System::openURLInBrowser(const char *url)
{
    @autoreleasepool {
        NSURL *nsurl = [NSURL URLWithString:@(url)];

        if (nsurl) {
            dispatch_async(dispatch_get_main_queue(), ^{
              [[UIApplication sharedApplication] openURL:nsurl options:@{} completionHandler:nil];
            });
        }
    }
}

const char *System::cwd()
{
    static char dir[MAXPATHLEN];

    if (!getcwd(dir, MAXPATHLEN)) {
        dir[0] = '\0';
    }

    return dir;
}

const char *System::getLanguage()
{
    return m_Language;
}

void System::alert(const char *message, AlertType type)
{
    ndm_logf(type == ALERT_CRITIC ? NDM_LOG_ERROR : NDM_LOG_WARN, "Alert", "%s", message);
}

} // namespace Interface
} // namespace Nidium
