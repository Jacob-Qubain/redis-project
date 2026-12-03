#pragma once

#include <string>
#include <vector>

#include "hash_table.hpp"

// Everything the server stores. Real Redis is built the same way: one table for
// the data, and a second table that only holds the keys that have an expiry.
struct Database {
    HashTable data;      // key -> value
    HashTable expires;   // key -> the time it expires, in milliseconds, saved as text ("11000")
};

// Run one command that the RESP parser already split into words.
//   args[0] is the command name (case-insensitive); the rest are its arguments.
//   now_ms is the current time in milliseconds. The server passes the real clock;
//   the tests pass made-up numbers so they can "travel forward" without sleeping.
// Returns the RESP-encoded reply, ready to write() to the client:
//   PING                    -> encode_simple("PONG")
//   SET key value           -> encode_simple("OK")   (also removes any old expiry on key)
//   SET key value EX secs   -> encode_simple("OK")   (key expires secs seconds from now)
//   GET key                 -> encode_bulk(value), or encode_null() if missing
//   DEL key                 -> encode_integer(1) if it existed, encode_integer(0) if not
//   EXPIRE key secs         -> encode_integer(1) if the key exists, encode_integer(0) if not
//   PEXPIREAT key ms        -> like EXPIRE, but ms is the exact moment it dies (milliseconds
//                              since 1970), not "seconds from now". The append-only file uses it.
//                              encode_integer(1) if the key exists, encode_integer(0) if not
//   TTL key                 -> seconds left; encode_integer(-1) if the key has no expiry,
//                              encode_integer(-2) if the key doesn't exist
// An expired key behaves exactly like a key that was never set, for every command.
// Errors:
//   unknown / empty args        -> encode_error("ERR unknown command")
//   wrong # of args             -> encode_error("ERR wrong number of arguments")
//   SET's 4th word isn't EX     -> encode_error("ERR syntax error")
//   secs isn't a whole number   -> encode_error("ERR value is not an integer or out of range")
std::string execute(Database& db, const std::vector<std::string>& args, long long now_ms);
