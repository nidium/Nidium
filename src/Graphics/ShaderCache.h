/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef graphics_shadercache_h__
#define graphics_shadercache_h__

#include <atomic>
#include <span>
#include <string>

#include <dawn/platform/DawnPlatform.h>

namespace Nidium {
namespace Graphics {

/*
    What Dawn compiled, kept from one run to the next in the cache directory of the user : a shader in the
    language of the GPU, or a pipeline of the driver. Direct3D takes 50 to 150 ms for one of Skia, and a file is
    read in less than one.

    A file is named after the hash of its key, which has all it depends on (the source, the options, the version of
    Dawn, the GPU), and starts with the hash of what follows : one that was cut is compiled again. Called from the
    threads that compile.
*/
class ShaderCache : public dawn::platform::Platform, public dawn::platform::CachingInterface
{
public:
    /* The one of the process, which is never deleted : Dawn uses it until the end */
    static ShaderCache *Get();

    dawn::platform::CachingInterface *GetCachingInterface() override;

    size_t FindKey(std::span<const std::byte> key) override;
    size_t LoadData(std::span<const std::byte> key, std::span<std::byte> dest) override;
    void StoreData(std::span<const std::byte> key, std::span<const std::byte> data) override;

private:
    ShaderCache();

    std::string fileOf(std::span<const std::byte> key) const;
    void trim() const;

    /* With a slash. Empty : nothing is kept */
    std::string m_Dir;
    std::atomic<bool> m_Trimmed{ false };
    std::atomic<unsigned> m_Written{ 0 };
};

} // namespace Graphics
} // namespace Nidium

#endif
