#pragma once

#include <string>

#include "store/Database.hpp"

namespace redis {

// Saves / loads the whole database to a single binary file.
//
// File layout (all integers are little-endian):
//
//   "MINIREDIS" + version byte                      header
//   repeated records:
//     u8   type        0=string 1=list 2=hash 3=set 4=zset
//     u8   hasExpiry   0 or 1
//     i64  expiresAt   (only if hasExpiry) Unix time in milliseconds
//     str  key
//     ...  value       string: str
//                      list/set: u64 count, then `count` strs
//                      hash: u64 count, then `count` (field str, value str) pairs
//                      zset: u64 count, then `count` (member str, f64 score) pairs
//   u8   0xFF                                        end-of-file marker
//
// where "str" means a u64 length followed by that many raw bytes.
namespace snapshot {

// Writes to `path + ".tmp"` and then renames it over `path`, so a crash in the
// middle of saving never leaves a half-written snapshot behind.
// Returns false (and leaves the old file untouched) on failure.
bool save(Database& db, const std::string& path);

// Replaces the contents of `db` with the snapshot at `path`.
// Returns false if the file is missing or corrupt (db is left empty if corrupt).
bool load(Database& db, const std::string& path);

}  // namespace snapshot
}  // namespace redis
