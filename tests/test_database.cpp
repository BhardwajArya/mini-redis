#include "TestFramework.hpp"
#include "store/Database.hpp"

using namespace redis;

TEST(DatabaseSetGetErase) {
    Database db;
    db.set("k", StringValue("v"));
    EXPECT_EQ(*db.find<StringValue>("k"), std::string("v"));
    EXPECT_TRUE(db.erase("k"));
    EXPECT_TRUE(db.find<StringValue>("k") == nullptr);
    EXPECT_FALSE(db.erase("k"));
}

TEST(DatabaseWrongTypeThrows) {
    Database db;
    db.set("k", StringValue("v"));
    bool threw = false;
    try {
        db.find<ListValue>("k");
    } catch (const WrongTypeError&) {
        threw = true;
    }
    EXPECT_TRUE(threw);
}

TEST(DatabaseLazyAndActiveExpiry) {
    Database db;
    int64_t now = 1000;
    db.setClock([&now] { return now; });

    db.set("lazy", StringValue("1"));
    db.set("active", StringValue("2"));
    db.set("forever", StringValue("3"));
    db.setExpiry("lazy", 1500);
    db.setExpiry("active", 1500);

    now = 2000;
    EXPECT_FALSE(db.exists("lazy"));         // removed on access
    EXPECT_EQ(db.removeExpiredKeys(), size_t(1));  // "active" removed in background
    EXPECT_EQ(db.size(), size_t(1));
    EXPECT_TRUE(db.exists("forever"));
}

TEST(DatabaseSetClearsExpiry) {
    Database db;
    db.set("k", StringValue("v"));
    db.setExpiry("k", db.now() + 10'000);
    db.set("k", StringValue("w"));
    EXPECT_FALSE(db.expiryOf("k").has_value());
}

TEST(DatabaseRenameKeepsExpiry) {
    Database db;
    db.set("a", StringValue("v"));
    db.setExpiry("a", db.now() + 10'000);
    EXPECT_TRUE(db.rename("a", "b"));
    EXPECT_FALSE(db.exists("a"));
    EXPECT_TRUE(db.expiryOf("b").has_value());
}
