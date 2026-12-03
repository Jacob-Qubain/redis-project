#include "resp.hpp"
#include <cctype>
#include <cstddef>
#include <string>
#include <vector>


static ParseStatus read_number(const std::string_view buf, std::size_t& pos, long long& out) {
    std::size_t end = buf.find("\r\n", pos);
    if (end == std::string::npos) {
        return  ParseStatus::Incomplete;
    }

    std::string digits(buf.substr(pos, end - pos));

    if (digits.empty()) {
        return ParseStatus::Error;
    }

    for (char c: digits) {
        if (!std::isdigit(c) && c != '-') {
            return ParseStatus::Error;
        }
    }

    out = std::stoll(digits);
    pos = end + 2;
    return ParseStatus::Complete;
}

ParseResult parse_command(const std::string_view buf) {
    if (buf.size() == 0) {
        return {ParseStatus::Incomplete, {}, 0};
    }
    if (buf[0] != '*') {
        return {ParseStatus::Error, {}, 0};
    }
    std::size_t pos = 1;
    long long count;
    ParseStatus s = read_number(buf, pos, count);
    if (s != ParseStatus::Complete) {
        return {s, {}, 0};
    }
    std::vector<std::string> args;
    for (long long i = 0; i < count; i++) {
        if (pos >=buf.size()) {
            return {ParseStatus::Incomplete, {}, 0};
        }
        if (buf[pos] != '$') {
            return {ParseStatus::Error, {}, 0};
        }
        pos++;

        long long len;
        s = read_number(buf, pos, len);
        if (s != ParseStatus::Complete) {
            return{s, {}, 0};
        }
        if (buf.size() < pos + len + 2) {
            return {ParseStatus::Incomplete, {}, 0};
        }
        if (buf[pos + len] != '\r' || buf[pos + len + 1] != '\n') {
            return {ParseStatus::Error, {}, 0};
        }
        args.push_back(std::string(buf.substr(pos, len)));
        pos = pos + len + 2;
    }
    return {ParseStatus::Complete, args, pos};
}

std::string encode_simple(const std::string& s) {
    return "+" + s + "\r\n";
}

std::string encode_error(const std::string& msg) {
    return "-" + msg + "\r\n";
}

std::string encode_integer(long long n) {
    return ":" + std::to_string(n) + "\r\n";
}

std::string encode_bulk(const std::string& s) {
    return "$" + std::to_string(s.size()) + "\r\n" + s + "\r\n";
}

std::string encode_null() {
    return "$-1\r\n";
}

// TODO(week 5, step 1): replace this stub. See resp.hpp.
std::string encode_command(const std::vector<std::string>& args) {
    std::string out = "*" + std::to_string(args.size()) + "\r\n";
    for (const std::string& a : args) {
        out += "$" + std::to_string(a.size()) + "\r\n" + a + "\r\n";
    }
    return out;
}
