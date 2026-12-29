# mini-redis

A small, readable Redis clone written in modern C++ (C++17).

The goal of this project is **clarity over cleverness**: every part of the
server — the wire protocol, the event loop, the data store and the commands —
lives in its own small module that you can read top to bottom.

> Work in progress. See the commit history for each milestone.

## Building

```bash
cmake -S . -B build
cmake --build build
./build/mini-redis
```
