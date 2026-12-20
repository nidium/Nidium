/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Net/HTTPCache.h"

#include <dirent.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <thread>
#include <vector>

#include "Core/Path.h"

namespace Nidium {
namespace Net {

namespace {

/* What the files can take, and what is left once there is more */
const uint64_t kMaxSize    = 256ull * 1024 * 1024;
const uint64_t kPrunedSize = 200ull * 1024 * 1024;
/* A larger response isn't kept (a film, a radio) */
const size_t kMaxBody = 16 * 1024 * 1024;
/* Checked when the first one is kept, then each time this much was */
const uint64_t kCheckEvery = 32ull * 1024 * 1024;
/* The time of a file says when it was used : not written again for less than this (seconds) */
const int64_t kUsedPrecision = 24 * 3600;

const char kMagic[8] = { 'n', 'd', 'm', 'h', 't', 'c', '0', '1' };

/* The end of a file */
struct Footer
{
    uint64_t m_BodySize;
    uint64_t m_Checksum;
    uint64_t m_InfoSize;
    char m_Magic[8];
};

std::string g_Directory;

uint64_t Hash(const void *data, size_t size, uint64_t h)
{
    const unsigned char *bytes = static_cast<const unsigned char *>(data);

    for (; size >= 8; size -= 8, bytes += 8) {
        uint64_t word;

        memcpy(&word, bytes, 8);
        h = (h ^ word) * 0x9E3779B97F4A7C15ull;
        h ^= h >> 32;
    }

    for (; size > 0; size--, bytes++) {
        h = (h ^ *bytes) * 0x100000001B3ull;
    }

    return h ^ (h >> 29);
}

/* Two URLs can't share a file : the one a file is for is in it */
std::string FileOf(const std::string &url)
{
    char name[40];

    snprintf(name, sizeof(name), "%016llx%016llx",
             static_cast<unsigned long long>(Hash(url.data(), url.size(), 0x6E6964)),
             static_cast<unsigned long long>(Hash(url.data(), url.size(), 0x69756D)));

    return g_Directory + name;
}

bool WriteAll(int fd, const void *data, size_t size)
{
    const char *bytes = static_cast<const char *>(data);

    while (size > 0) {
        ssize_t written = write(fd, bytes, size);

        if (written <= 0) {
            return false;
        }

        bytes += written;
        size -= static_cast<size_t>(written);
    }

    return true;
}

/* Calls |found| with each directive of a Cache-Control header, in lower case, and its value */
template <typename F>
void Directives(const char *header, F found)
{
    while (header != NULL && *header != '\0') {
        const char *end = strchr(header, ',');
        std::string one(header, end ? static_cast<size_t>(end - header) : strlen(header));

        header = end ? end + 1 : NULL;

        size_t from = one.find_first_not_of(" \t"), to = one.find_last_not_of(" \t");

        if (from == std::string::npos) {
            continue;
        }

        one = one.substr(from, to - from + 1);

        size_t eq         = one.find('=');
        std::string name  = one.substr(0, eq);
        std::string value = eq == std::string::npos ? "" : one.substr(eq + 1);

        std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return tolower(c); });
        value.erase(std::remove(value.begin(), value.end(), '"'), value.end());

        found(name, value);
    }
}

/* Seconds : what can't be read is old */
int64_t Seconds(const std::string &value)
{
    char *end      = NULL;
    long long time = strtoll(value.c_str(), &end, 10);

    return end == value.c_str() || time < 0 ? 0 : std::min<int64_t>(time, 10ll * 365 * 24 * 3600);
}

} // namespace

// {{{ Info, Entry
bool HTTPCache::Info::isFresh(int64_t now) const
{
    /* A clock that is behind (a machine that starts without the time) : it was received not long ago */
    return std::max<int64_t>(now - m_Date, 0) < m_MaxAge;
}

HTTPCache::Entry::~Entry()
{
    this->reset();
}

void *HTTPCache::Entry::release()
{
    void *data = m_Data;

    m_Data = nullptr;
    m_Size = 0;

    return data;
}

void HTTPCache::Entry::reset()
{
    if (m_Data != nullptr) {
        munmap(m_Data, m_Size);
    }

    m_Data = nullptr;
    m_Size = 0;
    m_Info = Info();
}
// }}}

// {{{ What can be kept
int64_t HTTPCache::Now()
{
    return static_cast<int64_t>(time(NULL));
}

int64_t HTTPCache::ParseDate(const char *date)
{
    static const char *kMonths = "JanFebMarAprMayJunJulAugSepOctNovDec";

    char month[4] = "";
    struct tm tm;

    memset(&tm, 0, sizeof(tm));

    /* Not strptime() : it reads the names in the language of the user */
    if (date == NULL
        || sscanf(date, "%*3s, %2d %3s %4d %2d:%2d:%2d", &tm.tm_mday, month, &tm.tm_year, &tm.tm_hour, &tm.tm_min,
                  &tm.tm_sec)
               != 6) {
        return -1;
    }

    const char *at = strlen(month) == 3 ? strstr(kMonths, month) : NULL;

    if (at == NULL || (at - kMonths) % 3 != 0) {
        return -1;
    }

    tm.tm_mon = static_cast<int>((at - kMonths) / 3);
    tm.tm_year -= 1900;

    return static_cast<int64_t>(timegm(&tm));
}

