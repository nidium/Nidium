/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include <stdlib.h>
#include <string.h>

#include <chrono>
#include <filesystem>
#include <map>
#include <string>

#include "unittest.h"

#include <Net/HTTPCache.h>

using Nidium::Net::HTTPCache;

typedef std::map<std::string, std::string> Map;

static HTTPCache::Headers From(const Map &map)
{
    return [&map](const char *name) -> const char * {
        auto it = map.find(name);

        return it == map.end() ? NULL : it->second.c_str();
    };
}

static std::string Directory()
{
    static std::string dir;

    if (dir.empty()) {
        const auto now = std::chrono::steady_clock::now().time_since_epoch().count();
        const std::filesystem::path path
            = std::filesystem::temp_directory_path() / ("nidium-http-cache-" + std::to_string(now));

        std::filesystem::create_directories(path);
        dir = path.generic_string() + "/";
        HTTPCache::Enable(dir);
    }

    return dir;
}

static int Files(std::string *last = NULL)
{
    int count = 0;

    for (const auto &entry : std::filesystem::directory_iterator(Directory())) {
        count++;
        if (last) *last = Directory() + entry.path().filename().string();
    }

    return count;
}

TEST(HTTPCache, Dates)
{
    EXPECT_EQ(HTTPCache::ParseDate("Sun, 06 Nov 1994 08:49:37 GMT"), 784111777);
    EXPECT_EQ(HTTPCache::ParseDate("0"), -1);
    EXPECT_EQ(HTTPCache::ParseDate("Sun, 06 Foo 1994 08:49:37 GMT"), -1);
    EXPECT_EQ(HTTPCache::ParseDate(NULL), -1);
}

TEST(HTTPCache, Evaluate)
{
    HTTPCache::Info info;
    auto keep = [&](const Map &map, int status = 200) { return HTTPCache::Evaluate(status, From(map), 1000, &info); };

    EXPECT_TRUE(keep({ { "cache-control", "public, max-age=60" }, { "etag", "\"a\"" } }));
    EXPECT_EQ(info.m_MaxAge, 60);
    EXPECT_EQ(info.m_ETag, "\"a\"");
    EXPECT_TRUE(info.isFresh(1059));
    EXPECT_FALSE(info.isFresh(1060));
    /* A clock that is behind */
    EXPECT_TRUE(info.isFresh(10));

    /* What it spent elsewhere, the case of the names */
    EXPECT_TRUE(keep({ { "cache-control", "Max-Age=\"60\"" }, { "age", "50" } }));
    EXPECT_EQ(info.m_MaxAge, 10);

    /* By the clock of the server ; max-age is the one that counts */
    Map dates = { { "date", "Sun, 06 Nov 1994 08:49:37 GMT" }, { "expires", "Sun, 06 Nov 1994 08:50:37 GMT" } };
    EXPECT_TRUE(keep(dates));
    EXPECT_EQ(info.m_MaxAge, 60);
    dates["cache-control"] = "max-age=5";
    EXPECT_TRUE(keep(dates));
    EXPECT_EQ(info.m_MaxAge, 5);

    /* Asked each time */
    EXPECT_TRUE(keep({ { "etag", "\"a\"" } }));
    EXPECT_EQ(info.m_MaxAge, 0);
    EXPECT_FALSE(info.m_MustRevalidate);
    EXPECT_TRUE(keep({ { "cache-control", "no-cache, max-age=60" }, { "last-modified", "x" } }));
    EXPECT_EQ(info.m_MaxAge, 0);
    EXPECT_TRUE(info.m_MustRevalidate);

    EXPECT_FALSE(keep({}));
    EXPECT_FALSE(keep({ { "expires", "0" } }));
    EXPECT_FALSE(keep({ { "cache-control", "no-store, max-age=60" } }));
    EXPECT_FALSE(keep({ { "cache-control", "max-age=60" } }, 404));
    EXPECT_FALSE(keep({ { "cache-control", "max-age=60" } }, 206));
    EXPECT_FALSE(keep({ { "cache-control", "max-age=60" }, { "set-cookie", "a=b" } }));
    EXPECT_FALSE(keep({ { "cache-control", "max-age=60" }, { "vary", "*" } }));
    EXPECT_FALSE(keep({ { "cache-control", "max-age=60" }, { "vary", "Accept-Encoding, Cookie" } }));
    EXPECT_TRUE(keep({ { "cache-control", "max-age=60" }, { "vary", "Accept-Encoding, Origin" } }));
}

