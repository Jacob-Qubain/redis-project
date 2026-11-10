#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "resp.hpp"

using Args = std::vector<std::string>;

// ---------- replies (start here: these are the easy ones) ----------

TEST_CASE("encode simple strings and errors") {
    REQUIRE(encode_simple("OK") == "+OK\r\n");
    REQUIRE(encode_simple("PONG") == "+PONG\r\n");
    REQUIRE(encode_error("ERR unknown command") == "-ERR unknown command\r\n");
}

TEST_CASE("encode integers") {
    REQUIRE(encode_integer(0) == ":0\r\n");
    REQUIRE(encode_integer(1) == ":1\r\n");
    REQUIRE(encode_integer(-2) == ":-2\r\n");
}

TEST_CASE("encode bulk strings and null") {
    REQUIRE(encode_bulk("jacob") == "$5\r\njacob\r\n");
    REQUIRE(encode_bulk("") == "$0\r\n\r\n");
    REQUIRE(encode_bulk("hello world") == "$11\r\nhello world\r\n");
    REQUIRE(encode_null() == "$-1\r\n");
}

// ---------- parsing ----------

TEST_CASE("parse a one-word command") {
    std::string buf = "*1\r\n$4\r\nPING\r\n";
    ParseResult r = parse_command(buf);
    REQUIRE(r.status == ParseStatus::Complete);
    REQUIRE(r.args == Args{"PING"});
    REQUIRE(r.consumed == buf.size());
}

TEST_CASE("parse SET name jacob") {
    std::string buf = "*3\r\n$3\r\nSET\r\n$4\r\nname\r\n$5\r\njacob\r\n";
    ParseResult r = parse_command(buf);
    REQUIRE(r.status == ParseStatus::Complete);
    REQUIRE(r.args == Args{"SET", "name", "jacob"});
    REQUIRE(r.consumed == buf.size());
}

TEST_CASE("bulk strings can hold spaces, \\r\\n, and nothing at all") {
    // "hi\r\nyou" is 7 bytes. Week 2's line framing would have cut it in half.
    std::string buf = "*3\r\n$3\r\nSET\r\n$7\r\nhi\r\nyou\r\n$0\r\n\r\n";
    ParseResult r = parse_command(buf);
    REQUIRE(r.status == ParseStatus::Complete);
    REQUIRE(r.args == Args{"SET", "hi\r\nyou", ""});
    REQUIRE(r.consumed == buf.size());
}

TEST_CASE("every partial command is Incomplete, never Error") {
    // TCP can split a command anywhere, so try every possible cut.
    std::string full = "*3\r\n$3\r\nSET\r\n$4\r\nname\r\n$5\r\njacob\r\n";
    for (std::size_t len = 0; len < full.size(); ++len) {
        ParseResult r = parse_command(full.substr(0, len));
        INFO("buffer was the first " << len << " bytes");
        REQUIRE(r.status == ParseStatus::Incomplete);
    }
}

TEST_CASE("only the first of two back-to-back commands is consumed") {
    std::string first = "*1\r\n$4\r\nPING\r\n";
    std::string second = "*2\r\n$3\r\nGET\r\n$1\r\nk\r\n";
    ParseResult r = parse_command(first + second);
    REQUIRE(r.status == ParseStatus::Complete);
    REQUIRE(r.args == Args{"PING"});
    REQUIRE(r.consumed == first.size());

    ParseResult r2 = parse_command((first + second).substr(r.consumed));
    REQUIRE(r2.status == ParseStatus::Complete);
    REQUIRE(r2.args == Args{"GET", "k"});
}

TEST_CASE("malformed input is an Error") {
    REQUIRE(parse_command("*x\r\n").status == ParseStatus::Error);              // count isn't a number
    REQUIRE(parse_command("*1\r\n+PING\r\n").status == ParseStatus::Error);     // item isn't a $bulk string
    REQUIRE(parse_command("*1\r\n$4\r\nPINGXX").status == ParseStatus::Error);  // no \r\n after 4 bytes
}
