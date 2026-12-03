# mini-redis

![CI](https://github.com/Jacob-Qubain/redis-project/actions/workflows/ci.yml/badge.svg)

A Redis-compatible key-value database server, built from scratch in C++20 to learn systems programming: manual memory management, sockets, an event loop, a wire protocol, persistence, and performance work.

The **real `redis-cli` and `redis-benchmark` connect to it unmodified**, and with 50 concurrent clients it keeps pace with real Redis on the same machine.

```
$ redis-cli -p 6380
127.0.0.1:6380> SET name jacob EX 60
OK
127.0.0.1:6380> GET name
"jacob"
127.0.0.1:6380> TTL name
(integer) 58
```

## Features
- **Commands:** `PING`, `GET`, `SET` (with `EX seconds`), `DEL`, `EXPIRE`, `PEXPIREAT`, `TTL`
- **RESP protocol:** the same wire format real Redis clients speak; binary-safe values (spaces, newlines, empty strings)
- **Single-threaded event loop** with `poll()`: many clients at once, no threads, no locks
- **Key expiry** (lazy, like Redis)
- **Append-only-file persistence:** data and timers survive restarts, and the server recovers from a crash mid-write
- **Hand-written hash table** (no `std::unordered_map`) with manual memory management
- **46 unit tests**, plus CI running AddressSanitizer and UndefinedBehaviorSanitizer on every push

## Architecture
```
   redis-cli / redis-benchmark / any Redis client
                      │  TCP, port 6380
                      ▼
 ┌───────────────────────────────────────────────────────────┐
 │ main.cpp: event loop                                      │
 │   poll() on [listening socket, client 1, client 2, ...]   │
 │   ready client ──► read() ──► that client's buffer        │
 └──────────────────────────┬────────────────────────────────┘
                            ▼
 ┌───────────────────────────────────────────────────────────┐
 │ resp.cpp: parse_command(buffer)                           │
 │   Complete → {"SET","name","jacob"}   Incomplete → wait   │
 │   Error → disconnect that client                          │
 └──────────────────────────┬────────────────────────────────┘
                            ▼
 ┌───────────────────────────────────────────────────────────┐
 │ commands.cpp: execute(db, args, now_ms)                   │
 │   check expiry ──► run command ──► RESP reply             │
 │                                                           │
 │   Database { data: HashTable     key → value              │
 │              expires: HashTable  key → death time (ms) }  │
 └─────────────┬──────────────────────────────┬──────────────┘
               │ change? aof_entry()          │ reply
               ▼                              ▼
     appendonly.aof (append)          write() to the client
               │
               └── on startup: aof_replay() rebuilds the Database
```

| File | What it does |
|---|---|
| `src/main.cpp` | Sockets, the `poll()` event loop, per-client buffers, startup replay |
| `src/resp.{hpp,cpp}` | RESP parser (length-prefixed framing) and reply encoders |
| `src/commands.{hpp,cpp}` | Command execution and key expiry |
| `src/aof.{hpp,cpp}` | What to log for each command, and replaying the log |
| `src/hash_table.{hpp,cpp}` | The storage engine |

## Benchmarks
`redis-benchmark`, Release build (`./dev.sh serve`), Apple M3 Pro, compared with **real Redis 8** on the same machine and settings (AOF on, `appendfsync no`):

| Test | mini-redis | Redis 8 |
|---|---|---|
| `SET`, 50 clients | **154K req/s** | 153K req/s |
| `GET`, 50 clients | **178K req/s** | 178K req/s |
| `SET`, 50 clients, pipelined ×16 | 291K req/s | 905K req/s |
| `GET`, 50 clients, pipelined ×16 | **1.12M req/s** | 1.64M req/s |

With ordinary traffic both servers are limited by the network, and mini-redis keeps pace. Under heavy pipelining Redis pulls ahead on writes, because mini-redis hands every logged command to the OS immediately, while Redis buffers replies per client and writes the log once per event-loop pass (see *What I'd do next*).

### A performance bug, found by measuring
After the benchmark, `appendonly.aof` held 300,000 commands (13.5 MB), and **restarting took 30.7 seconds**. Timing smaller logs showed that doubling the file roughly quadrupled the time: O(n²). The cause was `contents.substr(pos)` in the replay loop, which **copied the rest of the file** for every command. Switching the parser to take a `std::string_view` (a non-owning window, so `substr` copies nothing) made replay linear:

| Restart with a 300,000-command log | Time |
|---|---|
| Before (`std::string::substr`) | 30.7 s |
| **After (`std::string_view`)** | **0.13 s** (~200× faster) |

### The hash table
100,000 inserts then 100,000 lookups (`./dev.sh bench`):

| Version | `set` × 100K | `get` × 100K |
|---|---|---|
| Fixed 8 buckets (no resizing) | 4,094 ms | 4,112 ms |
| **Resizing at 0.75 load factor** | **8 ms** | **3 ms** |

Without resizing, each bucket grows to about 12,500 nodes and every operation becomes a linear scan. Resizing keeps chains about one node long, so lookups are about **1,300× faster** at this size.

## Design decisions
**Hash table: separate chaining with manual memory.** Each bucket is a singly linked list of `new`-allocated nodes. At a load factor of 0.75 the bucket array doubles and existing nodes are *relinked* into their new buckets rather than copied. Copying the table is disabled to prevent double frees.

```
buckets_ ──► [ Node* ][ Node* ][ Node* ] ... (capacity_ slots)
                │        │
             nullptr     └──► {key, value, next} ──► {key, value, next=nullptr}
```

**One thread and `poll()`, not a thread per client.** That's the same model as Redis and Node.js. No locks, no races, and one slow client never blocks the others. `poll()` reports which sockets are ready, and each one is read once per loop pass.

**TCP is a byte stream, so framing matters.** One `read()` can return half a command or several commands at once. Each client gets its own buffer, and `parse_command` returns *Incomplete* until a whole command has arrived. RESP prefixes every string with its length, so values can safely contain newlines.

**Lazy expiry.** No timers. Every command checks "is this key past its deadline?" before touching it. The current time is **passed into** `execute` instead of read inside it, so the tests can simulate hours passing instantly.

**Persistence as a replayable log.** Every command that changes data is appended to `appendonly.aof` *before* the client gets its reply, in the same RESP format clients send, so replay simply reuses the parser. Two details make it correct:
- **Relative times become absolute.** `EXPIRE k 10` is logged as `PEXPIREAT k <exact ms>`, so a restart doesn't give a key a fresh 10 seconds. That's also why the server uses the wall clock (`system_clock`) rather than a monotonic one.
- **Crash recovery.** If the server dies mid-write, the log ends in half a command. Replay stops at the last complete command, and the file is **truncated** there, so new writes aren't appended after the broken bytes. (This bug was found by testing *crash → write → restart*; the unit test for it is in `tests/test_aof.cpp`.)

## Testing
- **46 Catch2 unit tests** covering the hash table, the RESP parser (including every possible split point of a command), commands, expiry with a simulated clock, and log replay (restarts, crashes, corrupt files).
- **CI** (GitHub Actions, Ubuntu) builds twice on every push, once normally and once with **AddressSanitizer + UndefinedBehaviorSanitizer**, failing on any leak, use-after-free, or out-of-bounds access. Running on Linux also catches portability bugs.
- **Manual end-to-end tests** with `redis-cli`, 50 concurrent clients, pipelined and split commands, and restart and crash scenarios.

## What I'd do next
- **Per-client output buffers and `POLLOUT`.** Today a slow client's `write()` could block the loop. Buffering replies would also allow one log write per loop pass, closing the pipelined-`SET` gap with Redis.
- **Log compaction** (Redis's `BGREWRITEAOF`). The log only grows; rewriting it as one `SET` per live key would shrink it.
- **Active expiry.** A key that expires and is never touched stays in memory; Redis also samples keys in the background and deletes dead ones.
- **`fsync` policy.** Writes reach the OS immediately but aren't forced to disk, so a power loss can still lose the last moments. Redis lets you choose `always`, `everysec` or `no`.
- **`epoll` / `kqueue`** instead of `poll()` for thousands of connections.

## Build & run
Requires CMake 3.20+ and a C++20 compiler. Tested on macOS and Linux.
```bash
./dev.sh test    # build + run the unit tests (with sanitizers)
./dev.sh run     # debug server on port 6380 (with sanitizers)
./dev.sh serve   # optimized server on port 6380: use this for benchmarks
./dev.sh bench   # hash table benchmark
```
Then, in another terminal:
```bash
redis-cli -p 6380
redis-benchmark -p 6380 -t set,get -n 100000 -c 50 -q
```
On Linux, or on a Mac with up-to-date Command Line Tools, plain CMake also works:
```bash
cmake -B build -DSANITIZE=ON && cmake --build build && ./build/tests
```

## How it was built
Built over six weeks as a learning project: hash table → blocking TCP server → `poll()` event loop → RESP + expiry → persistence → benchmarks. Step-by-step notes are in [`LEARNING.md`](LEARNING.md).
