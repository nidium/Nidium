/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Core/System.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <map>
#include <mutex>
#include <thread>

#include "Core/Files.h"
#include "Core/Port.h"
#include "Core/Thread.h"
#include "Core/Utils.h"

#ifdef _WIN32
#include <io.h>
#include <iphlpapi.h>
#include <psapi.h>
#include <tlhelp32.h>
#include <userenv.h>
#else
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <pwd.h>
#include <sys/ioctl.h>
#include <sys/resource.h>
#include <sys/utsname.h>
#include <termios.h>
#include <time.h>
#endif
#ifdef __APPLE__
#include <CoreFoundation/CoreFoundation.h>
#include <mach-o/dyld.h>
#include <mach/mach.h>
#include <net/if_dl.h>
#include <sys/sysctl.h>
#endif
#ifdef __linux__
#include <netpacket/packet.h>
#include <sched.h>
#include <sys/sysinfo.h>
#endif

namespace Nidium {
namespace Core {
namespace System {

int GetParallelism()
{
#ifdef __linux__
    cpu_set_t set;

    if (sched_getaffinity(0, sizeof(set), &set) == 0) {
        return CPU_COUNT(&set);
    }
#endif
    return std::max(1, static_cast<int>(std::thread::hardware_concurrency()));
}

static std::string FormatMAC(const unsigned char *mac, size_t size)
{
    char text[18] = "00:00:00:00:00:00";

    if (size == 6) {
        snprintf(text, sizeof(text), "%02x:%02x:%02x:%02x:%02x:%02x", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    }

    return text;
}

static std::string FormatAddress(const struct sockaddr *addr)
{
    char text[INET6_ADDRSTRLEN] = "";

    if (addr->sa_family == AF_INET) {
        inet_ntop(AF_INET, &reinterpret_cast<const struct sockaddr_in *>(addr)->sin_addr, text, sizeof(text));
    } else {
        inet_ntop(AF_INET6, &reinterpret_cast<const struct sockaddr_in6 *>(addr)->sin6_addr, text, sizeof(text));
    }

    return text;
}

#ifndef _WIN32
// {{{ POSIX
std::vector<Address> GetAddresses()
{
    std::vector<Address> addresses;
    std::map<std::string, std::string> macs;
    struct ifaddrs *list = nullptr;

    if (getifaddrs(&list) != 0) {
        return addresses;
    }

    for (struct ifaddrs *i = list; i; i = i->ifa_next) {
        if (!i->ifa_addr) {
            continue;
        }

#ifdef __APPLE__
        if (i->ifa_addr->sa_family == AF_LINK) {
            const struct sockaddr_dl *dl = reinterpret_cast<const struct sockaddr_dl *>(i->ifa_addr);

            macs[i->ifa_name] = FormatMAC(reinterpret_cast<const unsigned char *>(LLADDR(dl)), dl->sdl_alen);
        }
#else
        if (i->ifa_addr->sa_family == AF_PACKET) {
            const struct sockaddr_ll *ll = reinterpret_cast<const struct sockaddr_ll *>(i->ifa_addr);

            macs[i->ifa_name] = FormatMAC(ll->sll_addr, ll->sll_halen);
        }
#endif

        const int family = i->ifa_addr->sa_family;

        if ((family != AF_INET && family != AF_INET6) || !(i->ifa_flags & IFF_UP) || !(i->ifa_flags & IFF_RUNNING)
            || !i->ifa_netmask) {
            continue;
        }

        /* The mask of some interfaces of macOS has no family */
        struct sockaddr_storage mask = {};

        memcpy(&mask, i->ifa_netmask, family == AF_INET ? sizeof(struct sockaddr_in) : sizeof(struct sockaddr_in6));
        mask.ss_family = static_cast<sa_family_t>(family);

        Address address;

        address.name       = i->ifa_name;
        address.address    = FormatAddress(i->ifa_addr);
        address.netmask    = FormatAddress(reinterpret_cast<struct sockaddr *>(&mask));
        address.isIPv6     = family == AF_INET6;
        address.isInternal = (i->ifa_flags & IFF_LOOPBACK) != 0;
        address.scope      = address.isIPv6
                                 ? reinterpret_cast<const struct sockaddr_in6 *>(i->ifa_addr)->sin6_scope_id : 0;
        addresses.push_back(address);
    }

    freeifaddrs(list);

    for (Address &address : addresses) {
        auto mac = macs.find(address.name);

        address.mac = mac == macs.end() ? "00:00:00:00:00:00" : mac->second;
    }

    return addresses;
}

bool GetUser(User *user, int64_t *error)
{
    std::vector<char> buffer(4096);
    struct passwd info, *found = nullptr;
    int ret;

    while ((ret = getpwuid_r(geteuid(), &info, buffer.data(), buffer.size(), &found)) == ERANGE) {
        buffer.resize(buffer.size() * 2);
    }

    if (!found) {
        *error = ret ? -ret : -ENOENT;
        return false;
    }

    user->uid   = info.pw_uid;
    user->gid   = info.pw_gid;
    user->name  = info.pw_name;
    user->home  = info.pw_dir;
    user->shell = info.pw_shell ? info.pw_shell : "";

    return true;
}

std::string GetHostname()
{
    char name[256] = "";

    gethostname(name, sizeof(name) - 1);

    return name;
}

std::string GetHome()
{
    const char *home = getenv("HOME");
    User user;
    int64_t error;

    if (home && *home) {
        return home;
    }

    return GetUser(&user, &error) ? user.home : "";
}

/*
    Of the environment rather than of setlocale() on Linux : setlocale() answers "C" for a
    locale whose data the system hasn't got installed, and nidium-server asks for none at
    all, while what somebody put in LANG is what they want to read either way -- which is
    what ICU already answers the same question in JS (Intl, navigator.language)
*/
std::string GetLanguage()
{
#ifdef __APPLE__
    /* An application started from the Finder has no LANG : the system keeps the list */
    CFArrayRef languages = CFLocaleCopyPreferredLanguages();
    std::string tag;

    if (languages) {
        if (CFArrayGetCount(languages) > 0) {
            char name[64];
            CFStringRef first = static_cast<CFStringRef>(
                CFArrayGetValueAtIndex(languages, 0));

            if (first
                && CFStringGetCString(first, name, sizeof(name),
                                      kCFStringEncodingUTF8)) {
                tag = name;
            }
        }

        CFRelease(languages);
    }

    return tag.empty() ? "en-US" : tag;
#else
    const char *locale = nullptr;

    /* The order POSIX asks for */
    for (const char *name : { "LC_ALL", "LC_MESSAGES", "LANG" }) {
        const char *value = getenv(name);

        if (value && *value) {
            locale = value;
            break;
        }
    }

    if (!locale) {
        return "en-US";
    }

    std::string tag;

    /* "fr_FR.UTF-8@euro" is "fr-FR" : what comes before the encoding and the variant */
    for (size_t i = 0;
         locale[i] != '\0' && locale[i] != '.' && locale[i] != '@'; i++) {
        char c = locale[i];

        if (c == '_') {
            c = '-';
        } else if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')
                     || (c >= '0' && c <= '9') || c == '-')) {
            return "en-US";
        }

        tag += c;
    }

