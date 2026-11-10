#include "commands.hpp"
#include "resp.hpp"
#include <cctype>
#include <optional>
#include <string>


// TODO(week 4, Part B): replace this stub. See commands.hpp for the reply table.
std::string execute(HashTable& db, const std::vector<std::string>& args) {
    if (args.empty()) {
        return encode_error("ERR unknown command");
    }

    std::string cmd = args[0];

    for (char& c : cmd) {
        c = std::toupper(c);
    }

    if (cmd == "PING") {
        return encode_simple("PONG");
    }
    if (cmd == "SET") {
        if (args.size() != 3) {
            return encode_error("ERR wrong number of arguments");
        }
        std::string key = args[1];
        std::string value = args[2];
        db.set(key, value);
        return encode_simple("OK");
    }
    if (cmd == "GET") {
        if (args.size() != 2) {
            return encode_error("ERR wrong number of arguments");
        }
        std::string key = args[1];
        std::optional<std::string> value = db.get(key);
        if (value == std::nullopt) {
            return encode_null();
        }
        return encode_bulk(*value);
    }
    if (cmd == "DEL") {
        if (args.size() != 2) {
            return encode_error("ERR wrong number of arguments");
        }

        std::string key = args[1];
        if (db.get(key)) {
            db.erase(key);
            return encode_integer(1);
        }
        return encode_integer(0);
    }
    return encode_error("ERR unknown command");
}
