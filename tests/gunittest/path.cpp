/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include <stdlib.h>
#include <string.h>
#include <errno.h>

#include <gtest/gtest.h>

#include <Core/FileSystem.h>
#include <Core/Path.h>
#include <IO/NFSStream.h>
#include <IO/FileStream.h>
#include <Net/HTTPStream.h>

#ifdef __APPLE__
#define TEST_ROOT "/"
#define TEST_DIR_IN_ROOT "private/tmp/"
#define TEST_DIR_DEPTH "../../"
#elif defined(_WIN32)
/* A directory every user can write in */
#define TEST_ROOT "C:/"
#define TEST_DIR_IN_ROOT "Users/Public/"
#define TEST_DIR_DEPTH "../../"
#else
#define TEST_ROOT "/"
#define TEST_DIR_IN_ROOT "tmp/"
#define TEST_DIR_DEPTH "../"
#endif

#define TEST_DIR TEST_ROOT TEST_DIR_IN_ROOT

#define TEST_DIR_OUTSIDE TEST_ROOT "foo/bar/"
#define TEST_HOST "www.example.com"
#define TEST_URL "http://" TEST_HOST "/"
#define TEST_FILE "test_file"
#define TEST_PREFIX "nvfs://"
#define USER_STREAM_BASE_DIR "/tmp/"

#define TEST_ABS_FILE TEST_DIR TEST_FILE
#define TEST_ABS_OUTSIDE_FILE TEST_DIR_OUTSIDE TEST_FILE
#define TEST_REL_FILE TEST_FILE
#define TEST_REL_OUTSIDE_FILE TEST_DIR_DEPTH TEST_FILE
#define TEST_URL_FILE TEST_URL TEST_FILE
#define TEST_URL_DIR TEST_URL "tmp/"
#define TEST_PREFIX_FILE TEST_PREFIX TEST_FILE

using Nidium::Core::Path;
namespace FileSystem = Nidium::Core::FileSystem;

static void MakeFile(const char *path)
{
    FILE *file = FileSystem::Open(path, "wb");

    ASSERT_NE(file, nullptr);
    fclose(file);
}

/*
    Class for testing prefixed stream with a base dir different than "/"
*/
class UserStream : public Nidium::IO::FileStream
{
  public:
    explicit UserStream(const char *location) :
        Nidium::IO::FileStream(location)
    {
    }

    static Nidium::IO::Stream *CreateStream(const char *location) {
        return new UserStream(location);
    }

    static bool AllowLocalFileStream() {
        return true;
    }

    static bool AllowSyncStream() {
        return true;
    }

    static const char *GetBaseDir() {
        return USER_STREAM_BASE_DIR;
    }
};

TEST(Path, RegisterScheme)
{
    Path::RegisterScheme(SCHEME_DEFINE("file://",    Nidium::IO::FileStream,    false), true); // default
    Path::RegisterScheme(SCHEME_DEFINE("http://",    Nidium::Net::HTTPStream,   true));
    Path::RegisterScheme(SCHEME_DEFINE("https://",   Nidium::Net::HTTPStream,   true));
    Path::RegisterScheme(SCHEME_DEFINE("nvfs://",    Nidium::IO::NFSStream,     true));
    Path::RegisterScheme(SCHEME_DEFINE("user://",    UserStream,    false));
}

// {{{ Sanitize
TEST(Path, Sanitize)
{
    char *sanitized = Path::Sanitize("dir/../");

    ASSERT_STREQ("", sanitized);

    free(sanitized);
}

TEST(Path, Sanitize2)
{
    char *sanitized = Path::Sanitize("dir//./a/.././file");

    ASSERT_STREQ("dir/file", sanitized);

    free(sanitized);
}

TEST(Path, Sanitize3)
{
    char *sanitized = Path::Sanitize("foo/bar/../file");

    ASSERT_STREQ("foo/file", sanitized);

    free(sanitized);
}

TEST(Path, SanitizeOneChar)
{
    char *sanitized = Path::Sanitize("a");

    EXPECT_STREQ(sanitized, "a");

    free(sanitized);
}

TEST(Path, Sanitize4)
{
    char *sanitized = Path::Sanitize("dir/..");

    ASSERT_STREQ("", sanitized);

    free(sanitized);
}

TEST(Path, Sanitize5)
{
    bool external = false;
    char *sanitized = Path::Sanitize("dir/../..", &external);

    ASSERT_STREQ("../", sanitized);
    ASSERT_TRUE(external);

    free(sanitized);
}

TEST(Path, SanitizeEmpty)
{
    char *sanitized = Path::Sanitize("");

    ASSERT_STREQ("", sanitized);

    free(sanitized);
}

