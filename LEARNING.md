# Week 1: Build a Hash Table in C++

**Goal:** `./dev.sh test` shows all 6 tests passing, using code you wrote and can explain.
**Time:** about 3–5 hours across the week. Session 1 (tomorrow) is about 1.5 hours.

The rule: **you write the code.** Claude explains, reviews, and helps you debug. If you get stuck for more than 15 minutes, ask. Being stuck that long isn't teaching you anything.

---

## Session 1 (tomorrow, ~90 min)

### 1. Read (30 min): C++ basics you'll need this week
From learncpp.com, skim these. You know Java, so a lot will feel familiar.
- **Pointers & references:** ch. 12 (12.1–12.9). This is the big difference from Java.
- **Dynamic allocation with `new` / `delete`:** ch. 19.1–19.3.
- **Classes, constructors, destructors:** ch. 14.1–14.9, 15.4.
- **`std::string`, `std::optional`:** skim when you see them.

Java → C++ in one sentence: in Java the garbage collector frees objects for you. In C++, **every `new` needs exactly one `delete`**, and the destructor is where that cleanup happens.

### 2. Understand the design (15 min)
Open `src/hash_table.hpp`. You're building this:

```
buckets_ (array of Node* pointers, capacity_ = 8)
 [0] -> nullptr
 [1] -> {"name","jacob"} -> {"age","19"} -> nullptr     <- collision: same bucket, linked list
 [2] -> nullptr
 [3] -> {"city","tulsa"} -> nullptr
 ...
```
- `bucket_index(key) = std::hash<std::string>{}(key) % capacity_`
- **set:** walk the bucket's list. If you find the key, overwrite it. Otherwise make `new Node{key, value, head}` and make it the new head.
- **get:** walk the list and return the value or `std::nullopt`.
- **erase:** walk with a pointer to the *previous* node so you can unlink, then `delete` the node.
- **grow:** when `size_ > capacity_ * 0.75`, allocate a bucket array twice as big and move every node into its new bucket. Re-hash; don't copy. Then free the old array.

### 3. Code (45 min): get the first 4 tests passing
1. Add the private members (`buckets_`, `capacity_`, `size_`) to `hash_table.hpp`.
2. Constructor: `buckets_ = new Node*[capacity_]();`. The `()` sets them all to `nullptr`.
3. Implement `size`, `set`, and `get`. Run `./dev.sh test` after each one.
4. Implement `erase`.

**Done for tomorrow:** the first 4 tests pass and you commit:
```bash
git add -A && git commit -m "Hash table: set/get/erase with separate chaining"
```

## Session 2 (later this week)
5. Destructor: free every node, then `delete[] buckets_`.
6. `grow()`, so the "many keys" test passes.
7. Play with it: `./dev.sh run`, then `SET name jacob`, `GET name`.
8. Explain it out loud: what's the big-O of get? What happens on a collision? Why does growing keep it O(1) on average? These are real interview questions.

## When something crashes
The build has **AddressSanitizer** turned on. If you use freed memory or go out of bounds, it stops the program and prints the exact line. Read the first few lines of its output, or paste it to Claude.

## Words to know by the end of the week
separate chaining, load factor, rehashing, amortized O(1), pointer, dangling pointer, memory leak, destructor, RAII (week 2 topic)

---

# Week 2: A TCP Server

**Goal:** run `./dev.sh run`, then from another terminal type `SET name jacob` / `GET name` with `nc localhost 6380` and get replies.
**Two parts:** (A) the command parser, which is pure logic and has tests; (B) the network server, the systems part.

## Part A: `handle_command` (session 1, ~90 min)
File: `src/commands.cpp`. Tests: `tests/test_commands.cpp` (9 of them; run `./dev.sh test`).

It takes one line like `"SET name jacob"` and returns the reply string. The work, in order:
1. **Clean the line:** drop a trailing `\r` (telnet and `nc` sometimes send `\r\n`) and trailing spaces.
2. **Split off the first word:** `std::istringstream in(line); in >> cmd;` works like Java's `Scanner.next()`, skipping any number of spaces.
3. **Uppercase the command** so `set` == `SET`. Loop over the string and call `std::toupper` on each char (`#include <cctype>`).
4. **Pick the branch:** `PING`, `SET`, `GET`, `DEL`, or the unknown-command error.
5. **Read the key** with `in >> key`. If that fails, it's "wrong number of arguments."
6. **For SET, the value is the rest of the line**, spaces included. `std::getline(in, rest)` grabs what's left; then strip its leading spaces.
7. **GET and DEL must have nothing after the key**, so any leftover text is an error.