    /* "C" and "POSIX" name no language */
    if (tag.size() < 2 || tag == "POSIX") {
        return "en-US";
    }

    return tag;
#endif
}

void GetName(std::string *type, std::string *release, std::string *version, std::string *machine)
{
    struct utsname name;

    if (uname(&name) == 0) {
        *type    = name.sysname;
        *release = name.release;
        *version = name.version;
        *machine = name.machine;
    }
}

void GetLoad(double load[3])
{
    if (getloadavg(load, 3) != 3) {
        load[0] = load[1] = load[2] = 0;
    }
}

Usage GetUsage()
{
    struct rusage info;
    Usage usage;

    if (getrusage(RUSAGE_SELF, &info) != 0) {
        return usage;
    }

    usage.user   = static_cast<int64_t>(info.ru_utime.tv_sec) * 1000000 + info.ru_utime.tv_usec;
    usage.system = static_cast<int64_t>(info.ru_stime.tv_sec) * 1000000 + info.ru_stime.tv_usec;
#ifdef __APPLE__
    usage.maxRSS = info.ru_maxrss / 1024;
#else
    usage.maxRSS = info.ru_maxrss;
#endif
    usage.faultsMinor         = info.ru_minflt;
    usage.faultsMajor         = info.ru_majflt;
    usage.blocksIn            = info.ru_inblock;
    usage.blocksOut           = info.ru_oublock;
    usage.switchesVoluntary   = info.ru_nvcsw;
    usage.switchesInvoluntary = info.ru_nivcsw;

    return usage;
}

int64_t GetParent()
{
    return getppid();
}

int64_t GetPriority(int64_t pid, int *priority)
{
    errno     = 0;
    *priority = getpriority(PRIO_PROCESS, static_cast<id_t>(pid));

    return *priority == -1 && errno ? -errno : 0;
}

int64_t SetPriority(int64_t pid, int priority)
{
    return setpriority(PRIO_PROCESS, static_cast<id_t>(pid), priority) == 0 ? 0 : -errno;
}

bool IsTerminal(int fd)
{
    return isatty(fd) == 1;
}

bool GetTerminalSize(int fd, int *columns, int *rows)
{
    struct winsize size;

    if (ioctl(fd, TIOCGWINSZ, &size) != 0) {
        return false;
    }

    *columns = size.ws_col;
    *rows    = size.ws_row;

    return true;
}

int64_t SetTerminalRaw(int fd, bool raw)
{
    static struct termios before;
    static bool changed = false;
    struct termios mode;

    if (!raw) {
        if (changed && tcsetattr(fd, TCSADRAIN, &before) != 0) {
            return -errno;
        }
        changed = false;
        return 0;
    }

    if (tcgetattr(fd, &mode) != 0) {
        return -errno;
    }

    if (!changed) {
        before = mode;
    }

    mode.c_iflag &= ~static_cast<tcflag_t>(BRKINT | ICRNL | INPCK | ISTRIP | IXON);
    mode.c_oflag |= ONLCR;
    mode.c_cflag |= CS8;
    mode.c_lflag &= ~static_cast<tcflag_t>(ECHO | ICANON | IEXTEN | ISIG);
    mode.c_cc[VMIN]  = 1;
    mode.c_cc[VTIME] = 0;

    if (tcsetattr(fd, TCSADRAIN, &mode) != 0) {
        return -errno;
    }

    changed = true;

    return 0;
}

// {{{ Signals
/* A handler can only do so much : it writes the number, a thread reads it */
static int g_SignalPipe[2] = { -1, -1 };
static std::mutex g_SignalLock;
static std::map<int, SignalCallback> g_SignalCallbacks;
static std::map<int, struct sigaction> g_SignalBefore;

static void OnSignal(int signal)
{
    const int error            = errno;
    const unsigned char number = static_cast<unsigned char>(signal);

    (void)!write(g_SignalPipe[1], &number, 1);
    errno = error;
}

int64_t WatchSignal(int signal, SignalCallback callback)
{
    std::lock_guard<std::mutex> lock(g_SignalLock);

    if (signal == SIGKILL || signal == SIGSTOP) {
        return -EINVAL;
    }

    if (g_SignalPipe[0] == -1) {
        if (pipe(g_SignalPipe) != 0) {
            return -errno;
        }

        for (int fd : g_SignalPipe) {
            fcntl(fd, F_SETFD, FD_CLOEXEC);
        }
        fcntl(g_SignalPipe[1], F_SETFL, O_NONBLOCK);

        std::thread thread;

        if (!StartThread(&thread, [] {
                unsigned char number;

                NameThread("Signals");

                for (;;) {
                    const ssize_t size = read(g_SignalPipe[0], &number, 1);

                    if (size == 1) {
                        std::lock_guard<std::mutex> guard(g_SignalLock);
                        auto found = g_SignalCallbacks.find(number);

                        if (found != g_SignalCallbacks.end()) {
                            found->second(number);
                        }
                    } else if (size == 0 || errno != EINTR) {
                        return;
                    }
                }
            })) {
            close(g_SignalPipe[0]);
            close(g_SignalPipe[1]);
            g_SignalPipe[0] = g_SignalPipe[1] = -1;

            return -EAGAIN;
        }

        thread.detach();
    }

    if (g_SignalCallbacks.find(signal) == g_SignalCallbacks.end()) {
        struct sigaction action = {}, before;

        action.sa_handler = OnSignal;
        action.sa_flags   = SA_RESTART;
        sigfillset(&action.sa_mask);

        if (sigaction(signal, &action, &before) != 0) {
            return -errno;
        }

        g_SignalBefore[signal] = before;
    }

    g_SignalCallbacks[signal] = std::move(callback);

    return 0;
}

void StopSignal(int signal)
{
    std::lock_guard<std::mutex> lock(g_SignalLock);
    auto before = g_SignalBefore.find(signal);

    if (before != g_SignalBefore.end()) {
        sigaction(signal, &before->second, nullptr);
        g_SignalBefore.erase(before);
    }

    g_SignalCallbacks.erase(signal);
}
// }}}
// }}}
#endif

#ifdef __APPLE__
// {{{ macOS, iOS
template <typename T>
static T SysctlValue(const char *name)
{
    T value     = {};
    size_t size = sizeof(value);

    return sysctlbyname(name, &value, &size, nullptr, 0) == 0 ? value : T{};
}

std::vector<CPU> GetCPUs()
{
    std::vector<CPU> cpus;
    natural_t count = 0;
    processor_cpu_load_info_data_t *load;
    mach_msg_type_number_t size;
    char model[256]  = "";
    size_t modelSize = sizeof(model) - 1;

    sysctlbyname("machdep.cpu.brand_string", model, &modelSize, nullptr, 0);

    /* Apple doesn't say it for its own : Node has the same constant */
    int64_t speed = static_cast<int64_t>(SysctlValue<uint64_t>("hw.cpufrequency") / 1000000);

    if (speed == 0) {
        speed = 2400;
    }

    if (host_processor_info(mach_host_self(), PROCESSOR_CPU_LOAD_INFO, &count,
                            reinterpret_cast<processor_info_array_t *>(&load), &size) != KERN_SUCCESS) {
        return cpus;
    }

    const double tick = 1000.0 / static_cast<double>(sysconf(_SC_CLK_TCK));

    for (natural_t i = 0; i < count; i++) {
        CPU cpu;

        cpu.model    = model;
        cpu.speed    = speed;
        cpu.times[0] = load[i].cpu_ticks[CPU_STATE_USER] * tick;
        cpu.times[1] = load[i].cpu_ticks[CPU_STATE_NICE] * tick;
        cpu.times[2] = load[i].cpu_ticks[CPU_STATE_SYSTEM] * tick;
        cpu.times[3] = load[i].cpu_ticks[CPU_STATE_IDLE] * tick;
        cpus.push_back(cpu);
    }

    vm_deallocate(mach_task_self(), reinterpret_cast<vm_address_t>(load), size * sizeof(integer_t));

    return cpus;
}

double GetUptime()
{
    const struct timeval boot = SysctlValue<struct timeval>("kern.boottime");

    return static_cast<double>(time(nullptr) - boot.tv_sec);
}

uint64_t GetFreeMemory()
{
    vm_statistics64_data_t info;
    mach_msg_type_number_t count = HOST_VM_INFO64_COUNT;

    if (host_statistics64(mach_host_self(), HOST_VM_INFO64, reinterpret_cast<host_info64_t>(&info), &count)
        != KERN_SUCCESS) {
        return 0;
    }

    return static_cast<uint64_t>(info.free_count) * static_cast<uint64_t>(sysconf(_SC_PAGESIZE));
}

uint64_t GetTotalMemory()
{
    return SysctlValue<uint64_t>("hw.memsize");
}

uint64_t GetMemoryLimit()
{
    return 0;
}

uint64_t GetRSS()
{
    mach_task_basic_info_data_t info;
    mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;

    return task_info(mach_task_self(), MACH_TASK_BASIC_INFO, reinterpret_cast<task_info_t>(&info), &count)
                   == KERN_SUCCESS
               ? info.resident_size : 0;
}

std::string GetExecutable()
{
    uint32_t size = 0;
    std::string real;

    _NSGetExecutablePath(nullptr, &size);

    std::vector<char> path(size + 1, 0);

    if (_NSGetExecutablePath(path.data(), &size) != 0) {
        return "";
    }

    return Files::RealPath(path.data(), &real) == 0 ? real : path.data();
}
// }}}
#elif defined(__linux__)
// {{{ Linux
static std::string ReadText(const char *path)
{
    std::vector<uint8_t> data;
    const int64_t fd = Files::Open(path, O_RDONLY, 0);

    if (fd < 0) {
        return "";
    }

    Files::ReadAll(static_cast<int>(fd), &data, 1 << 24);
    Files::Close(static_cast<int>(fd));

    return std::string(data.begin(), data.end());
}

std::vector<CPU> GetCPUs()
{
    std::vector<CPU> cpus;
    const std::string stat = ReadText("/proc/stat"), info = ReadText("/proc/cpuinfo");
    const double tick      = 1000.0 / static_cast<double>(sysconf(_SC_CLK_TCK));
    std::map<unsigned, std::string> models;
    unsigned current = 0;

    for (size_t at = 0; at < info.size();) {
        size_t end = std::min(info.find('\n', at), info.size());
        std::string line = info.substr(at, end - at);
        size_t colon     = line.find(": ");

        at = end + 1;

        if (colon == std::string::npos) {
            continue;
        }
        if (line.compare(0, 9, "processor") == 0) {
            current = static_cast<unsigned>(atoi(line.c_str() + colon + 2));
        } else if (line.compare(0, 10, "model name") == 0) {
            models[current] = line.substr(colon + 2);
        }
    }

    for (size_t at = 0; at < stat.size();) {
        size_t end = std::min(stat.find('\n', at), stat.size());
        std::string line = stat.substr(at, end - at);
        unsigned number;
        unsigned long long user, nice, sys, idle, wait, irq;

        at = end + 1;

        if (sscanf(line.c_str(), "cpu%u %llu %llu %llu %llu %llu %llu", &number, &user, &nice, &sys, &idle, &wait, &irq)
            != 7) {
            continue;
        }

        CPU cpu;
        auto model = models.find(number);
        const std::string khz = ReadText(
            ("/sys/devices/system/cpu/cpu" + std::to_string(number) + "/cpufreq/scaling_cur_freq").c_str());

        cpu.model    = model == models.end() ? "unknown" : model->second;
        cpu.speed    = atoll(khz.c_str()) / 1000;
        cpu.times[0] = static_cast<double>(user) * tick;
        cpu.times[1] = static_cast<double>(nice) * tick;
        cpu.times[2] = static_cast<double>(sys) * tick;
        cpu.times[3] = static_cast<double>(idle) * tick;
        cpu.times[4] = static_cast<double>(irq) * tick;
        cpus.push_back(cpu);
    }

    return cpus;
}

double GetUptime()
{
    struct timespec now;

    return clock_gettime(CLOCK_BOOTTIME, &now) == 0 ? static_cast<double>(now.tv_sec) + now.tv_nsec / 1e9 : 0;
}

/* A line of /proc/meminfo, in kB */
static uint64_t MemInfo(const char *name)
{
    const std::string info = ReadText("/proc/meminfo");
    const size_t at        = info.find(name);

    return at == std::string::npos ? 0 : strtoull(info.c_str() + at + strlen(name), nullptr, 10) * 1024;
}

uint64_t GetFreeMemory()
{
    return MemInfo("MemAvailable:");
}

uint64_t GetTotalMemory()
{
    return MemInfo("MemTotal:");
}

uint64_t GetMemoryLimit()
{
    const std::string limit = ReadText("/sys/fs/cgroup/memory.max");

    return limit.empty() || limit[0] == 'm' ? 0 : strtoull(limit.c_str(), nullptr, 10);
}

uint64_t GetRSS()
{
    unsigned long long total = 0, resident = 0;

    if (sscanf(ReadText("/proc/self/statm").c_str(), "%llu %llu", &total, &resident) != 2) {
        return 0;
    }

    return resident * static_cast<uint64_t>(sysconf(_SC_PAGESIZE));
}

std::string GetExecutable()
{
    std::string path;

    Files::ReadLink("/proc/self/exe", &path);

    return path;
}
// }}}
#elif defined(_WIN32)
// {{{ Windows
static std::string RegistryString(const char *key, const char *name)
{
    char value[512];
    DWORD size = sizeof(value);

    return RegGetValueA(HKEY_LOCAL_MACHINE, key, name, RRF_RT_REG_SZ, nullptr, value, &size) == ERROR_SUCCESS
               ? value : "";
}

std::vector<CPU> GetCPUs()
{
    /* What NtQuerySystemInformation(SystemProcessorPerformanceInformation) gives */
    struct Times
    {
        LARGE_INTEGER idle, kernel, user, dpc, interrupt;
        ULONG interrupts;
    };
    typedef LONG(WINAPI * Query)(int, void *, ULONG, ULONG *);

    std::vector<CPU> cpus;
    SYSTEM_INFO info;

    GetSystemInfo(&info);

    std::vector<Times> times(info.dwNumberOfProcessors);
    Query query = reinterpret_cast<Query>(
        reinterpret_cast<void *>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQuerySystemInformation")));

    if (!query || query(8, times.data(), static_cast<ULONG>(times.size() * sizeof(Times)), nullptr) != 0) {
        std::fill(times.begin(), times.end(), Times{});
    }

    for (size_t i = 0; i < times.size(); i++) {
        const std::string key = "HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\" + std::to_string(i);
        DWORD mhz             = 0, size = sizeof(mhz);
        CPU cpu;

        RegGetValueA(HKEY_LOCAL_MACHINE, key.c_str(), "~MHz", RRF_RT_REG_DWORD, nullptr, &mhz, &size);

        cpu.model    = RegistryString(key.c_str(), "ProcessorNameString");
        cpu.speed    = mhz;
        cpu.times[0] = static_cast<double>(times[i].user.QuadPart / 10000);
        cpu.times[2] = static_cast<double>((times[i].kernel.QuadPart - times[i].idle.QuadPart) / 10000);
        cpu.times[3] = static_cast<double>(times[i].idle.QuadPart / 10000);
        cpu.times[4] = static_cast<double>(times[i].interrupt.QuadPart / 10000);
        cpus.push_back(cpu);
    }

    return cpus;
}

static std::string FromWide(const wchar_t *str)
{
    const int size = WideCharToMultiByte(CP_UTF8, 0, str, -1, nullptr, 0, nullptr, nullptr);

    if (size <= 1) {
        return "";
    }

    std::string out(static_cast<size_t>(size), '\0');

    WideCharToMultiByte(CP_UTF8, 0, str, -1, &out[0], size, nullptr, nullptr);
    out.pop_back();

    return out;
}

std::string GetLanguage()
{
    wchar_t names[512] = L"";
    ULONG count = 0, size = sizeof(names) / sizeof(names[0]);

    /* The one of what the system displays, the first of the list */
    if (GetUserPreferredUILanguages(MUI_LANGUAGE_NAME, &count, names, &size)
        && count > 0) {
        return FromWide(names);
    }

    return "en-US";
}

std::vector<Address> GetAddresses()
{
    std::vector<Address> addresses;
    ULONG size = 16384, ret;
    std::vector<uint8_t> buffer;

    do {
        buffer.resize(size);
        ret = GetAdaptersAddresses(AF_UNSPEC,
                                   GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER, nullptr,
                                   reinterpret_cast<IP_ADAPTER_ADDRESSES *>(buffer.data()), &size);
    } while (ret == ERROR_BUFFER_OVERFLOW);

    if (ret != ERROR_SUCCESS) {
        return addresses;
    }

    for (IP_ADAPTER_ADDRESSES *adapter = reinterpret_cast<IP_ADAPTER_ADDRESSES *>(buffer.data()); adapter;
         adapter                       = adapter->Next) {
        if (adapter->OperStatus != IfOperStatusUp) {
            continue;
        }

        for (IP_ADAPTER_UNICAST_ADDRESS *unicast = adapter->FirstUnicastAddress; unicast; unicast = unicast->Next) {
            const struct sockaddr *addr  = unicast->Address.lpSockaddr;
            struct sockaddr_storage mask = {};
            Address address;

            mask.ss_family = addr->sa_family;

            uint8_t *bits = addr->sa_family == AF_INET
                                ? reinterpret_cast<uint8_t *>(&reinterpret_cast<struct sockaddr_in *>(&mask)->sin_addr)
                                : reinterpret_cast<uint8_t *>(
                                      &reinterpret_cast<struct sockaddr_in6 *>(&mask)->sin6_addr);

            for (int i = 0; i < unicast->OnLinkPrefixLength; i++) {
                bits[i / 8] |= static_cast<uint8_t>(0x80 >> (i % 8));
            }

            address.name       = FromWide(adapter->FriendlyName);
            address.address    = FormatAddress(addr);
            address.netmask    = FormatAddress(reinterpret_cast<struct sockaddr *>(&mask));
            address.mac        = FormatMAC(adapter->PhysicalAddress, adapter->PhysicalAddressLength);
            address.isIPv6     = addr->sa_family == AF_INET6;
            address.isInternal = adapter->IfType == IF_TYPE_SOFTWARE_LOOPBACK;
            address.scope      = address.isIPv6 ? reinterpret_cast<const struct sockaddr_in6 *>(addr)->sin6_scope_id : 0;
            addresses.push_back(address);
        }
    }

    return addresses;
}

std::string GetHome()
{
    const char *profile = getenv("USERPROFILE");

    if (profile && *profile) {
        return profile;
    }

    HANDLE token;
    char path[MAX_PATH + 1] = "";
    DWORD size              = sizeof(path);

    if (OpenProcessToken(GetCurrentProcess(), TOKEN_READ, &token)) {
        GetUserProfileDirectoryA(token, path, &size);
        CloseHandle(token);
    }

    return path;
}

bool GetUser(User *user, int64_t *error)
{
    char name[257];
    DWORD size = sizeof(name);

    if (!GetUserNameA(name, &size)) {
        *error = Files::LastError();
        return false;
    }

    user->name = name;
    user->home = GetHome();

    return true;
}

std::string GetHostname()
{
    char name[256];
    DWORD size = sizeof(name);

    return GetComputerNameExA(ComputerNameDnsHostname, name, &size) ? name : "";
}

void GetName(std::string *type, std::string *release, std::string *version, std::string *machine)
{
    typedef LONG(WINAPI * GetVersion)(OSVERSIONINFOW *);

    OSVERSIONINFOW info = {};
    SYSTEM_INFO system;
    GetVersion get = reinterpret_cast<GetVersion>(
        reinterpret_cast<void *>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion")));

    info.dwOSVersionInfoSize = sizeof(info);

    if (get) {
        get(&info);
    }

    *type    = "Windows_NT";
    *release = std::to_string(info.dwMajorVersion) + "." + std::to_string(info.dwMinorVersion) + "."
               + std::to_string(info.dwBuildNumber);
    *version = RegistryString("SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", "ProductName");

    /* The registry still says 10 there */
    if (info.dwBuildNumber >= 22000 && version->compare(0, 10, "Windows 10") == 0) {
        version->replace(0, 10, "Windows 11");
    }

    GetNativeSystemInfo(&system);
    *machine = system.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_ARM64 ? "arm64" : "x86_64";
}

double GetUptime()
{
    return static_cast<double>(GetTickCount64()) / 1000.0;
}

void GetLoad(double load[3])
{
    load[0] = load[1] = load[2] = 0;
}

uint64_t GetFreeMemory()
{
    MEMORYSTATUSEX status = {};

    status.dwLength = sizeof(status);

    return GlobalMemoryStatusEx(&status) ? status.ullAvailPhys : 0;
}

uint64_t GetTotalMemory()
{
    MEMORYSTATUSEX status = {};

    status.dwLength = sizeof(status);

    return GlobalMemoryStatusEx(&status) ? status.ullTotalPhys : 0;
}

uint64_t GetMemoryLimit()
{
    return 0;
}

uint64_t GetRSS()
{
    PROCESS_MEMORY_COUNTERS counters;

    return GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters)) ? counters.WorkingSetSize : 0;
}

Usage GetUsage()
{
    FILETIME created, ended, kernel, user;
    PROCESS_MEMORY_COUNTERS counters;
    IO_COUNTERS io;
    Usage usage;

    auto micro = [](const FILETIME &time) {
        return static_cast<int64_t>(((static_cast<uint64_t>(time.dwHighDateTime) << 32) | time.dwLowDateTime) / 10);
    };

    if (GetProcessTimes(GetCurrentProcess(), &created, &ended, &kernel, &user)) {
        usage.user   = micro(user);
        usage.system = micro(kernel);
    }
    if (GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters))) {
        usage.maxRSS      = static_cast<int64_t>(counters.PeakWorkingSetSize / 1024);
        usage.faultsMajor = counters.PageFaultCount;
    }
    if (GetProcessIoCounters(GetCurrentProcess(), &io)) {
        usage.blocksIn  = static_cast<int64_t>(io.ReadOperationCount);
        usage.blocksOut = static_cast<int64_t>(io.WriteOperationCount);
    }