static int64_t MaxAgeOf(const HTTPCache::Headers &headers, int64_t now, bool *noStore, bool *mustRevalidate)
{
    int64_t maxAge = -1;
    bool noCache   = false;

    *noStore        = false;
    *mustRevalidate = false;

    Directives(headers("cache-control"), [&](const std::string &name, const std::string &value) {
        if (name == "no-store") {
            *noStore = true;
        } else if (name == "no-cache") {
            noCache = true;
        } else if (name == "must-revalidate") {
            *mustRevalidate = true;
        } else if (name == "max-age") {
            maxAge = Seconds(value);
        }
    });

    if (noCache) {
        *mustRevalidate = true;

        return 0;
    }

    if (maxAge < 0 && headers("expires") != NULL) {
        int64_t expires = HTTPCache::ParseDate(headers("expires"));
        int64_t date    = HTTPCache::ParseDate(headers("date"));

        /* By the clock of the server, which can be another one */
        maxAge = expires < 0 ? 0 : std::max<int64_t>(expires - (date < 0 ? now : date), 0);
    }

    if (maxAge < 0) {
        /* Nothing is said : asked each time */
        return 0;
    }

    /* What it spent in the caches it went through */
    const char *age = headers("age");

    return std::max<int64_t>(maxAge - (age ? Seconds(age) : 0), 0);
}

bool HTTPCache::Evaluate(int status, const Headers &headers, int64_t now, Info *out)
{
    if (status != 200 || headers("set-cookie") != NULL) {
        return false;
    }

    /* A response that depends on what is asked with the URL : what is asked is always the same, but for this header */
    const char *vary = headers("vary");
    bool varies      = false;

    Directives(vary, [&](const std::string &name, const std::string &) {
        varies = varies || (name != "accept-encoding" && name != "origin" && name != "user-agent");
    });

    if (varies) {
        return false;
    }

    bool noStore = false;
    Info info;

    info.m_Date   = now;
    info.m_MaxAge = MaxAgeOf(headers, now, &noStore, &info.m_MustRevalidate);

    if (noStore) {
        return false;
    }

    const char *etag = headers("etag"), *modified = headers("last-modified");

    info.m_ETag         = etag ? etag : "";
    info.m_LastModified = modified ? modified : "";

    if (info.m_MaxAge == 0 && !info.canRevalidate()) {
        /* It would never be used */
        return false;
    }

    *out = info;

    return true;
}

bool HTTPCache::Renew(const std::string &url,
                      const Headers &headers,
                      int64_t now,
                      Info *info)
{
    bool noStore = false;
    const char *etag = headers("etag"), *modified = headers("last-modified");
    int64_t maxAge   = info->m_MaxAge;

    if (headers("cache-control") != NULL || headers("expires") != NULL) {
        maxAge = MaxAgeOf(headers, now, &noStore, &info->m_MustRevalidate);
    }

    info->m_Date   = now;
    info->m_MaxAge = maxAge;

    if (etag) {
        info->m_ETag = etag;
    }
    if (modified) {
        info->m_LastModified = modified;
    }
    if (noStore) {
        Remove(url);

        return false;
    }

    return true;
}
// }}}

// {{{ The files
void HTTPCache::Enable(const std::string &directory)
{
    const char *env = getenv("NIDIUM_HTTP_CACHE");

    if (env != NULL && strcmp(env, "0") == 0) {
        return;
    }

    Core::Path::Makedirs(directory.c_str());

    struct stat st;

    if (stat(directory.c_str(), &st) == 0 && S_ISDIR(st.st_mode)) {
        chmod(directory.c_str(), 0700);
        g_Directory = directory;
    }
}

bool HTTPCache::IsEnabled()
{
    return !g_Directory.empty();
}

