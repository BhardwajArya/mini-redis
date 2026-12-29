#include "CommandTestHelper.hpp"
#include "TestFramework.hpp"

namespace {

// A second client whose pushed messages are collected for inspection.
struct Listener {
    Listener() {
        state.send = [this](const redis::RespValue& message) { inbox.push_back(message); };
    }
    redis::ClientState state;
    std::vector<redis::RespValue> inbox;
};

redis::RespValue confirmation(const std::string& kind, const std::string& name, int64_t count) {
    return redis::RespValue::array({bulk(kind), bulk(name), integer(count)});
}

}  // namespace

TEST(SubscribeAndPublish) {
    CommandRunner r;
    Listener listener;

    EXPECT_EQ(r.runAs(listener.state, {"SUBSCRIBE", "news", "sports"}).type(),
              redis::RespValue::Type::NoReply);
    EXPECT_EQ(listener.inbox.size(), size_t(2));
    EXPECT_EQ(listener.inbox[0], confirmation("subscribe", "news", 1));
    EXPECT_EQ(listener.inbox[1], confirmation("subscribe", "sports", 2));

    EXPECT_EQ(r.run({"PUBLISH", "news", "hello"}), integer(1));
    EXPECT_EQ(r.run({"PUBLISH", "weather", "rain"}), integer(0));  // nobody listening
    EXPECT_EQ(listener.inbox.size(), size_t(3));
    EXPECT_EQ(listener.inbox[2], bulks({"message", "news", "hello"}));
}

TEST(PatternSubscriptions) {
    CommandRunner r;
    Listener listener;
    r.runAs(listener.state, {"PSUBSCRIBE", "news.*"});
    EXPECT_EQ(listener.inbox[0], confirmation("psubscribe", "news.*", 1));

    EXPECT_EQ(r.run({"PUBLISH", "news.tech", "cpp"}), integer(1));
    EXPECT_EQ(r.run({"PUBLISH", "sports", "goal"}), integer(0));
    EXPECT_EQ(listener.inbox.back(), bulks({"pmessage", "news.*", "news.tech", "cpp"}));
}

TEST(Unsubscribe) {
    CommandRunner r;
    Listener listener;
    r.runAs(listener.state, {"SUBSCRIBE", "a", "b"});
    r.runAs(listener.state, {"UNSUBSCRIBE", "a"});
    EXPECT_EQ(listener.inbox.back(), confirmation("unsubscribe", "a", 1));
    EXPECT_EQ(r.run({"PUBLISH", "a", "x"}), integer(0));

    r.runAs(listener.state, {"UNSUBSCRIBE"});  // no arguments = all channels
    EXPECT_EQ(listener.inbox.back(), confirmation("unsubscribe", "b", 0));
    EXPECT_EQ(r.run({"PUBLISH", "b", "x"}), integer(0));

    // Back to normal mode: regular commands work again.
    EXPECT_EQ(r.runAs(listener.state, {"SET", "k", "v"}), ok());
}

TEST(SubscribedClientsCanOnlyRunPubSubCommands) {
    CommandRunner r;
    r.run({"SUBSCRIBE", "news"});
    EXPECT_TRUE(isError(r.run({"GET", "k"})));
    EXPECT_EQ(r.run({"PING"}), redis::RespValue::simpleString("PONG"));
}

TEST(DisconnectRemovesSubscriptions) {
    CommandRunner r;
    Listener listener;
    r.runAs(listener.state, {"SUBSCRIBE", "news"});
    r.runAs(listener.state, {"PSUBSCRIBE", "*"});
    EXPECT_EQ(r.run({"PUBLISH", "news", "x"}), integer(2));  // channel + pattern
    r.pubsub.removeClient(listener.state);
    EXPECT_EQ(r.run({"PUBLISH", "news", "x"}), integer(0));
}

TEST(PubSubIntrospection) {
    CommandRunner r;
    Listener a, b;
    r.runAs(a.state, {"SUBSCRIBE", "news", "sports"});
    r.runAs(b.state, {"SUBSCRIBE", "news"});
    EXPECT_EQ(r.run({"PUBSUB", "CHANNELS", "n*"}), bulks({"news"}));
    EXPECT_EQ(r.run({"PUBSUB", "NUMSUB", "news", "nope"}),
              redis::RespValue::array({bulk("news"), integer(2), bulk("nope"), integer(0)}));
}