    return usage;
}

std::string GetExecutable()
{
    char path[MAXPATHLEN] = "";

    GetModuleFileNameA(nullptr, path, sizeof(path));

    return path;
}

int64_t GetParent()
{
    const DWORD self  = GetCurrentProcessId();
    HANDLE snapshot   = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32 it = {};
    int64_t parent    = -1;

    it.dwSize = sizeof(it);

    if (snapshot == INVALID_HANDLE_VALUE) {
        return -1;
    }

    for (BOOL ok = Process32First(snapshot, &it); ok; ok = Process32Next(snapshot, &it)) {
        if (it.th32ProcessID == self) {
            parent = it.th32ParentProcessID;
            break;
        }
    }

    CloseHandle(snapshot);

    return parent;
}

static HANDLE OpenFor(int64_t pid, DWORD access)
{
    return pid == 0 ? GetCurrentProcess() : OpenProcess(access, FALSE, static_cast<DWORD>(pid));
}

/* The numbers of os.constants.priority */
int64_t GetPriority(int64_t pid, int *priority)
{
    HANDLE process = OpenFor(pid, PROCESS_QUERY_LIMITED_INFORMATION);

    if (!process) {
        return GetLastError() == ERROR_INVALID_PARAMETER ? -ESRCH : Files::LastError();
    }

    switch (GetPriorityClass(process)) {
        case REALTIME_PRIORITY_CLASS: *priority = -20; break;
        case HIGH_PRIORITY_CLASS: *priority = -14; break;
        case ABOVE_NORMAL_PRIORITY_CLASS: *priority = -7; break;
        case BELOW_NORMAL_PRIORITY_CLASS: *priority = 10; break;
        case IDLE_PRIORITY_CLASS: *priority = 19; break;
        default: *priority = 0; break;
    }

    CloseHandle(process);

    return 0;
}

