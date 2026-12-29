#include "CommandTestHelper.hpp"
#include "TestFramework.hpp"

namespace {
redis::RespValue queued() { return redis::RespValue::simpleString("QUEUED"); }
}

TEST(MultiExecRunsQueuedCommandsInOrder) {
    CommandRunner r;
    EXPECT_EQ(r.run({"MULTI"}), ok());
    EXPECT_EQ(r.run({"SET", "balance", "100"}), queued());
    EXPECT_EQ(r.run({"DECRBY", "balance", "30"}), queued());
    EXPECT_EQ(r.run({"GET", "balance"}), queued());
    EXPECT_FALSE(r.db.exists("balance"));  // nothing has run yet

    EXPECT_EQ(r.run({"EXEC"}), redis::RespValue::array({ok(), integer(70), bulk("70")}));
    EXPECT_EQ(r.run({"GET", "balance"}), bulk("70"));  // back to normal mode
}

TEST(DiscardDropsTheQueue) {
    CommandRunner r;
    r.run({"MULTI"});
    r.run({"SET", "k", "v"});
    EXPECT_EQ(r.run({"DISCARD"}), ok());
    EXPECT_FALSE(r.db.exists("k"));
    EXPECT_TRUE(isError(r.run({"EXEC"})));
    EXPECT_TRUE(isError(r.run({"DISCARD"})));
}

TEST(InvalidCommandAbortsTheTransaction) {
    CommandRunner r;
    r.run({"MULTI"});
    r.run({"SET", "k", "v"});
    EXPECT_TRUE(isError(r.run({"NOSUCHCOMMAND"})));
    EXPECT_TRUE(isError(r.run({"GET"})));  // wrong argument count
    const auto reply = r.run({"EXEC"});
    EXPECT_TRUE(isError(reply));
    EXPECT_EQ(reply.text().substr(0, 9), std::string("EXECABORT"));
    EXPECT_FALSE(r.db.exists("k"));
}

TEST(RuntimeErrorsDoNotStopOtherCommands) {
    CommandRunner r;
    r.run({"SET", "text", "hello"});
    r.run({"MULTI"});
    r.run({"INCR", "text"});  // valid syntax, fails when run
    r.run({"SET", "after", "yes"});
    const auto replies = r.run({"EXEC"});
    EXPECT_EQ(replies.items().size(), size_t(2));
    EXPECT_TRUE(isError(replies.items()[0]));
    EXPECT_EQ(replies.items()[1], ok());
    EXPECT_EQ(r.run({"GET", "after"}), bulk("yes"));
}

TEST(MultiCannotBeNested) {
    CommandRunner r;
    r.run({"MULTI"});
    EXPECT_TRUE(isError(r.run({"MULTI"})));
    EXPECT_EQ(r.run({"EXEC"}), redis::RespValue::array({}));
}
