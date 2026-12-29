#include <algorithm>
#include <cstdio>
#include <fstream>

#include "TestFramework.hpp"
#include "persistence/Snapshot.hpp"

using namespace redis;

namespace {
const std::string kPath = "test_snapshot.mrdb";
}

TEST(SnapshotRoundTripsEveryType) {
    Database original;
    original.set("str", StringValue("hello\r\n\0world", 13));  // binary-safe
    original.set("list", ListValue{"a", "b", "c"});
    original.set("hash", HashValue{{"name", "arya"}, {"lang", "cpp"}});
    original.set("set", SetValue{"x", "y"});
    ZSetValue zset;
    zset.add("arya", 1.5);
    zset.add("sam", -3);
    original.set("zset", zset);
    original.set("ttl", StringValue("temp"));
    original.setExpiry("ttl", original.now() + 60'000);

    EXPECT_TRUE(snapshot::save(original, kPath));

    Database loaded;
    EXPECT_TRUE(snapshot::load(loaded, kPath));
    EXPECT_EQ(loaded.size(), size_t(6));
    EXPECT_EQ(*loaded.find<ZSetValue>("zset"), zset);
    EXPECT_EQ(*loaded.find<StringValue>("str"), *original.find<StringValue>("str"));
    EXPECT_EQ(*loaded.find<ListValue>("list"), (ListValue{"a", "b", "c"}));
    EXPECT_EQ(loaded.find<HashValue>("hash")->at("name"), std::string("arya"));
    EXPECT_EQ(loaded.find<SetValue>("set")->size(), size_t(2));
    EXPECT_EQ(loaded.expiryOf("ttl"), original.expiryOf("ttl"));
    std::remove(kPath.c_str());
}

TEST(SnapshotSkipsKeysThatExpiredWhileDown) {
    int64_t now = 1000;
    Database original;
    original.setClock([&now] { return now; });
    original.set("short", StringValue("v"));
    original.setExpiry("short", 2000);
    EXPECT_TRUE(snapshot::save(original, kPath));

    Database loaded;
    loaded.setClock([] { return int64_t(5000); });
    EXPECT_TRUE(snapshot::load(loaded, kPath));
    EXPECT_EQ(loaded.size(), size_t(0));
    std::remove(kPath.c_str());
}

TEST(SnapshotRejectsMissingOrCorruptFiles) {
    Database db;
    EXPECT_FALSE(snapshot::load(db, "does-not-exist.mrdb"));

    db.set("k", StringValue("v"));
    EXPECT_TRUE(snapshot::save(db, kPath));

    // Truncate the file to simulate a crash mid-write.
    std::ifstream in(kPath, std::ios::binary);
    std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    in.close();
    std::ofstream(kPath, std::ios::binary | std::ios::trunc)
        .write(bytes.data(), static_cast<std::streamsize>(bytes.size() - 3));

    Database loaded;
    EXPECT_FALSE(snapshot::load(loaded, kPath));
    EXPECT_EQ(loaded.size(), size_t(0));
    std::remove(kPath.c_str());
}