bool HTTPCache::Load(const std::string &url, Entry *out)
{
    out->reset();

    if (!IsEnabled()) {
        return false;
    }

    std::string path = FileOf(url);
    int fd           = open(path.c_str(), O_RDONLY | O_CLOEXEC);
    struct stat st;
    Footer footer;

    if (fd < 0) {
        return false;
    }

    auto refuse = [&]() {
        out->reset();
        close(fd);
        unlink(path.c_str());

        return false;
    };

    if (fstat(fd, &st) != 0 || st.st_size <= static_cast<off_t>(sizeof(footer))
        || pread(fd, &footer, sizeof(footer), st.st_size - static_cast<off_t>(sizeof(footer)))
               != static_cast<ssize_t>(sizeof(footer))
        || memcmp(footer.m_Magic, kMagic, sizeof(kMagic)) != 0 || footer.m_BodySize == 0 || footer.m_BodySize > kMaxBody
        || footer.m_InfoSize > 64 * 1024
        || footer.m_BodySize + footer.m_InfoSize + sizeof(footer) != static_cast<uint64_t>(st.st_size)) {
        return refuse();
    }

    std::string info(footer.m_InfoSize, '\0');

    if (pread(fd, &info[0], info.size(), static_cast<off_t>(footer.m_BodySize)) != static_cast<ssize_t>(info.size())) {
        return refuse();
    }

    /* Private and writable : what a body that was received is */
    void *data = mmap(NULL, footer.m_BodySize, PROT_READ | PROT_WRITE, MAP_PRIVATE, fd, 0);

    if (data == MAP_FAILED) {
        close(fd);

        return false;
    }

    out->m_Data = data;
    out->m_Size = footer.m_BodySize;

    if (Hash(info.data(), info.size(), Hash(data, out->m_Size, 0)) != footer.m_Checksum) {
        return refuse();
    }

    /* A line each : the URL, when it was received, how long it's good, whether it must be confirmed, its validators */
    std::vector<std::string> lines;

    for (size_t from = 0; from < info.size();) {
        size_t end = info.find('\n', from);

        if (end == std::string::npos) {
            break;
        }

        lines.push_back(info.substr(from, end - from));
        from = end + 1;
    }

    if (lines.size() != 6 || lines[0] != url) {
        /* Another URL with the same name : it's left to it */
        out->reset();
        close(fd);

        return false;
    }

    out->m_Info.m_Date           = strtoll(lines[1].c_str(), NULL, 10);
    out->m_Info.m_MaxAge         = strtoll(lines[2].c_str(), NULL, 10);
    out->m_Info.m_MustRevalidate = lines[3] == "1";
    out->m_Info.m_ETag           = lines[4];
    out->m_Info.m_LastModified   = lines[5];

    if (Now() - static_cast<int64_t>(st.st_mtime) > kUsedPrecision) {
        futimens(fd, NULL);
    }

    close(fd);

    return true;
}

void HTTPCache::Store(const std::string &url, const Info &info, const void *data, size_t size)
{
    static std::atomic<uint64_t> written(kCheckEvery);
    static std::atomic<unsigned int> serial(0);

    if (!IsEnabled() || size == 0 || size > kMaxBody) {
        return;
    }

    std::string text = url + "\n" + std::to_string(info.m_Date) + "\n" + std::to_string(info.m_MaxAge) + "\n"
                       + (info.m_MustRevalidate ? "1" : "0") + "\n" + info.m_ETag + "\n" + info.m_LastModified + "\n";
    std::string path = FileOf(url);
    std::string temp = path + "." + std::to_string(getpid()) + "." + std::to_string(serial++) + ".tmp";
    Footer footer;

    footer.m_BodySize = size;
    footer.m_InfoSize = text.size();
    footer.m_Checksum = Hash(text.data(), text.size(), Hash(data, size, 0));
    memcpy(footer.m_Magic, kMagic, sizeof(kMagic));

    int fd = open(temp.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);

    if (fd < 0) {
        return;
    }

    bool ok = WriteAll(fd, data, size) && WriteAll(fd, text.data(), text.size())
              && WriteAll(fd, &footer, sizeof(footer));

    close(fd);

    if (!ok || rename(temp.c_str(), path.c_str()) != 0) {
        /* No place left... */
        unlink(temp.c_str());

        return;
    }

    if (written.fetch_add(size) + size > kCheckEvery) {
        written = 0;
        /* Reading the directory can take a while on a card */
        std::thread([] { Prune(kMaxSize); }).detach();
    }
}

void HTTPCache::Remove(const std::string &url)
{
    if (IsEnabled()) {
        unlink(FileOf(url).c_str());
    }
}

void HTTPCache::Prune(uint64_t size)
{
    struct File
    {
        std::string m_Path;
        int64_t m_Used;
        uint64_t m_Size;
    };

    /* Not the one of somebody that enables another directory */
    const std::string directory = g_Directory;
    DIR *dir                    = directory.empty() ? NULL : opendir(directory.c_str());

    if (dir == NULL) {
        return;
    }

    std::vector<File> files;
    uint64_t total = 0;

    while (struct dirent *entry = readdir(dir)) {
        std::string path = directory + entry->d_name;
        struct stat st;

        if (stat(path.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) {
            continue;
        }

        if (strstr(entry->d_name, ".tmp") != NULL) {
            /* Left by a process that ended while it wrote */
            if (Now() - static_cast<int64_t>(st.st_mtime) > 3600) {
                unlink(path.c_str());
            }
            continue;
        }

        files.push_back({ path, static_cast<int64_t>(st.st_mtime), static_cast<uint64_t>(st.st_size) });
        total += static_cast<uint64_t>(st.st_size);
    }

    closedir(dir);

    if (total <= size) {
        return;
    }

    /* Below what is allowed, or it would be done again for the next one */
    uint64_t target = std::min(size, size == kMaxSize ? kPrunedSize : size);

    std::sort(files.begin(), files.end(), [](const File &a, const File &b) { return a.m_Used < b.m_Used; });

    for (const File &file : files) {
        if (total <= target) {
            break;
        }
        if (unlink(file.m_Path.c_str()) == 0) {
            total -= file.m_Size;
        }
    }
}
// }}}

} // namespace Net
} // namespace Nidium
