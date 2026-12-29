#include "CommandTestHelper.hpp"
#include "TestFramework.hpp"
#include "store/SortedSet.hpp"
#include "util/StringUtils.hpp"

using redis::SortedSet;

TEST(FormatAndParseDouble) {
    EXPECT_EQ(redis::formatDouble(3), std::string("3"));
    EXPECT_EQ(redis::formatDouble(110), std::string("110"));
    EXPECT_EQ(redis::formatDouble(-0.0), std::string("0"));
    EXPECT_EQ(redis::formatDouble(0.000125), std::string("0.000125"));
    EXPECT_EQ(redis::formatDouble(1.1), std::string("1.1"));
    EXPECT_EQ(redis::formatDouble(-0.5), std::string("-0.5"));
    EXPECT_EQ(redis::formatDouble(1.0 / 0.0), std::string("inf"));
    EXPECT_EQ(redis::parseDouble("-inf").value(), -1.0 / 0.0);
    EXPECT_EQ(redis::parseDouble("2.5").value(), 2.5);
    EXPECT_FALSE(redis::parseDouble("abc").has_value());
    EXPECT_FALSE(redis::parseDouble("nan").has_value());
    EXPECT_FALSE(redis::parseDouble("").has_value());
}

TEST(SortedSetOrdersByScoreThenMember) {
    SortedSet zset;
    EXPECT_TRUE(zset.add("bob", 2));
    EXPECT_TRUE(zset.add("alice", 2));
    EXPECT_TRUE(zset.add("carol", 1));
    EXPECT_FALSE(zset.add("carol", 3));  // update, not new
    EXPECT_EQ(zset.rangeByRank(0, 2),
              (std::vector<SortedSet::Entry>{{"alice", 2}, {"bob", 2}, {"carol", 3}}));
    EXPECT_EQ(zset.rank("carol").value(), size_t(2));
    EXPECT_TRUE(zset.remove("alice"));
    EXPECT_FALSE(zset.rank("alice").has_value());
}

TEST(ZAddAndLookups) {
    CommandRunner r;
    EXPECT_EQ(r.run({"ZADD", "board", "100", "arya", "80", "sam", "95", "lee"}), integer(3));
    EXPECT_EQ(r.run({"ZADD", "board", "110", "arya"}), integer(0));
    EXPECT_EQ(r.run({"ZADD", "board", "CH", "120", "arya"}), integer(1));
    EXPECT_EQ(r.run({"ZADD", "board", "NX", "1", "arya", "1", "new"}), integer(1));
    EXPECT_EQ(r.run({"ZADD", "board", "XX", "5", "ghost"}), integer(0));
    EXPECT_EQ(r.run({"ZSCORE", "board", "arya"}), bulk("120"));
    EXPECT_EQ(r.run({"ZSCORE", "board", "ghost"}), nil());
    EXPECT_EQ(r.run({"ZCARD", "board"}), integer(4));
    EXPECT_EQ(r.run({"ZRANK", "board", "new"}), integer(0));
    EXPECT_EQ(r.run({"ZREVRANK", "board", "arya"}), integer(0));
    EXPECT_EQ(r.run({"ZINCRBY", "board", "0.5", "sam"}), bulk("80.5"));
    EXPECT_TRUE(isError(r.run({"ZADD", "board", "notanumber", "x"})));
    EXPECT_TRUE(isError(r.run({"ZADD", "board", "1"})));
    EXPECT_EQ(r.run({"TYPE", "board"}), redis::RespValue::simpleString("zset"));
}

TEST(ZRangeCommands) {
    CommandRunner r;
    r.run({"ZADD", "z", "1", "a", "2", "b", "3", "c", "4", "d"});
    EXPECT_EQ(r.run({"ZRANGE", "z", "0", "-1"}), bulks({"a", "b", "c", "d"}));
    EXPECT_EQ(r.run({"ZRANGE", "z", "1", "2", "WITHSCORES"}), bulks({"b", "2", "c", "3"}));
    EXPECT_EQ(r.run({"ZREVRANGE", "z", "0", "1"}), bulks({"d", "c"}));
    EXPECT_EQ(r.run({"ZRANGE", "z", "10", "20"}), bulks({}));
    EXPECT_EQ(r.run({"ZRANGEBYSCORE", "z", "2", "3"}), bulks({"b", "c"}));
    EXPECT_EQ(r.run({"ZRANGEBYSCORE", "z", "(2", "+inf"}), bulks({"c", "d"}));
    EXPECT_EQ(r.run({"ZRANGEBYSCORE", "z", "-inf", "(2"}), bulks({"a"}));
    EXPECT_EQ(r.run({"ZCOUNT", "z", "-inf", "+inf"}), integer(4));
    EXPECT_EQ(r.run({"ZREM", "z", "a", "b", "c", "d"}), integer(4));
    EXPECT_EQ(r.run({"EXISTS", "z"}), integer(0));
}
