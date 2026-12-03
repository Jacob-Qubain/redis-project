#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "aof.hpp"
#include "commands.hpp"
#include "resp.hpp"

using Args = std::vector<std::string>;

// ---------- step 1: encode_command ----------

TEST_CASE("encode_command makes the same bytes redis-cli sends") {
    REQUIRE(encode_command({"PING"}) == "*1\r\n$4\r\nPING\r\n");
    REQUIRE(encode_command({"SET", "name", "jacob"}) == "*3\r\n$3\r\nSET\r\n$4\r\nname\r\n$5\r\njacob\r\n");
    REQUIRE(encode_command({"SET", "e", ""}) == "*3\r\n$3\r\nSET\r\n$1\r\ne\r\n$0\r\n\r\n");
}

TEST_CASE("parse_command can read back whatever encode_command wrote") {
    Args args = {"SET", "lines", "a\r\nb c"};
    ParseResult r = parse_command(encode_command(args));
    REQUIRE(r.status == ParseStatus::Complete);
    REQUIRE(r.args == args);
}

// ---------- step 2: PEXPIREAT (in commands.cpp) ----------

TEST_CASE("PEXPIREAT sets an exact time of death") {
    Database db;
    execute(db, {"SET", "k", "v"}, 1000);
    REQUIRE(execute(db, {"PEXPIREAT", "k", "11000"}, 1000) == ":1\r\n");
    REQUIRE(execute(db, {"TTL", "k"}, 1000) == ":10\r\n");
    REQUIRE(execute(db, {"GET", "k"}, 10999) == "$1\r\nv\r\n");
    REQUIRE(execute(db, {"GET", "k"}, 11000) == "$-1\r\n");
}

TEST_CASE("PEXPIREAT on a missing key, a time already passed, and bad input") {
    Database db;
    REQUIRE(execute(db, {"PEXPIREAT", "nope", "5000"}, 1000) == ":0\r\n");

    execute(db, {"SET", "k", "v"}, 9000);
    REQUIRE(execute(db, {"PEXPIREAT", "k", "5000"}, 9000) == ":1\r\n");   // already in the past
    REQUIRE(execute(db, {"GET", "k"}, 9000) == "$-1\r\n");                // so it's gone right away

    execute(db, {"SET", "k", "v"}, 9000);
    REQUIRE(execute(db, {"PEXPIREAT", "k", "later"}, 9000) == "-ERR value is not an integer or out of range\r\n");
    REQUIRE(execute(db, {"PEXPIREAT", "k"}, 9000) == "-ERR wrong number of arguments\r\n");
}

// ---------- step 3: aof_entry ----------

TEST_CASE("read-only commands and errors are not logged") {
    REQUIRE(aof_entry({"PING"}, "+PONG\r\n", 0) == "");
    REQUIRE(aof_entry({"GET", "k"}, "$1\r\nv\r\n", 0) == "");
    REQUIRE(aof_entry({"TTL", "k"}, ":-1\r\n", 0) == "");
    REQUIRE(aof_entry({"FLY"}, "-ERR unknown command\r\n", 0) == "");
    REQUIRE(aof_entry({"SET", "k"}, "-ERR wrong number of arguments\r\n", 0) == "");
}

TEST_CASE("SET is logged as itself") {
    REQUIRE(aof_entry({"SET", "name", "jacob"}, "+OK\r\n", 0) == encode_command({"SET", "name", "jacob"}));
    REQUIRE(aof_entry({"set", "name", "jacob"}, "+OK\r\n", 0) != "");                // lowercase counts too
}

TEST_CASE("DEL is logged only when it deleted something") {
    REQUIRE(aof_entry({"DEL", "k"}, ":1\r\n", 0) == encode_command({"DEL", "k"}));
    REQUIRE(aof_entry({"DEL", "k"}, ":0\r\n", 0) == "");
}

TEST_CASE("expiry is logged as an exact moment, not 'seconds from now'") {
    REQUIRE(aof_entry({"EXPIRE", "k", "10"}, ":1\r\n", 5000) == encode_command({"PEXPIREAT", "k", "15000"}));
    REQUIRE(aof_entry({"EXPIRE", "k", "10"}, ":0\r\n", 5000) == "");               // key didn't exist
    REQUIRE(aof_entry({"PEXPIREAT", "k", "123"}, ":1\r\n", 5000) == encode_command({"PEXPIREAT", "k", "123"}));

    REQUIRE(aof_entry({"SET", "k", "v", "EX", "10"}, "+OK\r\n", 5000) ==
            encode_command({"SET", "k", "v"}) + encode_command({"PEXPIREAT", "k", "15000"}));
    REQUIRE(aof_entry({"set", "k", "v", "ex", "2"}, "+OK\r\n", 0) ==
            encode_command({"SET", "k", "v"}) + encode_command({"PEXPIREAT", "k", "2000"}));
}

