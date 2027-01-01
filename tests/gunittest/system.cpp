/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include <stdlib.h>

#include <string>

#include "unittest.h"

#include <Core/System.h>

/* Whatever the system is, and whatever it says : a tag somebody can read */
TEST(System, Language)
{
    const std::string tag = Nidium::Core::System::GetLanguage();

    EXPECT_GE(tag.size(), 2u);
    /* A BCP 47 tag, so nothing of the name of a locale is left in it */
    EXPECT_EQ(tag.find('.'), std::string::npos);
    EXPECT_EQ(tag.find('_'), std::string::npos);
    EXPECT_EQ(tag.find('@'), std::string::npos);
    EXPECT_EQ(tag.find(' '), std::string::npos);
}

/*
    Only a system of POSIX that isn't an Apple one reads the environment : macOS and iOS ask
    CFLocale, Windows asks the system, and neither looks at what a test could set here
*/
#if !defined(_WIN32) && !defined(__APPLE__)
static void system_set(const char *name, const char *value)
{
    if (value) {
        setenv(name, value, 1);
    } else {
        unsetenv(name);
    }
}

static std::string system_language(const char *all,
                                   const char *messages,
                                   const char *lang)
{
    system_set("LC_ALL", all);
    system_set("LC_MESSAGES", messages);
    system_set("LANG", lang);

    return Nidium::Core::System::GetLanguage();
}

TEST(System, LanguageOfTheEnvironment)
{
    /* What the process was given, to leave it as it was found */
    const char *all      = getenv("LC_ALL");
    const char *messages = getenv("LC_MESSAGES");
    const char *lang     = getenv("LANG");
    const std::string keptAll(all ? all : ""),
        keptMessages(messages ? messages : ""), keptLang(lang ? lang : "");

    /* The name of a locale becomes a tag : no encoding, no variant, a dash */
    EXPECT_EQ(system_language(nullptr, nullptr, "fr_FR.UTF-8"), "fr-FR");
    EXPECT_EQ(system_language(nullptr, nullptr, "de_DE.UTF-8@euro"), "de-DE");
    EXPECT_EQ(system_language(nullptr, nullptr, "pt_BR"), "pt-BR");
    /* One that is already a tag is left alone */
    EXPECT_EQ(system_language(nullptr, nullptr, "en-GB"), "en-GB");

    /* The order POSIX asks for */
    EXPECT_EQ(system_language("ja_JP.UTF-8", "pt_BR.UTF-8", "fr_FR.UTF-8"),
              "ja-JP");
    EXPECT_EQ(system_language(nullptr, "pt_BR.UTF-8", "fr_FR.UTF-8"), "pt-BR");

    /* What names no language */
    EXPECT_EQ(system_language(nullptr, nullptr, "C"), "en-US");
    EXPECT_EQ(system_language(nullptr, nullptr, "POSIX"), "en-US");
    EXPECT_EQ(system_language(nullptr, nullptr, ""), "en-US");
    EXPECT_EQ(system_language(nullptr, nullptr, nullptr), "en-US");
    EXPECT_EQ(system_language(nullptr, nullptr, "nonsense!!"), "en-US");

    system_set("LC_ALL", all ? keptAll.c_str() : nullptr);
    system_set("LC_MESSAGES", messages ? keptMessages.c_str() : nullptr);
    system_set("LANG", lang ? keptLang.c_str() : nullptr);
}
#endif
