# mini-redis

A small, readable Redis clone written in modern C++ (C++17), with no dependencies.

It speaks the real Redis wire protocol (RESP), so you can talk to it with
`redis-cli` or any Redis client library. The goal is **clarity over cleverness**:
each part of the server lives in its own small file that you can read top to bottom.

## Features

- **RESP protocol** — incremental parser that handles partial reads and pipelining,
  plus inline commands (so `telnet` / `nc` work too)
- **Single-threaded event loop** built on `poll()` with non-blocking sockets,
  just like Redis: every command is atomic and the store needs no locks
- **Data types** — strings, lists, hashes, sets and sorted sets
- **Transactions** — `MULTI` / `EXEC` / `DISCARD`, atomic thanks to the single thread
- **Pub/Sub** — channels and glob patterns, delivered through the same event loop
- **Key expiry** — lazy (checked on access) and active (cleaned up every 100ms)
- **Persistence** — binary snapshots written atomically; loaded on startup,
  saved on `SAVE`, periodically and on shutdown
- **Tests** — 45+ unit tests using a tiny built-in test framework

## Quick start

```bash
cmake -S . -B build
cmake --build build
./build/mini-redis                 # listens on 127.0.0.1:6379
```

In another terminal:

```bash
redis-cli SET greeting "hello world"
redis-cli GET greeting
redis-cli RPUSH queue job1 job2
redis-cli LRANGE queue 0 -1
```

No `redis-cli`? Inline commands work over plain TCP:

```bash
printf 'PING\r\nSET a 1\r\nINCR a\r\n' | nc localhost 6379
```

### Options

```
--port N             TCP port (default 6379)
--bind ADDRESS       IPv4 address to listen on (default 127.0.0.1)
--snapshot PATH      snapshot file (default dump.mrdb)
--save-interval SEC  autosave period, 0 disables (default 300)
```

### Running the tests

```bash
cmake --build build && (cd build && ctest --output-on-failure)
```

## Supported commands

| Group       | Commands |
|-------------|----------|
| Connection  | `PING` `ECHO` `QUIT` `COMMAND` |
| Keys        | `DEL` `EXISTS` `KEYS` `TYPE` `RENAME` `DBSIZE` `FLUSHDB` `FLUSHALL` `EXPIRE` `PEXPIRE` `TTL` `PTTL` `PERSIST` |
| Strings     | `SET` (with `NX` `XX` `GET` `EX` `PX` `KEEPTTL`) `GET` `GETDEL` `MSET` `MGET` `INCR` `DECR` `INCRBY` `DECRBY` `APPEND` `STRLEN` |
| Lists       | `LPUSH` `RPUSH` `LPOP` `RPOP` `LLEN` `LRANGE` `LINDEX` `LSET` `LREM` |
| Hashes      | `HSET` `HGET` `HMGET` `HDEL` `HEXISTS` `HLEN` `HGETALL` `HKEYS` `HVALS` `HINCRBY` |
| Sets        | `SADD` `SREM` `SISMEMBER` `SCARD` `SMEMBERS` `SINTER` `SUNION` `SDIFF` |
| Sorted sets | `ZADD` (with `NX` `XX` `CH`) `ZREM` `ZINCRBY` `ZSCORE` `ZCARD` `ZRANK` `ZREVRANK` `ZRANGE` `ZREVRANGE` `ZRANGEBYSCORE` `ZCOUNT` |
| Transactions | `MULTI` `EXEC` `DISCARD` |
| Pub/Sub     | `SUBSCRIBE` `UNSUBSCRIBE` `PSUBSCRIBE` `PUNSUBSCRIBE` `PUBLISH` `PUBSUB CHANNELS` `PUBSUB NUMSUB` |
| Persistence | `SAVE` |

## How it works

```
 client ──TCP──▶ Server (poll loop) ──bytes──▶ RespParser ──RespValue──▶ CommandRegistry
                      ▲                                                       │
                      └──────────── reply.serialize() ◀── handler(ctx, args) ─┘
                                                               │
                                                           Database
```