TEST(Path, SanitizeDot)
{
    char *sanitized = Path::Sanitize(".");

    ASSERT_STREQ("", sanitized);

    free(sanitized);
}

TEST(Path, SanitizeDotSlash)
{
    char *sanitized = Path::Sanitize("./");

    ASSERT_STREQ("", sanitized);

    free(sanitized);
}

TEST(Path, SanitizeDotFile)
{
    char *sanitized = Path::Sanitize("dir/.config");

    ASSERT_STREQ("dir/.config", sanitized);

    free(sanitized);
}

TEST(Path, SanitizeFileDot)
{
    char *sanitized = Path::Sanitize("dir/config.");

    ASSERT_STREQ("dir/config.", sanitized);

    free(sanitized);
}

TEST(Path, SanitizeNull)
{
    char *sanitized = Path::Sanitize(nullptr);

    ASSERT_STREQ(nullptr, sanitized);

    free(sanitized);
}

TEST(Path, SanitizeAbsoluteInvalid)
{
    char *sanitized = Path::Sanitize(TEST_DIR TEST_DIR_DEPTH "../");

    ASSERT_STREQ(nullptr, sanitized);

    free(sanitized);
}

TEST(Path, SanitizeAbsolute)
{
    // Path is : /tmp/../tmp/file
    char *sanitized = Path::Sanitize(TEST_DIR TEST_DIR_DEPTH TEST_DIR_IN_ROOT TEST_FILE);

    ASSERT_STREQ(TEST_DIR TEST_FILE, sanitized);

    free(sanitized);
}

TEST(Path, SanitizeRelativeOutsideRoot)
{
    char *sanitized = Path::Sanitize("file/../../");

    ASSERT_STREQ("../", sanitized);

    free(sanitized);
}

// }}}

// {{{ Path without Chroot
TEST(Path, InvalidAbsoluteFileNoChroot)
{
    Path path("/absolute/path/file", false, false);

    ASSERT_STREQ(nullptr, path.dir());
    ASSERT_STREQ(nullptr, path.path());
}

TEST(Path, AbsoluteFileNoChroot)
{
    MakeFile(TEST_ABS_FILE);

    Path path(TEST_ABS_FILE, false, false);

    FileSystem::Remove(TEST_ABS_FILE);

    ASSERT_STREQ(TEST_DIR, path.dir());
    ASSERT_STREQ(TEST_ABS_FILE, path.path());
}

TEST(Path, InvalidRelativeFileNoChroot)
{
    Path path("file", false, false);

    ASSERT_STREQ(nullptr, path.dir());
    ASSERT_STREQ(nullptr, path.path());
}

TEST(Path, RelativeFileNoChroot)
{
    MakeFile(TEST_REL_FILE);

    Path path(TEST_REL_FILE, false, false);
    const std::string real = FileSystem::RealPath(TEST_REL_FILE);

    FileSystem::Remove(TEST_REL_FILE);

    ASSERT_FALSE(real.empty());
    ASSERT_STREQ(real.substr(0, real.rfind('/') + 1).c_str(), path.dir());
    ASSERT_STREQ(real.c_str(), path.path());
}

TEST(Path, HttpNoChroot)
{
    Path path(TEST_URL_FILE, false, false);

    ASSERT_STREQ(TEST_URL, path.dir());
    ASSERT_STREQ(TEST_URL_FILE, path.path());
}

// }}}

// {{{ cd & Chroot (local)
TEST(Path, CdLocal)
{
    Path::CD(TEST_DIR);

    ASSERT_STREQ(TEST_DIR, Path::GetCwd());
}

TEST(Path, ChrootLocal)
{
    Path::Chroot(TEST_DIR);

    ASSERT_STREQ(TEST_DIR, Path::GetRoot());
}
// }}}

// {{{ Relative paths
TEST(Path, RelativeFile)
{
    Path path(TEST_REL_FILE, false, false);

    ASSERT_STREQ(TEST_DIR, path.dir());
    ASSERT_STREQ(TEST_DIR TEST_REL_FILE, path.path());
}

TEST(Path, RelativeFileUTF8)
{
#define UTF8_FILENAME "♥ Nidium"
    Path path(UTF8_FILENAME, false, false);

    ASSERT_STREQ(TEST_DIR, path.dir());
    ASSERT_STREQ(TEST_DIR UTF8_FILENAME, path.path());
#undef UTF8_FILENAME
}

TEST(Path, RelativeFileDot)
{
    Path path("./" TEST_REL_FILE, false, false);

    ASSERT_STREQ(TEST_DIR, path.dir());
    ASSERT_STREQ(TEST_DIR TEST_REL_FILE, path.path());
}