int64_t SetPriority(int64_t pid, int priority)
{
    HANDLE process = OpenFor(pid, PROCESS_SET_INFORMATION);
    const DWORD level = priority < -14 ? REALTIME_PRIORITY_CLASS
                        : priority < -7 ? HIGH_PRIORITY_CLASS
                        : priority < 0  ? ABOVE_NORMAL_PRIORITY_CLASS
                        : priority < 10 ? NORMAL_PRIORITY_CLASS
                        : priority < 19 ? BELOW_NORMAL_PRIORITY_CLASS : IDLE_PRIORITY_CLASS;

    if (!process) {
        return GetLastError() == ERROR_INVALID_PARAMETER ? -ESRCH : Files::LastError();
    }

    const int64_t ret = SetPriorityClass(process, level) ? 0 : Files::LastError();

    CloseHandle(process);

    return ret;
}

static HANDLE Standard(int fd)
{
    return fd < 0 || fd > 2 ? INVALID_HANDLE_VALUE
                            : GetStdHandle(fd == 0 ? STD_INPUT_HANDLE : fd == 1 ? STD_OUTPUT_HANDLE : STD_ERROR_HANDLE);
}

bool IsTerminal(int fd)
{
    DWORD mode;

    return GetConsoleMode(Standard(fd), &mode) != 0;
}