Java equivalent of steps 2–3, for orientation:
```java
Scanner in = new Scanner(line);
String cmd = in.hasNext() ? in.next().toUpperCase() : "";
```

**Target:** all 15 tests pass, then commit.

## Part B: the server (session 2, ~90 min)
Rewrite `src/main.cpp` so that instead of reading stdin, it **listens on TCP port 6380** and answers each line a client sends using `handle_command`.

In Java you'd write `new ServerSocket(6380)` and `server.accept()`. In C/C++ you use the operating system's **socket API** directly. That's what "systems programming" means, and it's what interviewers ask about. The calls, in order:

| Step | Call | What it does |
|---|---|---|
| 1 | `socket(AF_INET, SOCK_STREAM, 0)` | Make a TCP socket; returns an `int` file descriptor (fd) |
| 2 | `setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, ...)` | Lets you restart the server without an "address already in use" error |
| 3 | `bind(fd, (sockaddr*)&addr, sizeof addr)` | Attach it to port 6380 (`addr.sin_port = htons(6380)`) |
| 4 | `listen(fd, 16)` | Start accepting connections |
| 5 | `int client = accept(fd, nullptr, nullptr)` | **Blocks** until someone connects; returns a new fd for that client |
| 6 | `read(client, buf, sizeof buf)` | Get bytes. Returns 0 when the client disconnects |
| 7 | `write(client, reply.data(), reply.size())` | Send the reply plus `"\n"` |
| 8 | `close(client)` | When the client leaves, go back to step 5 |

Headers: `<sys/socket.h>`, `<netinet/in.h>`, `<unistd.h>`, `<cstring>`.

**The one tricky part:** TCP is a stream of bytes, not messages. One `read` might give you half a line, or three lines at once. Keep a `std::string pending`. Append whatever `read` returns, then loop: while `pending` contains `'\n'`, cut off one line, handle it, and send the reply. This is called **framing**, and it's a classic interview topic.

**Check every return value.** `socket`, `bind`, `listen` and `accept` return `-1` on failure. Use `perror("bind")` to print why and exit.

**Try it:**
```bash
./dev.sh run                 # terminal 1: server waits
nc localhost 6380            # terminal 2: type SET name jacob, then GET name
```

**Limitation you'll notice (on purpose):** while one `nc` is connected, a second one just hangs, because `accept` and `read` block. Week 3 fixes this with an event loop (`poll()`). That's why we do blocking first: you'll feel the problem the event loop solves.

## Words to know by the end of week 2
socket, file descriptor, port, bind/listen/accept, blocking I/O, TCP byte stream, framing, `htons` (byte order)

---

# Week 3: An Event Loop with `poll()`

**Goal:** three `nc` windows connected at the same time, each sending commands, and every one gets answered right away.

## The problem
Your week 2 server is a restaurant with **one waiter who stays at the first table until those customers leave**. Everyone else waits at the door. That happens because `accept()` and `read()` **block**: they freeze the whole program until something arrives.

## The fix: one waiter, many tables
`poll()` lets you hand the operating system a **list of file descriptors** (the listening socket plus every connected client) and ask: *"wake me when any of these has something for me."* Then you only touch the ones that are ready, so you never wait on a quiet client.

```
loop forever:
    poll(all fds)                          <- sleeps until at least one is ready
    if the listening socket is ready:      -> accept() the new client, add its fd to the list
    for each client fd that is ready:
        read() once
        0 or error?  -> close it, remove it from the list, drop its buffer
        otherwise    -> append to THAT client's pending buffer, answer every complete line
```

This is the same design as the real Redis, nginx and Node.js: a **single-threaded event loop**. It's a top interview topic ("how does Node handle 10,000 connections with one thread?").

## The pieces
| Thing | C++ | Notes |
|---|---|---|
| The watch list | `std::vector<pollfd> fds;` | `pollfd` has `.fd`, `.events` (what you want: `POLLIN` = "readable"), `.revents` (what happened) |
| Add an fd | `fds.push_back({client_fd, POLLIN, 0});` | |
| Wait | `poll(fds.data(), fds.size(), -1)` | `-1` = wait forever. Returns -1 on error |
| "Is it ready?" | `fds[i].revents & POLLIN` | `&` is bitwise AND, testing one flag |
| Per-client buffer | `std::unordered_map<int, std::string> pending;` | key = client fd. (Using the standard library here is fine; the no-`unordered_map` rule was only for your database.) |

Header: `#include <poll.h>`.

