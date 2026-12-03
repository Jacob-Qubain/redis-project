#include "aof.hpp"
#include "resp.hpp"
#include <cctype>
#include <string>

// TODO(week 5, steps 3-4): replace each stub. See aof.hpp and LEARNING.md "Week 5".

std::string aof_entry(const std::vector<std::string>& args, const std::string& reply, long long now_ms) {
    if (reply.empty() || reply[0] == '-') {
        return "";
    }
    std::string cmd = args[0];
    for (char& c : cmd) {
        c = std::toupper(c);
    }
    if (cmd == "SET") {
        std::string out = encode_command({"SET", args[1], args[2]});
        if (args.size() == 5) {
            out += encode_command({"PEXPIREAT", args[1], std::to_string(now_ms + std::stoll(args[4]) * 1000)});
        }

        return out;
    }
    if (reply != ":1\r\n") return "";

    if (cmd == "DEL") {
        return encode_command({"DEL", args[1]});
    }
    if (cmd == "EXPIRE") {
        return encode_command({"PEXPIREAT", args[1], std::to_string(now_ms + std::stoll(args[2]) * 1000)});
    }
    if (cmd == "PEXPIREAT") {
        return encode_command(args);
    }
    return "";
}

bool aof_replay(Database& db, const std::string& contents, long long now_ms, std::size_t& good_bytes) {
    std::size_t pos = 0;
    while (pos < contents.size()) {
        ParseResult r = parse_command(std::string_view(contents).substr(pos));
        if (r.status == ParseStatus::Incomplete) {
            good_bytes = pos;
            return true;
        }
        if (r.status == ParseStatus::Error) {
            return false;
        }
        execute(db, r.args, now_ms);
        pos += r.consumed;
    }
    good_bytes = pos;
    return true;
}