// ---------- step 4: aof_replay ----------

// Runs commands on a "before restart" database at time now_ms and returns the log they produce.
static std::string run_and_log(Database& db, const std::vector<Args>& commands, long long now_ms) {
    std::string log;
    for (const Args& args : commands) {
        std::string reply = execute(db, args, now_ms);
        log += aof_entry(args, reply, now_ms);
    }
    return log;
}

TEST_CASE("an empty file replays to an empty database") {
    Database db;
    std::size_t good = 99;
    REQUIRE(aof_replay(db, "", 0, good));
    REQUIRE(good == 0);
    REQUIRE(execute(db, {"GET", "anything"}, 0) == "$-1\r\n");
}

TEST_CASE("replay rebuilds the database after a 'restart'") {
    Database before;
    std::string log = run_and_log(before, {
        {"SET", "name", "jacob"},
        {"SET", "school", "TU"},
        {"SET", "name", "Jacob Qubain"},      // overwrite
        {"SET", "tmp", "x"},
        {"DEL", "tmp"},
        {"DEL", "never-existed"},
        {"GET", "name"},
    }, 1000);

    Database after;                            // a brand-new, empty database: the "restart"
    std::size_t good = 0;
    REQUIRE(aof_replay(after, log, 2000, good));
    REQUIRE(good == log.size());               // the whole file was good
    REQUIRE(execute(after, {"GET", "name"}, 2000) == "$12\r\nJacob Qubain\r\n");
    REQUIRE(execute(after, {"GET", "school"}, 2000) == "$2\r\nTU\r\n");
    REQUIRE(execute(after, {"GET", "tmp"}, 2000) == "$-1\r\n");
}

TEST_CASE("timers survive a restart, and keys that died while the server was down stay dead") {
    Database before;
    std::string log = run_and_log(before, {
        {"SET", "long", "v", "EX", "100"},    // dies at 101000
        {"SET", "short", "v"},
        {"EXPIRE", "short", "5"},             // dies at 6000
        {"SET", "forever", "v"},
    }, 1000);

    Database after;
    std::size_t good = 0;
    REQUIRE(aof_replay(after, log, 51000, good));   // restarted 50 seconds later
    REQUIRE(execute(after, {"TTL", "long"}, 51000) == ":50\r\n");
    REQUIRE(execute(after, {"GET", "short"}, 51000) == "$-1\r\n");
    REQUIRE(execute(after, {"TTL", "forever"}, 51000) == ":-1\r\n");
}

TEST_CASE("a half-written last command (crash mid-write) is ignored") {
    std::string log = encode_command({"SET", "a", "1"}) + encode_command({"SET", "b", "2"});
    std::string cut = log.substr(0, log.size() - 3);
    Database db;
    std::size_t good = 0;
    REQUIRE(aof_replay(db, cut, 0, good));
    REQUIRE(good == encode_command({"SET", "a", "1"}).size());   // only the first command was whole
    REQUIRE(execute(db, {"GET", "a"}, 0) == "$1\r\n1\r\n");
    REQUIRE(execute(db, {"GET", "b"}, 0) == "$-1\r\n");
}

TEST_CASE("a corrupt file is reported") {
    Database db;
    std::size_t good = 0;
    REQUIRE_FALSE(aof_replay(db, "this is not RESP\r\n", 0, good));
    REQUIRE_FALSE(aof_replay(db, encode_command({"SET", "a", "1"}) + "garbage", 0, good));
}

TEST_CASE("after cutting off a broken tail, new writes replay cleanly") {
    // This is the bug: crash mid-write, restart, write more, restart again.
    std::string first = encode_command({"SET", "a", "1"});
    std::string file = first + "*3\r\n$3\r\nSET\r\n$4\r\nhal";     // crashed mid-write

    Database db;
    std::size_t good = 0;
    REQUIRE(aof_replay(db, file, 0, good));
    file = file.substr(0, good);                                    // what main.cpp must do
    file += encode_command({"SET", "b", "2"});                      // the next write after restart

    Database again;
    REQUIRE(aof_replay(again, file, 0, good));
    REQUIRE(execute(again, {"GET", "a"}, 0) == "$1\r\n1\r\n");
    REQUIRE(execute(again, {"GET", "b"}, 0) == "$1\r\n2\r\n");
}
