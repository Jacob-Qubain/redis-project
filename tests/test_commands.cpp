#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "commands.hpp"

// execute() takes the words the RESP parser produced plus the current time in
// milliseconds, and returns a RESP-encoded reply.

TEST_CASE("PING replies +PONG") {
    Database db;
    REQUIRE(execute(db, {"PING"}, 0) == "+PONG\r\n");
}

TEST_CASE("SET then GET") {
    Database db;
    REQUIRE(execute(db, {"SET", "name", "jacob"}, 0) == "+OK\r\n");
    REQUIRE(execute(db, {"GET", "name"}, 0) == "$5\r\njacob\r\n");
}

TEST_CASE("GET on a missing key is the null reply") {
    Database db;
    REQUIRE(execute(db, {"GET", "nope"}, 0) == "$-1\r\n");
}

TEST_CASE("DEL reports whether the key existed") {
    Database db;
    execute(db, {"SET", "a", "1"}, 0);
    REQUIRE(execute(db, {"DEL", "a"}, 0) == ":1\r\n");
    REQUIRE(execute(db, {"DEL", "a"}, 0) == ":0\r\n");
    REQUIRE(execute(db, {"GET", "a"}, 0) == "$-1\r\n");
}

TEST_CASE("values are binary-safe: spaces, newlines, even empty") {
    Database db;
    REQUIRE(execute(db, {"SET", "greeting", "hello there world"}, 0) == "+OK\r\n");
    REQUIRE(execute(db, {"GET", "greeting"}, 0) == "$17\r\nhello there world\r\n");

    REQUIRE(execute(db, {"SET", "lines", "a\r\nb"}, 0) == "+OK\r\n");
    REQUIRE(execute(db, {"GET", "lines"}, 0) == "$4\r\na\r\nb\r\n");

    REQUIRE(execute(db, {"SET", "empty", ""}, 0) == "+OK\r\n");
    REQUIRE(execute(db, {"GET", "empty"}, 0) == "$0\r\n\r\n");
}

TEST_CASE("command names are case-insensitive, keys are not") {
    Database db;
    REQUIRE(execute(db, {"set", "Key", "v"}, 0) == "+OK\r\n");
    REQUIRE(execute(db, {"gEt", "Key"}, 0) == "$1\r\nv\r\n");
    REQUIRE(execute(db, {"GET", "key"}, 0) == "$-1\r\n");
}

TEST_CASE("unknown commands are errors") {
    Database db;
    REQUIRE(execute(db, {"FLY", "away"}, 0) == "-ERR unknown command\r\n");
    REQUIRE(execute(db, {}, 0) == "-ERR unknown command\r\n");
}

TEST_CASE("the wrong number of arguments is an error") {
    Database db;
    std::string wrong = "-ERR wrong number of arguments\r\n";
    REQUIRE(execute(db, {"GET"}, 0) == wrong);
    REQUIRE(execute(db, {"GET", "a", "b"}, 0) == wrong);
    REQUIRE(execute(db, {"SET", "onlykey"}, 0) == wrong);
    REQUIRE(execute(db, {"SET", "k", "v", "extra"}, 0) == wrong);
    REQUIRE(execute(db, {"DEL"}, 0) == wrong);
    REQUIRE(execute(db, {"TTL"}, 0) == wrong);
    REQUIRE(execute(db, {"EXPIRE", "k"}, 0) == wrong);
}

// ---------- Week 4, Part C: expiry ----------
// The last argument is "now" in milliseconds. 1000 ms = 1 second.

TEST_CASE("TTL: -2 for a missing key, -1 for a key with no expiry") {
    Database db;
    REQUIRE(execute(db, {"TTL", "nope"}, 1000) == ":-2\r\n");
    execute(db, {"SET", "k", "v"}, 1000);
    REQUIRE(execute(db, {"TTL", "k"}, 1000) == ":-1\r\n");
}

TEST_CASE("EXPIRE sets a countdown that TTL reports in seconds") {
    Database db;
    execute(db, {"SET", "k", "v"}, 1000);
    REQUIRE(execute(db, {"EXPIRE", "k", "10"}, 1000) == ":1\r\n");   // expires at 11000
    REQUIRE(execute(db, {"TTL", "k"}, 1000) == ":10\r\n");
    REQUIRE(execute(db, {"TTL", "k"}, 6000) == ":5\r\n");
    REQUIRE(execute(db, {"GET", "k"}, 6000) == "$1\r\nv\r\n");
}

