# Runtime Commands

> AI navigation: read one section at a time. Start with Command Tree for syntax
> and Client Console View for commands accepted from a connected client.

## Table of Contents

- [Command Tree](#command-tree)
- [Client Console View](#client-console-view)
- [Root Commands](#root-commands)
- [Self-check](#self-check)
- [Authorization](#authorization)
- [Profiling](#profiling)
- [Plugins](#plugins)
- [Extensions](#extensions)
- [Name And Index Resolution](#name-and-index-resolution)
- [Persistent State](#persistent-state)
- [MiniFastDL](#minifastdl)
- [MCP](#mcp)
- [Errors](#errors)

SourceJS registers `sjs` during VSP `Load()`. The server console and RCON expose
the administrative tree across map changes. Connected clients receive a separate
read-only view. Root help is console output, and an unknown command also produces
a warning in the SourceJS log.

## Command Tree

This tree expands the server-console command groups. Run `sjs` for the shorter
console help.

```text
sjs
sjs version
sjs profiler
sjs profiler status
sjs profiler help
sjs profiler start [<seconds>] [--plugin <name>]
sjs profiler stop
sjs profiler reset
sjs profiler top [--sort <total|p95|max|calls>]
sjs profiler show <name> [--sort <total|self|p95|max|calls>]
sjs profiler v8 status
sjs profiler v8 start <plugin> [<seconds>]
sjs profiler v8 stop
sjs profiler export <perfetto|cpuprofile> [<name>]
sjs profiler tracy status
sjs profiler tracy enable
sjs profiler tracy disable
sjs extensions
sjs extensions load <name>
sjs extensions list
sjs extensions unload <name/index>
sjs extensions reload <name/index>
sjs extensions disable <name/index>
sjs extensions enable <name/index>
sjs extensions unload_all
sjs extensions reload_all
sjs selfcheck
sjs auth
sjs auth permission player add <network-id> <permission>
sjs auth permission player remove <network-id> <permission>
sjs auth permission player add_parent <network-id> <parent>
sjs auth permission player remove_parent <network-id> <parent>
sjs auth permission player test <network-id> <permission>
sjs auth permission player list
sjs auth permission parent add <parent> <permission>
sjs auth permission parent remove <parent> <permission>
sjs auth permission parent add_parent <parent> <inherited-parent>
sjs auth permission parent remove_parent <parent> <inherited-parent>
sjs auth permission parent list
sjs modules
sjs plugins
sjs plugins load <name>
sjs plugins list
sjs plugins unload <name/index>
sjs plugins reload <name/index>
sjs plugins disable <name/index>
sjs plugins enable <name/index>
sjs plugins unload_all
sjs plugins reload_all
sjs minifastdl
sjs minifastdl status
sjs minifastdl enable [--enable-bz2] [--public] [--port <port>]
sjs minifastdl disable
sjs mcp
sjs mcp status
sjs mcp enable [--public] [--port <port>]
sjs mcp disable [--grace <seconds>]
sjs mcp auth
sjs mcp auth status
sjs mcp auth configure
sjs mcp auth rotate
sjs mcp clients
sjs mcp clients list
sjs mcp clients revoke <id>
sjs mcp policy
sjs mcp policy show
sjs mcp policy reload
sjs mcp audit
sjs mcp audit query [options]
```

## Client Console View

Entering `sjs` in a connected client's console prints the SourceJS version and
help for these read-only commands.

```text
sjs version
sjs plugins list [0|10|20|...]
sjs extensions list [0|10|20|...]
```

Use `sjs version` for the version without help. Plugin and extension mutations
and native-module listing are available through the server console.

Each plugin or extension page shows up to ten rows. The optional offset is
zero-based and must be a multiple of ten. Each row keeps its one-based index
in the current loaded list.

```text
sjs plugins list
sjs plugins list 10
sjs plugins list 20

sjs extensions list
sjs extensions list 10
```

The footer shows the commands for the previous or next page when available.
Client rows include the index, name and available version and author. The server
view also shows filesystem paths and administrative state. A page offset controls
browsing. Unloading a record can change later indices, so refresh the list before
selecting a record by index.

## Root Commands

| Command | Console output |
| --- | --- |
| `sjs` | SourceJS version and target, loaded plugin and extension counts, and command help. |
| `sjs version` | SourceJS version, SDK branch, platform and architecture, and `Runtime: V8`. |
| `sjs modules` | Native V8 module contracts in registration order. |

## Self-check

`sjs selfcheck` runs the startup diagnostics on demand. It checks the active
engine interfaces, V8 and public package registry. It validates signature,
offset and method definitions in project GameData under `main` and the active
SourceMod snapshot selected for the current game. Native GameData resolvers also
check `VirtualMethodPatches` against live engine metadata.

On success, SourceJS attempts to remove the current day's earlier reports.
On failure, it writes a fresh pair of reports at these paths.

```text
addons/sourcejs/logs/selfcheck-<YYYY>-<MM>-<DD>.log
addons/sourcejs/logs/selfcheck-<YYYY>-<MM>-<DD>.html
```

The same check runs during SourceJS startup. Console and RCON diagnostics are
in English. The HTML report includes the checked files, definition counts and
failed checks, including failures from optional SDK-specific resolvers.

## Authorization

`sjs auth` lists authorization commands for the server console and authorized
RCON sessions. See [Add an administrator](server-administration.md#add-an-administrator)
for direct grants, configuration paths and the all-permissions list in `simple.txt`.

`sjs auth permission player list` and `sjs auth permission parent list` each
print one JSON document. The flat-file backend uses `addons/sourcejs/configs/auth/`.

Commands that the engine attributes to a player stay in the client dispatcher
on both dedicated and listen servers. The SDK callback and native command route
coordinate to dispatch each SourceJS command once.

## Profiling

`sjs profiler` reports capture state. Start a 15-second instrumented capture
with `sjs profiler start 15`. After it finishes, use `sjs profiler top` or
`sjs profiler show <name>` to inspect the results. For CPU sampling, use
`sjs profiler v8 start <plugin>`, then export the completed capture with
`sjs profiler export cpuprofile <name>`.

In a Tracy-enabled build, `sjs profiler tracy enable` opens a loopback listener.
Query it with `sjs profiler tracy status` and stop it with
`sjs profiler tracy disable`. The listener starts disabled and stops on unload.

Profiling commands are server-console/RCON only. See the [profiler API](api/profiler.md)
for exact options and JavaScript zones.

## Plugins

`sjs plugins` and `sjs plugins list` show loaded plugins, including manual
loads. Each row gives the index, directory name, optional version and author,
and the entry path relative to `addons/sourcejs/plugins` using the host's path
separator. Version and author are separate nonempty strings from `plugin.json`.

```text
1. cpu-other [Version 1.0.0] [RenardDev] [.\cpu-other\index.js]
2. hello [Version 0.4.1] [RenardDev] [.\disabled\hello\index.js]
```

| Command | Effect |
| --- | --- |
| `sjs plugins load <name>` | Loads the selected directory from disk even if autoload is disabled. The persisted state is retained. |
| `sjs plugins unload <name/index>` | Unloads the selected plugin and runs its unload lifecycle. The persisted state is retained. |
| `sjs plugins reload <name/index>` | Unloads the selected plugin, then loads it again if unloading succeeded. |
| `sjs plugins disable <name/index>` | Unloads a loaded plugin before saving `Disabled: true`. A failed unload prevents the save. A failed save can leave the plugin unloaded. |
| `sjs plugins enable <name/index>` | Saves `Disabled: false` before loading. A failed load leaves the saved enabled state in effect. |
| `sjs plugins unload_all` | Attempts to unload loaded plugins in list order. |
| `sjs plugins reload_all` | Unloads all plugins and repeats startup discovery. |

Use a directory name such as `server-administration` or the explicit selector
`disabled/health-roulette` for a plugin in `plugins/disabled`. A plugin loaded
from the disabled directory keeps its directory name as its runtime identity.
Use the explicit `disabled/<name>` selector or a current list index to unload
or reload it.
Manual load uses a direct filesystem lookup.

Startup and `reload_all` discover enabled directories whose manifests permit
`Autoload`. They skip the `plugins/disabled` directory. Manual load remains
available for those plugins and for plugins with a persisted disabled flag.

## Extensions

`sjs extensions` and `sjs extensions list` show the extension registry. Rows
use the plugin-list format, with optional `Version` and `Author` from
`extension.json` and a binary path relative to `addons/sourcejs/extensions`.
A retained library awaiting cleanup is marked `[cleanup pending]`.

The repository's `echo` example sets `Autoload: false`. This row shows a
Windows x86 binary after explicit loading.

```text
1. echo [RenardDev] [.\echo\bin\windows-x86\echo.dll]
```

| Command | Effect |
| --- | --- |
| `sjs extensions load <name>` | Looks up the directory and loads the matching ABI library, even when the persisted state is disabled. |
| `sjs extensions unload <name/index>` | Revokes bindings, runs cleanup, destroys the V8 isolate and closes the library. |
| `sjs extensions reload <name/index>` | Unloads the selected extension, then loads it from the same directory if unloading succeeded. |
| `sjs extensions disable <name/index>` | Unloads the extension before saving `Disabled: true`. A failed unload prevents the save. A failed save can leave the extension unloaded. |
| `sjs extensions enable <name/index>` | Saves `Disabled: false` before loading. A failed load leaves the saved enabled state in effect. |
| `sjs extensions unload_all` | Attempts to unload each extension in list order, continuing after reported failures. |
| `sjs extensions reload_all` | Runs the extension unload pass and repeats startup discovery. |

Use `disabled/<name>` for a library under `addons/sourcejs/extensions/disabled`.
Startup and bulk reload skip that directory and honor the enabled state and
`Autoload` option for other extensions. Use the case-sensitive keys `Binary`
and `Autoload` in manifests. Lowercase `binary` or `autoload` makes the manifest
invalid.

A live binding can block unload. Retry after it returns. If cleanup fails after
revocation, the library remains registered for another unload attempt. Previously
held functions throw even after a successful reload. Require the module again
to acquire its new bindings.

Bulk extension commands leave plugins loaded. During normal SourceJS shutdown,
plugins unload before extensions.

## Name And Index Resolution

Commands that take `<name/index>` resolve a valid one-based index against the
current loaded list. Refresh the list before using an index after an unload or
reload. Store directory names in configuration.

A bare name selects a record from the normal directory. Use `disabled/<name>`
when selecting a record from the disabled directory by name. Loaded names are
compared byte-for-byte, including on Windows. Use the exact directory spelling.

`load` uses directory names on disk, with the same `disabled/` prefix when
appropriate. Name-based `enable` and `disable` can also find an unloaded
record's directory. The manifest's descriptive `Name` field does not select it.

## Persistent State

The managers store enabled and disabled state under these paths.

```text
addons/sourcejs/data/PluginsState.json
addons/sourcejs/data/ExtensionsState.json
```

Each record is keyed by its directory name.

```json
{
	"addon-layout-probe": {
		"Disabled": true
	}
}
```

A missing file, record or `Disabled` field means enabled. Saving a new flag
preserves other fields in that record. `Disabled: true` overrides `Autoload: true`
at startup and during bulk reload. Explicit loading leaves the flag in place.

The managers parse state using RapidJSON. Malformed files, unreadable files and
symlinks block new loads for the affected manager. Enable and disable persist
changes in the state file and preserve other records. A failed write is reported.
Both managers still read the legacy `{ "Disabled": ["addon-name"] }` format and
write the keyed format on the next successful state change.

## MiniFastDL

MiniFastDL starts disabled. Enable it from the server console or RCON before
clients connect.

```text
sjs minifastdl enable --enable-bz2 --port 8300
sjs minifastdl status
```

The listener serves downloads over HTTP on the game's resolved local IPv4
address and TCP port `8298` by default. `hostip` supplies the concrete address
when the game listens on all interfaces. Pass `--port <port>` once to select a
port from 1 through 65535. Both `sv_downloadurl` and `sjs minifastdl status`
show the selected port.

With `--public`, MiniFastDL obtains the public IPv4 address through an outbound
HTTPS request to `api.ipify.org` and advertises it in `sv_downloadurl`. The
listener keeps the local bind address. Clients behind NAT need the advertised
port to be reachable. Lookup or bind failure preserves the previous URL.

MiniFastDL indexes supported files under `models/`, `materials/`, `sound/` and
`particles/` from standalone VPKs mounted with `filesystem.MountVPK()`. It skips
private mounts and external segments of split VPKs. Use unique game-relative asset
paths across plugins. SourceJS advertises eligible assets in the engine's download
table. Clients must allow downloads and reach the advertised HTTP address.

One dedicated Libevent loop handles up to 32 simultaneous connections. With
`--enable-bz2`, two separate workers compress requested `.bz2` files on demand
and cache the result in memory. Raw downloads are still available, and the
server does not write compressed copies to disk.

While enabled, SourceJS keeps `sv_downloadurl` set to the MiniFastDL URL.
`sjs minifastdl disable` stops the listener, restores the original value and
allows it to be changed again. Change the map to remove existing MiniFastDL
entries from the current download table.

## MCP

SourceJS exposes an HTTP-only Streamable HTTP MCP endpoint at `/mcp`. The
listener is disabled by default and uses TCP port `8310` when no port is
supplied. It pins MCP protocol version `2025-11-25`, and TLS termination belongs
to an external reverse proxy.

```text
sjs mcp enable
sjs mcp status
```

Without `--public`, the listener binds to `127.0.0.1`. With `--public`, it
uses the engine's configured IP address and fails to start if SourceJS cannot
resolve a bind address. Public mode requires `SOURCEJS_MCP_TOKEN` or
`SOURCEJS_MCP_JWT_SECRET` and checks the bearer credential on each request.

`SOURCEJS_MCP_SCOPES` limits the configured bearer token. An empty scope list
grants that token `sourcejs.root`.

A nonempty `SOURCEJS_MCP_CONFIRM_TOKEN` enables confirmation checks for
mutating tools. In the default bound mode, `params.arguments.confirm_token`
carries a confirmation for the specific call. Keep the configured secret on
the server.

SourceJS permission checks for `sourcejs.commands.execute` and mutating
`engine.players.*` tools can be enabled with
`SOURCEJS_MCP_REQUIRE_SOURCEJS_PERMISSIONS=1`. The MCP principal is mapped to
the SourceJS player authorization subject from `SOURCEJS_MCP_SOURCEJS_SUBJECT`
and must have `mcp.commands.execute` or `mcp.players.control` respectively.

JWT authentication can be enabled with `SOURCEJS_MCP_JWT_SECRET`. Optional
`SOURCEJS_MCP_JWT_AUDIENCE` and `SOURCEJS_MCP_JWT_ISSUER` values validate the
corresponding JWT claims. JWTs use HS256 and carry scopes in a `scope` string
or a `scopes` array.

```text
sjs mcp enable [--public] [--port <port>]
sjs mcp disable [--grace <seconds>]
```

POST carries JSON-RPC messages. GET opens a server-sent events (SSE) stream
that begins with an `endpoint` event containing `/mcp`.

`tools/list` publishes both `inputSchema` and `outputSchema` for each tool.
`prompts/list` and `prompts/get` expose the inspection and diagnostic prompts.
The `mcp://status` resource reports the listener state, endpoint, and
authentication mode. Paginated resources accept `limit` from `0` to `256` and
an unsigned integer `cursor` as URI query parameters. The defaults are `256`
and `0`, respectively.

`sourcejs.minifastdl.status` reports the HTTP listener state and indexed asset
count. `sourcejs.minifastdl.enable` and `sourcejs.minifastdl.disable` require
administrator access. `engine.console.execute` and `engine.map.change` require
`sourcejs.control` for game-thread server control.

`sourcejs.profiler.status` reports the game-thread profiler state and
completed sample count. Administrator tools include `sourcejs.profiler.start`,
`sourcejs.profiler.stop`, and `sourcejs.profiler.reset`.
`sourcejs.profiler.top` and `sourcejs.profiler.show` read bounded reports
from the latest completed capture. `sourcejs.profiler.export` queues a
`perfetto` or `cpuprofile` export in the profiler data directory and reports
its state. An optional export name accepts only alphanumeric characters,
underscores, and hyphens.

`sourcejs.profiler.v8.status`, `sourcejs.profiler.v8.start`, and
`sourcejs.profiler.v8.stop` expose the V8 CPU sampler.
`sourcejs.profiler.tracy.status`, `sourcejs.profiler.tracy.enable`, and
`sourcejs.profiler.tracy.disable` expose the Tracy connection lifecycle.

`sourcejs.auth.status` reports whether the SourceJS authentication manager is
initialized. The administrator tool `mcp.auth.rotate` rotates the in-memory
bearer token and returns `rotated` and `delivery`. The response identifies the
server console as the delivery location.

`sourcejs.commands.list` returns a page of SourceJS command namespaces.
`sourcejs.commands.execute` dispatches a named command through the same
game-thread `CommandDispatcher` used by the server console.

`sourcejs.events.catalog` and `sourcejs://events/catalog` list event topics.
`sourcejs.events.query`, `sourcejs.events.replay`, and
`sourcejs://events/recent` return retained records. Each record contains
`event_id`, `timestamp_ms`, `server_generation`, `map_generation`, `topic`,
`source`, and `payload`. A payload that cannot be parsed as JSON is returned
as a string.

The query and replay tools accept an exact `topic`, a substring `filter` of
up to 256 bytes, inclusive `from` and `to` timestamps in Unix milliseconds,
and pagination through `limit` and `cursor`. A `next_cursor` of `null` marks
the end of the current list. A cursor is an offset in the retained records,
which can shift as older events are dropped from the buffer.

`SOURCEJS_MCP_EVENT_RETENTION` sets the default retention limit.
`SOURCEJS_MCP_EVENT_RETENTION_PLAYER`, `SOURCEJS_MCP_EVENT_RETENTION_ENTITY`,
`SOURCEJS_MCP_EVENT_RETENTION_PLUGIN`, and
`SOURCEJS_MCP_EVENT_RETENTION_EXTENSION` override it for topics with the
corresponding `player.`, `entity.`, `plugin.`, and `extension.` prefixes.
The shared buffer holds at most 4096 records across all categories.
`mcp.policy.get` reports the active limits.

`SOURCEJS_MCP_EVENT_SAMPLE_RATE` accepts `1` through `1024`. A topic's first
event passes the sample filter, and subsequent events pass at that interval. `SOURCEJS_MCP_EVENT_DEBOUNCE_MS` suppresses repetitions of the
same topic and payload for up to 60 seconds. These filters run before events
are recorded and delivered. `mcp.status` and `mcp.policy.get` report the
active settings.

`engine.players.list` and `sourcejs://server/players` report connected player
identities and state. `engine.entities.list` and `sourcejs://server/entities`
report active edict indices, class names, and serials. Both lists carry
`server_generation` and `map_generation`.

`engine.entities.get` and `engine.entities.details` return `found: false`
and `stale: true` when a supplied nonzero `serial` differs from the active
edict's serial. The details tool reports whether it could read the SourceJS
datamap, inputs, outputs, and keyvalues in `details_available`.
`engine.entities.input` accepts a delay in seconds from `0` to `3600`.
It and `engine.entities.write_datamap` require control access and follow the
configured confirmation policy. `engine.entities.teleport` applies origin,
angles, or velocity through the SourceJS datamap vector setters.
`engine.entities.fire_output` calls an output descriptor when its `Fire`
method is available. Both check the entity and any supplied nonzero serial.

`engine.players.message` and `engine.players.kick` require moderation access
and follow the configured confirmation policy. `engine.players.message_many`
accepts 1 to 64 player indices and sends only to connected players. It,
`engine.players.kick_many`, and `engine.players.ban_many` report
`applied_count` and `failed_count`. `engine.players.slap` requires the engine's
`slap` command and accepts damage from `0` to `1000`.
`engine.players.voice_set` and `engine.players.voice_proximity` update the
listening or proximity setting for a receiver and sender pair through the
SourceJS `players/voice` API.

`engine.sound.play` emits a precached sound with optional recipients.
`engine.effects.temp_entity` creates a temporary-entity effect, and
`engine.precache.add` precaches a model, generic file, decal, or sound.
These tools require control access and return a boolean `ok` result from
game-thread dispatch.

`engine.messages.send` supports `say_text`, `say_text2`, and `client_console`
delivery through the SourceJS messages API. It requires `message_type`,
`recipient_indices` with 1 to 64 entries, and a `message` of up to 1024 bytes.
It accepts optional `sender_index` and `chat` and returns a boolean `ok` result.

MCP attaches an `operation_id` when it starts tracking a mutating call. Read
its phase and progress percentage through `sourcejs.operations.get` or
`sourcejs://operations/{operation_id}`. Progress updates can also reach
subscribed clients as `operation.progress` events.

`sourcejs.runtime.evaluate` and `sourcejs.runtime.call` are audited tools for
executing JavaScript or invoking a module export. Both require root access and
an enabled runtime policy. Public requests follow the listener's credential
policy.

`sourcejs.runtime.inspect` reads a module or export in the game-thread V8
context and reports its type and JSON-serializable value when available. It
also requires an enabled runtime policy.

`sourcejs.gamedata.list` and `sourcejs.gamedata.resolve` require native access
and expose SourceMod GameData records and resolution results. MCP memory,
hook, and native-handle tools also require the native policy to be enabled.
Mutating calls follow the configured confirmation policy.

`sourcejs.memory.address.issue` returns an opaque handle for
`sourcejs.memory.read`, `sourcejs.memory.write`, and `sourcejs.memory.call`.
`sourcejs.hooks.enable` validates a hook ID and resumes the global memory-hook
dispatcher. `sourcejs.hooks.create` registers a no-op pre or post
hook for a known GameData signature and reports the hook metadata. Duplicate
hook records are rejected.

`sourcejs.native.handle.issue` returns an opaque entity handle for an active
`entity_index` and matching `serial`. `sourcejs.native.handle.validate` checks
server and map generations and the entity's current serial.
`sourcejs.native.handles.list` and `sourcejs://native/handles` report bounded
entity and address handle metadata and validity.

A running plugin can register a namespaced tool with
`sourcejs.RegisterMCPTool(strName, strDescription, InputSchema, OutputSchema, Callback, Options?)`.
The schema arguments are objects. `Callback(Arguments)` receives one JSON
object and returns a JSON-serializable value. The optional `Options` object
accepts `readOnly` and `requiredScope`, which default to `true` and
`sourcejs.read`. Registration returns a boolean. `sourcejs.UnregisterMCPTools()`
removes the current plugin's tools and returns `true`. Unloading the plugin
also removes its registrations.

SourceJS's internal C++ extension integration can register tools with
`MCPServer::RegisterExtensionDynamicTool`. Those tools use the
`sourcejs.extension.<name>.<tool>` namespace. SourceJS removes them before
unloading the extension library.

`notifications/cancelled` takes `params.requestId` for a queued request.
The endpoint returns HTTP `202` when it marks a request cancelled, or `204`
when there is no queued match. Requests already running on the game thread
finish normally.

`sjs mcp auth status` reports whether an in-memory bearer token is configured.
`sjs mcp auth configure` reloads authentication and policy settings from the
server process environment. `sjs mcp auth rotate` generates a 256-bit bearer
token in memory and prints it to the server console. Reloading authentication
restores the configured environment value.

`sjs mcp policy show` reports the active built-in policy.
`sjs mcp policy reload` refreshes the environment-backed settings.

`sjs mcp audit query` prints a page of recent request records. `--limit <count>`
sets the page size up to 256, and `--cursor <count>` starts from a record offset.
`--principal <name>` matches the recorded principal exactly.
`--operation <name>` matches a substring of the operation name.
`--status <code>` matches a recorded status from `100` to `599`.

Each record includes `id`, `timestamp_ms`, `server_generation`,
`map_generation`, `duration_ms`, `operation`, `principal`, `argument_hash`,
`denial_reason`, `status`, and `ok`. The audit stores a hash of the request
body and excludes tokens and raw request bodies.

`sjs mcp clients list` shows registered MCP client IDs.
`sjs mcp clients revoke <id>` blocks subsequent requests from a registered
client ID.

## Errors

Check the server console for command usage and operation results. The root
queries `sjs version`, `sjs modules`, and `sjs selfcheck` reject operands and
show root help. Missing selectors can produce action-specific usage. Bare
`sjs plugins` and `sjs extensions` list the current records.

```text
[SourceJS] [WARNING] Plugin not found: admin
[SourceJS] [WARNING] ExtensionManager.Load rejected numeric Selector="1".
[SourceJS] [ERROR] ExtensionManager.Load native V8 ABI mismatch Extension="echo"; rebuild against this SourceJS build.
```

SourceJS sends messages through the Source console and spew handlers. During
a JavaScript client or say command callback, the logger also mirrors standard
`INFO`, `WARNING`, and `ERROR` lines to the issuing client's console. Detailed
V8 exceptions go to the server console and the dedicated JavaScript exception
file described in [Daily SourceJS logs](api/loggers.md#daily-sourcejs-logs).

`enable` saves `Disabled: false` before attempting a load. `reload` unloads
the current record before loading its replacement. A failed load during
`reload_all` can leave only some plugins or extensions loaded. Correct the
reported disk, ABI, or script error before retrying.
