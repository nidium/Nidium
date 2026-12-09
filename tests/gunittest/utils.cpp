/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include <stdlib.h>
#include <string.h>
#include <string>

#include "unittest.h"

#include <Core/Utils.h>

TEST(Utils, NonCopyable)
{
    class Nidium::Core::NonCopyable *nc = new Nidium::Core::NonCopyable();

    delete nc;
}

TEST(Utils, NativeTick)
{
    uint64_t tick;
    Nidium::Core::Utils nu;

    tick = nu.GetTick(true);
    EXPECT_TRUE(tick > 10);
}

static std::string utils_hex(const unsigned char *data, size_t len)
{
    static const char digits[] = "0123456789abcdef";
    std::string out;

    for (size_t i = 0; i < len; i++) {
        out += digits[data[i] >> 4];
        out += digits[data[i] & 0xf];
    }

    return out;
}

TEST(Utils, SHA1hmac)
{
    const char *key = "key";
    const char *buf = "The quick brown fox jumps over the lazy dog";
    unsigned char out[20];

    Nidium::Core::Utils::SHA1hmac((const unsigned char *)key, strlen(key),
                                  (const unsigned char *)buf, strlen(buf), out);

    EXPECT_EQ(utils_hex(out, 20), "de7c9b85b8b78aa6bc8a7a36f70a90701c9db4d9");
}

TEST(Utils, SHA1)
{
    unsigned char out[20];

    Nidium::Core::Utils::SHA1((const unsigned char *)"abc", 3, out);
    EXPECT_EQ(utils_hex(out, 20), "a9993e364706816aba3e25717850c26c9cd0d89d");

    Nidium::Core::Utils::SHA1((const unsigned char *)"", 0, out);
    EXPECT_EQ(utils_hex(out, 20), "da39a3ee5e6b4b0d3255bfef95601890afd80709");
}

TEST(Utils, B64)
{
    // RFC 4648
    const char *tests[][2] = {
        {"", ""}, {"f", "Zg=="}, {"fo", "Zm8="}, {"foo", "Zm9v"},
        {"foob", "Zm9vYg=="}, {"fooba", "Zm9vYmE="}, {"foobar", "Zm9vYmFy"}};

    for (auto &test : tests) {
        char *out = Nidium::Core::Utils::B64Encode(
            (const unsigned char *)test[0], strlen(test[0]));

        ASSERT_TRUE(out != NULL);
        EXPECT_STREQ(out, test[1]);

        free(out);
    }
}

TEST(Utils, HttpTime)
{
    char buf[35];
    memset(&buf[0], '\0', 35);

    Nidium::Core::Utils::HTTPTime(buf);
    EXPECT_TRUE(strlen(buf) > 0);
}

TEST(Utils, MinMax)
{
    size_t mini, maxi;
    long minil, maxil;

    mini = 16;
    maxi = 129;
    minil = nidium_min(mini, maxi);
    maxil = nidium_max(mini, maxi);
    EXPECT_EQ(minil, mini);
    EXPECT_EQ(maxil, maxi);
    EXPECT_EQ(nidium_clamp(1, mini, maxi), 16);
    EXPECT_EQ(nidium_clamp(17, mini, maxi), 17);
    EXPECT_EQ(nidium_clamp(177, mini, maxi), 129);
}

struct constStrMacro{
        const char * str;
        const int len;
};

#if 0
// This is locking oO
TEST(Utils, TreadLock)
{
    pthread_mutex_t mutex;

    class Nidium::Core::PthreadAutoLock * pt = new Nidium::Core::PthreadAutoLock(&mutex);

    delete pt;
}
#endif

TEST(Utils, PtrAuteDelete)
{
    int i;

    i = 0;
    Nidium::Core::PtrAutoDelete<int*> * adp = new Nidium::Core::PtrAutoDelete<int*>(&i, NULL);
    EXPECT_TRUE(adp != NULL);

    i++;
    int *ip = adp->ptr();
    EXPECT_TRUE(ip == &i);
    EXPECT_EQ(*ip, 1);

    adp->disable();
    ip = adp->ptr();
    EXPECT_TRUE(ip == NULL);

    delete adp;
}

TEST(Utils, UserAgentUtils_GetOS)
{
    EXPECT_TRUE(Nidium::Core::UserAgentUtils::kOS_Windows == Nidium::Core::UserAgentUtils::GetOS("Mozilla/5.0 (compatible; U; ABrowse 0.6; Syllable) AppleWebKit/420+ (KHTML, like Gecko)"));
    EXPECT_TRUE(Nidium::Core::UserAgentUtils::kOS_Windows == Nidium::Core::UserAgentUtils::GetOS("Mozilla/4.0 (compatible; Mozilla/5.0 (compatible; MSIE 8.0; Windows NT 6.0; Trident/4.0; Acoo Browser 1.98.744; .NET CLR 3.5.30729); Windows NT 5.1; Trident/4.0)"));
    EXPECT_TRUE(Nidium::Core::UserAgentUtils::kOS_Windows == Nidium::Core::UserAgentUtils::GetOS("Mozilla/4.0 (compatible; MSIE 7.0; AOL 9.1; AOLBuild 4334.5000; Windows NT 5.1; Trident/4.0)"));
    EXPECT_TRUE(Nidium::Core::UserAgentUtils::kOS_Other == Nidium::Core::UserAgentUtils::GetOS("wget"));
}

TEST(Utils, ConstStrLenMacro)
{
        {
#define MYSTR NULL
        struct constStrMacro test = { CONST_STR_LEN(MYSTR)};
        EXPECT_EQ(test.len, 0);
        EXPECT_TRUE(test.str == NULL);
#undef MYSTR
        }
        {
#define MYSTR "HELLO"
        struct constStrMacro test = { CONST_STR_LEN(MYSTR)};
        EXPECT_EQ(test.len, 5);
        EXPECT_TRUE(strcmp(test.str, MYSTR) == 0);
#undef MYSTR
        }
        {
#define MYSTR "H\0ELLO"
        struct constStrMacro test = { CONST_STR_LEN(MYSTR)};
        EXPECT_EQ(test.len, 6);
        EXPECT_TRUE(strcmp(test.str, "H") == 0);
#undef MYSTR
        }

}

TEST(Utils, filename)
{
    EXPECT_EQ(strcmp(__FILENAME__, "utils.cpp" ), 0);

}