TEST_CASE("EXPIRE on a missing key returns 0") {
    Database db;
    REQUIRE(execute(db, {"EXPIRE", "nope", "10"}, 1000) == ":0\r\n");
    REQUIRE(execute(db, {"TTL", "nope"}, 1000) == ":-2\r\n");
}

TEST_CASE("an expired key acts like it was never set") {
    Database db;
    execute(db, {"SET", "k", "v"}, 1000);
    execute(db, {"EXPIRE", "k", "10"}, 1000);                        // expires at 11000

    REQUIRE(execute(db, {"GET", "k"}, 10999) == "$1\r\nv\r\n");      // 1 ms before: still here
    REQUIRE(execute(db, {"GET", "k"}, 11001) == "$-1\r\n");          // 1 ms after: gone
    REQUIRE(execute(db, {"TTL", "k"}, 11001) == ":-2\r\n");
    REQUIRE(execute(db, {"DEL", "k"}, 11001) == ":0\r\n");
    REQUIRE(execute(db, {"EXPIRE", "k", "10"}, 11001) == ":0\r\n");
}

TEST_CASE("every command notices expiry on its own, not just GET") {
    Database a;
    execute(a, {"SET", "k", "v"}, 0);
    execute(a, {"EXPIRE", "k", "1"}, 0);
    REQUIRE(execute(a, {"TTL", "k"}, 5000) == ":-2\r\n");

    Database b;
    execute(b, {"SET", "k", "v"}, 0);
    execute(b, {"EXPIRE", "k", "1"}, 0);
    REQUIRE(execute(b, {"DEL", "k"}, 5000) == ":0\r\n");

    Database c;
    execute(c, {"SET", "k", "v"}, 0);
    execute(c, {"EXPIRE", "k", "1"}, 0);
    REQUIRE(execute(c, {"EXPIRE", "k", "100"}, 5000) == ":0\r\n");
    REQUIRE(execute(c, {"GET", "k"}, 5000) == "$-1\r\n");
}

TEST_CASE("SET key value EX seconds") {
    Database db;
    REQUIRE(execute(db, {"SET", "k", "v", "EX", "10"}, 1000) == "+OK\r\n");
    REQUIRE(execute(db, {"TTL", "k"}, 1000) == ":10\r\n");
    REQUIRE(execute(db, {"GET", "k"}, 5000) == "$1\r\nv\r\n");
    REQUIRE(execute(db, {"GET", "k"}, 11001) == "$-1\r\n");

    REQUIRE(execute(db, {"set", "k2", "v", "ex", "3"}, 0) == "+OK\r\n");   // lowercase "ex" works too
    REQUIRE(execute(db, {"TTL", "k2"}, 0) == ":3\r\n");
}

TEST_CASE("a plain SET removes the old expiry") {
    Database db;
    execute(db, {"SET", "k", "v", "EX", "10"}, 1000);
    REQUIRE(execute(db, {"SET", "k", "v2"}, 2000) == "+OK\r\n");
    REQUIRE(execute(db, {"TTL", "k"}, 2000) == ":-1\r\n");
    REQUIRE(execute(db, {"GET", "k"}, 999999) == "$2\r\nv2\r\n");     // long past the old expiry
}

TEST_CASE("a key can be set again after it expired") {
    Database db;
    execute(db, {"SET", "k", "old", "EX", "1"}, 0);
    REQUIRE(execute(db, {"SET", "k", "new"}, 5000) == "+OK\r\n");
    REQUIRE(execute(db, {"GET", "k"}, 5000) == "$3\r\nnew\r\n");
    REQUIRE(execute(db, {"TTL", "k"}, 5000) == ":-1\r\n");
}

TEST_CASE("bad expiry arguments are errors") {
    Database db;
    execute(db, {"SET", "k", "v"}, 0);
    std::string not_int = "-ERR value is not an integer or out of range\r\n";
    REQUIRE(execute(db, {"EXPIRE", "k", "soon"}, 0) == not_int);
    REQUIRE(execute(db, {"EXPIRE", "k", ""}, 0) == not_int);
    REQUIRE(execute(db, {"SET", "k", "v", "EX", "abc"}, 0) == not_int);
    REQUIRE(execute(db, {"SET", "k", "v", "PX", "10"}, 0) == "-ERR syntax error\r\n");
    REQUIRE(execute(db, {"TTL", "k"}, 0) == ":-1\r\n");               // none of those set an expiry
}
