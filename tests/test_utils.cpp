#include "TestFramework.hpp"
#include "util/StringUtils.hpp"

using redis::globMatch;
using redis::parseInt64;

TEST(ParseInt64) {
    EXPECT_EQ(parseInt64("42").value(), int64_t(42));
    EXPECT_EQ(parseInt64("-7").value(), int64_t(-7));
    EXPECT_FALSE(parseInt64("").has_value());
    EXPECT_FALSE(parseInt64("1.5").has_value());
    EXPECT_FALSE(parseInt64("12abc").has_value());
    EXPECT_FALSE(parseInt64("99999999999999999999").has_value());
}

TEST(GlobMatch) {
    EXPECT_TRUE(globMatch("*", "anything"));
    EXPECT_TRUE(globMatch("user:*", "user:42"));
    EXPECT_FALSE(globMatch("user:*", "session:42"));
    EXPECT_TRUE(globMatch("h?llo", "hello"));
    EXPECT_FALSE(globMatch("h?llo", "hllo"));
    EXPECT_TRUE(globMatch("h[ae]llo", "hallo"));
    EXPECT_FALSE(globMatch("h[ae]llo", "hillo"));
    EXPECT_TRUE(globMatch("h[^e]llo", "hallo"));
    EXPECT_TRUE(globMatch("h[a-c]llo", "hbllo"));
    EXPECT_TRUE(globMatch("a\\*b", "a*b"));
    EXPECT_FALSE(globMatch("a\\*b", "axb"));
    EXPECT_TRUE(globMatch("*a*b*", "xxaxxbxx"));
}
