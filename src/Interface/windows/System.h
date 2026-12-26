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

/* Windows has UTF-16, nidium UTF-8 */
std::wstring ToWide(const char *text);
/* With slashes, as every path of nidium */
std::string PathOf(const wchar_t *path);

class System : public SystemInterface
{
public:
    System();
    ~System() override = default;
    /* The one of the main display until there is a window, which follows its own (WindowsUIInterface) */
    float backingStorePixelRatio() override;
    void setBackingStorePixelRatio(float ratio)
    {
        m_fBackingStorePixelRatio = ratio;
    }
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