## Milestones
1. **Fix CI first:** delete `#include <sys/_types/_ssize_t.h>`. It's a Mac-only internal header, and `ssize_t` already comes from `<unistd.h>`. Lesson: CI on a different OS catches portability bugs.
2. **Poll only the server socket.** Put `server_fd` in `fds`, call `poll`, and when it's readable, `accept`. Behavior is the same as week 2, but the shape is new.
3. **Add clients to `fds`.** After `accept`, push the client. When a client fd is readable, read **once** (don't loop on `read` anymore; `poll` tells you when there's more), append to `pending[fd]`, and answer complete lines.
4. **Handle disconnects.** When `read` returns 0 or -1: `close(fd)`, `pending.erase(fd)`, and remove it from `fds`. Watch out: removing from a vector while looping over it by index skips the next element. Loop **backwards**, or swap the element with the last one and `pop_back()`.
5. **Test with 3 `nc` windows at once.**

## Known limitation (we'll accept it for now)
`write()` might not send everything if a client is slow to read. For tiny replies like ours that basically never happens. A production server keeps an outgoing buffer per client and also watches `POLLOUT`. Mention it in interviews as "what I'd add next." That shows you know it.

## Words to know by the end of week 3
event loop, I/O multiplexing, `poll`/`select`/`epoll`/`kqueue`, readiness, blocking vs non-blocking, file descriptor table, C10K problem

---

# Week 4: Speak Real Redis (RESP) + Key Expiry

**Goal:** run your server, then in another terminal run `redis-cli -p 6380`, type `SET name jacob` and `GET name`, and see `OK` and `"jacob"` come back. That's the actual Redis client, unmodified, talking to code you wrote.
**Three parts:** (A) RESP parser + reply encoders, which is pure logic with tests; (B) plug it into the server; (C) key expiry (TTL).

## Why a new protocol?
Week 2's rule was "one line = one command." That breaks the moment a value contains a newline, and there's no way to send binary data. Real Redis uses **RESP**: every string says **how long it is** before the bytes. That's called **length-prefixed framing**, the other classic way to frame a byte stream (you already know the first one, delimiter framing).

What `redis-cli` sends for `SET name jacob`:
```
*3\r\n            array of 3 items
$3\r\nSET\r\n     bulk string: 3 bytes, the bytes, \r\n
$4\r\nname\r\n
$5\r\njacob\r\n
```
What you send back depends on the reply type:

| Reply | Bytes | Used for |
|---|---|---|
| Simple string | `+OK\r\n` | `OK`, `PONG` |
| Error | `-ERR unknown command\r\n` | all errors |
| Integer | `:1\r\n` | `DEL`, `TTL`, `EXPIRE` |
| Bulk string | `$5\r\njacob\r\n` | `GET` when the key exists |
| Null | `$-1\r\n` | `GET` when it doesn't |

## Part A: `src/resp.cpp` (session 1, ~90 min)
Files: `src/resp.hpp` (read the comments first), `src/resp.cpp` (stubs), `tests/test_resp.cpp` (9 tests; run `./dev.sh test`).

### Step 1: the encoders (~15 min)
Start here, they're one line each. Pieces you need:
- Joining strings: `"+" + s + "\r\n"` works just like Java.
- Number to string: `std::to_string(n)`, like Java's `String.valueOf(n)`.
- Length of a string: `s.size()`, like `s.length()`.

Do these first and you'll get 3 tests passing quickly.

### Step 2: `parse_command` (~60 min)
Think of it as a **cursor** (`std::size_t pos`) walking through `buf`. Three outcomes:
- **Complete:** you got through the whole array. Return the args and `consumed = pos`.
- **Incomplete:** you ran out of bytes partway. Return Incomplete; the server will call you again after the next `read()`.
- **Error:** a byte is wrong (not `*`, not `$`, not a number, or no `\r\n` where one must be).

The plan:
```
if buf is empty                      -> Incomplete
if buf[0] != '*'                     -> Error
read the number after '*' up to "\r\n"    (this is the count)
repeat count times:
    if pos is at the end of buf      -> Incomplete
    if buf[pos] != '$'               -> Error
    read the number after '$' up to "\r\n" (this is len)
    if buf doesn't have len + 2 more bytes  -> Incomplete
    if the 2 bytes after the string aren't "\r\n" -> Error
    args.push_back(the len bytes); move pos past them and the \r\n
-> Complete
```
**You'll read a number twice** (after `*` and after `$`), so write a small helper function for it. Something like:
```cpp
// Reads digits from buf starting at pos, up to "\r\n".
// On success: stores the number in out, moves pos past the "\r\n", returns true.
static bool read_number(const std::string& buf, std::size_t& pos, long long& out /*, ... */);
```
`static` here means "private to this file," like a `private static` helper in Java. The `&` parameters let the helper **change the caller's variables**, which is how you return more than one thing. Java can't do that with primitives; C++ can. You'll also need a way to say "Incomplete vs Error" when it fails. That's your call (an extra `bool&` works, or return a `ParseStatus`).

