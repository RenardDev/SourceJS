# SourceJS Architecture

> AI navigation: start with Core Decision for runtime ownership and module flow.
> Use its native-contract subsections for failure and memory-access boundaries;
> follow the API links for public signatures and safe-use examples. Consult SDK
> Support for branch/platform availability. Read one bounded section at a time;
> address-range checks and source-contract tests are not live-engine safety proofs.

## Table of Contents

- [SDK](#sdk)
- [Core Decision](#core-decision)
  - [Native GameData Contracts](#native-gamedata-contracts)
  - [Native Translation Contracts](#native-translation-contracts)
  - [Native String-Table And Download Contracts](#native-string-table-and-download-contracts)
  - [Native GameRules Contracts](#native-gamerules-contracts)
  - [Native Studio Contracts](#native-studio-contracts)
  - [Native Physics Contracts](#native-physics-contracts)
  - [Native Manager Contracts](#native-manager-contracts)
  - [Native External-IO Contracts](#native-external-io-contracts)
- [Code Style](#code-style)
- [Runtime Layout](#runtime-layout)
- [Native Layers](#native-layers)
- [SDK Branch ABI](#sdk-branch-abi)
- [VSP Entrypoint](#vsp-entrypoint)
- [Selected SDK Interfaces](#selected-sdk-interfaces)
- [V8 Host Model](#v8-host-model)
- [Mandatory External Libraries](#mandatory-external-libraries)
- [Plugin Model](#plugin-model)
- [Extension Model](#extension-model)
- [Runtime Command Model](#runtime-command-model)
- [Object Lifetime Rules](#object-lifetime-rules)
- [Hooking And ABI Calls](#hooking-and-abi-calls)
- [API Shape](#api-shape)
- [Implementation Checkpoints](#implementation-checkpoints)

SourceJS is a Valve Server Plugin (VSP) for Source 1. The engine loads it from
`addons/sourcejs.vdf` at startup, or from the server console with
`plugin_load addons/sourcejs/bin/sourcejs`.

The bootstrap validation branch is Left 4 Dead 2 (`l4d2`). Runtime, packaging,
and CI support only the Source 1 branch/platform/architecture combinations
listed in [SDK Support](sdk-support.md). Source 2 branches such as `cs2`, `dota`
and `deadlock` are excluded because they do not provide the VSP contract used
by SourceJS.

## SDK

Set `HL2SDK_ROOT` in CMake to the [HL2SDK checkout](https://github.com/alliedmodders/hl2sdk) for the target game branch.

## Core Decision

SourceJS hosts the plugin and extension runtimes inside the Source 1 dedicated server.

```mermaid
flowchart TD
  A["Source Dedicated Server"] --> B["VSP loader"]
  B --> C["addons/sourcejs/bin/sourcejs.dll or addons/sourcejs/bin/sourcejs.so"]
  C --> D["IServerPluginCallbacks"]
  D --> E["SourceJS Core"]
  E --> F["Selected SDK Engine Interfaces"]
  E --> G["V8 Host"]
  E --> H["Plugin Manager"]
  E --> I["Extension Manager"]
  E --> M["V8 Module Bindings"]
  G --> J["Per-plugin V8 Contexts"]
  I --> N["Private V8 isolate per extension"]
  N -->|Registered native callbacks| P["Host-owned extension bindings"]
  J -->|require| P
  P -->|Copied arguments and results| L["User plugins"]
  M --> K["internal globalThis.sourcejs native modules"]
  K --> O["public require(#quot;...#quot;) SourceJS packages"]
  O --> L
```

`src/sourcejs/modules/ModuleBindings.cpp` installs native modules as V8 objects.
The CommonJS modules in `packages/sourcejs` expose the bindings and implement
package-level ownership, collections and lifecycle where needed.

Native extensions register C++ callbacks for one private V8 isolate per
load. `src/sourcejs/V8Runtime.cpp` reserves `extensions/<name>/<module>`
for these bindings. It publishes host functions that copy structured values
across isolates; it does not compile extension-supplied source.

SourceJS modules should be native-first. If an API depends on Source SDK,
engine interfaces, Detours, SOCI, redis++ or cpr, the callable implementation
lives in C++. Methods absent from the selected SDK are omitted at compile time.
Synchronous native calls can throw through V8. Asynchronous external-I/O APIs
can throw while validating arguments and report request failures through their
documented callback contract. JavaScript packages handle imports and pure value
objects. SDK wrappers and branch availability come from the native bindings.

SourceJS provides these runtime systems:

- VSP lifecycle.
- Engine interface lookup.
- Game event listeners.
- Command registration and dispatch.
- Entity/player handles.
- Plugin and extension managers.
- Hooking and detours, when needed.
- GameData/signature loading.

Branch-aware JSON/INI GameData loading is documented in
[`memory/gamedata`](api/memory-gamedata.md); signature resolution and callable
type descriptors are documented in [`memory/manager`](api/memory-manager.md).

### Native GameData Contracts

For the virtual-slot patcher and its validation rules, see [Native GameData](native-gamedata.md).

Native GameData helpers preserve the original V8 error when a property getter,
branch or platform selection, or JSON parsing fails. Those errors stop traversal.
Absent optional fields can still produce `null` or be skipped. Native callback
boundaries translate C++ failures while preserving any earlier V8 exception.

INI parsing preserves complete keys and creates checked own data properties.
The signed 32-bit integer parser checks the full input for trailing bytes and
range errors before committing its output. Module and symbol lookups reject
embedded NUL in their names. Invalid `bigint` identifiers fail before symbol
lookup. An explicit record `Address` takes precedence. Named signature resolution
precedes byte-pattern fallback. Unresolved binary, pattern, symbol and identifier
lookups return `null`. Conversion errors propagate to the caller.

Native binary records have checked own `Name`, `Path`, `Address` and `Size`
properties. The JavaScript facade exposes `Size` as `ByteCount` and preserves
`bigint` addresses. Binary and file-list entries, callable options, the loaded
file's `Path` and native manager exports also use checked own properties to
bypass inherited setters. The public `GetPackagedGameDataRootPath` export remains
available.

Native file enumeration skips unavailable roots, may skip permission-denied
entries and can return a partial list after other traversal errors. Scanning
checks the entire address range before reading bytes. The caller still needs a
module that remains mapped and readable. See [`memory/gamedata`](api/memory-gamedata.md)
for the JavaScript loader's file format and selection rules.

### Native Translation Contracts

Private text-file helpers reject empty paths and paths with embedded NUL. C++
failures return `false`. Reads use bounded binary blocks and publish the full
value only after success, including for an empty file. Writes check the byte
count before converting it to the stream-size type, create required parent
directories and check the stream after flushing. A failed truncating write can
leave a partial file. The ensure helper leaves existing paths intact. All file
I/O is synchronous, including best-effort creation of default configuration
and server-override files.

INI parsing stages phrase and default-language updates until the entire stream
has been parsed successfully. Alias configuration keeps the built-in defaults
if parsing fails. The loader skips malformed records and merges successful
server overrides into the main file. It rejects paths containing NUL before
normalization. A rejected path of this kind yields empty file metadata and
phrases with the selected default language.

Formatting stops if enumeration, a getter or string conversion fails. It
preserves the original V8 error and translates C++ failures before publishing
a result. Successful UTF-8 conversion preserves complete strings, including
embedded NUL. Each placeholder scan resumes after the inserted text. Keys are
processed in enumeration order, so a later key can match text inserted by an
earlier replacement.

Language-state, phrase and file records and phrase-key arrays use checked own
data properties with complete dynamic names. Installation publishes eleven
native callbacks and their runtime data through checked own function properties.
These callbacks translate C++ failures and preserve caught V8 errors. String
reads check UTF-8 conversion before committing a value. `GetLanguage` and
`GetPhrase` return `null` when the requested value is absent. `SetDefaultLanguage`
commits the resolved code before enabling the override. `GetPhraseKeys` reports
an array size that V8 cannot represent. `GetText` and `FormatText` propagate
formatting errors before creating a result string.

`HasPhrase` returns `false` for a missing phrase before inspecting its optional
language argument. For an existing phrase, omitted or `undefined` language
returns `true`. A supplied language string must resolve to a language with text
for that phrase to return `true`. See [`translations`](api/translations.md) for
the file format and public selection rules.

### Native String-Table And Download Contracts

String-table installation, native getters, descriptor construction and the
`GetAllStringTables`, `FindStringTable` and `GetString` callbacks translate C++
failures and preserve caught V8 errors. Table names preserve complete UTF-8 input
and reject embedded NUL before native lookup. Nullable reads return `null` for
absent tables or indices outside the table. Malformed input and failures during
conversion or result construction propagate as errors. Enumeration creates
checked own array elements. The five native properties remain enumerable,
read-only and non-configurable. The table address is an exact `bigint`.
Descriptors borrow the engine-owned table. Discard them before teardown and
reacquire them after the table is recreated.

Required reads accept nonnegative integers within the native `int` range.
They throw for absent tables and missing, null or empty entries. If converting
an invalid index for diagnostics throws, that exception is preserved. String
insertion validates UTF-8 and rejects NUL before calling the appropriate SDK
`AddString` signature. Download-path normalization, lookup and insertion reject
NUL before filesystem or native string use. Downloadable queries and mutations
translate C++ failures and preserve existing V8 exceptions. Result arrays use
checked own data properties and publish only after construction succeeds.
A tracking allocation can fail after the engine has already added the entry.

Directory untracking and restoration validate the tracking-list size against
the native signed `int` range before modifying state. Directory traversal runs
synchronously. It can skip individual entries and stop on iterator failure.
Collected paths are sorted and deduplicated before SDK calls. Individual engine
insertions stay in effect if a later operation fails. Installation preserves the
ten downloadable callback bindings, their runtime data and the engine's exact
`downloadables` table name. See [`stringtables`](api/stringtables.md) and
[`stringtables/downloads`](api/stringtables-downloads.md) for public results and
lifetime.

### Native GameRules Contracts

GameRules callbacks translate C++ failures and preserve caught V8 errors.
Address results use an exact unsigned `uintptr_t` to `uint64_t` conversion,
with `0n` for a null address. The caller must ensure that engine memory remains
live and accessible.

Property names preserve full UTF-8 input and reject embedded NUL. Metadata
lookup commits its output only after success. Each property-info record has
nine checked PascalCase own data properties. Recursive collection visits depths
through 32 and skips null children and offsets outside the signed `int` range.
Array-index exhaustion or an own indexed write failure stops the caller before
it publishes the result.

Scalar getters use checked byte copies over the full representable range.
Integer, boolean, character and floating-point setters validate the input and
the field range before writing. Integer results use `number` through 32 bits
and `bigint` at 64 bits. Both 64-bit setters require a lossless `bigint`. The
character setter accepts exactly one UTF-8 byte, including a single NUL. The
string-address getter checks the address field. The referenced string must
have its own valid storage. Select the accessor for the field width and
representation on the active SDK and use live storage with the permissions
required by the operation.

Inline string scans and copies check the full declared bound or capacity.
Stored addresses use checked scalar byte copies. Both C-string setters decode
full UTF-8 input and reject embedded NUL. The string-address setter validates
text and field range before accessing the backing map. A nonthrowing swap
replaces the retained string before its address is written to the field.

Vector conversion stages its output. Whole-Vector assignment checks alignment
and the full representable SDK range. Live float components also check alignment
and their full range and use scalar byte copies. The view builder checks each
V8 result and defines `Address` as an exact `bigint` own property before
publishing a complete view.

Color and Interval setters stage all components before checking the destination
range and assigning. Live color-byte operations require a non-null V8 External
address and a complete representable byte range. They use byte copies and accept
only integer `number` values from 0 through 255 on writes. Color, Interval and
Quaternion views validate the whole SDK extent before taking member addresses.
Their builders check each V8 result and define an exact `bigint` `Address` as an
own property. A failed view build stops before publication.

Quaternion writes validate four finite-float components, then check alignment
and the full SDK range before assigning. Edict fields use byte copies over the
complete address-sized range and can be unaligned. Getters return `null` for
null, free or unresolved Edicts. The setter can write a null address and return
`true`. Views borrow engine storage. Range checks establish address arithmetic
bounds only, so callers must honor the SDK layout and storage lifetime. Writes
can take effect individually before a later step fails.

The installer checks each function, name and property result. It creates own
function properties in the established order for all 47 registrations. The
first failure stops installation and leaves earlier properties in place. See
[`engines/gamerules`](api/engines-gamerules.md) for the public contracts.

### Native Studio Contracts

Studio bindings translate C++ failures and preserve caught V8 errors. Handle
conversion stages its output and model methods check delegated results before
publishing. Model records install checked own properties for handles, methods
and exact `bigint` addresses. Handle widths, invalid sentinels and method
availability follow the selected SDK. Primitive accessors check alignment
and complete scalar ranges before copying bytes. Failed conversion stops a
write. A null C-string address returns `null`. Metadata or conversion errors
propagate.

Math, bone, bone-controller, hitbox, attachment, header and sequence builders
check fixed-record range and alignment before field access. Integer arrays
check count multiplication and the full nonempty range. Their input addresses
must be non-null even when the count is zero. Address extraction stages its
lossless `bigint` output. Matrix rows, nested vectors and child views or methods
are attached as checked own properties after delegated construction succeeds.

Unsigned integer accessors retain strict `uint32_t` conversion. Signed scalar
accessors use integral `number` values through 32 bits and exact `bigint` for
64-bit values. Collection index and operation helpers stage successful outputs.
Header, hitbox-set and sequence resolution propagate delegated exceptions before
constructing fallback diagnostics.

Indexed model and header callbacks return `null` for out-of-range indices and
stop on delegated failure before SDK access or publication. Nested hitbox
lookup validates the aligned set record before reading its count. Hitbox
enumeration checks count multiplication and nonempty table alignment and range.
Array entries and methods are written as checked own properties.

All five header collection families check count-to-byte overflow and nonempty
table alignment and range. Empty tables skip first-record lookup. The builders
verify operation metadata and own entries before publication. Sequence animation
lookup checks dimensions, index and relative-address arithmetic, and the aligned
table range through the selected `short` before calling the SDK. Weight lookup
checks the whole header range and selected `float` range before copying scalar
bytes.

Sequence header lookup checks signed relative-address arithmetic and passes the
resulting address to the header builder for range validation. Views borrow SDK
storage. Correct relative offsets, string capacities, record extents and access
permissions remain requirements when using them.

Cache lookup strings reject embedded NUL before the SDK call. A noncopyable
owner holds a `FindMDL` reference until result publication. If publication
fails, the owner attempts one native release and logs cleanup exceptions while
preserving the original error. The compiled cache-reference fixture exercises
that owner with an SDK double on 32-bit and 64-bit targets.

Cache exports and SDK data-type constants, model-type and flag constants, and
invalid indices use checked own properties. Numeric values and availability
follow the selected SDK. See [`studio`](api/studio.md) and
[`studio/cache`](api/studio-cache.md) for public results and reference ownership.

### Native Physics Contracts

Physics callbacks preserve caught V8 errors and translate C++ failures. Receiver
resolution reads the public `Address` as a `bigint`. Vector, angle, strict scalar
and operation-metadata conversions stage their outputs until validation succeeds.
Native record builders check accessor and own-property installation. Entity-object
enumeration stages the complete result and needs stable SDK counts and lists on
the game thread.

Live component getters validate external metadata before invoking the SDK and
check results before publishing. Position and velocity component setters preserve
untouched components. Position component writes use non-teleporting updates.
Inverse inertia and mass center are read-only. SDK mutations take effect immediately
and can remain in effect after a later error.
Object queries stage SDK values before V8 allocation. Setters enforce their
strict conversions and enum bounds, with selected-SDK availability for features
such as sphere radius. A null GameData address is `0n`. Updates require a `bigint`
that fits the native address width. Position options stop at the first getter
failure, in their established order with positional overrides. A setter may
read the current pose before input validation. It mutates only after successful
parsing. Velocity parsing stages both vectors before committing outputs and
preserves omitted components.
Velocity, force, torque, vector-transform and collision or contact operations
check delegated results before publication. Contact queries publish checked own
`Hit`, `Point` and `Object` fields. `Point` is a detached snapshot. `Object`
borrows the contacted object and is `null` when the SDK supplies none. A null
collide address is `0n`. Physics-object construction checks nested views,
callback metadata, function creation and own field and method publication.
Availability and registration order follow the selected SDK.
Environment gravity edits preserve untouched components and use the selected
SDK's call signature. Active-object enumeration rejects negative counts and null
entries, checks own array indices and returns only a complete array. An empty
list returns an empty array. Optional entity lookups can return `null` on absence.
Conversion, SDK and wrapping failures propagate. Environment construction checks
own `Index`, `Address` and `Gravity` fields and each available method. Wrapping a
foreign `bigint` address borrows storage. The caller must supply a live object.
Entity-object arrays validate count narrowing and null entries before checked
own indexed publication. Interface wrappers publish a `bigint` `Address` and
invoke methods through the current SDK interface. Module installation checks
each own function and the read-only interface accessor, preserving registration
order and runtime or `undefined` callback data. A failure leaves earlier fields
in place. The source-contract test exercises failure-boundary checks through
source mutations. See [`physics`](api/physics.md) for live-object usage and
lifetime requirements.

### Native Manager Contracts

Autodoc discovery, plugin selector parsing and list construction translate C++
failures and preserve caught V8 errors. Autodoc can return an empty result for
an ordinary miss. Enumeration failures stop before publishing a partial list.
Plugin parsers commit validated values, and list and record builders publish
checked own properties.

Plugin and extension lifecycle callbacks check parsing and manager-call results
before publishing a value. Earlier lifecycle side effects can remain after a
later error. Extension selectors are strings, and extension arrays use checked
own indices. Native resource parsing validates the runtime, positive integer
`Handle` values and required strings before committing outputs. Reading
`Handle` can invoke an existing getter, whose exception is preserved. The core
runtime accepts an empty plugin name. See [`plugins/manager`](api/plugins-manager.md)
and [`extensions`](api/extensions.md) for lifecycle and ownership rules.

### Native External-IO Contracts

Optional argument parsers and SOCI parameter conversion preserve nested V8 errors
and translate C++ failures. A nullish optional string argument clears its output.
Nullish optional properties retain defaults. Parsers publish only validated outputs
and complete SOCI parameter collections. SOCI accepts positional arrays and own named
keys in their established getter order. It retains finite `number` values, lossless
signed 64-bit `bigint` values and SQL null indicators. Signed 64-bit result values
are `bigint`.

Requests require `Options` and `Callback` in both execution modes. Dispatch admits
work only from a live root or registered plugin context. A rejected request leaves
no worker or callback registered. Result conversion checks the stored type and the
converted V8 value on the game thread. Completed native work can remain in effect
if result publication fails.

SOCI session lookup is game-thread-owned and avoids taking the worker's session
mutex. Backend registration synchronizes once across workers. `Connect` validates
its V8 handle result before registry insertion. `Close` validates the boolean result
before removing only the matching session entry. Explicit session cleanup and
statement execution run on workers. Query results use complete column names and
checked own row and array properties. The callback receives the array only after
every row is built successfully.

Backend-name, generated-ID, sequence, transaction, reconnect and status callbacks
use shared result validation for text, signed 64-bit `bigint` values and booleans.
Workers release session locks before callback delivery. Callers must coordinate
dependent requests because completion order can vary.

Socket lookup propagates handle-getter and parsing failures before reading the
registry. Lookup is game-thread-confined and avoids the socket mutex and native
I/O. Workers retain the connection and check its handle state. `Send` validates
the byte snapshot before admission. `Connect` validates the JavaScript handle
before inserting a new registry entry. `Close` validates its boolean result
before removing only the matching entry. Same-direction I/O locks stay on workers
and are released before callbacks. See [`soci`](api/soci.md) and
[`socket`](api/socket.md) for request, lifetime and completion behavior.

## Code Style

[CODE_STYLE_GUIDE.md](../CODE_STYLE_GUIDE.md) governs project-owned source,
scripts, templates, generated source and executable documentation. The repository's
ownership and compatibility exceptions apply before formatting.

Keep dependency order visible from includes and aliases through data layout,
constants, helpers and entry points. Use tabs and K&R / 1TBS braces in source.
Name values using their actual categories, such as `unSize`, `strName`, `vecBytes`,
`bEnabled` and `m_unField`. In C++, use west `const` for simple scalars and keep
compound qualifiers next to the type they qualify (`const int nResult`,
`Type const& Value`, `Type const* pValue`). Use the guide's specific cases for
`auto` and keep ownership-bearing types explicit.

## Runtime Layout

Install the package under the game's directory. Each build supplies the VSP binary
for its target platform. The following tree shows the shared layout and both
possible binary names.

```text
game/
  addons/
    sourcejs.vdf
    sourcejs/
      bin/
        sourcejs.dll          # Windows VSP binary
        sourcejs.so           # Linux VSP binary
      data/
        sourcejs/             # packaged branch-aware module data
      docs/
        sourcejs/             # installed project and API documentation
      configs/                # SourceJS configuration and authorization files
      extensions/             # install compiled extensions here
      gamedata/               # GameData location for the runtime and server additions
      logs/                   # populated by SourceJS at runtime
      LICENSE
      package-manifest.json
      packages/
        sourcejs/             # canonical CommonJS SDK
      plugins/
        server-administration/
        server-protection/
        disabled/
      translations/           # SourceJS translation catalogs
```

The installed `addons/sourcejs.vdf` uses the binary path without a platform
extension.

```text
"Plugin"
{
	"file"	"addons/sourcejs/bin/sourcejs"
}
```

## Native Layers

```text
src/sourcejs/
  SourceJSPlugin.cpp           # IServerPluginCallbacks and sjs ConCommand
  Application.cpp              # runtime lifecycle
  EngineInterfaces.cpp         # engine/game interface lookup
  V8Runtime.cpp                # V8 platform, isolate, context and callbacks
  modules/ModuleBindings.cpp   # native V8 modules
  SourceSDKKeyValues.cpp       # selected-SDK KeyValues adapter
  PluginManager.cpp            # JavaScript plugin loading and lifecycle
  ExtensionManager.cpp         # native extension loading and lifecycle
  CommandDispatcher.cpp        # command dispatch
  RuntimePaths.cpp             # installed runtime paths
  public/ISourceJSExtension.h  # native extension ABI
```

The `sourcejs` module exports the VSP interface. It also hosts V8, manages
per-plugin contexts and coordinates the native extension lifecycle.

## SDK Branch ABI

Each target gets its SDK libraries from the selected `hl2sdk` checkout. CMake
checks the [supported platform and architecture matrix](sdk-support.md). L4D2
and Source 1 CS:GO targets are x86. TF2 and other dual-ABI branches supply both
architectures where the pinned SDK has complete server libraries. CS:GO's Linux
x64 client libraries do not provide the required x64 server tier libraries.
SourceJS requires the Source 1 VSP interface.

`SourceSDKKeyValues.cpp` is a thin adapter over the selected branch's
`KeyValues`, `IFileSystem` and `CUtlBuffer` APIs. Tree operations,
`LoadFromBuffer`, `LoadFromFile`, `SaveToFile` and `RecursiveSaveToFile` link
from that same branch's `tier1` library, preserving branch-specific signatures
and behavior.

For GNU C++20, CMake generates a `utlsymbol.h` include overlay from the selected
checkout when the old inline `HasElement` comparison needs an explicit
`CUtlSymbol` conversion. The build uses the generated header and leaves the SDK
checkout intact.

The selected branch's `toolframework/itoolentity.h` defines `IServerTools`
and its branch-specific entity pointer signatures. Its
`VSERVERTOOLS_INTERFACE_VERSION` is `VSERVERTOOLS001` on L4D2 and
`VSERVERTOOLS003` on the pinned TF2 branch. SourceJS uses those declarations
and version strings directly.

`require("engines/server")` returns the selected SDK's native V8 module.
`GetServer()` publishes a borrowed wrapper for the live engine-owned `IServer`.
The server wrapper exposes live `IClient` objects. SourceJS calls
`IVEngineServer::GetIServer()` directly where the selected SDK provides it. L4D2
resolves the singleton using `sdktools.games` from the managed GameData snapshot.
Linux resolves `Signatures.sv`.
Linux x86 reads `linux`; Linux x64 prefers `linux64` and falls back to `linux`.
Windows x86 validates the GameData `Keys.CreateFakeClient_Windows` pattern and
reads `Offsets.sv.windows`. The loader checks stream failures before passing
comment-stripped text to the selected SDK parser. Windows x86 checks readable
committed ranges and offset arithmetic before copying the vtable slot or
signature bytes. The engine retains ownership and can change that memory.
If the branch file cannot be loaded or lacks the required library or signature,
the resolver attempts `engine.ep2.txt` from the same GameData source. L4D2 Windows
x86 requires its branch-specific signature. Builds target Windows and Linux.

`GetGlobalVariables()` exposes live `CGlobalVars` accessors. Use the accessors
while native global storage is available.

The module's `IVEngineServer` callbacks implement level changes; map/precache
checks; BSP PVS and area queries; area-portal state; edict lifetime; sentence
APIs; view/light/decal operations; player net-channel inspection; ambient sound
emission; client commands/console printing; fake-client state; authentication;
and engine metadata.
The V8 binding validates arguments and reports unavailable SDK operations.
PVS data crosses the V8 boundary as `Uint8Array`.
`GetPlayerNetworkChannelInformation()` reads the selected SDK's live
`INetChannelInfo` through `IVEngineServer::GetPlayerNetInfo()`.
`GetPlayerInformation()` copies fields from the selected branch's `player_info_t`.
The SDK declaration determines whether optional members such as L4D2's `xuid`
are available.
`GetTextMessage()` serializes the engine-owned `client_textmessage_t`, while
save-state and adjacent-entity loads call `LoadGameState`/`LoadAdjacentEntities`
directly. Transmit bitsets, `CCheckTransmitInfo`, `PVSInfo_t`, shared edict
change state and `IChangeInfoAccessor` are read from the selected SDK structures
and exposed through live native views with `bigint` addresses. Spatial partitions
and moved-solid notifications call the selected `IVEngineServer` overload.
`ExecuteClientCommandKeyValues()` transfers an owned `KeyValues` hierarchy to
SDK `ClientCommandKeyValues()` and invalidates SourceJS handles for that tree
before the engine deletes it. Native code owns the accumulated PVS buffer so
the address passed to `ResetPVS` remains valid for subsequent `AddOriginToPVS`
calls. Optional exports depend on the selected SDK declarations.

SDK-specific `IVEngineServer` methods use the same compile-time selection.
SourceJS exposes server Steam identity/version, extended fake clients,
matchmaking end-game, launch options, user-ID loading state, engine logging and
timescale directly when the selected branch declares them. The same native
visitor layer covers menu/low-violence/reslist flags, split-screen edicts,
single-player shared memory, achievement managers, pause/session/refresh calls
and the branch's `IServerGameDLL` hibernation method. Availability is determined
at compile time. The pinned L4D2 headers, for example, declare launch options,
user-ID loading state, logging, timescale and split-screen methods.
Blade/CS:GO paint-map, XUID, active-app, noclip, choreo latency, cross-play,
instance-baseline and queued-reservation methods follow the same rule. Paint-map
RLE data crosses V8 as `Uint32Array`, backed by the SDK's
`CUtlVector<unsigned int>`. The 64-bit XUID values are returned as JavaScript
`bigint`.

Source 1 targets use the SDK's server-side `GAME_DLL` declarations. The
`Entity(nEntityIndex).CallInput()` binding uses `CBaseEntity` and `inputdata_t`
from the selected SDK's `game/server/cbase.h` and invokes the virtual
`CBaseEntity::AcceptInput()` method.

`ICvar` is resolved through `CreateInterface` with `CVAR_INTERFACE_VERSION` or
`VENGINE_CVAR_INTERFACE_VERSION`, as supplied by the selected SDK. See
[`engines/server`](api/engines-server.md) for branch-dependent exports and native
ownership rules.

## VSP Entrypoint

The module exports a singleton implementing `IServerPluginCallbacks`. Its
`Load()` delegates runtime startup to `Application::Load()`. This excerpt shows
selected callback declarations with the SDK's exact spellings, including `UnPause`.

```cpp
class CSourceJSPlugin : public IServerPluginCallbacks {
public:
	bool Load(CreateInterfaceFn InterfaceFactory, CreateInterfaceFn GameServerFactory) override;
	void Unload() override;
	void Pause() override;
	void UnPause() override;
	char const* GetPluginDescription() override;

	void LevelInit(char const* const pszMapName) override;
	void ServerActivate(edict_t*, const int nEdictCount, const int nMaximumClients) override;
	void GameFrame(const bool bSimulating) override;
	void LevelShutdown() override;

	void ClientActive(edict_t* const pEntity) override;
	void ClientDisconnect(edict_t* const pEntity) override;
	void ClientPutInServer(edict_t* const pEntity, char const* const pszPlayerName) override;
	void SetCommandClient(const int nClientIndex) override;
	void ClientSettingsChanged(edict_t* const pEdict) override;
	PLUGIN_RESULT ClientConnect(bool* const pbAllowConnectOut, edict_t* const pEntity, char const* const pszName, char const* const pszAddress, char* const pszRejectOut, const int nMaximumRejectLength) override;
#ifdef SOURCEJS_OLD_CONSOLE_API
	PLUGIN_RESULT ClientCommand(edict_t* const pEntity) override;
#else
	PLUGIN_RESULT ClientCommand(edict_t* const pEntity, CCommand const& Command) override;
#endif
	PLUGIN_RESULT NetworkIDValidated(char const* const pszUserName, char const* const pszNetworkID) override;
};
```

The [full declaration](../src/sourcejs/SourceJSPlugin.h) also includes the
selected SDK's query-CVar callback and compatibility virtuals for edict,
client-connect and network-crypt notifications. The declaration order preserves
the VSP callback slots. Runtime subsystems own their game-event listeners.

## Selected SDK Interfaces

`EngineInterfaces::Connect()` requests these L4D2 interfaces from the engine
and game-server factories, in acquisition order:

- `IVEngineServer`
- `IGameEventManager2`
- `IEngineSound`
- `IEngineTrace`
- `INetworkStringTableContainer`
- `IServerGameDLL`
- `IServerGameEnts`
- `IServerGameClients`
- `IServerTools`
- `IMDLCache`
- `IFileSystem`
- `IServerPluginHelpers`
- `IVoiceServer`
- `IPhysics`
- `IPlayerInfoManager`
- `ICvar`

The runtime borrows `CGlobalVars` from `IPlayerInfoManager::GetGlobalVars()` when
the manager is available. Startup fails if either factory is missing or
`IVEngineServer` cannot be resolved. The latter error identifies the interface
version it requested. Additional lookups depend on SDK declarations, and each
API defines how an unavailable optional interface is reported.

## V8 Host Model

SourceJS embeds V8 and provides its own CommonJS-style resolver. Node built-ins
such as `fs`, `net` and `process`, and npm resolution, require a compatible
SourceJS implementation.

- One `v8::Platform`.
- One `v8::Isolate` for the host and its plugins. Each loaded native extension
  has a separate isolate; see [Extension Model](#extension-model).
- One host control `v8::Context` and one isolated `v8::Context` per plugin.
- Each plugin context has its own global object, CommonJS cache, native module
  bindings, `module` and `exports`. These isolate JavaScript state. Native
  operations still run inside the server process.
- Main-thread-only access to Source Engine APIs.
- Built-in `sourcejs` global object.
- Package imports use `require("sourcejs/<module>")` or bare names such as
  `require("core")`, `require("cvars")` and `require("entities/entity")`.
  The internal native root is available as `require("source")`.
- Plugin entry points and their local modules may use `require("./file")` or
  `require("./directory")`. These imports resolve to `.js` or `index.js`
  inside that plugin's own directory and use a per-plugin cache. Explicit file
  extensions and parent (`..`) components are rejected, and resolved paths
  may not escape the plugin root.
- Hook/listener callbacks stored as V8 persistent function handles.
- Exceptions caught and printed through the SourceJS logger.

V8 initialization runs on the game thread. `Initialize()` returns success if
called on the active runtime. A failure before calling `v8::V8::Initialize()`
can be retried. After that call, failed startup or completed shutdown requires
a server-process restart. JavaScript plugins can reload within an active runtime.

`Shutdown()` propagates C++ cleanup exceptions to the caller. A cleanup exception
in the destructor or a failed V8 disposal is fatal. SourceJS logs the failure
before terminating.

Bundled packages use named imports without the `.js` suffix. The resolver tries
a matching `.js` file, then the directory's `index.js` inside the package root.
When `index.js` is selected, the directory import and explicit index import
share a module instance per context. For example, `require("entities")` and
`require("entities/index")` return the same exports. Package entry points use
`.js`, and relative imports are reserved for plugin-local modules.

For `soci`, `redis`, `cpr` and `socket`, no package file is present. `require()`
returns the native module from `globalThis.sourcejs` after package lookup.
`websocket` has a JavaScript package that wraps its native module. Uncached
requests in `extensions/<name>/...` resolve through the native extension registry.

A missing package permits native-module fallback. A read, compilation, execution
or property-access failure stops resolution. Nonthrowing construction failures
report `RequirePackageModule`, the module name and the operation that failed.
The fallback looks up own properties of the native namespace, including own
getters. An exception while checking or reading such a property propagates.

Circular CommonJS imports can observe provisional `exports` during evaluation.
If execution or reading `module.exports` fails, the loader removes that cache
entry before propagating the JavaScript or C++ failure. It looks up the cache
entry again after JavaScript runs because JavaScript can clear the cache. Keep
the plugin runtime loaded throughout its callback.

Plugin-local module names and parent-script metadata preserve full UTF-8 input
and reject embedded NUL before filesystem resolution. `require("./module")`
rejects any `..` path component. After resolving symlinks or junctions, the file
must remain inside the current plugin directory. Package files must resolve inside
`addons/sourcejs/packages/sourcejs`. Running plugins retain the server process's
filesystem permissions. Keep install directories writable only by trusted operators.

The native `require()` callback preserves a caught JavaScript exception even if
C++ unwinds during lookup. A C++ exception on its own becomes
`RequireCallback failed with a C++ exception.` The message omits the underlying
exception text.

Native event dispatch snapshots callback context and function handles before
invocation. Registry changes affect later emissions. Dispatch still visits
callbacks captured for the current emission. The handles borrow the active V8
scope, and the plugin runtime must stay loaded throughout dispatch.

The native permission-result parser reads the case-sensitive keys `Allowed`,
`RejectMessage`, `Reason` and `Message`. The packaged client-connect wrapper
accepts `Allowed` and `RejectMessage`. If a getter throws, the parser logs the
exception and stops looking up message fields for that result. An earlier veto
still applies. The boolean result is the allow or veto decision. Each normal
return commits the final rejection message or an empty string.

Game-event registration prepares the C++ handles and registry entry before
calling SDK `AddListener`. If SDK registration fails or throws, SourceJS removes
the owned entry. Any side effects inside the SDK call can remain.

Removing the last callback for an event retains its map node and V8 handles until
listener rebuilding succeeds. If the rebuild fails or throws, SourceJS restores
the record and attempts to restore the original SDK subscriptions. Any restore
failure is logged and can leave subscriptions incomplete. The original C++
exception, if present, propagates.

`FireGameEvent` uses the same borrowed-handle snapshot. It removes the active
event token after dispatch, including on C++ exception paths. A token collision
leaves the other event's token in place. The SDK callback boundary catches and
logs C++ exceptions. A fatal V8 failure can still terminate the process.

Event-argument getters and setters, including `IsEventEmpty`, translate C++
exceptions to fixed operation-specific JavaScript errors. Their reporter uses
fixed strings and contains secondary C++ exceptions. V8 may still allocate or
terminate fatally. Failed callback-data reads preserve the pending V8 exception.

Game-event keys and string values preserve the full UTF-8 input length and reject
embedded NUL before the SDK call. String values may be empty. Keys must be
nonempty. Output strings are committed after validation succeeds.

Server, client and say-command dispatch snapshot callback handles before each
phase. Client and say filters run first. Their command-registration changes
can affect command callbacks in the same dispatch because those callbacks are
resolved after filtering. Newly registered filters run on a later dispatch.
The plugin must remain loaded throughout each callback.

Failed server-command registration removes a newly inserted record and
unregisters any SDK address before destroying the owner. Prior commands and
callbacks survive a failed attempt to add another callback. Client and
say-command registration removes empty records on storage failure while keeping
prior listeners. Removing the last client-command callback recreates an owned
server command without client flags. If replacement fails, SourceJS restores the
previous owner and attempts to register it again. The callback remains removed,
and re-registration can fail. The failure is logged and a later server-command
registration retries an inactive command.

Runtime getters require the owning thread and isolate. `GetSourceJSObject()`
returns the active plugin's object when available, then the existing root object,
then an empty handle. `GetContext()` returns the stored root context. Returned
handles borrow their V8 scope. `GetCurrentPluginName()` commits the registered
plugin name for a plugin context or an empty name for the root context.
It preserves its output on failure.

`Application::Load()` runs the [SourceJS package entry point](../packages/sourcejs/index.js)
in the root runtime with an application startup marker to call
`AnnounceAvailableUpdate()`. A regular `require("sourcejs")` exposes the lazy
package exports. C++ registers entity lifecycle listeners during startup and
installs player command hooks on the game thread when players and subscribers
are present. The engine's level shutdown callback releases the per-map hooks.

## Mandatory External Libraries

CMake requires SOCI with both SQLite3 and MySQL/MariaDB backend targets. It also
requires redis++, CPR, libcurl 8.16 or later with `WS` and `WSS`, RapidJSON,
OpenSSL Crypto and zlib. CI requests `soci[mysql,sqlite3]` and `curl[websockets]`.
See [External Libraries](external-libraries.md) for dependency setup.

The native module surface is:

- `require("soci")`: SQL sessions, prepared parameter binding, dynamic rows,
  affected-row counts, backend metadata and transactions through
  `soci::session`, `soci::statement` and `soci::values`.
- `require("redis")`: generic RESP commands and dedicated string, key, hash,
  list, set and publish operations through `sw::redis::Redis`.
- `require("cpr")`: HTTP/HTTPS requests through CPR, with redirects, cookies,
  authentication, binary request bodies and raw response bytes.
- `require("socket")` provides TCP client `Connect`, `Close`, `Send` and `Receive`
  operations over bytes. See [Socket API](api/socket.md).
- `require("websocket")` wraps the libcurl-backed client and serializes requests
  per connection. See [WebSocket API](api/websocket.md).

Native I/O requests in these modules require a trailing `Options` object and
`Callback`. `Options.Blocking` defaults to `false`. Each admitted native request
runs on a dedicated worker and delivers its callback on the game thread. With
`Blocking: true`, the game thread waits for that worker and invokes the callback
before the native method returns.

Task and conversion failures invoke `Callback(RequestError, undefined)`. Success
invokes `Callback(null, Result)`. A pending V8 exception makes conversion fail
even if it produced a value. Delivery takes ownership of the registration before
formatting errors or invoking user code. The normal completion pump processes up
to its initial completion count, including when a callback enqueues more work.
If the runtime cannot create an error value, it logs the delivery failure and
releases the registration.

`WaitForAsyncRequest` waits for and delivers the selected pending result in the
current context. `SQLBackend.Open()` uses it through `WaitForRequest` when a
blocking caller joins an asynchronous open. It follows that open's connection
and schema continuations until the blocking caller's callback runs. See
[SQL backend](api/auth-backends-sql.md).

Unloading a script context removes its pending callback registrations. Backend
work can continue, and late results are discarded. After the game thread releases
callback and converter captures, the original worker destroys its native result
and task captures. Frame pumps reap only workers whose cleanup has finished.
Published handles follow the owning module's resource contract.

Shutdown rejects new requests and releases pending registrations and converter
captures without calling them. It acknowledges consumption and joins pending and
retired workers. An active callback acknowledges its result when delivery unwinds,
even after a reentrant stop. A blocking request invokes the callback before waiting
for worker cleanup. Both blocking execution and shutdown can wait for native I/O
and cleanup.

C++ validates required arguments before dispatch. Invalid inputs throw through V8.
Accepted requests report operation failures through the error-first callback.
Native 64-bit integer database and Redis values are exposed as `bigint`.

Each plugin has context-local globals, top-level lexical bindings and module
caches. External resource handles are checked against the owning context. The
plugin manager keeps `module.exports` in the plugin context and calls its exported
cleanup function during unload or reload. The internal listener channel serializes
payloads between plugin contexts.

## Plugin Model

Place the manifest and entry file in the plugin's own directory.

```text
addons/sourcejs/plugins/hello/
  plugin.json
  index.js
```

```json
{
  "Name": "hello",
  "Entry": "index.js",
  "Version": "1.0.0"
}
```

SourceJS looks up the case-sensitive CommonJS exports `Load` after evaluating
the entry and `Unload` before unload or reload. Missing, `undefined` and `null`
exports are optional. A non-function `Load` export, a throwing getter or a
throwing `Load` call causes startup to fail. If reading or calling `Unload`
fails, SourceJS logs the failure and continues cleanup. Lifecycle function
return values are ignored.

```js
const { LogInfo } = require("loggers");

exports.Load = function Load() {
	LogInfo("Hello plugin loaded.");
};

exports.Unload = function Unload() {
	LogInfo("Hello plugin unloaded.");
};
```

For a complete, executable lifecycle example, see the
[commands and ConVars plugin](../examples/plugins/disabled/api-commands-cvars/index.js).
It tracks acquired registrations, attempts every independent release, checks
boolean cleanup results, and preserves both startup and cleanup failures.
Its lifecycle and command callbacks are exercised by the
[commands runtime smoke test](../tools/smoke_commands_runtime.js), including
partial startup, repeated and reentrant cleanup, and temporary public-ConVar
restoration. These controlled-dependency tests do not prove native SDK behavior.

A failed release stays owned by the example for explicit retry while its script
context remains alive. For game-event registrations, preserve engine event and
key names as specified in the [Events API](api/events.md).

## Extension Model

SourceJS loads each native extension into a private V8 isolate and context.
Plugin calls go through host-owned functions that copy supported arguments and
results between isolates. V8 handles, executable closures and shared buffers
remain local to their owning isolate.

```text
addons/sourcejs/extensions/echo/
  extension.json
  bin/
    linux-x86/
      echo.so
    windows-x86/
      echo.dll
```

```json
{
  "Name": "echo",
  "Autoload": false,
  "Author": "RenardDev",
  "Description": "Example SourceJS native extension manifest."
}
```

The directory name identifies the extension. `Binary` overrides the library
path relative to that directory. With no override, the manager selects
`bin/<platform>-<architecture>/<name>.<suffix>` when it exists and otherwise
selects `bin/<name>.<suffix>`. `Autoload` defaults to `true`. Set it to `false`
to exclude the extension from startup loading. `Name`, `Description`,
`Version` and `Author` are metadata.

The manifest keys `Binary` and `Autoload` are case-sensitive. Lowercase
`binary` or `autoload` rejects the manifest, including when a canonical key is
also present. A `Binary` override must be relative and contain no `..`
components. The manifest and binary must resolve inside the extension directory.
Install trusted native libraries because they run inside the server process.

The native extension ABI is versioned independently of the manifest. ABI 3
libraries export `SourceJS_GetNativeExtensionAPI` and report their ABI version,
record size and matching V8 build tag. See
[the public header](../src/sourcejs/public/ISourceJSExtension.h) and
[extension documentation](api/extensions.md).

The extension manager persists enabled state and autoloads enabled extensions
outside `extensions/disabled` whose manifests allow it. It validates the native
ABI before invoking extension code through the runtime. The extension context
supplies the root path, SDK branch, platform, architecture and log callback.
Native binding tables are bounded and namespaced by extension name.

On unload, the manager invalidates cached modules and permanently revokes held
functions. It disposes the extension isolate before closing the library. It tracks
loaded extensions and libraries awaiting cleanup. Shutdown iterates a forward
snapshot of the active registry so each extension can be unloaded independently.

Extensions are managed with the `sjs extensions ...` command tree documented in
[runtime-commands.md](runtime-commands.md).

## Runtime Command Model

`sjs` is registered as a server command during VSP `Load()`. On the server it
shows the command inventory, including version, profiling, diagnostics, module
administration, MiniFastDL and MCP.

The client dispatcher accepts `sjs`, `sjs version`, `sjs plugins list [offset]`
and `sjs extensions list [offset]`. Lists use ten-record pages with offsets
`0`, `10`, `20` and so on. Administrative commands require the server console.
During JavaScript client and say callbacks, a scoped console target mirrors
native log messages to the issuing client. The target ends with the callback
scope. See [Runtime Commands](runtime-commands.md) for the full command reference.

## Object Lifetime Rules

Live wrappers can expose a borrowed Source Engine address as an exact `bigint`.
The engine retains ownership of its storage. Each operation requires current,
valid storage and the native layout expected by the selected SDK. Numeric range
checks cover address arithmetic. The caller must keep the storage mapped and
alive for foreign-memory views and native calls.

- Player slots and edict indices can be reused. Resolve a fresh player after
  disconnects and map changes. Use the player identity required by the API to
  check any saved index. See [`players/entity`](api/players-entity.md).
- For delayed entity work, use the expected serial or native handle where the
  API supports it. An index alone identifies the current occupant of the slot.
  See [`entities/entity`](api/entities-entity.md).
- ConVar views borrow native state. SourceJS unregisters its owned ConVars at
  runtime shutdown. See [`cvars`](api/cvars.md).
- An event's native address is borrowed for the dispatch only. Retain copied
  values when data is needed after the callback. See [`events`](api/events.md).

## Hooking And ABI Calls

`listeners` delivers JavaScript lifecycle and runtime events. `memory/hooks`
uses Detours for function and vtable hooks on x86 and x86_64. The hook manager
supports pre and post callbacks, return overrides and enable or disable state.
A pre-hook can invoke the original through its trampoline.

`CallFunction()` uses Detours `CallAddress()` for direct native calls. Its
`Arguments` contains values. Hook definitions use `Arguments` for ABI types.
The following example checks a registered engine interface against the address
returned by the SDK's `CreateInterface` export.

```js
const { GetAllInterfaceNames, GetInterfaceRecord } = require("interfaces");
const { CallFunction } = require("memory/hooks");
const { GetBinarySymbol } = require("memory/manager");

function IsServerGameDLLInterface(strInterfaceName) {
	return strInterfaceName.startsWith("ServerGameDLL");
}

const strInterfaceName = GetAllInterfaceNames().find(IsServerGameDLLInterface);
if (typeof strInterfaceName !== "string") {
	throw new Error("The current SDK does not expose a ServerGameDLL interface.");
}

const unCreateInterfaceAddress = GetBinarySymbol("server", "CreateInterface");
const InterfaceRecord = GetInterfaceRecord(strInterfaceName);
if (InterfaceRecord === null) {
	throw new Error("The selected ServerGameDLL interface record is unavailable.");
}

const unRegisteredAddress = InterfaceRecord.Address;

if ((typeof unCreateInterfaceAddress !== "bigint") || (unCreateInterfaceAddress <= 0n)) {
	throw new Error("CreateInterface could not be resolved in the server binary.");
}

if ((typeof unRegisteredAddress !== "bigint") || (unRegisteredAddress <= 0n)) {
	throw new Error(`The ${strInterfaceName} registry address is invalid.`);
}

const CallResult = CallFunction({
	Address: unCreateInterfaceAddress,
	Convention: "cdecl",
	ReturnType: "address",
	Arguments: [strInterfaceName, 0n],
	ReturnContext: true,
});
if (CallResult === null) {
	throw new Error("CreateInterface could not be called.");
}

if (CallResult.ReturnValue !== unRegisteredAddress) {
	throw new Error("CreateInterface returned an unexpected address.");
}
```

`CallFunction()` accepts `cdecl`, `stdcall`, `thiscall` and `fastcall`. It
normalizes case and leading underscores and treats `c` as `cdecl`. On x86,
argument placement follows the selected convention and compiler ABI. On x86_64,
the build determines the Windows or System V ABI. Callers may supply input
registers and request the documented post-call snapshot with `ReturnContext: true`.
See [`memory/hooks`](api/memory-hooks.md) for the signature and register contracts.

The `memory/hooks` package exposes `HookType`, `PreHook` and `PostHook` along
with native hook state, callback context and the Detours trampoline address.
`Payload.CallHookTrampoline()` accepts replacement arguments and input registers.
It returns `{ ReturnValue, Registers }` on success. `Registers` contains the
captured fields supported by the active architecture.

[`listeners/tick`](api/listeners-tick.md) provides `Delay`, `Repeat`, `RepeatStatus`
and `GameThreadTask`, driven by the VSP `GameFrame` tick.

## API Shape

Import the named APIs from their documented module paths.

```js
const { LogInfo } = require("loggers");
const { CallFunction, CreateFunctionHook } = require("memory/hooks");
const { Player } = require("players/entity");
```

Public packages are canonical CommonJS `.js` modules:

```text
addons/sourcejs/packages/sourcejs/
  index.js
  commands.js
  memory/
    hooks.js
```

Use the runtime's CommonJS exports and the per-module API documentation for
public signatures, results and SDK availability.

## Implementation Checkpoints

Validate the artifact for the selected SDK, platform and architecture using the
[build verification checklist](build-l4d2.md#build-verification-checklist). The
[VSP smoke test](build-l4d2.md#vsp-smoke-test) covers direct loading and the `sjs`
command, and should be run on the target server branch.

For lifecycle checks, verify engine interface resolution, V8 and module
initialization, extension autoload before plugin autoload, startup script execution
and shutdown cleanup. Check context-local CommonJS state and copied listener
payloads with independent plugin contexts.