TEST(Path, RelativeFileOutChroot)
{
    Path path(TEST_REL_OUTSIDE_FILE, false, false);

    ASSERT_STREQ(nullptr, path.dir());
    ASSERT_STREQ(nullptr, path.path());
}

TEST(Path, RelativeFileOutChrootAllowAll)
{
    Path path(TEST_REL_OUTSIDE_FILE, true, false);

    ASSERT_STREQ(TEST_ROOT, path.dir());
    ASSERT_STREQ(TEST_ROOT TEST_FILE, path.path());
}
// }}}

// {{{ Absolute paths
TEST(Path, AbsoluteFile)
{
    Path path(TEST_ABS_FILE, false, false);

    ASSERT_STREQ(TEST_DIR, path.dir());
    ASSERT_STREQ(TEST_DIR TEST_FILE, path.path());
}

TEST(Path, AbsoluteFileOutChroot)
{
    Path path(TEST_ABS_OUTSIDE_FILE, false, false);

    ASSERT_STREQ(nullptr, path.dir());
    ASSERT_STREQ(nullptr, path.path());
}

TEST(Path, AbsoluteFileOutChrootAllowAll)
{
    Path path(TEST_ABS_OUTSIDE_FILE, true, false);

    ASSERT_STREQ(TEST_DIR_OUTSIDE, path.dir());
    ASSERT_STREQ(TEST_DIR_OUTSIDE TEST_FILE, path.path());
}
// }}}

// {{{ Http Paths
TEST(Path, WithHttp)
{
    Path path(TEST_URL_FILE);

    ASSERT_STREQ(TEST_HOST, path.host());
    ASSERT_STREQ(TEST_URL, path.dir());
    ASSERT_STREQ(TEST_URL_FILE, path.path());
}

TEST(Path, WithHttpNoFile)
{
    Path path(TEST_URL);

    ASSERT_STREQ(TEST_HOST, path.host());
    ASSERT_STREQ(TEST_URL, path.dir());
    ASSERT_STREQ(TEST_URL, path.path());
}

TEST(Path, WithHttpComplex)
{
    Path path(TEST_URL "foo/../");

    ASSERT_STREQ(TEST_HOST, path.host());
    ASSERT_STREQ(TEST_URL, path.dir());
    ASSERT_STREQ(TEST_URL, path.path());
}

TEST(Path, WithHttpComplex2)
{
    Path path(TEST_URL "/foo/bar/../file");

    ASSERT_STREQ(TEST_HOST, path.host());
    ASSERT_STREQ(TEST_URL "foo/", path.dir());
    ASSERT_STREQ(TEST_URL "foo/file", path.path());
}

TEST(Path, WithHttpProtoTooMuchSlashes)
{
    Path path("http:///www.example.com/");

    ASSERT_STREQ(TEST_HOST, path.host());
    ASSERT_STREQ(TEST_URL, path.dir());
    ASSERT_STREQ(TEST_URL, path.path());
}

TEST(Path, WithHttpHostWithoutTrailingSlash)
{
    Path path("http://www.example.com");

    ASSERT_STREQ(TEST_HOST, path.host());
    ASSERT_STREQ(TEST_URL, path.dir());
    ASSERT_STREQ(TEST_URL, path.path());
}

TEST(Path, WithInvalidHttp)
{
    Path path(TEST_URL "foo/../../");

    ASSERT_STREQ(nullptr, path.host());
    ASSERT_STREQ(nullptr, path.dir());
    ASSERT_STREQ(nullptr, path.path());

}
// }}}

// {{{ Prefixed paths
TEST(Path, SanitizePrefixFile)
{
    Path path("nvfs://" TEST_FILE);

    ASSERT_STREQ("nvfs://" TEST_FILE, path.path());
    ASSERT_STREQ("nvfs://", path.dir());
}

TEST(Path, SanitizePrefixDir)
{
    Path path("nvfs:///" TEST_DIR_IN_ROOT);

    ASSERT_STREQ("nvfs://" TEST_DIR_IN_ROOT, path.path());
    ASSERT_STREQ("nvfs://" TEST_DIR_IN_ROOT, path.dir());
}

TEST(Path, SanitizePrefixUser)
{
    Path path("user://foo/bar");

    ASSERT_STREQ(USER_STREAM_BASE_DIR "foo/", path.dir());
    ASSERT_STREQ(USER_STREAM_BASE_DIR "foo/bar", path.path());
}

