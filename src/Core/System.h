/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef core_system_h__
#define core_system_h__

#include <stdint.h>

#include <functional>
#include <string>
#include <vector>

namespace Nidium {
namespace Core {

/* What the system says of itself and of the process, for the "os" and "process" modules */
namespace System {

struct CPU
{
    std::string model;
    int64_t speed = 0;
    /* In milliseconds : user, nice, sys, idle, irq */
    double times[5] = { 0, 0, 0, 0, 0 };
};

struct Address
{
    std::string name;
    std::string address;
    std::string netmask;
    std::string mac;
    bool isIPv6     = false;
    bool isInternal = false;
    uint32_t scope  = 0;
};

struct User
{
    int64_t uid = -1;
    int64_t gid = -1;
    std::string name;
    std::string home;
    std::string shell;
};

struct Usage
{
    /* In microseconds */
    int64_t user    = 0;
    int64_t system  = 0;
    /* In kilobytes */
    int64_t maxRSS  = 0;
    int64_t faultsMinor = 0, faultsMajor = 0;
    int64_t blocksIn = 0, blocksOut = 0;
    int64_t switchesVoluntary = 0, switchesInvoluntary = 0;
};

std::vector<CPU> GetCPUs();
int GetParallelism();
std::vector<Address> GetAddresses();
/* false : -errno in |error| */
bool GetUser(User *user, int64_t *error);
std::string GetHostname();
std::string GetHome();
/* The language of the user, a BCP 47 tag ("fr-FR"). "en-US" when the system names none */
std::string GetLanguage();
/* "Darwin", "27.2.0", "Darwin Kernel Version...", "arm64" */
void GetName(std::string *type, std::string *release, std::string *version, std::string *machine);
double GetUptime();
void GetLoad(double load[3]);
uint64_t GetFreeMemory();
uint64_t GetTotalMemory();
/* What the process may use (a container), 0 when nothing says */
uint64_t GetMemoryLimit();

uint64_t GetRSS();
Usage GetUsage();
std::string GetExecutable();
int64_t GetParent();
/* -errno */
int64_t GetPriority(int64_t pid, int *priority);
int64_t SetPriority(int64_t pid, int priority);

/* Columns and rows of a terminal. false for what isn't one */
bool IsTerminal(int fd);
bool GetTerminalSize(int fd, int *columns, int *rows);
/* Each key as it's typed, not echoed */
int64_t SetTerminalRaw(int fd, bool raw);

/* |callback| is called by another thread each time |signal| comes, until StopSignal() */
typedef std::function<void(int signal)> SignalCallback;
int64_t WatchSignal(int signal, SignalCallback callback);
void StopSignal(int signal);

} // namespace System
} // namespace Core
} // namespace Nidium

#endif
