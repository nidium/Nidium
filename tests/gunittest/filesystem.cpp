/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include <errno.h>
#include <string.h>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <string>

#include "unittest.h"

#include <Core/FileSystem.h>

using namespace Nidium::Core;

namespace {

class FileSystemTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        const auto now = std::chrono::steady_clock::now().time_since_epoch().count();

        /* (a name that isn't ASCII : a path is UTF-8 everywhere) */
        m_Dir = std::filesystem::temp_directory_path().generic_string();
        if (m_Dir.back() != '/') m_Dir += '/';
        m_Dir += "nidium-été-" + std::to_string(now) + "/";

        ASSERT_TRUE(FileSystem::MakeDir(m_Dir.c_str(), 0700));
    }

    void TearDown() override
    {
        EXPECT_TRUE(FileSystem::RemoveAll(m_Dir.c_str()));
        EXPECT_FALSE(this->exists(""));
    }

    std::string at(const std::string &name)
    {
        return m_Dir + name;
    }

    bool exists(const std::string &name)
    {
        FileSystem::Info info;

        return FileSystem::GetInfo(this->at(name).c_str(), &info);
    }

    void write(const std::string &name, const std::string &data, const char *mode = "w")
    {
        FILE *file = FileSystem::Open(this->at(name).c_str(), mode);

        ASSERT_NE(file, nullptr) << name;
        EXPECT_EQ(fwrite(data.data(), 1, data.size(), file), data.size());
        fclose(file);
    }

    std::string read(const std::string &name)
    {
        FILE *file = FileSystem::Open(this->at(name).c_str(), "r");
        uint64_t size = 0;

        if (!file) {
            return "(no file)";
        }

        EXPECT_TRUE(FileSystem::GetSize(file, &size));
        std::string data(size, '\0');
        EXPECT_EQ(fread(&data[0], 1, size, file), size);
        fclose(file);

        return data;
    }

    void makeDir(const std::string &name)
    {
        ASSERT_TRUE(FileSystem::MakeDir(this->at(name).c_str(), 0700));
    }

    /* False where the user may not make links (Windows) */
    bool link(const std::string &to, const std::string &name, bool dir)
    {
        std::error_code error;

        if (dir) {
            std::filesystem::create_directory_symlink(this->at(to), this->at(name), error);
        } else {
            std::filesystem::create_symlink(this->at(to), this->at(name), error);
        }

        return !error;
    }

    std::string m_Dir;
};

} // namespace

TEST_F(FileSystemTest, RemoveAllLeavesWhatLinksLeadTo)
{
    this->makeDir("kept");
    this->makeDir("kept/sub");
    this->write("kept/file", "1");
    this->write("kept/sub/file", "2");
    this->write("alone", "3");

    this->makeDir("gone");
    this->makeDir("gone/sub");
    this->write("gone/sub/file", "4");

    if (!this->link("kept", "gone/dir", true) || !this->link("alone", "gone/sub/file-link", false)
        || !this->link("nothing", "gone/broken", false)) {
        GTEST_SKIP() << "no right to make links";
    }

    /* Through the link, to be sure it's one */
    EXPECT_EQ(this->read("gone/dir/sub/file"), "2");

    EXPECT_TRUE(FileSystem::RemoveAll(this->at("gone").c_str()));

    EXPECT_FALSE(this->exists("gone"));
    EXPECT_EQ(this->read("kept/file"), "1");
    EXPECT_EQ(this->read("kept/sub/file"), "2");
    EXPECT_EQ(this->read("alone"), "3");
}

TEST_F(FileSystemTest, RemoveAllOfALink)
{
    this->makeDir("kept");
    this->write("kept/file", "1");

    if (!this->link("kept", "link", true)) {
        GTEST_SKIP() << "no right to make links";
    }

    EXPECT_TRUE(FileSystem::RemoveAll(this->at("link").c_str()));
    EXPECT_FALSE(this->exists("link"));
    EXPECT_EQ(this->read("kept/file"), "1");
}

