# External Libraries

> AI navigation: read Build Contract for dependency setup, then Runtime API and
> Request Scheduling And Ownership for callback and resource lifetime rules.

## Table of Contents

- [Build Contract](#build-contract)
- [Runtime API](#runtime-api)
- [Request Scheduling And Ownership](#request-scheduling-and-ownership)

SourceJS links native libraries for SQL, Redis, HTTP and WebSocket I/O. Use
this reference when configuring a build or integrating a plugin with those APIs.

## Build Contract

CMake resolves these dependencies before configuring `sourcejs`.

```cmake
find_package(SOCI CONFIG REQUIRED)
find_package(redis++ CONFIG REQUIRED)
find_package(CURL 8.16 CONFIG REQUIRED COMPONENTS WS WSS)
find_package(cpr CONFIG REQUIRED)
find_package(RapidJSON CONFIG REQUIRED)
find_package(OpenSSL CONFIG REQUIRED COMPONENTS Crypto)
find_package(ZLIB REQUIRED)
```

GitHub Actions installs dependencies with vcpkg for the selected target. Use
`curl[websockets]` to provide the required libcurl protocols. See the
[build notes](build-l4d2.md#soci-redis-and-cpr) for local setup.

SOCI must export both SQLite3 and MySQL/MariaDB backend targets. The build
accepts names such as `SOCI::SQLite3`, `SOCI::soci_sqlite3_static`,
`SOCI::MySQL` and `SOCI::soci_mysql_static`. CMake uses `WHOLE_ARCHIVE` to link
both static backends into the VSP. Before opening the first session, SourceJS
registers both factories once. The SOCI vcpkg overlay disables GCC LTO so
`lld` can link its static objects alongside LLVM-bitcode V8. CI installs
`soci[mysql,sqlite3]`.

Linux CI inspects the linked symbol table in `sourcejs.so`. It rejects undefined
symbols matching `cpr::`, `soci::`, `sw::redis::`, `register_factory_sqlite3` or
`register_factory_mysql`, and requires a defined symbol for each pattern.

When configuring Windows with vcpkg, CMake maps the existing `SQLite3::SQLite3`
imported target to the selected triplet's debug `sqlite3.lib` for Debug and the
release library for Release, MinSizeRel and RelWithDebInfo. Both libraries must
be present. This sets the correct import location in a multi-configuration build.

## Runtime API

The API references explain supported arguments, callback results and errors.

- SOCI exposes native SQLite, MySQL and MariaDB sessions. [SOCI API](api/soci.md)
- Redis keeps its lowercase exports, including `connect`, `get`, `set` and
  `close`. The generic command accepts string parts and returns structured
  replies. [Redis API](api/redis.md)
- CPR supports generic HTTP requests and helpers for `GET`, `POST`, `PUT`,
  `PATCH`, `DELETE`, `HEAD` and `OPTIONS`. Results can include raw response
  bytes. [CPR API](api/cpr.md)
- Socket uses native TCP and exposes `Connect`, `Send`, `Receive`, `Close`
  and `CancelRequest`. Sends take bytes and can be short. Receives return a
  `Uint8Array`. Encode and decode text explicitly. [Socket API](api/socket.md)
- WebSocket uses libcurl and a JavaScript connection wrapper. Messages carry
  text or binary data. [WebSocket API](api/websocket.md)

The runnable integration example lives in
[`examples/plugins/disabled/api-external-libraries`](../examples/plugins/disabled/api-external-libraries).

## Request Scheduling And Ownership

Requests in `soci`, `redis`, `cpr` and `socket` take a trailing `Options`
object and `Callback`. Use `{}` when no options are needed. CPR includes HTTP
settings in the request options. Each accepted native request runs on a dedicated
worker. The game-frame pump converts results and delivers asynchronous callbacks
on the game thread. The WebSocket wrapper queues operations by connection before
dispatching native requests.

These four modules treat omitted, `null` or `undefined` `Options.Blocking` as
`false`. With `{ Blocking: true }`, the game thread waits for the worker and
invokes the required callback before returning. Reserve blocking for bootstrap or
controlled testing. A socket `Receive` without a timeout may wait for incoming
data or a closed connection. Consult each API for timeout and failure rules.
For CPR, inspect the response record for HTTP status and transport diagnostics.

Invalid arguments, rejected admission and worker-start failures throw
synchronously. The runtime shares a limit of 128 outstanding asynchronous
requests across these APIs and cleanup tasks. Sequence dependent operations
through callbacks because independent workers can finish out of order.

SOCI sessions, Redis clients and socket connections belong to their creating
runtime context. Close owned connections with the required `Options` and
`Callback`. CPR delivers a response record. Unload and shutdown release owned
resources and suppress callbacks to removed contexts. Use numeric handles only
in their owning context. See [runtime architecture](architecture.md) for cleanup
and lifetime limits.
