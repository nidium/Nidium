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

class System : public SystemInterface
{
public:
    System();
    ~System();
    float backingStorePixelRatio();
    const char *getCacheDirectory();
    const char *getEmbedDirectory();
    const char *getUserDirectory();
    void alert(const char *message, AlertType type = ALERT_INFO);
    bool initSystemUI();
    bool systemUIReady() const
    {
        return m_SystemUIReady;
    }
    const char *cwd();
    const char *getLanguage();
    void sendNotification(const char *title, const char *content, bool sound);
    const char *execute(const char *cmd);

private:
    bool m_SystemUIReady;
    bool m_SystemUIFailed = false;
    char *m_EmbedPath;
    std::string m_Output;
};

} // namespace Interface
} // namespace Nidium

#endif
