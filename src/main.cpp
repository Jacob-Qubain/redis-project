#include <cstddef>
#include <cstdio>
#include <cstring>
#include <netinet/in.h>
#include <sys/poll.h>
#include <sys/socket.h>
#include <unistd.h>
#include <iostream>
#include <string>
#include <vector>
#include <poll.h>
#include <unordered_map>
#include <chrono>
#include "commands.hpp"
#include "hash_table.hpp"
#include "resp.hpp"
#include <fstream>
#include <sstream>
#include "aof.hpp"
#include <filesystem>


static long long now_ms() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
}

int main() {
    int server_fd = socket(AF_INET, SOCK_STREAM, 0);

    if (server_fd == -1) {
        perror("socket");

        return 1;
    }

    int yes = 1;
    setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));

    sockaddr_in addr;
    std::memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(6380);

    if (bind(server_fd, (sockaddr*)&addr, sizeof(addr)) == -1) {
        perror("bind");
        return 1;
    }
    if (listen(server_fd, 16) == -1) {
        perror("listen");
        return 1;
    }

    std::cout << "mini-redis listening on port 6380" << std::endl;

    Database db;
    {
        std::ifstream in("appendonly.aof", std::ios::binary);
        std::stringstream whole;
        whole << in.rdbuf();        // read the entire file into memory
        std::size_t good = 0;
        if (!aof_replay(db, whole.str(), now_ms(), good)) {
            std::cerr << "appendonly.aof is corrupt" << std::endl;
            return 1;
        }
        if (good < whole.str().size()) {
            std::filesystem::resize_file("appendonly.aof", good); //cutt off broken tail
        }
    }
    std::ofstream aof("appendonly.aof", std::ios::binary | std::ios::app);   // app = append, don't wipe it
    std::vector<pollfd> fds;
    fds.push_back({server_fd, POLLIN, 0});
    std::unordered_map<int, std::string> pending;   // client fd -> that client's buffer
    char buf[1024];

    while (true) {
        if (poll(fds.data(), fds.size(), -1) == -1) {
            perror("poll");
            return 1;
        }

        if (fds[0].revents & POLLIN) {
            int client_fd = accept(server_fd, nullptr, nullptr);
            if (client_fd != -1) {
                fds.push_back({client_fd, POLLIN, 0});
            }
        }

        for (std::size_t i = 1; i < fds.size(); ) {
            if (!(fds[i].revents & (POLLIN | POLLHUP | POLLERR))) {
                ++i;          // this client has nothing, move on
                continue;
            }

            int fd = fds[i].fd;
            ssize_t n = read(fd, buf, sizeof(buf));   // read ONCE, no inner loop

            if (n <= 0) {
                close(fd);
                pending.erase(fd);
                fds[i] = fds.back();
                fds.pop_back();
                continue;
            }

            pending[fd].append(buf, n);

            bool bad = false;
            while (true) {
                ParseResult r = parse_command(pending[fd]);
                if (r.status == ParseStatus::Incomplete) {
                    break;
                }
                if (r.status == ParseStatus::Error) {
                    bad = true;
                    break;
                }
                pending[fd].erase(0, r.consumed);

                long long now = now_ms();
                std::string reply = execute(db, r.args, now);
                std::string entry = aof_entry(r.args, reply, now);
                if (!entry.empty()) {
                    aof << entry;
                    aof.flush();
                }
                write(fd, reply.data(), reply.size());
            }

            if (bad) {
                close(fd);
                pending.erase(fd);
                fds[i] = fds.back();
                fds.pop_back();
                continue;
            }
            ++i;
        }
    }
}
