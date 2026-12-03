#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

//
// A client sends every command as an ARRAY of BULK STRINGS. "SET name jacob" arrives as:
//   *3\r\n          <- array of 3 items
//   $3\r\nSET\r\n   <- bulk string, 3 bytes long, then the bytes, then \r\n
//   $4\r\nname\r\n
//   $5\r\njacob\r\n
//
// Because every string says its length up front, a value can contain spaces,
// newlines, anything. That is the big upgrade over week 2's "one line = one command".

enum class ParseStatus {
    Complete,     // one full command was at the front of the buffer
    Incomplete,   // need more bytes from read(); try again later
    Error         // the bytes are not valid RESP
};

struct ParseResult {
    ParseStatus status;
    std::vector<std::string> args;   // e.g. {"SET", "name", "jacob"} when Complete
    std::size_t consumed = 0;        // how many bytes that command used (erase these from the buffer)
};

// Try to parse ONE command from the front of buf. Does not modify buf.
ParseResult parse_command(const std::string_view buf);

// Replies. Each returns the complete bytes to write() back, including the final \r\n.
std::string encode_simple(const std::string& s);    // "OK"     -> "+OK\r\n"
std::string encode_error(const std::string& msg);   // "ERR x"  -> "-ERR x\r\n"
std::string encode_integer(long long n);            // 1        -> ":1\r\n"
std::string encode_bulk(const std::string& s);      // "jacob"  -> "$5\r\njacob\r\n"
std::string encode_null();                          //          -> "$-1\r\n"  (a missing key)

// Week 5: encode a whole command the way a client sends it (an array of bulk strings).
//   {"SET", "name", "jacob"} -> "*3\r\n$3\r\nSET\r\n$4\r\nname\r\n$5\r\njacob\r\n"
// The append-only file stores commands in exactly this format, so parse_command can read it back.
std::string encode_command(const std::vector<std::string>& args);