Java to C++ cheat sheet for this part:

| Java | C++ |
|---|---|
| `s.indexOf("\r\n", from)` | `s.find("\r\n", from)`, returns `std::string::npos` if not found (Java gives -1) |
| `s.substring(a, b)` (end index) | `s.substr(a, count)` (**a length**, not an end index!) |
| `Long.parseLong(t)` | `std::stoll(t)`, but it **throws** on garbage, so check the characters are digits first (`std::isdigit` from `<cctype>`) |
| `s.charAt(i)` | `s[i]` (no bounds check, so check `i < s.size()` first) |
| `list.add(x)` | `args.push_back(x)` |

**The test that will catch you:** "every partial command is Incomplete." It feeds you the first 0, 1, 2, ... bytes of a command, so every place you look at `buf[pos]` or call `substr` needs to check there are enough bytes first. If you get an Error or an AddressSanitizer crash there, that's what's going on.

**Done:** all 24 tests pass. Commit:
```bash
git add -A && git commit -m "RESP parser and reply encoders"
```

## Part B: plug RESP into the server (session 2)
1. **Change the commands to take args, not a line.** Replace `handle_command(db, line)` with
   `std::string execute(HashTable& db, const std::vector<std::string>& args);`
   It returns the **RESP-encoded** reply (`encode_simple("OK")`, `encode_bulk(*value)`, `encode_null()`, ...). Nice side effect: the whole string-cleaning part (`\r`, spaces, `istringstream`) goes away, because RESP already split the words for you. `args[0]` is the command, `args.size()` is the argument count. The tests in `tests/test_commands.cpp` get rewritten for the new shape.
2. **Swap the framing loop in `main.cpp`.** The `find("\n")` loop becomes:
   ```
   loop:
       r = parse_command(pending[fd])
       Incomplete -> break (wait for more bytes)
       Error      -> send an error, close the client
       Complete   -> erase r.consumed bytes from pending[fd], write(execute(db, r.args))
   ```
3. **Try it with `redis-cli -p 6380`.** When it connects it also sends a `COMMAND DOCS` command. Your server answers "unknown command," and that's fine: redis-cli shrugs and works anyway.

## Part C: key expiry, aka TTL (session 3)
New commands: `EXPIRE key seconds`, `TTL key`, and `SET key value EX seconds`. The full reply table is in `src/commands.hpp`; the tests are at the bottom of `tests/test_commands.cpp`.

**The design (same as real Redis):**
- **Two tables.** `db.data` holds key -> value. `db.expires` holds key -> the time it expires in milliseconds, saved as text. Only keys with an expiry are in `db.expires`.
- **Lazy expiry.** No timers. Every command that touches a key first asks "is this key past its expiry?" If yes, erase it from both tables, then carry on as if it was never there.
- **The clock is passed in.** `execute` takes `now_ms` as a parameter. The server passes the real clock; the tests pass made-up numbers to "travel forward" without sleeping. This is called **dependency injection**.

**Steps:**
1. Make it compile again: new `execute` signature, `db.` becomes `db.data.`, and `main.cpp` passes the clock.
2. Write `static void expire_if_needed(Database& db, const std::string& key, long long now_ms)` and call it at the top of GET and DEL.
3. Write `static bool parse_int(const std::string& s, long long& out)` (digits only; you did the same check in `read_number`).
4. Add `EXPIRE` and `TTL`.
5. Extend `SET`: 3 words = plain SET (and erase any old expiry); 5 words = `EX seconds`.

**Known limitation (say this in interviews):** a key that expires and is never touched again stays in memory forever. Real Redis also runs a background job that samples random keys and deletes the expired ones ("active expiry").

## Words to know by the end of week 4
RESP, length-prefixed vs delimiter framing, binary-safe, wire protocol, lazy expiry, TTL, dependency injection (passing in the clock)

---

# Week 5: Survive a Restart (Append-Only File)

**Goal:** `SET name jacob`, stop the server with Ctrl+C, start it again, `GET name` → `"jacob"`.

## The idea
Right now everything lives in memory, so stopping the server wipes it. The fix real Redis uses: **write down every command that changes data** in a file (`appendonly.aof`), and on startup **run the whole file again**. It's like replaying a diary to rebuild your day.

