#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "commands.hpp"

// Week 4, Part B: execute() takes the words the RESP parser produced
// and returns a RESP-encoded reply.

TEST_CASE("PING replies +PONG") {
    HashTable db;
    REQUIRE(execute(db, {"PING"}) == "+PONG\r\n");
}

TEST_CASE("SET then GET") {
    HashTable db;
    REQUIRE(execute(db, {"SET", "name", "jacob"}) == "+OK\r\n");
    REQUIRE(execute(db, {"GET", "name"}) == "$5\r\njacob\r\n");
}

TEST_CASE("GET on a missing key is the null reply") {
    HashTable db;
    REQUIRE(execute(db, {"GET", "nope"}) == "$-1\r\n");
}

TEST_CASE("DEL reports whether the key existed") {
    HashTable db;
    execute(db, {"SET", "a", "1"});
    REQUIRE(execute(db, {"DEL", "a"}) == ":1\r\n");
    REQUIRE(execute(db, {"DEL", "a"}) == ":0\r\n");
    REQUIRE(execute(db, {"GET", "a"}) == "$-1\r\n");
}

TEST_CASE("values are binary-safe: spaces, newlines, even empty") {
    HashTable db;
    REQUIRE(execute(db, {"SET", "greeting", "hello there world"}) == "+OK\r\n");
    REQUIRE(execute(db, {"GET", "greeting"}) == "$17\r\nhello there world\r\n");

    REQUIRE(execute(db, {"SET", "lines", "a\r\nb"}) == "+OK\r\n");
    REQUIRE(execute(db, {"GET", "lines"}) == "$4\r\na\r\nb\r\n");

    REQUIRE(execute(db, {"SET", "empty", ""}) == "+OK\r\n");
    REQUIRE(execute(db, {"GET", "empty"}) == "$0\r\n\r\n");
}

TEST_CASE("command names are case-insensitive, keys are not") {
    HashTable db;
    REQUIRE(execute(db, {"set", "Key", "v"}) == "+OK\r\n");
    REQUIRE(execute(db, {"gEt", "Key"}) == "$1\r\nv\r\n");
    REQUIRE(execute(db, {"GET", "key"}) == "$-1\r\n");
}

TEST_CASE("unknown commands are errors") {
    HashTable db;
    REQUIRE(execute(db, {"FLY", "away"}) == "-ERR unknown command\r\n");
    REQUIRE(execute(db, {}) == "-ERR unknown command\r\n");
}

TEST_CASE("the wrong number of arguments is an error") {
    HashTable db;
    std::string wrong = "-ERR wrong number of arguments\r\n";
    REQUIRE(execute(db, {"GET"}) == wrong);
    REQUIRE(execute(db, {"GET", "a", "b"}) == wrong);
    REQUIRE(execute(db, {"SET", "onlykey"}) == wrong);
    REQUIRE(execute(db, {"SET", "k", "v", "extra"}) == wrong);
    REQUIRE(execute(db, {"DEL"}) == wrong);
}
