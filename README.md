# Multithreaded Chat Server

A small TCP group-chat server written in C. The server accepts multiple IPv4
clients, starts one worker thread per connection, and broadcasts each
newline-terminated message to every connected client.

## Features

- Thread-per-client connection handling with `pthread`
- Mutex-protected client registry and broadcast path
- Line-based TCP protocol that works with the included client or tools like
  `nc`
- Graceful client removal on disconnect
- Configurable port and maximum client count

## Build

```sh
cmake -S . -B build
cmake --build build
```

This creates two executables:

- `build/server`
- `build/client`

## Run

Start the server:

```sh
./build/server 8000 100
```

Connect one or more clients:

```sh
./build/client 127.0.0.1 8000
```

Each line typed into a client is sent to the server. The server prefixes the
message with the sender address and relays it to all connected clients,
including the sender.

You can also connect with netcat:

```sh
nc 127.0.0.1 8000
```

## Protocol

The protocol is plain text over TCP. Messages are delimited by `\n`. The server
broadcasts each complete line in this format:

```text
[client-ip:client-port] message
```

## Project Layout

```text
include/utils.h  shared constants and socket helpers
src/server.c     multithreaded chat server
src/client.c     simple interactive chat client
```
