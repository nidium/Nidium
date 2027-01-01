/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef interface_linux_system_h__
#define interface_linux_system_h__

#include "SystemInterface.h"

#include <string>

namespace Nidium {
namespace Interface {

/*
    GTK, opened once for the process and not for a window : an alert of `System` before there
    is a window asks for it, and so do the dialogs and the console of `UIX11Interface`.
    `InitSystemUI()` answers false where there is no display to open. Free functions since
    2026-12-31, as `ToWide()` and `PathOf()` are on Windows : the pair was on `System`, which
    made the toolkit a member of what answers for the operating system, and left the window
    interface casting the instance down to this class to reach it.
*/
bool InitSystemUI();
bool SystemUIReady();

class System : public SystemInterface
{
public:
    System();
    ~System();
    float backingStorePixelRatio() override;
    const char *getCacheDirectory() override;
    const char *getEmbedDirectory() override;
    const char *getUserDirectory() override;
    void openURLInBrowser(const char *url) override;
    void alert(const char *message, AlertType type = ALERT_INFO) override;
    void sendNotification(const char *title,
                          const char *content,
                          bool sound) override;
    const char *execute(const char *cmd) override;

private:
    char *m_EmbedPath;
    std::string m_Output;
};

} // namespace Interface
} // namespace Nidium

#endif
