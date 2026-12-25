/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef interface_windows_system_h__
#define interface_windows_system_h__

#include <string>

#include "Interface/SystemInterface.h"

namespace Nidium {
namespace Interface {

class System : public SystemInterface
{
public:
    System();
    ~System() override = default;
    /*
        The scale of the main display when the application starts. TODO : the one of the display the window
        is on, which can change
    */
    float backingStorePixelRatio() override;
    void openURLInBrowser(const char *url) override;
    const char *execute(const char *cmd) override;
    const char *getCacheDirectory() override;
    const char *getEmbedDirectory() override;
    const char *getUserDirectory() override;
    void alert(const char *message, AlertType type = ALERT_INFO) override;
    const char *cwd() override;
    const char *getLanguage() override;

private:
    std::string m_Embed, m_Cache, m_User, m_Cwd, m_Language, m_Output;
};

} // namespace Interface
} // namespace Nidium

#endif
