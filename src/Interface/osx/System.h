/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef interface_osx_system_h__
#define interface_osx_system_h__

#include "../SystemInterface.h"
#include <sys/param.h> /* for MAXPATHLEN */

namespace Nidium {
namespace Interface {

/*
    Enable Retina support
*/
#define NIDIUM_ENABLE_HIDPI 1

class System : public SystemInterface
{
public:
    System();
    ~System(){};
    float backingStorePixelRatio() override;
    const char *getCacheDirectory() override;
    const char *getDataDirectory() override;
    const char *getEmbedDirectory() override;
    const char *getUserDirectory() override;
    void openURLInBrowser(const char *url) override;
    void alert(const char *message, AlertType type = ALERT_INFO) override;
    void sendNotification(const char *title,
                          const char *content,
                          bool sound = false) override;
    const char *execute(const char *cmd) override;

private:
    char m_EmbedPath[MAXPATHLEN];
};

} // namespace Interface
} // namespace Nidium

#endif