TEST(HTTPCache, Files)
{
    HTTPCache::Info info;
    std::string url = "https://example.com/a.png", path;
    std::string body(100000, 'x');

    Directory();
    ASSERT_TRUE(HTTPCache::IsEnabled());

    body[5]          = '\0';
    info.m_Date      = HTTPCache::Now();
    info.m_MaxAge    = 60;
    info.m_ETag      = "\"e\"";

    {
        HTTPCache::Entry entry;

        EXPECT_FALSE(HTTPCache::Load(url, &entry));
        HTTPCache::Store(url, info, body.data(), body.size());
        ASSERT_TRUE(HTTPCache::Load(url, &entry));
        EXPECT_EQ(entry.m_Size, body.size());
        EXPECT_EQ(memcmp(entry.m_Data, body.data(), body.size()), 0);
        EXPECT_EQ(entry.m_Info.m_ETag, "\"e\"");
        EXPECT_EQ(entry.m_Info.m_MaxAge, 60);
        EXPECT_FALSE(HTTPCache::Load("https://example.com/b.png", &entry));
        EXPECT_FALSE(entry);
    }

    /* Nothing is left beside, and what is there replaces what was */
    EXPECT_EQ(Files(&path), 1);
    HTTPCache::Store(url, info, "new", 3);
    EXPECT_EQ(Files(), 1);

    HTTPCache::Entry entry;
    ASSERT_TRUE(HTTPCache::Load(url, &entry));
    EXPECT_EQ(entry.m_Size, 3u);

    /* One byte that changed, or a file that was cut : not used, and gone */
    FILE *file = fopen(path.c_str(), "r+");
    fputc('N', file);
    fclose(file);
    EXPECT_FALSE(HTTPCache::Load(url, &entry));
    EXPECT_EQ(Files(), 0);

    HTTPCache::Store(url, info, body.data(), body.size());
    std::filesystem::resize_file(path, 50000);
    EXPECT_FALSE(HTTPCache::Load(url, &entry));
    EXPECT_EQ(Files(), 0);

    HTTPCache::Store(url, info, body.data(), body.size());
    std::filesystem::resize_file(path, 0);
    EXPECT_FALSE(HTTPCache::Load(url, &entry));
}

TEST(HTTPCache, Renew)
{
    HTTPCache::Info info;
    std::string url = "https://example.com/renewed.png";
    int64_t now     = HTTPCache::Now();

    Directory();
    HTTPCache::Prune(0);

    info.m_Date   = now - 100;
    info.m_MaxAge = 60;
    info.m_ETag   = "\"e\"";
    HTTPCache::Store(url, info, "body", 4);
    EXPECT_EQ(Files(), 1);

    /* Nothing said : good again, for as long as it was */
    Map same;
    EXPECT_TRUE(HTTPCache::Renew(url, From(same), now, &info));
    EXPECT_EQ(info.m_Date, now);
    EXPECT_EQ(info.m_MaxAge, 60);
    EXPECT_EQ(info.m_ETag, "\"e\"");

    /* What the server says of it now */
    Map other = { { "cache-control", "max-age=10" }, { "etag", "\"f\"" } };
    EXPECT_TRUE(HTTPCache::Renew(url, From(other), now, &info));
    EXPECT_EQ(info.m_MaxAge, 10);
    EXPECT_EQ(info.m_ETag, "\"f\"");
    EXPECT_EQ(Files(), 1);

    /* Not to keep anymore : it's gone, and who asked is told not to store it again */
    Map gone = { { "cache-control", "no-store" } };
    EXPECT_FALSE(HTTPCache::Renew(url, From(gone), now, &info));
    EXPECT_EQ(Files(), 0);
}

TEST(HTTPCache, Prune)
{
    HTTPCache::Info info;
    std::string body(10000, 'x');

    Directory();
    HTTPCache::Prune(0);
    EXPECT_EQ(Files(), 0);

    info.m_Date   = HTTPCache::Now();
    info.m_MaxAge = 60;

    std::string first;
    HTTPCache::Store("http://a/0", info, body.data(), body.size());
    Files(&first);

    /* Used the longest ago */
    std::filesystem::last_write_time(
        first, std::filesystem::file_time_type::clock::now() - std::chrono::hours(24 * 365));

    for (int i = 1; i < 5; i++) {
        HTTPCache::Store("http://a/" + std::to_string(i), info, body.data(), body.size());
    }

    EXPECT_EQ(Files(), 5);
    HTTPCache::Prune(45000);
    EXPECT_EQ(Files(), 4);

    HTTPCache::Entry entry;
    EXPECT_FALSE(HTTPCache::Load("http://a/0", &entry));
    EXPECT_TRUE(HTTPCache::Load("http://a/4", &entry));

    HTTPCache::Prune(0);
    rmdir(Directory().c_str());
}
