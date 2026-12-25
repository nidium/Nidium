/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Graphics/ShaderCache.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <vector>

#include <openssl/evp.h>

#include "Core/FileSystem.h"
#include "Core/Utils.h"
#include "Interface/SystemInterface.h"

namespace Nidium {
namespace Graphics {

namespace fs = Core::FileSystem;

static constexpr size_t kHashSize = 32;
/* What the files can take, all together */
static constexpr uint64_t kMaxBytes = 64 * 1024 * 1024;

struct Hash
{
    unsigned char bytes[kHashSize] = {};

    explicit Hash(std::span<const std::byte> data)
    {
        unsigned int size = 0;

        EVP_Digest(data.data(), data.size(), bytes, &size, EVP_sha256(), nullptr);
    }
};

/* The file that was found last by this thread : Dawn asks for its size, then for what it has */
struct Found
{
    std::string file;
    std::vector<std::byte> data;
};

static thread_local Found t_Found;

ShaderCache *ShaderCache::Get()
{
    static ShaderCache *cache = new ShaderCache();

    return cache;
}

ShaderCache::ShaderCache()
{
    const char *cache = Interface::SystemInterface::GetInstance()->getCacheDirectory();
    fs::Info info;

    /* NIDIUM_NO_SHADER_CACHE=1 : each run compiles all it needs, as the first one does */
    if (!cache || getenv("NIDIUM_NO_SHADER_CACHE")) {
        return;
    }

    std::string dir = cache;

    dir += dir.empty() || dir.back() != '/' ? "/shaders" : "shaders";

    if ((fs::GetInfo(dir.c_str(), &info) && info.isDir) || fs::MakeDir(dir.c_str(), 0700)) {
        m_Dir = dir + "/";
    }
}

dawn::platform::CachingInterface *ShaderCache::GetCachingInterface()
{
    return m_Dir.empty() ? nullptr : this;
}

std::string ShaderCache::fileOf(std::span<const std::byte> key) const
{
    static const char digits[] = "0123456789abcdef";
    const Hash hash(key);
    std::string name = m_Dir;

    for (unsigned char byte : hash.bytes) {
        name += digits[byte >> 4];
        name += digits[byte & 15];
    }

    return name;
}

size_t ShaderCache::FindKey(std::span<const std::byte> key)
{
    uint64_t size = 0;

    t_Found.file = this->fileOf(key);
    t_Found.data.clear();

    FILE *file = fs::Open(t_Found.file.c_str(), "rb");

    if (!file) {
        return 0;
    }

    unsigned char hash[kHashSize];
    bool ok = fs::GetSize(file, &size) && size > kHashSize && size <= kMaxBytes
              && fread(hash, 1, kHashSize, file) == kHashSize;

    if (ok) {
        t_Found.data.resize(static_cast<size_t>(size) - kHashSize);
        ok = fread(t_Found.data.data(), 1, t_Found.data.size(), file) == t_Found.data.size()
             && memcmp(hash, Hash(t_Found.data).bytes, kHashSize) == 0;
    }

    fclose(file);

    if (!ok) {
        t_Found.data.clear();
        fs::Remove(t_Found.file.c_str());
    }

    return t_Found.data.size();
}

size_t ShaderCache::LoadData(std::span<const std::byte> key, std::span<std::byte> dest)
{
    if (t_Found.data.empty() || t_Found.data.size() != dest.size() || t_Found.file != this->fileOf(key)) {
        return 0;
    }

    memcpy(dest.data(), t_Found.data.data(), dest.size());
    t_Found.data = {};

    return dest.size();
}

void ShaderCache::StoreData(std::span<const std::byte> key, std::span<const std::byte> data)
{
    /* Written apart, then renamed : another process that reads it has all of it, or nothing */
    const std::string name = this->fileOf(key);
    const std::string part = name + "." + std::to_string(Core::Utils::GetTick()) + "."
                             + std::to_string(m_Written.fetch_add(1)) + ".part";
    FILE *file = fs::Open(part.c_str(), "wb");

    if (!file) {
        return;
    }

    const Hash hash(data);
    bool ok = fwrite(hash.bytes, 1, kHashSize, file) == kHashSize
              && fwrite(data.data(), 1, data.size(), file) == data.size();

    ok = fclose(file) == 0 && ok;

    if (!ok || !fs::Rename(part.c_str(), name.c_str())) {
        fs::Remove(part.c_str());
    }

    /* Once a run, when it adds something */
    if (!m_Trimmed.exchange(true)) {
        this->trim();
    }
}

/* Over the limit, the files written the longest ago go until three quarters of it are left */
void ShaderCache::trim() const
{
    struct File
    {
        std::string path;
        uint64_t size;
        int64_t written;
    };

    std::vector<fs::Entry> entries;
    std::vector<File> files;
    uint64_t total = 0;

    fs::List(m_Dir.c_str(), &entries);

    for (const fs::Entry &entry : entries) {
        const std::string path = m_Dir + entry.name;
        fs::Info info;

        if (fs::GetInfo(path.c_str(), &info) && info.isFile) {
            files.push_back({ path, info.size, info.modified });
            total += info.size;
        }
    }

    if (total <= kMaxBytes) {
        return;
    }

    std::sort(files.begin(), files.end(), [](const File &a, const File &b) { return a.written < b.written; });

    for (const File &file : files) {
        if (total <= kMaxBytes / 4 * 3) {
            break;
        }

        if (fs::Remove(file.path.c_str())) {
            total -= file.size;
        }
    }
}

} // namespace Graphics
} // namespace Nidium
