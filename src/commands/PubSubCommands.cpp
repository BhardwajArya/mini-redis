// Publish / subscribe messaging.
//
//   SUBSCRIBE ch [ch ...]       PSUBSCRIBE pattern [pattern ...]
//   UNSUBSCRIBE [ch ...]        PUNSUBSCRIBE [pattern ...]     (no args = all)
//   PUBLISH ch message          PUBSUB CHANNELS [pattern] | NUMSUB [ch ...]
//
// (UN)SUBSCRIBE reply once *per channel*, so those handlers send their replies
// through ctx.client.send() and return RespValue::noReply().

#include "commands/Commands.hpp"
#include "util/StringUtils.hpp"

namespace redis {

namespace {

// Confirmation sent for each (un)subscription: [kind, name, total subscriptions].
void confirm(CommandContext& ctx, const std::string& kind, const std::string& name) {
    ctx.client.send(RespValue::array(
        {RespValue::bulkString(kind), RespValue::bulkString(name),
         RespValue::integer(static_cast<int64_t>(ctx.client.subscriptionCount()))}));
}

RespValue subscribe(CommandContext& ctx, const Args& args) {
    for (const auto& channel : args) {
        ctx.pubsub.subscribe(ctx.client, channel);
        confirm(ctx, "subscribe", channel);
    }
    return RespValue::noReply();
}

RespValue psubscribe(CommandContext& ctx, const Args& args) {
    for (const auto& pattern : args) {
        ctx.pubsub.psubscribe(ctx.client, pattern);
        confirm(ctx, "psubscribe", pattern);
    }
    return RespValue::noReply();
}

// Shared by UNSUBSCRIBE and PUNSUBSCRIBE.
// `current` is the client's channel or pattern set; `remove` does the unsubscribe.
template <typename RemoveFn>
RespValue unsubscribeFrom(CommandContext& ctx, const Args& args,
                          const std::unordered_set<std::string>& current,
                          const std::string& kind, RemoveFn remove) {
    // With no arguments, unsubscribe from everything (copy: `current` shrinks).
    const std::vector<std::string> targets =
        args.empty() ? std::vector<std::string>(current.begin(), current.end()) : args;

    if (targets.empty()) {
        // Nothing to unsubscribe from: Redis still sends one reply, with a nil name.
        ctx.client.send(RespValue::array(
            {RespValue::bulkString(kind), RespValue::null(),
             RespValue::integer(static_cast<int64_t>(ctx.client.subscriptionCount()))}));
        return RespValue::noReply();
    }
    for (const auto& name : targets) {
        remove(name);
        confirm(ctx, kind, name);
    }
    return RespValue::noReply();
}

RespValue unsubscribe(CommandContext& ctx, const Args& args) {
    return unsubscribeFrom(ctx, args, ctx.client.channels, "unsubscribe",
                           [&](const std::string& ch) { ctx.pubsub.unsubscribe(ctx.client, ch); });
}

RespValue punsubscribe(CommandContext& ctx, const Args& args) {
    return unsubscribeFrom(ctx, args, ctx.client.patterns, "punsubscribe",
                           [&](const std::string& p) { ctx.pubsub.punsubscribe(ctx.client, p); });
}

RespValue publish(CommandContext& ctx, const Args& args) {
    return RespValue::integer(static_cast<int64_t>(ctx.pubsub.publish(args[0], args[1])));
}

// PUBSUB CHANNELS [pattern] | PUBSUB NUMSUB [channel ...]
RespValue pubsubInfo(CommandContext& ctx, const Args& args) {
    const std::string subcommand = toUpper(args[0]);

    if (subcommand == "CHANNELS" && args.size() <= 2) {
        return RespValue::bulkStringArray(ctx.pubsub.activeChannels(args.size() == 2 ? args[1] : "*"));
    }
    if (subcommand == "NUMSUB") {
        std::vector<RespValue> reply;
        for (size_t i = 1; i < args.size(); ++i) {
            reply.push_back(RespValue::bulkString(args[i]));
            reply.push_back(RespValue::integer(static_cast<int64_t>(ctx.pubsub.subscriberCount(args[i]))));
        }
        return RespValue::array(std::move(reply));
    }
    return RespValue::error("ERR unknown subcommand or wrong number of arguments for 'PUBSUB'");
}

}  // namespace

void registerPubSubCommands(CommandRegistry& registry) {
    //            name            min  max         handler
    registry.add({"SUBSCRIBE",    1,   kUnlimited, subscribe});
    registry.add({"PSUBSCRIBE",   1,   kUnlimited, psubscribe});
    registry.add({"UNSUBSCRIBE",  0,   kUnlimited, unsubscribe});
    registry.add({"PUNSUBSCRIBE", 0,   kUnlimited, punsubscribe});
    registry.add({"PUBLISH",      2,   2,          publish});
    registry.add({"PUBSUB",       1,   kUnlimited, pubsubInfo});
}

}  // namespace redis