1. **`server/Server`** waits on all sockets with `poll()`. When a client sends
   data it is appended to that client's read buffer.
2. **`resp/RespParser`** pulls complete commands out of the buffer. Anything
   incomplete stays there until the next read.
3. **`commands/CommandRegistry`** looks up the command by name, checks the
   argument count, and calls the handler.
4. Handlers in **`commands/*Commands.cpp`** read and modify the
   **`store/Database`**, and return a `RespValue` reply.
5. The reply is serialized into the client's write buffer and flushed when the
   socket is writable.

**Pub/Sub** is the one place where a command produces output for *other*
clients. Each connection's `ClientState` carries a `send` callback that appends
to that connection's write buffer; `PUBLISH` calls it for every subscriber, and
the event loop flushes those buffers like any other reply.

Between iterations the loop runs housekeeping: removing expired keys and autosaving.

## Project layout

```
src/
├── main.cpp                    flags, startup, shutdown, housekeeping
├── resp/
│   ├── RespValue.*             the RESP value type + serialization
│   └── RespParser.*            incremental parser
├── server/
│   ├── Config.hpp              runtime settings
│   ├── Connection.hpp          per-client buffers
│   └── Server.*                poll()-based event loop
├── store/
│   ├── Database.*              keys → std::variant<string, list, hash, set, zset>, expiry
│   └── SortedSet.*             score-ordered set (hash map + std::set)
├── commands/
│   ├── Command.hpp             handler signature, CommandSpec, common errors
│   ├── ClientState.hpp         per-client state (transaction queue, subscriptions)
│   ├── CommandRegistry.*       name → handler dispatch, MULTI queuing
│   ├── Commands.hpp            registers every command family
│   ├── ConnectionCommands.cpp  PING, ECHO, ...
│   ├── KeyCommands.cpp         DEL, EXPIRE, TTL, ...
│   ├── StringCommands.cpp      GET, SET, INCR, ...
│   ├── ListCommands.cpp        LPUSH, LRANGE, ...
│   ├── HashCommands.cpp        HSET, HGETALL, ...
│   ├── SetCommands.cpp         SADD, SINTER, ...
│   ├── SortedSetCommands.cpp   ZADD, ZRANGE, ...
│   ├── TransactionCommands.cpp MULTI, EXEC, DISCARD
│   ├── PubSubCommands.cpp      SUBSCRIBE, PUBLISH, ...
│   └── PersistenceCommands.cpp SAVE
├── pubsub/
│   └── PubSub.*                channel/pattern → subscribers, message routing
├── persistence/
│   └── Snapshot.*              binary save/load
└── util/
    ├── Range.hpp               negative-index ranges (LRANGE, ZRANGE)
    └── StringUtils.*           number parsing/formatting, glob matching, ...
tests/                          unit tests + a ~70 line test framework
```

## Adding a command

Every command is a plain function plus one line of registration. For example,
`STRLEN` in `src/commands/StringCommands.cpp`:

```cpp
RespValue strlen(CommandContext& ctx, const Args& args) {
    const StringValue* value = ctx.db.find<StringValue>(args[0]);
    return RespValue::integer(value ? static_cast<int64_t>(value->size()) : 0);
}

//            name      min  max  handler
registry.add({"STRLEN", 1,   1,   strlen});
```

`db.find<T>()` returns `nullptr` for a missing key and throws `WrongTypeError`
for a key of another type, which the registry turns into a `WRONGTYPE` reply,
so handlers only deal with the happy path.

## Differences from real Redis

This is a learning project, not a drop-in replacement. Not implemented:
replication, clustering, `WATCH` (optimistic locking), Lua scripting,
multiple databases (`SELECT`), AOF, and `BGSAVE` (saving blocks the loop),
sharded pub/sub and RESP3.

Try pub/sub with two terminals:

```bash
redis-cli SUBSCRIBE chat          # terminal 1: waits for messages
redis-cli PUBLISH chat "hello"    # terminal 2: terminal 1 prints it
```