The neat part: the file stores commands in **RESP**, the exact format `redis-cli` sends. So reading the file back is just your week 4 parser in a loop. You've already written the hard half.

```
appendonly.aof
*3\r\n$3\r\nSET\r\n$4\r\nname\r\n$5\r\njacob\r\n      <- SET name jacob
*2\r\n$3\r\nDEL\r\n$3\r\ntmp\r\n                       <- DEL tmp
*3\r\n$9\r\nPEXPIREAT\r\n$1\r\nt\r\n$13\r\n1796...\r\n  <- t dies at this exact moment
```

## The one tricky part: time
If the file says `EXPIRE t 100` ("100 seconds from now") and you restart a day later, replaying it would give `t` a fresh 100 seconds. Wrong. So expiry is written down as an **exact moment**: `PEXPIREAT t 1796...` ("t dies at this millisecond"). Real Redis does the same rewrite.

That also means the clock must be a real date-and-time clock. `steady_clock` (what `main.cpp` uses now) restarts from zero when the computer reboots, so a saved moment would mean nothing later. Switch to `system_clock`, which counts milliseconds since Jan 1, 1970.

## Steps (tests in `tests/test_aof.cpp`, run `./dev.sh test` after each)
1. **`encode_command`** in `src/resp.cpp`: the reverse of `parse_command`. `"*"` + the count + `"\r\n"`, then `encode_bulk` of each word. About 4 lines. (2 tests)
2. **`PEXPIREAT key ms`** in `src/commands.cpp`: a copy of your EXPIRE branch, except the number is already the exact moment, so no `now_ms + secs * 1000`. (2 tests)
3. **`aof_entry`** in `src/aof.cpp`: decides what to write down. The rules are in `src/aof.hpp`. (4 tests)
4. **`aof_replay`** in `src/aof.cpp`: a loop like the one in `main.cpp`. Parse a command from where you are, run it with `execute`, move forward by `consumed`. Incomplete means the end (return true); Error means a broken file (return false). (5 tests)
5. **Wire it into `main.cpp`:** switch the clock, replay the file before the loop, append after each command. Then try the restart test by hand.

## Words to know by the end of week 5
durability, append-only log, replay, write-ahead log (databases like Postgres use the same idea), fsync, wall clock vs monotonic clock, log compaction (what you'd add next)

---

# Week 6: Measure It, Speed It Up, Write It Up

**Goal:** real numbers for the README and resume, one performance bug found and fixed with before/after measurements, and a README a recruiter can read in 60 seconds.

## Step 1: Benchmark (Release build, no sanitizers)
```bash
./dev.sh serve                                                          # terminal 1
redis-benchmark -p 6380 -t set,get -n 100000 -c 50 -q                   # terminal 2: 50 clients
redis-benchmark -p 6380 -t set,get -n 200000 -c 50 -P 16 -q             # 16 commands per round trip ("pipelining")
```
Run real Redis on the same machine for comparison (port 6390 so it doesn't clash):
```bash
redis-server --port 6390 --save "" --appendonly yes --appendfsync no --daemonize yes
redis-benchmark -p 6390 -t set,get -n 100000 -c 50 -q
redis-cli -p 6390 shutdown nosave
```
Always compare against something on the **same machine**. A number on its own means nothing.

## Step 2: The restart is O(n²). Find it, fix it, prove it
After the benchmark, `appendonly.aof` holds about 300,000 commands. Restarting took **30.7 seconds**. Doubling the file roughly quadruples the time, which is the fingerprint of O(n²).

**Why:** in `aof_replay`, `contents.substr(pos)` **copies** the whole rest of the file every loop: 300,000 copies of up to 13 MB each.

**Fix:** `std::string_view`, a read-only *window* into a string. It's just a pointer plus a length, so its `substr` makes a new window instead of copying. It's like Java's `CharSequence.subSequence`, but guaranteed not to copy.

Changes:
1. `resp.hpp`: `#include <string_view>`, and `parse_command(std::string_view buf)`.
2. `resp.cpp`: the same type for `parse_command` and `read_number`. Two places then need a real `std::string` built from the view: `digits` (`std::stoll` only takes a string) and the word you `push_back` into `args`. Construct one: `std::string(buf.substr(pos, len))`.
3. `aof.cpp`: `parse_command(std::string_view(contents).substr(pos))`.

Then restart against the same big file and time it again.

## Step 3: Write-up
The README gets an architecture diagram, the benchmark table, design decisions, and "what I'd do next."

## Words to know by the end of week 6
throughput vs latency, p50/p99, pipelining, O(n²) vs O(n), profiling, `std::string_view`, benchmark methodology
