#pragma once

#include <string>
#include <vector>

#include "hash_table.hpp"

// Week 4, Part B: run one command that the RESP parser already split into words.
//   args[0] is the command name (case-insensitive); the rest are its arguments.
// Returns the RESP-encoded reply, ready to write() to the client:
//   PING           -> encode_simple("PONG")
//   SET key value  -> encode_simple("OK")
//   GET key        -> encode_bulk(value), or encode_null() if missing
//   DEL key        -> encode_integer(1) if it existed, encode_integer(0) if not
//   unknown / empty args  -> encode_error("ERR unknown command")
//   wrong # of args       -> encode_error("ERR wrong number of arguments")
// Once main.cpp uses this, handle_command above can be deleted.
std::string execute(HashTable& db, const std::vector<std::string>& args);
