/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Core/Port.h"

#include <shellapi.h>
#include <shlobj.h>

#include "Core/FileSystem.h"
#include "Core/Path.h"
#include "Core/Utils.h"
#include "Interface/windows/System.h"

namespace Nidium {
namespace Interface {

static std::string ToUTF8(const wchar_t *text)
{
    int size = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
    std::string out(size > 0 ? size - 1 : 0, '\0');

    WideCharToMultiByte(CP_UTF8, 0, text, -1, out.data(), size, nullptr, nullptr);

    return out;
}

std::wstring ToWide(const char *text)
{
    int size = MultiByteToWideChar(CP_UTF8, 0, text, -1, nullptr, 0);
    std::wstring out(size > 0 ? size - 1 : 0, L'\0');

    MultiByteToWideChar(CP_UTF8, 0, text, -1, out.data(), size);

    return out;
}

std::string PathOf(const wchar_t *path)
{
    std::string out = ToUTF8(path);

    for (char &c : out) {
        if (c == '\\') {
            c = '/';
        }
    }

    return out;
}

static std::string KnownFolder(REFKNOWNFOLDERID id)
{
    wchar_t *path = nullptr;
    std::string out;

    if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &path))) {
        out = PathOf(path) + "/";
    }

    CoTaskMemFree(path);

    return out;
}

System::System()
{
    wchar_t path[4096] = L"";

    m_fBackingStorePixelRatio = GetDpiForSystem() / 96.0f;

    GetModuleFileNameW(nullptr, path, 4096);

    /* The directory above the one of nidium.exe, as on Linux */
    std::string embed = PathOf(path);

    for (int i = 0; i < 2; i++) {
        embed.resize(embed.find_last_of('/') == std::string::npos ? 0 : embed.find_last_of('/'));
    }

    m_Embed = embed + "/src/Embed/";
}

float System::backingStorePixelRatio()
{
    return m_fBackingStorePixelRatio;
}

const char *System::getEmbedDirectory()
{
    return m_Embed.c_str();
}

/* %LOCALAPPDATA%\nidium */
const char *System::getCacheDirectory()
{
    if (m_Cache.empty()) {
        std::string dir = KnownFolder(FOLDERID_LocalAppData) + "nidium/";
        Core::FileSystem::Info info;

        Core::Path::Makedirs(dir.c_str());

        if (!Core::FileSystem::GetInfo(dir.c_str(), &info) || !info.isDir) {
            ndm_logf(NDM_LOG_ERROR, "System", "Can't create cache directory %s", dir.c_str());
            return nullptr;
        }

        m_Cache = dir;
    }

    return m_Cache.c_str();
}

const char *System::getUserDirectory()
{
    if (m_User.empty()) {
        m_User = KnownFolder(FOLDERID_Profile);
    }

    return m_User.c_str();
}

const char *System::cwd()
{
    m_Cwd = Core::FileSystem::WorkingDir();

    return m_Cwd.c_str();
}

const char *System::getLanguage()
{
    if (m_Language.empty()) {
        wchar_t names[512] = L"";
        ULONG count = 0, size = 512;

        /* The one of what the system displays, the first of the list */
        m_Language = GetUserPreferredUILanguages(MUI_LANGUAGE_NAME, &count, names, &size) && count > 0
                         ? ToUTF8(names)
                         : "en-US";
    }

    return m_Language.c_str();
}

void System::alert(const char *message, AlertType type)
{
    fprintf(stderr, "%s\n", message);

    if (HidesWindow()) {
        return;
    }

    UINT icon = type == ALERT_CRITIC ? MB_ICONERROR : (type == ALERT_WARNING ? MB_ICONWARNING : MB_ICONINFORMATION);

    /* The application waits for it : its window takes nothing meanwhile (MB_TASKMODAL) */
    MessageBoxW(nullptr, ToWide(message).c_str(), L"nidium", MB_OK | MB_SETFOREGROUND | MB_TASKMODAL | icon);
}

void System::openURLInBrowser(const char *url)
{
    /* Only what a browser or a mail program opens : anything else could be a program to run */
    if (strncasecmp(url, "http://", 7) != 0 && strncasecmp(url, "https://", 8) != 0
        && strncasecmp(url, "mailto:", 7) != 0) {
        return;
    }

    ShellExecuteW(nullptr, L"open", ToWide(url).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

/* _popen() opens a console for each command : an application with a window has none to give */
const char *System::execute(const char *cmd)
{
    SECURITY_ATTRIBUTES inherited = { sizeof(inherited), nullptr, TRUE };
    HANDLE output, input;

    if (!CreatePipe(&output, &input, &inherited, 0)) {
        return nullptr;
    }

    SetHandleInformation(output, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOW startup        = {};
    PROCESS_INFORMATION process = {};
    const wchar_t *shell        = _wgetenv(L"COMSPEC");
    /* With /s, only the first and the last quotes go */
    std::wstring line = L"cmd.exe /s /c \"" + ToWide(cmd) + L"\"";

    startup.cb         = sizeof(startup);
    startup.dwFlags    = STARTF_USESTDHANDLES;
    startup.hStdInput  = GetStdHandle(STD_INPUT_HANDLE);
    startup.hStdOutput = input;
    startup.hStdError  = GetStdHandle(STD_ERROR_HANDLE);

    const bool started = CreateProcessW(shell, line.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr,
                                        &startup, &process);

    /* It ends when nobody has the other side */
    CloseHandle(input);

    if (!started) {
        CloseHandle(output);
        return nullptr;
    }

    char buffer[4096];
    DWORD size;

    m_Output.clear();

    while (ReadFile(output, buffer, sizeof(buffer), &size, nullptr) && size > 0) {
        m_Output.append(buffer, size);
    }

    WaitForSingleObject(process.hProcess, INFINITE);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    CloseHandle(output);

    for (size_t at = 0; (at = m_Output.find("\r\n", at)) != std::string::npos;) {
        m_Output.erase(at, 1);
    }

    return m_Output.c_str();
}

} // namespace Interface
} // namespace Nidium