TEST_F(FileSystemTest, List)
{
    std::vector<FileSystem::Entry> entries;

    this->makeDir("dir");
    this->write("file", "");
    this->write(".hidden", "");
    this->write("æ.txt", "");
    const bool linked = this->link("dir", "link", true);

    ASSERT_TRUE(FileSystem::List(m_Dir.c_str(), &entries));

    auto typeOf = [&](const std::string &name) -> std::string {
        auto it = std::find_if(entries.begin(), entries.end(), [&](const auto &entry) { return entry.name == name; });

        return it == entries.end() ? "" : it->type;
    };

    EXPECT_EQ(entries.size(), linked ? 5u : 4u);
    EXPECT_EQ(typeOf("dir"), "dir");
    EXPECT_EQ(typeOf("file"), "file");
    EXPECT_EQ(typeOf(".hidden"), "file");
    EXPECT_EQ(typeOf("æ.txt"), "file");
    EXPECT_EQ(typeOf("link"), linked ? "link" : "");

    entries.clear();
    EXPECT_FALSE(FileSystem::List(this->at("nothing").c_str(), &entries));
    EXPECT_EQ(errno, ENOENT);
}

TEST_F(FileSystemTest, OpenModes)
{
    /* Nothing is translated */
    const std::string lines("a\nb\r\n\x1a\0c", 8);

    this->write("file", lines);
    EXPECT_EQ(this->read("file"), lines);

    this->write("file", "+", "a");
    EXPECT_EQ(this->read("file"), lines + "+");

    this->write("file", "A", "r+");
    EXPECT_EQ(this->read("file"), "A" + lines.substr(1) + "+");

    this->write("file", "new");
    EXPECT_EQ(this->read("file"), "new");

    EXPECT_EQ(FileSystem::Open(this->at("file").c_str(), "wx"), nullptr);
    EXPECT_EQ(errno, EEXIST);
    EXPECT_EQ(FileSystem::Open(this->at("nothing").c_str(), "r"), nullptr);
    EXPECT_EQ(errno, ENOENT);
    EXPECT_EQ(FileSystem::Open(this->at("nothing").c_str(), "r+"), nullptr);
}

TEST_F(FileSystemTest, AnOpenFileCanBeReplacedAndRemoved)
{
    char data[4] = {};

    this->write("file", "old");
    this->write("next", "new");

    FILE *file = FileSystem::Open(this->at("file").c_str(), "r");
    ASSERT_NE(file, nullptr);

    EXPECT_TRUE(FileSystem::Rename(this->at("next").c_str(), this->at("file").c_str()));
    EXPECT_EQ(this->read("file"), "new");
    EXPECT_TRUE(FileSystem::Remove(this->at("file").c_str()));
    EXPECT_FALSE(this->exists("file"));

    EXPECT_EQ(fread(data, 1, 3, file), 3u);
    EXPECT_STREQ(data, "old");
    fclose(file);

    /* Not a directory */
    this->makeDir("dir");
    EXPECT_FALSE(FileSystem::Remove(this->at("dir").c_str()));
    EXPECT_TRUE(this->exists("dir"));
}

TEST_F(FileSystemTest, Pages)
{
    const size_t size = 1024 * 1024 * 1024;
    char *reserved    = static_cast<char *>(Pages::Reserve(size));

    ASSERT_NE(reserved, nullptr);
    ASSERT_TRUE(Pages::Commit(reserved, 0, 10));
    ASSERT_TRUE(Pages::Commit(reserved, 10, 100000));
    EXPECT_EQ(reserved[100009], 0);
    memset(reserved, 'x', 100010);
    /* What was written stays */
    ASSERT_TRUE(Pages::Commit(reserved, 5, 200000));
    EXPECT_EQ(reserved[100009], 'x');
    Pages::Free(reserved, size);

    this->write("file", std::string(100000, 'f'));
    FILE *file = FileSystem::Open(this->at("file").c_str(), "r");
    ASSERT_NE(file, nullptr);

    char *mapped = static_cast<char *>(Pages::Map(file, 100000));
    char *loaded = static_cast<char *>(Pages::Load(file, 5000));
    ASSERT_NE(mapped, nullptr);
    ASSERT_NE(loaded, nullptr);
    fclose(file);

    EXPECT_EQ(mapped[99999], 'f');
    EXPECT_EQ(loaded[4999], 'f');
    loaded[0] = 'L';
    EXPECT_EQ(mapped[0], 'f');

    Pages::Unmap(mapped, 100000);
    Pages::Free(loaded, 5000);
    EXPECT_EQ(this->read("file")[0], 'f');
}
