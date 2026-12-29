// MULTI / EXEC / DISCARD.
//
//   MULTI         start queuing: following commands reply +QUEUED
//   EXEC          run every queued command, reply with an array of their replies
//   DISCARD       throw the queue away
//
// The server runs one command at a time on one thread, so nothing from other
// clients can run in the middle of EXEC: the transaction is atomic for free.
// The queuing itself happens in CommandRegistry::execute().

#include "commands/Commands.hpp"

namespace redis {

namespace {

RespValue multi(CommandContext& ctx, const Args&) {
    auto& transaction = ctx.client.transaction;
    if (transaction.active) {
        return RespValue::error("ERR MULTI calls can not be nested");
    }
    transaction = ClientState::Transaction{};
    transaction.active = true;
    return RespValue::ok();
}

RespValue discard(CommandContext& ctx, const Args&) {
    auto& transaction = ctx.client.transaction;
    if (!transaction.active) {
        return RespValue::error("ERR DISCARD without MULTI");
    }
    transaction = ClientState::Transaction{};
    return RespValue::ok();
}

RespValue exec(const CommandRegistry& registry, CommandContext& ctx) {
    auto& transaction = ctx.client.transaction;
    if (!transaction.active) {
        return RespValue::error("ERR EXEC without MULTI");
    }

    // Take the queue and leave transaction mode *before* running anything,
    // so the queued commands execute normally instead of being queued again.
    ClientState::Transaction finished = std::move(transaction);
    transaction = ClientState::Transaction{};

    if (finished.hasErrors) {
        return RespValue::error("EXECABORT Transaction discarded because of previous errors.");
    }

    // A failing command does not stop the others: each reply (or error) is
    // returned in order, exactly like Redis. There is no rollback.
    std::vector<RespValue> replies;
    for (const RespValue& command : finished.queuedCommands) {
        RespValue reply = registry.execute(ctx, command);
        // (P)SUBSCRIBE already sent its replies directly; there is nothing to add.
        if (reply.type() != RespValue::Type::NoReply) {
            replies.push_back(std::move(reply));
        }
    }
    return RespValue::array(std::move(replies));
}

}  // namespace

void registerTransactionCommands(CommandRegistry& registry) {
    registry.add({"MULTI", 0, 0, multi});
    registry.add({"DISCARD", 0, 0, discard});
    // EXEC needs the registry to run the queued commands, so it captures it.
    registry.add({"EXEC", 0, 0, [&registry](CommandContext& ctx, const Args&) {
                      return exec(registry, ctx);
                  }});
}

}  // namespace redis