bool GetTerminalSize(int fd, int *columns, int *rows)
{
    CONSOLE_SCREEN_BUFFER_INFO info;

    if (!GetConsoleScreenBufferInfo(Standard(fd), &info)) {
        return false;
    }

    *columns = info.srWindow.Right - info.srWindow.Left + 1;
    *rows    = info.srWindow.Bottom - info.srWindow.Top + 1;

    return true;
}

int64_t SetTerminalRaw(int fd, bool raw)
{
    static constexpr DWORD kCooked = ENABLE_ECHO_INPUT | ENABLE_LINE_INPUT | ENABLE_PROCESSED_INPUT;
    HANDLE console                 = Standard(fd);
    DWORD mode;

    if (!GetConsoleMode(console, &mode)) {
        return Files::LastError();
    }

    mode = raw ? (mode & ~kCooked) | ENABLE_VIRTUAL_TERMINAL_INPUT : (mode | kCooked) & ~ENABLE_VIRTUAL_TERMINAL_INPUT;

    return SetConsoleMode(console, mode) ? 0 : Files::LastError();
}

/* What a console sends, by a thread of the system */
static std::mutex g_SignalLock;
static std::map<int, SignalCallback> g_SignalCallbacks;

static BOOL WINAPI OnConsole(DWORD event)
{
    /* SIGINT, SIGBREAK, SIGHUP */
    const int signal = event == CTRL_C_EVENT ? 2 : event == CTRL_BREAK_EVENT ? 21 : event == CTRL_CLOSE_EVENT ? 1 : 0;
    std::lock_guard<std::mutex> lock(g_SignalLock);
    auto found = g_SignalCallbacks.find(signal);

    if (found == g_SignalCallbacks.end()) {
        return FALSE;
    }

    found->second(signal);

    return TRUE;
}

int64_t WatchSignal(int signal, SignalCallback callback)
{
    std::lock_guard<std::mutex> lock(g_SignalLock);

    if (g_SignalCallbacks.empty()) {
        SetConsoleCtrlHandler(OnConsole, TRUE);
    }

    g_SignalCallbacks[signal] = std::move(callback);

    return 0;
}

void StopSignal(int signal)
{
    std::lock_guard<std::mutex> lock(g_SignalLock);

    g_SignalCallbacks.erase(signal);
}
// }}}
#endif

} // namespace System
} // namespace Core
} // namespace Nidium
