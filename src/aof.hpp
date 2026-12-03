#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "commands.hpp"

// Week 5: the append-only file (AOF). Every command that CHANGES data is appended to a file
// on disk. When the server restarts, it reads the file and runs every command again, which
// rebuilds the database exactly as it was. Real Redis calls this "appendonly.aof".

// What to append to the file after execute() ran args and returned reply.
// Returns the bytes to append (RESP, made with encode_command), or "" if nothing changed.
//   the reply is an error (starts with '-')  -> ""   (failed commands changed nothing)
//   PING, GET, TTL, unknown commands         -> ""   (read-only)
//   SET key value                            -> SET key value
//   SET key value EX secs                    -> SET key value, then PEXPIREAT key (now_ms + secs*1000)
//   DEL key                                  -> DEL key, but only if the reply was :1 (it deleted something)
//   EXPIRE key secs                          -> PEXPIREAT key (now_ms + secs*1000), only if the reply was :1
//   PEXPIREAT key ms                         -> PEXPIREAT key ms, only if the reply was :1
// Expiry is rewritten as an exact moment because "10 seconds from now" would mean a
// different time when the file is replayed after a restart.
std::string aof_entry(const std::vector<std::string>& args, const std::string& reply, long long now_ms);

// Run every command in contents (the whole file) against db, oldest first.
// If the file ends partway through a command (the server crashed mid-write), ignore that
// last piece and return true. If the bytes aren't valid RESP, return false.
// good_bytes is set to how many bytes, from the start, held complete commands. When that is
// less than the file's size, the caller must cut the file down to good_bytes before appending
// anything, or the new commands get glued onto the broken piece and the NEXT restart fails.
bool aof_replay(Database& db, const std::string& contents, long long now_ms, std::size_t& good_bytes);
