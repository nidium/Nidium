/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef interface_ios_system_h__
#define interface_ios_system_h__

#include "../SystemInterface.h"
#include <sys/param.h> /* for MAXPATHLEN */

namespace Nidium {
namespace Interface {

/*
    What nidium asks the system on iOS. The application lives in its
    container : the cache is its Library/Caches, the user directory its
    Documents.
*/
class System : public SystemInterface
{
public:
    System();
    ~System(){};
    float backingStorePixelRatio() override;
    /* The scale of the screen of the window (2 or 3), given by the shell once it has one */
    void setBackingStorePixelRatio(float ratio)
    {
        m_fBackingStorePixelRatio = ratio;
    }
    const char *getCacheDirectory() override;
    const char *getEmbedDirectory() override;
    const char *getUserDirectory() override;
    void openURLInBrowser(const char *url) override;
    const char *cwd() override;
    const char *getLanguage() override;
    /* Logged : an alert of UIKit doesn't wait, and nothing here is written to wait for it */
    void alert(const char *message, AlertType type = ALERT_INFO) override;

private:
    char m_EmbedPath[MAXPATHLEN];
    char m_CachePath[MAXPATHLEN];
    char m_UserPath[MAXPATHLEN];
    char m_Language[64];
};

} // namespace Interface
} // namespace Nidium

#endif
