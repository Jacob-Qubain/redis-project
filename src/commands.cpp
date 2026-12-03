#include "commands.hpp"
#include "resp.hpp"
#include <cctype>
#include <optional>
#include <string>

static void expire_if_needed(Database& db, const std::string& key, long long now_ms) {
    std::optional<std::string> when = db.expires.get(key);
    if (when == std::nullopt) {
        return;
    }
    if (now_ms >= std::stoll(*when)) {
        db.data.erase(key);
        db.expires.erase(key);
    }
}

static bool parse_int(const std::string& s, long long& out) {
    if (s.empty()) {
        return false;
    }
    for (char c : s) {
        if (!std::isdigit(c)) {
            return false;
        }
    }
    out = std::stoll(s);
    return true;
}

std::string execute(Database& db, const std::vector<std::string>& args, long long now_ms) {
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
        if (args.size() != 3 && args.size() != 5) {
            return encode_error("ERR wrong number of arguments");
        }
        std::string key = args[1];
        std::string value = args[2];
        if (args.size() == 3) {
            db.data.set(key, value);
            db.expires.erase(key);
            return encode_simple("OK");
        } else {
            std::string expiration = args[3];
            for (char& c : expiration) {
                c = std::toupper(c);
            }
            if (expiration == "EX") {
                long long secs;
                if (!parse_int(args[4], secs)) {
                    return encode_error("ERR value is not an integer or out of range");
                }
                db.data.set(key, value);
                db.expires.set(key, std::to_string(now_ms + secs * 1000));
                return encode_simple("OK");
            }
            return encode_error("ERR syntax error");
        }
    }
    if (cmd == "GET") {
        if (args.size() != 2) {
            return encode_error("ERR wrong number of arguments");
        }
        std::string key = args[1];
        expire_if_needed(db, key, now_ms);
        std::optional<std::string> value = db.data.get(key);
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
        expire_if_needed(db, key, now_ms);
        if (db.data.get(key)) {
            db.data.erase(key);
            db.expires.erase(key);
            return encode_integer(1);
        }
        return encode_integer(0);
    }
    if (cmd == "EXPIRE") {
        if (args.size() != 3) {
            return encode_error("ERR wrong number of arguments");
        }
        std::string key = args[1];
        long long secs;
        if (!parse_int(args[2], secs)) {
            return encode_error("ERR value is not an integer or out of range");
        }
        expire_if_needed(db, key, now_ms);
        std::optional<std::string> value = db.data.get(key);
        if (value == std::nullopt) {
            return encode_integer(0);
        }
        db.expires.set(key, std::to_string(now_ms + secs * 1000));
        return encode_integer(1);
    }
    if (cmd == "TTL") {
        if (args.size() != 2) {
            return encode_error("ERR wrong number of arguments");
        }
        std::string key = args[1];
        expire_if_needed(db, key, now_ms);
        if (db.data.get(key) == std::nullopt) {
            return encode_integer(-2);
        }
        std::optional<std::string> when = db.expires.get(key);
        if (when == std::nullopt) {
            return encode_integer(-1);
        }
        return encode_integer((std::stoll(*when) - now_ms) / 1000);
    }
    if (cmd == "PEXPIREAT") {
        if (args.size() != 3) {
            return encode_error("ERR wrong number of arguments");
        }
        std::string key = args[1];
        long long at;
        if (!parse_int(args[2], at)) {
            return encode_error("ERR value is not an integer or out of range");
        }
        expire_if_needed(db, key, now_ms);
        std::optional<std::string> value = db.data.get(key);
        if (value == std::nullopt) {
            return encode_integer(0);
        }
        db.expires.set(key, std::to_string(at));
        return encode_integer(1);
    }
    return encode_error("ERR unknown command");
}