TEST(Path, SanitizePrefixUserOutside)
{
    Path path("user://foo/../../");

    ASSERT_STREQ(nullptr, path.dir());
    ASSERT_STREQ(nullptr, path.path());
}
// }}}

// {{{ cd subdirectory of Chroot
TEST(Path, CdLocalSubdir)
{
    Path::CD(TEST_DIR "/bar/");

    ASSERT_STREQ(TEST_DIR "/bar/", Path::GetCwd());
}

TEST(Path, RelativeFileDifferentCwd)
{
    Path path(TEST_REL_FILE, false, false);

    ASSERT_STREQ(TEST_DIR "bar/", path.dir());
    ASSERT_STREQ(TEST_DIR "bar/" TEST_REL_FILE, path.path());
}
// }}}

// {{{ cd & Chroot (remote with directory)
TEST(Path, CdRemote)
{
    Path::CD(TEST_URL_DIR);

    ASSERT_STREQ(TEST_URL_DIR, Path::GetCwd());
}

TEST(Path, ChrootRemote)
{
    Path::Chroot(TEST_URL_DIR);

    ASSERT_STREQ(TEST_URL_DIR, Path::GetRoot());
}
// }}}

// {{{ Path with remote Chroot in a directory
TEST(Path, RelativeRemote)
{
    Path path(TEST_FILE, false, false);

    ASSERT_STREQ(TEST_URL_DIR, path.dir());
    ASSERT_STREQ(TEST_URL_DIR TEST_FILE, path.path());
}

TEST(Path, FilePrefixWithRemoteRoot)
{
    Path path("file://foo/bar", false, false);

    ASSERT_STREQ(nullptr, path.dir());
    ASSERT_STREQ(nullptr, path.path());
}

TEST(Path, AbsolutePathRemoteRoot)
{
    Path path("/foo/bar", false, false);

    ASSERT_STREQ(TEST_HOST, path.host());
    ASSERT_STREQ(TEST_URL "foo/", path.dir());
    ASSERT_STREQ(TEST_URL "foo/bar", path.path());
}

TEST(Path, AbsoluteOtherHost)
{
    Path path("http://www.foo.com/dir/file", false, false);

    ASSERT_STREQ("www.foo.com", path.host());
    ASSERT_STREQ("http://www.foo.com/dir/", path.dir());
    ASSERT_STREQ("http://www.foo.com/dir/file", path.path());
}

TEST(Path, RelativeRemoteOutsideChroot)
{
    Path path("../../", false, false);

    ASSERT_STREQ(nullptr, path.dir());
    ASSERT_STREQ(nullptr, path.path());
}
// }}}

// {{{ cd & Chroot (remote "/")
TEST(Path, CdRemoteSlash)
{
    Path::CD(TEST_URL);

    ASSERT_STREQ(TEST_URL, Path::GetCwd());
}

TEST(Path, ChrootRemoteSlash)
{
    Path::Chroot(TEST_URL);

    ASSERT_STREQ(TEST_URL, Path::GetRoot());
}
// }}}

// {{{ Path with remote Chroot on /
TEST(Path, RelativeRemoteSlash)
{
    Path path(TEST_FILE, false, false);

    ASSERT_STREQ(TEST_URL, path.dir());
    ASSERT_STREQ(TEST_URL TEST_FILE, path.path());
}

TEST(Path, AbsolutePathRemoteRootSlash)
{
    Path path("/foo/bar", false, false);

    ASSERT_STREQ(TEST_HOST, path.host());
    ASSERT_STREQ(TEST_URL "foo/", path.dir());
    ASSERT_STREQ(TEST_URL "foo/bar", path.path());
}
// }}}

#ifdef _WIN32
// {{{ Paths as Windows writes them
TEST(Path, WindowsPaths)
{
    Path::CD(TEST_DIR);
    Path::Chroot(TEST_DIR);

    for (const char *written : { "C:\\Users\\Public\\a\\file", "c:/Users/Public/a/file", "file:///C:/Users/Public/a/file",
                                 "C:/Users/Public/b/../a/file", "a\\file" }) {
        Path path(written, false, false);

        EXPECT_STREQ("C:/Users/Public/a/file", path.path()) << written;
        EXPECT_STREQ("C:/Users/Public/a/", path.dir()) << written;
    }

    /* Another case is the same directory */
    EXPECT_NE(nullptr, Path("C:/USERS/public/file", false, false).path());

    for (const char *outside : { "C:/Users/file", "..\\file", "C:\\Users\\Public\\..\\file", "D:/Users/Public/file",
                                 "file:///C:/Users/file" }) {
        EXPECT_STREQ(nullptr, Path(outside, false, false).path()) << outside;
    }
}
// }}}
#endif
