# `require("engines/server")`

> Use the table of contents to review one operation group at a time.

`engines/server` forwards the native operations registered for the selected Source SDK.

Compile-time checks determine which optional root functions are exported. With `ServerAPI` imported, use `typeof ServerAPI.FunctionName === "function"` to check a documented optional export. Runtime interface and lifecycle checks still apply. Some always-registered functions and wrapper methods throw when the selected SDK lacks the operation.

## Table of contents

- [Location and purpose](#location-and-purpose)
- [Import and safety](#import-and-safety)
- [Core state and native objects](#core-state-and-native-objects)
- [Commands and console output](#commands-and-console-output)
- [Visibility, areas, and level state](#visibility-areas-and-level-state)
- [Clients and identity](#clients-and-identity)
- [Entities, transmission, and spatial partitions](#entities-transmission-and-spatial-partitions)
- [Resources, sound, and presentation](#resources-sound-and-presentation)
- [Platform and branch capabilities](#platform-and-branch-capabilities)
- [Returned object contracts](#returned-object-contracts)
- [Practical workflows](#practical-workflows)
- [Lifecycle and ownership](#lifecycle-and-ownership)

## Location and purpose

Use the module for direct server-engine, client, entity, and branch-specific operations. See the [JavaScript entry point](../../packages/sourcejs/engines/server.js) and [native bindings](../../src/sourcejs/modules/ModuleBindings.cpp).

## Import and safety

```js
const ServerAPI = require("engines/server");
```

Use `unAddress` for non-negative `bigint` addresses. The parser requires a value within native `uintptr_t` range. Some operations also reject zero. Address wrappers expose an exact `bigint` in `Address` and a string in `Kind`. Check each signature. `GetServerFromAddress()` also accepts a wrapper and can invoke its `Address` getter. Keep the receiver when calling native wrapper methods, and use only live addresses of the expected native type and extent.

Call these APIs synchronously on the game thread after server initialization. Keep borrowed wrappers on that thread.

Several operations mutate engine-global state, transfer native ownership, disconnect clients, create edicts, or change levels. Keep those calls behind explicit administrator commands and validate the current map/client/entity before invoking them.

### Native errors

Callbacks with a native exception boundary translate C++ failures into JavaScript errors with operation context. An error after engine dispatch can leave the operation in effect. Interpret ordinary `false`, negative indices, empty strings, `null`, and `undefined` using the contract of the individual function.

- `GetClientCVarValue()` and `PrintToClientConsole()` preserve an original `Index` getter exception. They stop before looking up the client, converting the CVar name or message, or calling the engine.
- User-ID, shared-memory index, timescale, and split-screen conversion errors propagate before dispatch. Split-screen indices and slots use V8 `ToInt32` like user IDs. Missing arguments can return `undefined` from `SetTimescale()` and the split-screen queries. The two-argument split-screen lookup converts the first index before checking for the slot.
- Paint values and RLE elements are converted before native mutation, and original JavaScript getter or conversion errors propagate. The RLE input must fit the SDK's signed `int` count and the native buffer size. The callback reserves storage before reading entries and passes the parsed buffer to the engine. The SDK handles RLE interpretation.

## Core state and native objects

Import `ServerAPI` before using the table examples. Run each operation with the live engine objects and prerequisites stated in its contract.

| Export | Contract | Concrete use |
| --- | --- | --- |
| `GetServerConstants()` | Returns `MapLoadType` and optionally `QueryCVarStatus`. The map load keys are `NEW_GAME`, `LOAD_GAME`, `TRANSITION`, and `BACKGROUND`. Query status keys are `Success`, `NotFound`, `Invalid`, and `Protected`. All values are SDK integers. The result and nested records have writable, enumerable, configurable own data properties. Failed installation propagates the original exception or termination without returning a partial object. | `const nSuccessStatus = ServerAPI.GetServerConstants().QueryCVarStatus?.Success;` |
| `GetGlobalVariables()` | Returns a new live view using the same factory as `globals.GetGlobalVariables()`. | `const flCurrentTime = ServerAPI.GetGlobalVariables().CurrentTime;` |
| `GetMaximumClients()` | Reads `CGlobalVars::maxClients`. | `const nMaximumClients = ServerAPI.GetMaximumClients();` |
| `GetMaximumHumanClients()` | Reads the game-specific human slot limit from the selected SDK when available. Falls back to `GetMaximumClients()` if the game does not expose a valid override. Read it again after a mode or map change. | `const nMaximumHumanClients = ServerAPI.GetMaximumHumanClients();` |
| `GetMaximumEntities()` | Reads `CGlobalVars::maxEntities`. | `const nMaximumEntities = ServerAPI.GetMaximumEntities();` |
| `GetServerCount()` | Reads `CGlobalVars::serverCount` on SDKs with that field. | `const nServerCount = ServerAPI.GetServerCount();` |
| `GetServerTime()` | Reads the engine time in `CGlobalVars::curtime`. | `const flCurrentTime = ServerAPI.GetServerTime();` |
| `GetServerTick()` | Reads `CGlobalVars::tickcount`. | `const nCurrentTick = ServerAPI.GetServerTick();` |
| `GetServerTickInterval()` | Reads `CGlobalVars::interval_per_tick` in seconds per tick. Require a positive finite value before deriving a rate. | `const flTickInterval = ServerAPI.GetServerTickInterval();` |
| `GetMapName()` | Reads `CGlobalVars::mapname`. Check map readiness separately. | `const strCurrentMapName = ServerAPI.GetMapName();` |
| `GetGameDirectory()` | Reads the active game directory using a 260-byte buffer and terminates the final byte before UTF-8 decoding. The result can contain a truncated path of up to 259 input bytes. | `const strGameRoot = ServerAPI.GetGameDirectory();` |
| `GetGameDescription()` | Returns a copy of `IServerGameDLL::GetGameDescription()` or `""` for a native null string. A pending JavaScript exception propagates, and result construction or native errors are reported with context. | `const strGameDescription = ServerAPI.GetGameDescription();` |
| `IsDedicatedServer()` | Reports `IVEngineServer::IsDedicatedServer()`. | `const bDedicated = ServerAPI.IsDedicatedServer();` |
| `GetEntityCount()` | Returns `IVEngineServer::GetEntityCount()`. Entity allocation has its own success or failure result. | `const nEntityCount = ServerAPI.GetEntityCount();` |
| `GetClusterCount()` | Returns the BSP cluster count; the export remains present but throws if the selected SDK interface lacks the operation. | `const nClusterCount = ServerAPI.GetClusterCount();` |
| `GetMapEntitiesString()` | Returns a JavaScript string copied from the map entity text, or `null` when the engine returns no text. | `const strEntityLump = ServerAPI.GetMapEntitiesString();` |
| `GetApplicationID()` | Returns the Steam application ID; omitted when the selected SDK lacks `GetAppID`. | `const unApplicationID = ServerAPI.GetApplicationID();` |
| `GetServerVersion()` | Returns the engine server version; omitted when the selected SDK lacks `GetServerVersion`. | `const nServerVersion = ServerAPI.GetServerVersion();` |
| `GetGameServerSteamID()` | Returns a copied server `SteamID` fields object, or `null` when the engine returns no ID; omitted when the selected SDK lacks `GetGameServerSteamID`. A build without `steam/steamclientpublic.h` support throws if this callback is exposed. | `const ServerSteamID = ServerAPI.GetGameServerSteamID();` |
| `GetLaunchOptions()` | Returns a borrowed `KeyValues` handle, or `null` when the engine returns no launch options. SDKs without the operation omit this export. Handle-registration exhaustion returns `undefined`. An unavailable plugin context throws. | `const LaunchOptions = ServerAPI.GetLaunchOptions();` |
| `GetServer()` | Returns a borrowed `IServer` wrapper on SDKs with `IServer` support. | `const Server = ServerAPI.GetServer();` |
| `GetServerFromAddress(unAddress)` | Wraps a live `IServer` through a nonzero `bigint` address in `uintptr_t` range or a wrapper with that `Address`. SDKs without `IServer` omit this export. An exception from the `Address` getter propagates before wrapper construction. | On a supporting branch, rewrap an existing live `Server` view with `const ServerView = ServerAPI.GetServerFromAddress(Server.Address);` |

Each `GetGlobalVariables()` call creates a new JavaScript object. Native accessors resolve global storage when invoked. Use the accessor while that storage remains available. See the [globals reference](globals.md) for the shared view contract.

| Property | Type | Access |
| --- | --- | --- |
| `Address` | `bigint` | Read-only native accessor for the current `CGlobalVars` address. The engine owns the storage. |
| `SDKBranch` | `string` | Ordinary JavaScript property initialized to the compiled SDK branch. |
| `RealTime` | `number` | Live `realtime` in native float storage. Writes require a finite primitive `number` in float range and can round. |
| `FrameCount` | `number` (integer) | Live `framecount`. Writes require an exact native-range integer. |
| `AbsoluteFrameTime` | `number` | Live `absoluteframetime`. Uses the same write validation as `RealTime`. |
| `CurrentTime` | `number` | Live `curtime`. The setter checks the float representation. The caller must preserve engine timing invariants. |
| `FrameTime` | `number` | Live `frametime`. The setter accepts any finite primitive number in native float range. |
| `MaximumClients` | `number` (integer) | Live `maxClients`. Writes check integer representation only. Use engine controls for client capacity changes. |
| `TickCount` | `number` (integer) | Live `tickcount`. Writes check integer representation only. The caller must preserve valid tick progression. |
| `IntervalPerTick` | `number` | Live `interval_per_tick` in seconds. Writes validate the float representation and update only that field. |
| `InterpolationAmount` | `number` | Live `interpolation_amount`. Writes validate the float representation. |
| `SaveRestoreDataAddress` | `bigint` | Live `pSaveData` address. Writes accept a non-negative `bigint` in `uintptr_t` range, including zero. The caller must ensure the target is valid for the engine and remains live. |
| `MapName` | `string` | Current map name through a native getter. Check map readiness separately. |
| `MapVersion` | `number` (integer) | Live `mapversion`. Writes require an exact native-range integer and change only the global field. |
| `StartSpot` | `string` | Live `startspot` string through a native getter. |
| `MapLoadType` | `number` (integer) | Live `eLoadType`. Writes update the field and require an integer from `MapLoad_NewGame` through `MapLoad_Background`, inclusive. |
| `MapLoadFailed` | `boolean` | Optional accessor installed when the SDK declares `bMapLoadFailed`. A write requires a primitive boolean and SDK assignment support, otherwise it throws. |
| `IsDeathmatch` | `boolean` | Live `deathmatch`. A primitive boolean write changes only the global field. |
| `IsCooperative` | `boolean` | Live `coop`. A primitive boolean write changes only the global field. |
| `IsTeamplay` | `boolean` | Live `teamplay`. A primitive boolean write changes only the global field. |
| `MaximumEntities` | `number` (integer) | Live `maxEntities`. An exact native-range integer write changes only the global field. |

Optional SDK members include `AbsoluteFrameStartTimeStandardDeviation`, `ServerCount`, `EdictArrayAddress`, `MapGroupName`, `SimulatedTicksThisFrame`, `NetworkProtocol`, `IsClient()`, `IsRemoteClient()`, and `GetNetworkBase(nTick, nEntityIndex)`. Check for the member before use. `GetNetworkBase()` validates native-range signed integers for both arguments. Verify the entity index against the current engine state.

## Commands and console output

| Export | Contract | Concrete use |
| --- | --- | --- |
| `ExecuteServerCommand(strCommand)` | Requires a non-empty string, appends a newline, and calls `ServerCommand` followed by `ServerExecute` on the shared command buffer. Returns `true` after both engine calls return. | `const bCommandSubmitted = ServerAPI.ExecuteServerCommand("status");` |
| `QueueServerCommand(strCommand)` | Requires a non-empty string, appends `;`, and submits it to `ServerCommand`. Returns `true` after submission. The engine executes the buffer separately. | `const bCommandQueued = ServerAPI.QueueServerCommand("exec sourcejs.cfg");` |
| `InsertServerCommand(strCommand)` | Requires a non-empty string, appends `;`, and submits it to native `InsertServerCommand`. Returns `true` after submission. The engine executes the buffer separately. | `const bCommandInserted = ServerAPI.InsertServerCommand("echo SourceJS ready");` |
| `ExecuteClientCommand(ClientOrIndex, strCommand, bServerSide?)` | Requires a primitive command string with a non-empty full UTF-8 conversion and a connected client. A failed index conversion or negative result returns `undefined` unless conversion threw. Omit `bServerSide` or pass a nullish value for `false`. A supplied non-nullish value must be boolean. `false` prefers plugin helpers when available and falls back to the engine. `true` selects the engine directly. A successful result reports submission. | For a validated connected player at index 1, use `const bClientCommandResult = ServerAPI.ExecuteClientCommand(1, "play ui/buttonclick.wav", true);` |
| `ExecuteClientCommandKeyValues(Client, KeyValues)` | Requires a connected client and a registered root KeyValues hierarchy owned by the current plugin context. Captures the native client handle before reading KeyValues getters. Checks identity and connectivity again before releasing the hierarchy to the engine and calling `ClientCommandKeyValues`. Returns `true` on submission. SDKs without the method omit this export. | Given live `CurrentPlayer` and owned `CommandHierarchy`, use `const bSubmitted = ServerAPI.ExecuteClientCommandKeyValues(CurrentPlayer, CommandHierarchy);` Discard the hierarchy handle after transfer. |
| `PrintToClientConsole(ClientOrIndex, strMessage)` | Requires a primitive string and connected client. Empty text is valid. `ClientPrintf` receives the NUL-terminated UTF-8 prefix with the supplied line endings. A failed index conversion or negative result returns `undefined` unless conversion threw. `true` reports that the native call returned. | For a validated connected player at index 1, use `const bMessageResult = ServerAPI.PrintToClientConsole(1, "SourceJS diagnostics complete\n");` |
| `PrintDeveloperOverlayLine(nConsolePosition, strConsoleMessage)` | Calls `Con_NPrintf` and returns `true`; omitted without that SDK method. This basic callback does not require `con_nprint.h`. A successful call does not guarantee a visible overlay. | `const bOverlaySubmitted = ServerAPI.PrintDeveloperOverlayLine(2, "SourceJS: trace active");` |
| `PrintDeveloperOverlayLineExtended(DeveloperOverlayInformation, strConsoleMessage)` | Calls `Con_NXPrintf` with required `Index`, `TimeToLive`, Vector-compatible `Color`, and boolean `FixedWidthFont` fields; returns `true` after the call, not visibility confirmation. Omitted without the SDK method; an exposed callback throws without `con_nprint.h` support. | `const bExtendedOverlaySubmitted = ServerAPI.PrintDeveloperOverlayLineExtended({ Index: 3, TimeToLive: 2, Color: { X: 0, Y: 1, Z: 0 }, FixedWidthFont: true }, "SourceJS OK");` |
| `PrintEngineLog(strMessage)` | Requires a primitive message string whose native UTF-8 prefix before the first NUL is nonempty, and passes only that prefix to `LogPrint` without appending a newline. Returns `true` after the call, not confirmation of log persistence. | `const bLogSubmitted = ServerAPI.PrintEngineLog("[SourceJS] round initialized\n");` |

Command APIs forward text directly to the engine. A NUL byte ends the native command or log text. Use fixed, trusted commands without NUL and keep untrusted player data separate. For logging, keep secrets out of the message and sanitize untrusted line endings to preserve record boundaries.

`ExecuteClientCommandKeyValues()` stops before transfer if client or hierarchy preparation fails, including an original `Index` or `Handle` getter exception. A still-valid hierarchy remains owned by the plugin until transfer. The recursive handle parser may reread a getter while resolving the argument and stops before inspecting a value at depth 16, starting at depth zero. The transfer uses the already resolved handle.

## Visibility, areas, and level state

Map validity and the model, decal, and generic precache checks share the `engines/server precache/map check` diagnostic. Visibility and portal arguments are parsed before native dispatch, and original JavaScript getter or conversion errors propagate. Where specified, V8 `ToInt32` can coerce, truncate, or wrap the input before range checks. Returned PVS arrays copy the current bytes. Changes to the shared accumulator can persist after a later result-construction error.

| Export | Contract | Concrete use |
| --- | --- | --- |
| `ChangeLevel(strMapName, strLandmark?)` | Requires a non-empty map name. Omitted or nullish landmarks become a null native string. An empty string remains empty. Returns `true` after the native request returns. | For an administrator-selected installed map, use `const bLevelChangeRequested = ServerAPI.ChangeLevel("c1m2_streets");` |
| `IsMapValid(strResourceName)` | Returns whether native `IsMapValid` reports nonzero for a non-empty map name. | `const bMapValid = ServerAPI.IsMapValid("c1m2_streets");` |
| `GetInstalledMaps()` | Lists distinct valid names in ascending order from `maps/*.bsp` in the engine's `GAME` search path. The search covers only that directory and strips `.bsp` from the names. Returns `[]` for no matches and throws if the engine filesystem is unavailable. | `const vecMaps = ServerAPI.GetInstalledMaps();` |
| `IsInEditMode()` | Returns whether native `IsInEditMode` reports nonzero. | `const bEditing = ServerAPI.IsInEditMode();` |
| `GetClusterForOrigin(Origin)` | Parses a Vector-compatible position and returns the signed native cluster result. Coordinate-getter errors propagate before the native query. | For a known world position, use `const nClusterIndex = ServerAPI.GetClusterForOrigin({ X: 0, Y: 0, Z: 0 });` Validate the result against the current BSP before using it as an index. |
| `GetPVSForCluster(nClusterIndex)` | Applies V8 `ToInt32` then requires the index to be inside the loaded BSP. Returns `{ RequiredBytes, Bytes }` with `Bytes` copied into a `Uint8Array` of the final native length. Rejects sizes above 1 MiB and retries once if the initial buffer is too small. Defines `RequiredBytes` then `Bytes` as own writable, enumerable, configurable data fields. | With a validated current-map cluster, use `const PVS = ServerAPI.GetPVSForCluster(nClusterIndex);` |
| `CheckOriginInPVS(Origin, PVSBytes)` | Copies a non-empty `ArrayBuffer` or view of native signed length and returns the engine's point-in-PVS result. The caller must supply complete PVS data for the current map. | With current-map `PVS`, use `const bOriginInPVS = ServerAPI.CheckOriginInPVS({ X: 0, Y: 0, Z: 0 }, PVS.Bytes);` Use tracing for line of sight. |
| `CheckBoxInPVS(MinimumBounds, MaximumBounds, PVSBytes)` | Tests a box against copied PVS bytes using the point test's buffer checks. The caller must order the bounds and express them in world space. | Supply ordered world-space bounds and complete current-map PVS data. |
| `GetMulticastRecipients(bUsePAS, Origin)` | Requires a primitive boolean and Vector-compatible origin; returns an array of set recipient indices from 1 through `ABSOLUTE_PLAYER_LIMIT - 1`. PAS/PVS selection does not confirm actual sound delivery or continued client connectivity. The installed callback throws without `bitvec.h` and `ABSOLUTE_PLAYER_LIMIT`. | For a known current-map position: `const vecPASRecipients = ServerAPI.GetMulticastRecipients(true, { X: 0, Y: 0, Z: 0 });` |
| `ResetPVS(nPVSByteCount?)` | Requires a positive current cluster count, replaces the shared accumulator, calls native `ResetPVS`, and returns a copied `Uint8Array`. Omitted or nullish size uses the current cluster count rounded up to bytes. A supplied size uses V8 `ToInt32` and must resolve to 1 through 1,048,576. The caller must ensure an override covers the map's PVS. SDKs without the method omit this export. | Use the map-derived size with `const arrAccumulatedPVS = ServerAPI.ResetPVS();` |
| `AddOriginToPVS(Origin)` | Requires a non-empty shared accumulator from `ResetPVS`, adds the native origin, and returns a copy in a `Uint8Array`. SDKs without the method omit this export. | After resetting for the current map, use `const arrUpdatedPVS = ServerAPI.AddOriginToPVS({ X: 0, Y: 0, Z: 0 });` Coordinate access with other accumulator users. |
| `SetAreaPortalState(nAreaPortalNumber, bIsAreaPortalOpen)` | Parses the portal number and requires a primitive boolean, mapped to native 0/1. Calls `SetAreaPortalState` and returns `true` without validating portal membership or confirming the resulting state. | Only for a verified portal in the current map: `const bPortalStateSubmitted = ServerAPI.SetAreaPortalState(12, true);` |
| `SetAreaPortalStates(vecAreaPortalNumbers, vecAreaPortalOpenStates)` | Requires non-empty, equally sized arrays with a count that fits native `int`. Parses portal numbers and converts primitive boolean states to native 0 or 1. Copies both arrays before one native call and returns `true` after that call. SDKs without the bulk operation omit this export. | For verified current-map portals, use `const bPortalStatesSubmitted = ServerAPI.SetAreaPortalStates([12, 13], [true, false]);` |
| `IsHeadNodeVisible(nHeadNodeIndex, PVSBytes)` | Parses the head-node index, copies a nonempty `ArrayBuffer` or view with length fitting native `int`, and returns whether `CheckHeadnodeVisible` reports nonzero. Does not validate the node against the BSP or the buffer against map-required size/provenance. | For a verified `nHeadNodeIndex` and matching current-map `arrPVSBytes`: `const bVisibleInPVS = ServerAPI.IsHeadNodeVisible(nHeadNodeIndex, arrPVSBytes);` This is not a line-of-sight test. |
| `AreAreasConnected(nFirstAreaNumber, nSecondAreaNumber)` | Parses both area numbers and returns whether native `CheckAreasConnected` reports nonzero; the binding does not validate area membership in the current BSP. Omitted when the selected SDK lacks the method. | For two verified current-map areas: `const bConnected = ServerAPI.AreAreasConnected(2, 5);` |
| `GetAreaForOrigin(Origin)` | Parses a Vector-compatible position and returns the signed native `GetArea` result unchanged; validate it before using it as an area or array index. | For a known current-map position: `const nAreaNumber = ServerAPI.GetAreaForOrigin({ X: 0, Y: 0, Z: 0 });` |
| `GetAreaBits(nAreaNumber)` | Parses the area number without checking BSP membership, calls the engine with zero-initialized `MAX_AREA_STATE_BYTES` storage, and returns a copied `Uint8Array` of that full size. Omitted without the SDK method; an installed callback throws without `MAX_AREA_STATE_BYTES`. | Given a verified current-map area: `const arrAreaBits = ServerAPI.GetAreaBits(nAreaNumber);` |
| `GetAreaPortalPlane(Origin, nAreaPortalKey)` | Parses a Vector-compatible origin and portal key without validating key membership in the BSP. Returns `{ Normal, Distance }` on native success or `null` on native failure; inspect the result before reading fields. The success record defines own enumerable, writable, configurable data fields in `Normal`, `Distance` order; inherited setters are bypassed. Omitted without the SDK method; an installed callback throws without `VPlane` support. | For a verified current-map portal and position: `const Plane = ServerAPI.GetAreaPortalPlane({ X: 0, Y: 0, Z: 0 }, 12);` |
| `LoadGameState(strMapName, bCreatePlayers?)` | Requires a nonempty map string and an optional primitive boolean; omitted/nullish `bCreatePlayers` defaults to true. Returns the native saved-state load result, not a transactional rollback guarantee. Omitted when unsupported by the SDK. | Only in the appropriate saved-state lifecycle for an installed map: `const bGameStateLoaded = ServerAPI.LoadGameState("d1_trainstation_01", true);` |
| `LoadAdjacentEntities(strOldLevelName, strLandmarkName)` | Requires two nonempty strings and calls native `LoadAdjacentEnts`; returns `true` after the call, not a separate success or entity-count result. Omitted when unsupported by the SDK. | Only during a valid transition with matching level and landmark: `const bAdjacentEntitiesRequested = ServerAPI.LoadAdjacentEntities("d1_trainstation_01", "landmark_a");` |
| `ClearSaveDirectoryAfterClientLoad()` | Calls native `ClearSaveDirAfterClientLoad` and returns `true` without inspecting the resulting save directory. The binding does not wait for client loading or validate that cleanup is appropriate. | At the reviewed engine post-load point, on a branch exposing this operation: `const bCleanupSubmitted = ServerAPI.ClearSaveDirectoryAfterClientLoad();` Do not use it as a generic file cleanup command. |
| `SetPaused(bPaused, bForcePauseState?)` | Requires primitive booleans; omitted/nullish `bForcePauseState` defaults to false. Calls native `Pause` and returns `true` without reading back the pause state; omitted when unsupported by the selected SDK. | Administrator-controlled request: `const bPauseRequested = ServerAPI.SetPaused(true, false);` |
| `IsPaused()` | Returns the native engine pause-state boolean at the time of the call. | `const bPaused = ServerAPI.IsPaused();` |
| `GetTimescale()` | Returns the native timescale as a JavaScript `number` through a float intermediate, without validating the returned range or finiteness; omitted when unsupported by the SDK. | `const flPreviousTimescale = ServerAPI.GetTimescale();` |
| `SetTimescale(flTimescale)` | An omitted argument returns `undefined` without native dispatch; otherwise converts the argument to a finite native-range float, then calls `SetTimescale` or the SDK's `SetGameTimescale` fallback. Does not require a positive value or read back the result; `true` reports completion of the native call. Omitted when unsupported by the SDK. | Administrator-controlled request using a game-supported value: `const bTimescaleRequested = ServerAPI.SetTimescale(0.5);` |
| `ValidateHostSession()` | Calls native `HostValidateSession` and returns `true`; this is not a returned session-validity verdict. Omitted when unsupported by the SDK. | At the appropriate host-session lifecycle point: `const bSessionValidationRequested = ServerAPI.ValidateHostSession();` |
| `RefreshScreenIfNecessary()` | Calls native `RefreshScreenIfNecessary` and returns `true`; the binding does not confirm that a screen refresh occurred or control its timing. Omitted when unsupported by the SDK. | `const bScreenRefreshRequested = ServerAPI.RefreshScreenIfNecessary();` |
| `EndMultiplayerGame()` | Calls native `MultiplayerEndGame` and returns `true` without independently confirming game termination. Omitted when unsupported by the SDK. | Administrator-controlled request at an appropriate game lifecycle point: `const bGameEndRequested = ServerAPI.EndMultiplayerGame();` |
| `SetServerHibernation(bHibernating)` | Requires a primitive boolean and calls `IServerGameDLL::ServerHibernationUpdate`, or `SetServerHibernation` as a fallback. Returns `true` after the call without confirming engine hibernation state; omitted without either SDK method. | At the appropriate server lifecycle point: `const bHibernationRequested = ServerAPI.SetServerHibernation(false);` |
| `ReserveServerForQueuedGame(strQueuedGameReservationPayload)` | Requires a primitive string and forwards its NUL-terminated UTF-8 prefix, including an empty prefix; returns the native reservation boolean. Embedded NUL is not rejected. The binding neither parses JSON nor validates the payload schema. Omitted when unsupported by the SDK. | With a trusted payload matching the selected engine's reservation contract: `const strReservationPayload = "<trusted reservation payload>"; const bServerReserved = ServerAPI.ReserveServerForQueuedGame(strReservationPayload);` |

## Clients and identity

Verify that an index still identifies the intended client before using it. Where an
operation accepts an object with an `Index` getter, a getter exception propagates
before the native lookup. Client indices, session user IDs and account IDs have
separate meanings.

| Export | Contract | Concrete use |
| --- | --- | --- |
| `GetClientCVarValue(PlayerOrIndex, strCVarName)` | Reads an exact native-range integer `number` or an object's `Index`; unrecognized selectors resolve to `-1`, while getter errors propagate. Requires a nonempty primitive string name; the native query consumes its NUL-terminated UTF-8 prefix, and embedded NUL is not rejected. Returns a copied native string; nonpositive indices and null native results produce an empty string, indistinguishable from an empty value. The binding does not check positive-index bounds or connectivity here. | For a verified connected player at index 1: `const strRate = ServerAPI.GetClientCVarValue(1, "rate");` |
| `GetPlayerInformation(Player)` | Resolves an index from a number or index-bearing object, rejects negative indices, and delegates the lookup to the engine without an upper-bound or connectivity check. Returns a copied fields object with own data properties on native success or `null` on native failure; it is not a live view or an authentication verdict. Omitted without the SDK method; an exposed callback throws without `player_info_t` support. | For a verified current player index, then check for `null`: `const PlayerInformation = ServerAPI.GetPlayerInformation(1);` |
| `GetClientSteamID(PlayerOrIndex, bValidatedOnly?)` | Resolves an index from a number or index-bearing object and requires an index in `1..maxClients` with a nonfree edict. An original `Index` getter error stops before native lookup. Returns copied SteamID fields or `null` for a null native result. Omitted/nullish `bValidatedOnly` defaults to false; a provided value must be boolean. The flag is passed only to the SDK's two-argument overload and is ignored by the one-argument fallback, so true alone does not prove validation. Omitted without the SDK method; an exposed callback throws without SteamID header support. | For a verified current client, then check for `null` and the SDK's authentication contract: `const SteamID = ServerAPI.GetClientSteamID(1, true);` |
| `GetClientXUID(ClientOrIndex)` | Resolves an index from a number or index-bearing object and requires a positive index with a nonfree edict; the edict lookup follows index resolution. The callback does not separately verify `maxClients`, connectivity, or authentication. Returns the native result converted to unsigned 64-bit `bigint`, including zero if supplied by the engine. Omitted when unsupported by the SDK. | For a verified current client: `const unXUID = ServerAPI.GetClientXUID(1);` Keep it as `bigint` rather than converting to a potentially imprecise `number`. |
| `GetPlayerNetworkChannelInformation(nPlayerIndex)` | Requires a positive signed-32-bit `number` index and returns a borrowed native netchannel-info view, or `null` when `GetPlayerNetInfo` returns null. The binding does not separately check the maximum client index here. Accessors use the receiver's native address; retaining the JavaScript view does not retain the channel. Do not reuse it after disconnection or channel replacement. | For a verified current client: `const flOutgoingLatency = ServerAPI.GetPlayerNetworkChannelInformation(1)?.LatencyOutgoing;` A null view produces `undefined`, not zero latency; optional chaining does not protect against a stale native address. |
| `GetClientCrossPlayPlatform(nClientIndex)` | Applies V8 `ToInt32` conversion, including coercion, truncation and wrapping, then requires a positive result. Missing arguments are rejected; original conversion errors stop before native dispatch. No independent maximum-client-index or connectivity check. Returns the native platform code converted to `int`; interpret codes using the selected SDK, not a project-wide assumed enumeration. Omitted when unsupported by the SDK. | For a verified current client: `const nPlatform = ServerAPI.GetClientCrossPlayPlatform(1);` |
| `IsClientFullyAuthenticated(Client)` | Resolves an edict and returns the native engine authentication boolean. This is not a plugin permission check or a guarantee of later connectivity; pass a verified current client. Omitted without the SDK method; an exposed old-console callback throws as unsupported. | `const bClientFullyAuthenticated = ServerAPI.IsClientFullyAuthenticated(1);` |
| `StartClientCVarQuery(Client, strCVarName)` | Resolves an edict and requires a primitive name string with a nonempty native UTF-8 prefix before the first NUL. Submits through `IServerPluginHelpers` and throws if that interface is unavailable. Completion reported by the engine reaches `RegisterQueryCVarValueFinishedListener`. Returns the signed native cookie unchanged, not the CVar value or status. Compare it to the SDK's invalid-cookie sentinel and correlate completion with that cookie; this call does not subscribe a JavaScript callback. Omitted without SDK support; an exposed Dark Messiah callback throws as unsupported. | For a verified current client with completion handling already arranged: `const nQueryCookie = ServerAPI.StartClientCVarQuery(1, "cl_language");` |
| `IsUserIDInUse(nUserID)` | Applies V8's signed 32-bit integer conversion (JavaScript `ToInt32` semantics) and returns the engine's current in-use boolean; the binding does not require a positive ID. Use a session user ID, not a client index or SteamID. This does not establish authentication or future connectivity. Omitted when unsupported by the SDK. | With `PlayerInformation` from `GetPlayerInformation`: `const bUserIDActive = PlayerInformation ? ServerAPI.IsUserIDInUse(PlayerInformation.UserID) : false;` |
| `GetUserLoadingProgress(nUserID)` | Applies the same signed 32-bit integer conversion to a user ID and returns native `GetLoadingProgressForUserID` as an integer, without normalizing its range or checking that the ID is active. Interpret progress and sentinel values using the selected SDK; do not assume a fraction or percentage. Omitted when unsupported by the SDK. | With `PlayerInformation` from `GetPlayerInformation`: `const nLoadingProgress = PlayerInformation ? ServerAPI.GetUserLoadingProgress(PlayerInformation.UserID) : null;` Null here means no player information, not zero progress. |
| `CreateFakeClient(strFakeClientName)` | Requires a primitive name string whose native UTF-8 prefix before the first NUL is nonempty, and passes only that prefix to native `CreateFakeClient`; returns an edict wrapper, or `null` for a null native result. Wrapper-construction failure propagates a pending JavaScript exception, or returns `undefined` when none is pending. Native creation precedes wrapper construction, and the callback does not remove the client if wrapping fails. The wrapper does not own the client's lifetime or guarantee game-specific bot setup. Native edict address records copy `Kind` and `ClassName` into owned JavaScript strings and create own data properties without invoking inherited setters; non-writable prototype fields do not block construction. This preserves the string snapshot, not the lifetime of the reported entity/address. | Administrator-controlled creation with lifecycle handling arranged: `const BotEdict = ServerAPI.CreateFakeClient("SourceJS Bot");` Check for a non-nullish object before use; a missing wrapper does not prove that no client was created. |
| `CreateFakeClientWithOptions(strFakeClientName, bReportFakeClient?)` | Requires a primitive string with a nonempty native UTF-8 prefix before any NUL; omitted/nullish reporting flag defaults to true, otherwise it must be a primitive boolean. Forwards to native `CreateFakeClientEx` and returns an edict wrapper or `null` for native creation failure. Like `CreateFakeClient`, wrapper-construction failure can throw or return `undefined`, and does not roll back native creation. Its edict record uses the same string-snapshot and borrowed-address lifetime policy as `CreateFakeClient`. Omitted when unsupported by the SDK. | With administrator approval and client lifecycle handling arranged: `const BotEdict = ServerAPI.CreateFakeClientWithOptions("Director Bot", false);` Check for a non-nullish object; reporting semantics depend on the selected engine. |
| `SetFakeClientCVarValue(Client, strCVarName, strCVarValue)` | Resolves an edict, then requires primitive name and value strings. Converts each to its UTF-8 prefix before the first NUL; the name prefix must be nonempty, while the value prefix may be empty. Calls `SetFakeClientConVarValue` with those prefixes. The callback does not independently verify fake-client status or read back the value; `true` reports the native call. | With `BotEdict` from creation and its current fake-client identity verified: `const bFakeClientCVarSubmitted = BotEdict ? ServerAPI.SetFakeClientCVarValue(BotEdict.Index, "name", "SourceJS Bot") : false;` |
| `FadeClientVolume(Client, flFadePercent, flFadeOutSeconds, flHoldTime, flFadeInSeconds)` | Resolves an edict and converts four finite, float-range numeric values before calling the engine. If any numeric argument is an object, conversion can run JavaScript: the callback captures the original full entity handle before conversion, then requires the same live entry/serial and refreshes the edict before dispatch. Removal, replacement, or an unavailable handle rejects the call after successful numeric conversion; original conversion errors take precedence. Primitive numeric arguments do not add a handle requirement. This identity check does not pin native storage or validate percentage/time policy or independently check client connectivity; `true` reports the native call, not playback or completion. | For a verified connected client, with the percentage chosen according to the target SDK and nonnegative times in seconds: `const bVolumeFadeSubmitted = ServerAPI.FadeClientVolume(1, 25, 0.5, 1, 0.5);` |
| `IsSplitScreenPlayer(nPlayerIndex)` | Applies V8 `ToInt32` conversion, including coercion, truncation and wrapping, and returns the native boolean. An omitted argument returns `undefined` without native dispatch. The callback does not independently check the player range or connectivity; omitted when unsupported by the selected SDK. | With a verified current player index: `const bSplitScreen = ServerAPI.IsSplitScreenPlayer(2);` |
| `GetSplitScreenPlayerAttachment(nPlayerIndex)` | Applies V8 `ToInt32` conversion, including coercion, truncation and wrapping, to `nPlayerIndex`, then wraps the result of `GetSplitScreenPlayerAttachToEdict`, or returns `null` for a null native result. An omitted argument returns `undefined` without native dispatch; conversion errors propagate without native dispatch. The wrapper borrows engine storage; the callback does not independently check the player range or connectivity. Omitted when unsupported by the selected SDK. | With a verified current player index, check the result before use and do not retain it past the edict's lifetime: `const ParentEdict = ServerAPI.GetSplitScreenPlayerAttachment(2);` |
| `GetSplitScreenPlayerForEntity(nEntityIndex, nSplitScreenSlot)` | Converts `nEntityIndex` first, then `nSplitScreenSlot`, using V8 `ToInt32` conversion, including coercion, truncation and wrapping, then wraps the result of `GetSplitScreenPlayerForEdict`, or returns `null` for a null native result. With no arguments returns `undefined`; with only the entity index it converts that argument before returning `undefined` for the missing slot. Conversion errors propagate without native dispatch. Neither entity nor slot bounds are independently checked; the wrapper borrows engine storage. Omitted when unsupported by the selected SDK. | With a verified current entity and valid attached slot, check the result before use and respect the edict's lifetime: `const ChildEdict = ServerAPI.GetSplitScreenPlayerForEntity(1, 0);` |
| `GetAttachedSplitScreenUserCount(nEntityIndex)` | Applies V8 `ToInt32` conversion, including coercion, truncation and wrapping, to `nEntityIndex` and returns the native integer from `GetNumSplitScreenUsersAttachedToEdict`. An omitted argument returns `undefined` without native dispatch; conversion errors propagate without native dispatch. The callback does not independently validate entity bounds or normalize the result; omitted when unsupported by the selected SDK. | With a verified current entity index: `const nAttachedUserCount = ServerAPI.GetAttachedSplitScreenUserCount(1);` |
| `SendPaintMapDataToClient(ClientOrIndex)` | Resolves a positive client index from a number or index-bearing object, requires a nonfree edict, and calls `SendPaintmapDataToClient`. There is no separate maximum-client or connectivity check; `true` reports the native call, not delivery. Omitted when unsupported by the selected SDK. | For a verified connected client during the appropriate paint-map lifecycle: `const bPaintMapSubmitted = ServerAPI.SendPaintMapDataToClient(1);` |

Check for an object before reading returned fields or passing an edict to another
operation. The edict-returning calls can return `undefined` if wrapper construction
fails without a pending JavaScript exception. Fake-client creation may take effect
before wrapping fails. Edict wrappers borrow engine storage. Reacquire and validate
the edict after a lifecycle change.

### `IServer` object

`GetServer()` builds a wrapper around the cached native address when one is
available. A cache hit skips discovery and lifetime validation. On a miss, the
resolver requires `IVEngineServer`, tries the SDK's direct `GetIServer()` if
available, and continues to packaged discovery if that method is absent or
returns null.

Packaged discovery reads `[IServer]` in
`SOURCE_DATA_ROOT/memory/<engine-group>/GlobalAddresses.ini`. It resolves a
symbol or byte pattern in the loaded binary, applies the signed `offset`, and
follows `level` native-width addresses. On x64, field selection tries
`<field>_<platform>64`, then `<field>_<platform>`, then `<field>`. For example,
`identifier_linux64` takes precedence over `identifier_linux` and `identifier`.
These spellings belong to the INI format. On x64 a byte pattern requires an
explicit `identifier_<platform>64`. The loader rejects malformed or duplicate
records, invalid offsets or counts, and accessor-based records. Pattern scans
use readable mapped ranges. Each indirect read must copy a complete
native-width address.

If packaged discovery cannot resolve the server, SourceJS consults `sdktools.games` in the active [startup snapshot](memory-gamedata.md), or existing local GameData when no snapshot is available. On Windows x86, `master.games.txt` selects the file for the active game directory. The fallback requires that file's `CreateFakeClient_Windows` signature and `sv` offset, and a `CreateFakeClient` vtable slot derivable from the selected SDK. It verifies the method bytes before reading the embedded address and does not substitute another game's recipe. Other Windows architectures do not use this instruction format. The non-Windows fallback resolves `@`-prefixed symbols, not byte patterns. Discovery still depends on data matching the installed engine build: range checks do not establish that a signature identifies the intended native object. Successful discovery populates the cache; the stored address remains borrowed, and caching does not extend server lifetime.

`GetServer()` and `GetServerFromAddress()` create the same wrapper for a
borrowed `IServer`. `Address` is the native address as a `bigint`. `Kind` is the
descriptive string `"iserver"`. Methods read the address from their receiver and
queries read live engine state. Keep calls qualified on the wrapper and use it
only while its original address identifies the live server.

`GetServerFromAddress()` requires a verified live `IServer` address. Supply a
nonzero `bigint` that fits native `std::uintptr_t`, either directly or in the
`Address` property of a supported object. If ordinary discovery suffices, call
`GetServer()`. It throws an `Error` when discovery fails.

Server and client wrappers install `Address` and `Kind` as own writable,
enumerable, configurable data properties. `IServer` installs the methods below
with the same attributes. Construction bypasses inherited setters and
non-writable prototype fields.

An exception from the receiver's `Address` getter stops native dispatch.
Caught C++ failures in the queries, setters, disconnect and wrapper factories
follow the JavaScript exception policy above. A native mutation or disconnect
can take effect before a later step fails.

If result construction fails in `GetServer()`, `GetServerFromAddress()`,
`GetClient()` or `GetNetworkStatistics()`, the call propagates a pending
JavaScript exception or returns `undefined`. Check for a complete object before
using the result.

| Method | Result or effect |
| --- | --- |
| `GetConnectedClientCount()` | Current native integer client count from `IServer::GetNumClients()`, not a count restricted to authenticated human players. |
| `GetProxyClientCount()` | Native integer count of attached HLTV proxies from `IServer::GetNumProxies()`. |
| `GetFakeClientCount()` | Native integer fake-client/bot count from `IServer::GetNumFakeClients()`. |
| `GetMaximumClients()` | Current native integer client limit from `IServer::GetMaxClients()`, not the number of free slots or allocated client objects. |
| `GetAllocatedClientCount()` | Native integer client-slot count from `IServer::GetClientCount()`, including used and unused slots; not the connected-client count. |
| `GetUDPPort()` | Native port converted to an integer, preferring `GetLocalUDPPort()` and falling back to `GetUDPPort()`. No independent port-range validation; throws when neither getter is supported by the selected SDK. |
| `GetServerTime()` | Current game-world time from `IServer::GetTime()`, returned from a native float; not wall-clock time or a cross-map monotonic clock. |
| `GetServerTick()` | Current game-world tick from `IServer::GetTick()`, returned as a native integer; not a lifetime-monotonic sequence identifier. |
| `GetServerTickInterval()` | Native float tick interval in seconds from `IServer::GetTickInterval()`. The binding does not validate positivity before returning it. |
| `GetServerTimescale()` | Current `IServer::GetTimescale()` value converted through a native float, without result-range validation; throws when the selected SDK lacks that getter. |
| `GetServerSpawnCount()` | Native integer from `IServer::GetSpawnCount()`. Do not treat this counter alone as proof that a retained native address is still valid. |
| `GetServerClassCount()` | Native integer class count from `IServer::GetNumClasses()`, not a JavaScript class inventory. |
| `GetServerClassBitCount()` | Native integer class-ID bit count from `IServer::GetClassBits()`. |
| `GetRealPlayerCount()` | Native integer from `IServer::GetNumPlayers()`. The binding does not independently filter clients or verify authentication; interpretation follows the target engine. |
| `GetServerName()` | Copies the public server name from `IServer::GetName()` into a JavaScript string; a null native string becomes `""`. |
| `GetMapName()` | Copies the current BSP map name from `IServer::GetMapName()` into a JavaScript string; a null native string becomes `""`. This query alone does not establish map readiness. |
| `GetServerPassword()` | Copies `IServer::GetPassword()` into a JavaScript string; a null native string becomes `""`. Treat the result as a secret: do not log, dump, or expose it to clients. |
| `IsServerActive()` | Current native `IServer::IsActive()` boolean; does not establish readiness of every subsystem. |
| `IsServerLoading()` | Current native `IServer::IsLoading()` boolean; querying does not wait for loading to finish. |
| `IsDedicatedServer()` | Native `IServer::IsDedicated()` boolean indicating dedicated-server mode. |
| `IsServerPaused()` | Current native `IServer::IsPaused()` boolean; a query, not a pause request. |
| `IsMultiplayerServer()` | Native `IServer::IsMultiplayer()` boolean, not a test that multiple clients are currently connected. |
| `IsServerPausable()` | Native `IServer::IsPausable()` boolean; does not itself change pause state. |
| `IsHLTVServer()` | Native `IServer::IsHLTV()` boolean describing this server, not the presence of attached HLTV clients. |
| `IsReplayServer()` | Native `IServer::IsReplay()` boolean describing this server; throws when the selected SDK lacks that method, rather than treating unsupported replay queries as `false`. |
| `GetClient(nClientIndex)` | Applies V8 `ToInt32` to the argument and requires the result to be in the range from zero (inclusive) to `IServer::GetClientCount()` (exclusive). A missing or invalid slot or a null native client throws. Conversion exceptions propagate before the native slot lookup. Pass a zero-based client slot. The wrapper borrows native storage. Reacquire the wrapper and verify client identity after slot reuse. |
| `GetNetworkStatistics()` | Samples `IServer::GetNetStats()` once and copies its two native float outputs into own writable, enumerable, configurable data properties `{ Incoming, Outgoing }`, in that order. Construction bypasses prototype setters and non-writable prototype fields. The TF2 SDK specifies total incoming and outgoing rates in bytes per second. The binding returns the values in the selected SDK's units without validation. |
| `SetServerPassword(strPassword)` | Requires a primitive string, permits an empty string, and passes its null-terminated representation to `IServer::SetPassword()`. Embedded NUL ends the native value. `true` reports the call, not a readback or verified access policy; keep passwords out of logs and examples containing real credentials. |
| `SetServerPaused(bPaused)` | Requires a primitive boolean and calls `IServer::SetPaused()`. `true` reports the call, not a readback confirming the resulting pause state. |
| `SetServerTimescale(dblServerTimescale)` | Converts a numeric argument, rejects nonfinite or out-of-float-range values, and calls `IServer::SetTimescale()` with the float conversion. An exception from argument conversion propagates unchanged; the binding does not call the native setter after that failure. Does not require positivity; choose a value supported by the target engine. `true` reports the call, not a readback. Throws for an invalid value or when the selected SDK lacks the setter. |
| `DisconnectClient(Client, strReason?)` | Accepts an Int32 `number` in the range of allocated zero-based slots, or a verified live `IClient` address. The address must be a nonzero `bigint` fitting `std::uintptr_t`, supplied directly or in a supported wrapper's `Address` property. A getter exception propagates before native disconnection. Verify that the client belongs to this server and still occupies the intended slot. A missing or nullish reason defaults to `Disconnected by SourceJS.`. A supplied reason must be a primitive string. It can be empty, and the first NUL ends the native reason. `true` confirms submission to `IServer::DisconnectClient()`. |

### `IClient` object

`Server.GetClient(nClientIndex)` returns a borrowed wrapper for a zero-based
slot. Its metadata includes `Address` (a `bigint`), `Kind` (a string), and
`Index` (a `number`). Methods and native accessors read the address from the
receiver. Keep the original receiver and address, and discard the wrapper
after disconnection, destruction or slot reuse.

`PlayerSlot`, `UserID`, `Name`, `NetworkID`, `Rate`, `UpdateRate`,
`MaximumAcknowledgedTickCount`, `Connected`, `Spawned`, `Active`, `FakeClient`,
`IsHLTV`, and `NetworkChannelAddress` query native state on every read.
A null native name or network ID becomes `""`. Verify wrapper lifetime
before reading any accessor, including `Connected`. `NetworkChannelAddress`
is a borrowed channel address as a `bigint`, with zero indicating no channel.

The wrapper installs `Index` and the methods below as own writable,
enumerable, configurable data properties, alongside `Address` and `Kind`.
Construction bypasses inherited setters and non-writable prototype fields.

An exception from the receiver's `Address` getter propagates before native
dispatch. A missing, invalid, zero or out-of-range address causes a JavaScript
error. The caller must ensure the address refers to a live `IClient`.

Both rate methods convert the required rate argument first, validate the optional `bForce` next, and resolve `Address` only after those checks. An original JavaScript rate-conversion error propagates unchanged; invalid arguments stop before address resolution and native dispatch.

| Method | Result or effect |
| --- | --- |
| `DisconnectClient(strReason?)` | Calls native `IClient::Disconnect()` and returns `true` without confirming completion. A missing/nullish reason uses `Disconnected by SourceJS.`; otherwise a primitive string is required, including an empty string. Embedded NUL ends the native reason. Do not reuse the wrapper after disconnecting. |
| `ExecuteClientStringCommand(strCommand)` | Requires a primitive string and returns the native `IClient::ExecuteStringCommand()` boolean. Empty strings are allowed; embedded NUL ends the native command. The binding performs no escaping or command authorization: use trusted commands, not concatenated untrusted input. |
| `PrintToClientConsole(strMessage)` | Requires a primitive string, permits empty strings, and calls `IClient::ClientPrintf()` with a fixed `%s` format. Embedded NUL ends the native text; no newline is appended. `true` reports the call, not client receipt. |
| `GetUserSetting(strName)` | Requires a primitive string and calls `IClient::GetUserSetting()` with its null-terminated representation; empty names are not rejected and embedded NUL ends the name. Copies the native value into a JavaScript string, mapping null to `""`, so an empty result does not distinguish missing from empty settings. Treat client-supplied settings as untrusted data, not authentication or authorization evidence. |
| `SetNetworkRate(nRate, bForce?)` | Applies V8's signed 32-bit conversion (`ToInt32`, including coercion, truncation, and wrapping) and calls `IClient::SetRate()`, without checking positivity or engine-specific limits. Omitted `bForce` defaults to `false`; any supplied value, including `null` or `undefined`, must be a primitive boolean. `true` reports the native call, not the effective rate after engine policy. |
| `SetUpdateRate(nUpdateRate, bForce?)` | Applies V8's signed 32-bit conversion (`ToInt32`, including coercion, truncation, and wrapping) and calls `IClient::SetUpdateRate()`, without checking positivity or engine-specific limits. Omitted `bForce` defaults to `false`; any supplied value, including `null` or `undefined`, must be a primitive boolean. `true` reports the native call, not the effective update rate. |

## Entities, transmission, and spatial partitions

Transmission and edict-change records copy native values before constructing
the JavaScript result. Fields are own writable, enumerable, configurable data
properties in the listed order, and copied arrays use the same attributes for
their indices. Construction bypasses inherited setters and non-writable
prototype fields. Each `Address` is the borrowed native address as a `bigint`.
Treat the copies as samples. Leave native storage untouched and discard
borrowed addresses when their engine-owned lifetime ends.

| Export | Contract | Concrete use |
| --- | --- | --- |
| `CreateEdict(nForcedEntityIndex?)` | Calls `CreateEdict()` and returns a borrowed wrapper or `null` for a null native result. Omission/nullish passes `-1`; other values use V8 `ToInt32` conversion, including coercion, truncation, and wrapping, without independent slot-policy checks. Creation precedes wrapping, with no rollback if wrapping fails; checked wrapper-construction failure can propagate an exception or return `undefined` without one. | During an appropriate entity-creation phase, with an explicit cleanup plan: `const Edict = ServerAPI.CreateEdict();` This alone does not initialize a game entity. |
| `RemoveEdict(Edict)` | Resolves an edict and calls `RemoveEdict()`; `true` reports the call. Existing JavaScript aliases are not cleared or made safe by the callback: stop using all wrappers/views referring to the removed storage. | Only for the still-live edict created above, when engine lifecycle rules permit removal: `const bEdictRemovalSubmitted = Edict ? ServerAPI.RemoveEdict(Edict) : false;` |
| `AllowImmediateEdictReuse()` | Calls the engine-wide `AllowImmediateEdictReuse()` operation and returns `true`; this does not repair stale wrappers or validate retained addresses. Omitted when unsupported by the selected SDK; the Dark Messiah callback reports unsupported use. | Only at an engine-supported lifecycle point with no retained stale aliases: `const bImmediateReuseSubmitted = ServerAPI.AllowImmediateEdictReuse();` |
| `ForceFlushEntity(EntityOrIndex)` | Accepts a nonnegative signed 32-bit integer `number` or an object whose `Index` resolves to one, then calls `IVEngineServer::ForceFlushEntity()`. An original `Index` getter error propagates without native dispatch. No independent entity-slot upper-bound/liveness check; `true` reports the call, not completed transmission. | With a verified live, fully initialized `Entity` appropriate for this operation: `const bEntityFlushSubmitted = ServerAPI.ForceFlushEntity(Entity.Index);` |
| `EnsureEntityInstanceBaseline(EntityOrIndex)` | Resolves an index or index-bearing object, rejects negative results, and calls `IVEngineServer::EnsureInstanceBaseline()`. An original `Index` getter error propagates without replacement or native dispatch. No independent upper-bound/liveness check; `true` reports the call without reading back baseline state. | With a verified live, fully initialized `Entity` during the appropriate baseline phase: `const bBaselineSubmitted = ServerAPI.EnsureEntityInstanceBaseline(Entity.Index);` |
| `NotifyEdictFlagsChange(Entity)` | Resolves an index, rejects negative results, and calls `IVEngineServer::NotifyEdictFlagsChange()` without independently checking upper bounds or liveness. Does not mutate flags itself; `true` reports the notification call. Omitted when unsupported by the selected SDK. | After a valid flag change on a verified live `Entity`: `const bFlagsChangeNotificationSubmitted = ServerAPI.NotifyEdictFlagsChange(Entity.Index);` |
| `GetEntityTransmitBitsForClient(nClientIndex)` | Applies V8 `ToInt32` to the client index. Conversion errors propagate before dispatch. Verify client range and connectivity first. A null native bitset returns `null`. Otherwise returns `{ Address, Kind, MaximumBits, Indexes }`. `Kind` is `"CBitVec<MAX_EDICTS>"`, `MaximumBits` is `MAX_EDICTS`, and `Indexes` contains the copied set indices in ascending order, from zero to `MAX_EDICTS - 1`. This is a transmission sample. Requires the SDK method and bit-vector support. | For a verified current client index at an appropriate transmission phase: `const TransmitBits = ServerAPI.GetEntityTransmitBitsForClient(1);` Require a non-nullish object before reading `Indexes`. |
| `GetPreviousCheckTransmitInformation(Client)` | Resolves a positive client index or index-bearing object to a nonfree edict. Verify client range and connectivity first. Returns `null` for a null native result. Otherwise returns `{ Address, Kind, Client, PVSSize, PVS, TransmitEdicts, TransmitAlways, AreasNetworked, Areas, MapAreas, AreaFloodNumbers }` with `Kind` set to `"CCheckTransmitInfo"`. `Client` is a borrowed edict wrapper or `null`. Its index and class name are copied. `PVS` and `AreaFloodNumbers` are arrays of bytes. `Areas` is an array of integers. `PVSSize`, `AreasNetworked`, and `MapAreas` are clamped to the capacities of those native arrays. The two transmit arrays contain ascending set indices, or are empty for absent bitsets. Requires the SDK method, transmit-info declarations and bit-vector support. | For a verified current player at the appropriate transmission phase: `const PreviousInformation = ServerAPI.GetPreviousCheckTransmitInformation(1);` Require a non-nullish object; do not retain or write through the native address, and do not interpret this historical sample as delivery confirmation. |
| `GetSharedEdictChangeInformation()` | Returns `null` for a null `GetSharedEdictChangeInfo()` result. Otherwise returns `{ Address, Kind, SerialNumber, ChangeInformationCount? }` with `Kind` set to `"CSharedEdictChangeInfo"`. `SerialNumber` and the optional `ChangeInformationCount` are copied integers. `ChangeInformationCount` is present when the SDK record exposes `m_nChangeInfos`. Requires the SDK method and change-info declarations. | During a valid engine phase: `const SharedInformation = ServerAPI.GetSharedEdictChangeInformation();` Require a non-nullish object; do not retain or write through the native address. |
| `GetEntityChangeAccessor(Entity)` | Resolves a nonnegative index or index-bearing object to a nonfree edict, then calls `GetChangeAccessor()`. Returns `null` for a null native result. Otherwise returns `{ Address, Kind, ChangeInformation, SerialNumber }` with `Kind` set to `"IChangeInfoAccessor"`. `ChangeInformation` and `SerialNumber` are copied integer results from `GetChangeInfo()` and `GetChangeInfoSerialNumber()`. Requires the SDK method and change-accessor declarations. | With a verified live `Entity`: `const ChangeAccessor = ServerAPI.GetEntityChangeAccessor(Entity.Index);` Require a non-nullish object; do not retain or write through the native address after entity/lifecycle changes. |
| `CreateSpatialPartition(WorldMinimum, WorldMaximum)` | Converts two Vector-compatible bounds and calls the engine without independently checking component ordering. A null native result becomes `null`; otherwise returns `{ Address, Kind }` with the exact native address as a `bigint` and `Kind` `"ISpatialPartition"`. A nonnull allocation stays under a temporary owner until its wrapper is returned. Reentrant public destruction of any partition still under construction on the callback thread is rejected before SDK dispatch, including outer nested constructions; the guard remains active during owning cleanup. An empty wrapper or C++ wrapping exception triggers a destruction attempt before returning `undefined` or propagating the error. Cleanup failure reports a contextual error unless an earlier JavaScript exception or termination must be preserved; a throwing SDK destructor cannot guarantee reclamation. Successfully returned address objects have no automatic native cleanup. Requires SDK spatial-partition support. | With validated, ordered world bounds and a matching `DestroySpatialPartition()` cleanup plan: `const Partition = ServerAPI.CreateSpatialPartition(WorldMinimum, WorldMaximum);` Check that the result is a nonnull object before reading `Address`. |
| `DestroySpatialPartition(unSpatialPartitionAddress)` | Requires a nonzero JavaScript `bigint` address fitting native `std::uintptr_t`, then calls `DestroySpatialPartition()` and returns `true`. Pass `Partition.Address`, not the wrapper itself. Addresses belonging to an active `CreateSpatialPartition()` result construction on this callback thread are rejected. Outside that narrow guard, it does not verify type, ownership, prior destruction, or lifetime, and does not clear JavaScript aliases. Destroy only a still-live partition created for this purpose, exactly once, and stop using all aliases afterward. Requires SDK spatial-partition support. | Once, for the owned `Partition` from creation above, after its final use: `const bPartitionDestructionSubmitted = Partition ? ServerAPI.DestroySpatialPartition(Partition.Address) : false;` |
| `DrawSpatialPartitionMapToScratchPad(unScratchPad3DAddress, unDrawFlags)` | Requires a nonzero JavaScript `bigint` address fitting native `std::uintptr_t` and converts flags with JavaScript/V8 `ToUint32`, including numeric coercion, truncation, and wrapping; conversion errors stop native dispatch. It then calls `IVEngineServer::DrawMapToScratchPad()` with an `unsigned long` conversion. Address validation proves neither a live `IScratchPad3D` nor valid SDK flag combinations. `true` reports the native call, not display completion; the scratchpad remains caller-managed and must stay alive across flag coercion, which can execute JavaScript. | With a verified live scratchpad and target-SDK drawing flags during a valid map phase: `const bPartitionMapDrawSubmitted = ServerAPI.DrawSpatialPartitionMapToScratchPad(unScratchPad3DAddress, unDrawFlags);` |
| `NotifySolidMoved(Entity, unCollideableAddress?, PreviousOrigin?, bTestSurroundingBoundsOnly?)` | Resolves a nonfree edict and requires a collideable. Missing/nullish optionals select the edict's collideable, no previous origin, and `false`; supplied values require a nonzero JavaScript `bigint` address fitting native `std::uintptr_t`, Vector-compatible value, and primitive boolean respectively. With a nonnullish previous origin, a full entity handle is captured before component getters/coercion; successful conversion requires that the same live entry and serial can still be resolved. A missing valid handle or changed entity prevents dispatch, while original getter errors are preserved. The edict and default collideable are refreshed after conversion. An explicit address is not checked for type, lifetime, or association with the entity and remains the caller's responsibility across conversion. Calls `SolidMoved()`; SDKs with only the three-argument overload ignore `bTestSurroundingBoundsOnly`. `true` reports the notification call, not a movement operation. | After a valid movement of a verified live `Entity`: `const bSolidMoveNotificationSubmitted = ServerAPI.NotifySolidMoved(Entity.Index);` |
| `NotifyTriggerMoved(Entity, bTestSurroundingBoundsOnly?)` | Resolves an entity/index-bearing object or nonnegative index to a nonfree edict, without independently verifying trigger type. Omitted/nullish `bTestSurroundingBoundsOnly` defaults to `false`; otherwise a primitive boolean is required. Calls `TriggerMoved()`; a one-argument SDK overload ignores the flag. `true` reports the notification call, not movement of the entity. | After a valid movement of a verified live trigger `Entity`: `const bTriggerMoveNotificationSubmitted = ServerAPI.NotifyTriggerMoved(Entity.Index);` |
| `BuildEntityClusterList(Entity, PVSInformation?)` | Requires a nonfree edict and native PVS storage. Missing/nullish storage uses the entity's networkable PVS record; an explicit value first resolves as an entity/index, then falls back to a nonzero JavaScript `bigint` PVS address fitting `std::uintptr_t`, without type/lifetime validation. Pass the direct `bigint` address, not an address wrapper. Original `Index` getter errors stop processing before address fallback or native submission. When explicit storage is object-valued, the first entity's full native handle is captured before reading the object's `Index`; successful parsing requires the same live entry and serial, then refreshes the first edict before native submission. A missing valid handle or changed first entity rejects this reentrant path. Getter/argument errors retain precedence over identity rejection. Primitive index, `bigint`, missing, and nullish storage paths do not add this handle requirement. Mutates native storage before returning `{ Address, Kind, HeadNode, ClusterCount, Area, SecondaryArea, Center, Clusters }`; `Address` is a borrowed native address as a `bigint`, and `Kind` is `"PVSInfo_t"`. Native scalar fields, center, and bounded cluster storage are copied before result construction. The ordinary result object defines all listed fields in order as own writable, enumerable, configurable data properties; copied cluster indices have the same attributes on an ordinary array. Inherited setters and non-writable properties cannot intercept construction. These copies neither validate nor extend the borrowed address's lifetime. Wrapping failure does not undo the build. `Clusters` is capped at 65,536 entries and empty for nonpositive counts or a null cluster address; `ClusterCount` retains the native reported count. | With a verified live networkable `Entity` during an engine-approved PVS update phase: `const PVSInformation = ServerAPI.BuildEntityClusterList(Entity.Index);` Follow the native storage owner's cleanup protocol; do not treat the returned address as newly owned storage. |
| `CleanUpEntityClusterList(PVSInformationOrEntity)` | Resolves a networkable entity first, otherwise a nonzero JavaScript `bigint` PVS address fitting native `std::uintptr_t`, and calls the SDK's `CleanUpEntityClusterList()`. Pass the direct `bigint` address, not an address wrapper. Original `Index` getter errors stop processing before address fallback or native cleanup. The address fallback does not prove type, extent, ownership, or lifetime. `true` reports the call; copied JavaScript fields are not refreshed and native aliases may become invalid. Requires SDK PVS support. | Only when the native storage owner's lifecycle explicitly requires this cleanup, while its PVS record is still live: `const bClusterListCleanupSubmitted = ServerAPI.CleanUpEntityClusterList(PVSInformation.Address);` Do not repeat cleanup or free engine-owned data merely because a wrapper was returned. |
| `GetSinglePlayerSharedMemorySpace(strSharedMemoryName, nEntityIndex?)` | Requires a primitive string with a nonempty UTF-8 conversion. The native method receives its NUL-terminated prefix; embedded NUL characters are not rejected, so avoid them in names. Missing/nullish index uses `MAX_EDICTS` when declared; otherwise an explicit non-nullish value is required. A supplied index uses V8 `ToInt32` conversion, not strict integer validation; an original conversion error stops before native dispatch. No independent entity-range or single-player-mode check. Returns `null` for a null native result, otherwise `{ Address, Kind }` with the exact native address as a `bigint` and kind `"ISPSharedMemory"`; this supplies no buffer extent, layout, lifetime, or synchronization guarantee. | With a verified entity index and a known target-engine shared-memory contract: `const SharedMemory = ServerAPI.GetSinglePlayerSharedMemorySpace("SourceJS", Entity.Index);` Require a non-nullish object; do not dereference or free the address without that contract. |

Result construction can propagate a pending JavaScript exception or return
`undefined`. Check for an object before reading fields or passing the result
to another operation. The operation-specific rows describe side effects that
can occur before the wrapper is built.

Addresses in transmit, change-info, PVS-info, and shared-memory records refer
to borrowed engine storage. Pass an `Address` property directly to an operation
that expects it as a `bigint` and independently verify the native object's type,
lifetime and ownership. Only destroy a partition that your call to
`CreateSpatialPartition()` returned, after final use and while it remains live.

`CreateEdict()` and `RemoveEdict()` are registered on every supported SDK.
The other exports require the selected SDK's corresponding method. An
installed callback throws if a supporting declaration is missing. In addition
to the declarations named in the table, transmit bitsets require `MAX_EDICTS`,
partition creation and destruction require `ISpatialPartition`, and
cluster-list operations require `PVSInfo_t`.

## Resources, sound, and presentation

The precache calls and resource queries through `GetSoundDuration()` take
primitive string names or samples. The engine consumes the nonempty UTF-8
prefix up to the first NUL. For these precache calls, omit `bPreload` or pass
`undefined` to use `false`. Any other supplied value must be a primitive boolean.

| Export | Contract | Concrete use |
| --- | --- | --- |
| `IsModelPrecached(strResourceName)` | Returns `IVEngineServer::IsModelPrecached()`. Does not precache the model, verify disk contents, or establish client availability. | During a valid map phase: `const bModelPrecached = ServerAPI.IsModelPrecached("models/props_junk/wood_crate001a.mdl");` |
| `IsGenericPrecached(strResourceName)` | Returns `IVEngineServer::IsGenericPrecached()`. Does not precache the resource or add it to downloads. | During a valid map phase: `const bGenericPrecached = ServerAPI.IsGenericPrecached("scripts/sourcejs.txt");` |
| `IsDecalPrecached(strResourceName)` | Returns `IVEngineServer::IsDecalPrecached()`. Does not precache, apply, or download the decal. | During a valid map phase: `const bDecalPrecached = ServerAPI.IsDecalPrecached("decals/blood1");` |
| `PrecacheModel(strModelPath, bPreload?)` | Returns the native integer model index unchanged. The TF2 SDK uses zero for failure. This does not add downloads or guarantee client availability. | During the permitted precache phase: `const nModelIndex = ServerAPI.PrecacheModel("models/props_junk/wood_crate001a.mdl", true);` Check the target SDK's failure sentinel before using the index. |
| `PrecacheGeneric(strFilePath, bPreload?)` | Returns `IVEngineServer::PrecacheGeneric()`'s integer unchanged. Generic indices are not model indices: do not infer failure from zero without the target SDK contract. This callback does not add a download entry. | During the permitted precache phase: `const nGenericIndex = ServerAPI.PrecacheGeneric("scripts/sourcejs.txt", true);` Validate the native result before using it. |
| `PrecacheDecal(strDecalName, bPreload?)` | Returns `IVEngineServer::PrecacheDecal()`'s integer unchanged. Decal indices are not model indices: zero is not a universal failure sentinel. This does not apply the decal or add downloads. | During the permitted precache phase: `const nDecalIndex = ServerAPI.PrecacheDecal("decals/blood1", true);` Validate the result using the target SDK's decal contract. |
| `PrecacheSound(strSample, bPreload?, bUISound?)` | Returns the `IEngineSound::PrecacheSound()` boolean. Omitted or `undefined` `bUISound` defaults to `false`. Any other supplied value must be a primitive boolean. Old-console SDKs validate `bUISound` and call the overload without it. A missing `IEngineSound` interface throws. Playback and downloads are separate operations. | During the permitted precache phase: `const bSoundPrecached = ServerAPI.PrecacheSound("ui/buttonclick.wav", true, true);` Handle `false` before attempting playback. |
| `IsSoundPrecached(strSample)` | Returns `IEngineSound::IsSoundPrecached()`, without precaching or playing it. With a ready sound interface, omission returns `undefined`; interface availability is checked first and may throw even without an argument. | During a valid map phase: `const bSoundPrecached = ServerAPI.IsSoundPrecached("ui/buttonclick.wav");` This does not establish download or playback completion. |
| `PrefetchSound(strSample)` | Calls `IEngineSound::PrefetchSound()`. `true` reports submission, not completed loading; no completion callback or promise is returned. With a ready sound interface, omission returns `undefined`; availability checks can throw first. | During an appropriate resource-loading phase: `const bSoundPrefetchSubmitted = ServerAPI.PrefetchSound("ui/buttonclick.wav");` Do not use this result as playback readiness. |
| `IsLoopingSound(strSample)` | Returns the engine's looping-state boolean; does not start playback. With a ready sound interface, omission returns `undefined`, but availability checks can throw first. Omitted when the selected SDK lacks the method; missing `IEngineSound` reports an error. | During a valid resource phase: `const bLooping = ServerAPI.IsLoopingSound("ambient/alarms/klaxon1.wav");` Do not interpret this as proof that the sound is currently playing. |
| `GetSoundDuration(strSample)` | Returns the engine's duration in seconds without validating positivity or finiteness. With a ready sound interface, omission returns `undefined`; availability checks can throw first. This is not remaining playback time or completion notification. | During a valid resource phase: `const flSoundDuration = ServerAPI.GetSoundDuration("ui/buttonclick.wav");` Validate the result before using it in timing calculations. |
| `EmitSound(SoundOptions)` | Requires exactly one non-array options object using the [engines/sound options](engines-sound.md). `true` reports a supported native emission call, not receipt, audibility, or playback completion. Missing `IEngineSound` or an unsupported emission overload reports an error; preserve the exact public option keys. | With the sample precached and recipient/entity 1 verified for the current engine phase: `const bSoundEmissionSubmitted = ServerAPI.EmitSound({ Recipients: [1], Sample: "ui/buttonclick.wav", Entity: 1 });` |
| `StopSound(SoundOptions)` | Requires exactly one non-array [sound options object](engines-sound.md) with a nonempty native sample string, then calls `IEngineSound::StopSound()` for the resolved entity/channel/sample. Uses sound-entry hash zero on SDKs requiring that argument. `true` reports the call, not proof that a matching sound existed or stopped; missing `IEngineSound` reports an error. | For the same verified entity, channel, and sample used for emission: `const bSoundStopSubmitted = ServerAPI.StopSound({ Channel: 0, Sample: "ui/buttonclick.wav", Entity: 1 });` |
| `EmitAmbientSound(EntityOrIndex, Position, strSample, flVolume, nSoundLevel, nFlags, nPitch, flDelay?)` | Requires seven arguments: an entity or index resolving to a nonnegative index, a Vector-compatible position, a primitive sample string with a nonempty full UTF-8 conversion, finite native-float volume, and V8 `ToInt32` conversions for sound level, flags, and pitch (including coercion, truncation, and wrapping). Sound level must be in the SDK's regular `0`–`255` range before conversion to `soundlevel_t`; GoldSrc compatibility codes `256`–`511` are not accepted. The native sample is its prefix before the first NUL; embedded NUL is not rejected, so this prefix can be empty even when the full conversion is nonempty. Omitted or nullish delay defaults to `0`; otherwise it must convert to a finite native float. Original entity/vector getter and numeric-conversion errors propagate before sound submission. The binding does not establish entity liveness or validate other SDK-specific sound parameter ranges. `true` reports the native call, not client receipt or completed playback. | With a precached sample and parameters valid for the selected SDK: `const bAmbientSoundSubmitted = ServerAPI.EmitAmbientSound(0, { X: 0, Y: 0, Z: 0 }, "ambient/alarms/klaxon1.wav", 0.8, 75, 0, 100, 0);` |
| `ForceExactFile(strFilePath)` | Requires a primitive string whose native UTF-8 prefix before any NUL is nonempty, then calls `IVEngineServer::ForceExactFile()`. TF2's SDK requires marking the file after precaching it. `true` reports the call, not a completed consistency check or file transfer; missing engine interface reports an error. | After precaching the file in the appropriate SDK lifecycle phase: `const bConsistencyCheckRequested = ServerAPI.ForceExactFile("materials/sourcejs/status.vmt");` |
| `ForceSimpleMaterial(strMaterialName)` | Requires a primitive string whose native UTF-8 prefix before any NUL is nonempty, then calls `IVEngineServer::ForceSimpleMaterial()`. TF2's SDK marks the VMT for consistency checking: differing client content is restricted to `VertexLitGeneric` with only `$baseTexture` and `$bumpmap` variables. `true` reports the call, not completed client validation or a material rewrite; missing engine interface reports an error. | With a material name and lifecycle phase valid for the selected SDK: `const bMaterialConsistencyCheckRequested = ServerAPI.ForceSimpleMaterial("sourcejs/status");` |
| `ForceModelBounds(strModelPath, ModelMinimums, ModelMaximums)` | Requires a primitive string with a nonempty native UTF-8 prefix before any NUL and two Vector-compatible bounds, then calls `IVEngineServer::ForceModelBounds()`. The binding does not check minimum/maximum ordering or model availability. `true` reports the call, not readback of changed model geometry; missing engine interface reports an error. | With ordered bounds and a model valid for the selected SDK lifecycle: `const bModelBoundsSubmitted = ServerAPI.ForceModelBounds("models/props_junk/wood_crate001a.mdl", { X: -16, Y: -16, Z: -16 }, { X: 16, Y: 16, Z: 16 });` |
| `PlayTemporaryEntity(strTemporaryEntityName, PropertyValues?, Recipients?, flDelay?, bReliable?)` | Uses the same native callback as [`effects.CreateTempEntity()`](effects.md): resolves a nonempty native template name and prepares zero-initialized sender storage. Omitted/nullish `PropertyValues` leave it unchanged; otherwise this must be an object whose own properties are resolved and applied, with errors for unknown or invalid properties. `Recipients` accepts a player/recipient value, an array of recipient values, or a filter object with a `RecipientIndexes` array; omission or `null`/`undefined` selects all current players, including bots. Omitted/nullish delay and reliability default to `0` and `false`. Other delays must convert to finite native floats; reliability must be a primitive boolean. `true` reports submission, not client receipt or rendering. | With a supported template and verified current recipients: `const bTemporaryEntitySubmitted = ServerAPI.PlayTemporaryEntity("BeamPoints", {}, [1, 2], 0, true);` |
| `GetTextMessage(strTextMessageName)` | Requires a primitive string with a nonempty native UTF-8 prefix before any NUL. Returns `null` for no native message, or copied `{ Effect, ColorOne, ColorTwo, X, Y, FadeIn, FadeOut, HoldTime, EffectTime, FontName, Name, Message }` data with `{ Red, Green, Blue, Alpha }` colors. Builds without `SOURCEJS_OLD_CONSOLE_API` also copy `RoundedBackdrop`, `BoxSize`, `BoxColor`, and `ClearMessage`. Native fields and strings are copied before result construction. The result and nested colors retain ordinary object prototypes; fields are created in the listed order as own writable, enumerable, configurable data properties, bypassing inherited setters and non-writable properties. Null native string fields become empty strings; modifying the returned object does not update the engine or display a message. The export is omitted when the SDK method is unavailable; an installed callback throws without `client_textmessage_t` support or the required engine interface. | `const TextMessage = ServerAPI.GetTextMessage("Game_connected");` Require a non-nullish object before reading its fields. |
| `SetLightStyle(nLightStyle, strLightPattern)` | Game-thread only. Applies V8 `ToInt32` to the required index. Accepts a primitive string, including an empty pattern. Copies its UTF-8 prefix up to the first NUL, plus the terminator, to immutable storage before calling `IVEngineServer::LightStyle()`, which requires a stable input address. Identical prefixes reuse an address. Each distinct prefix retains page-rounded storage until process exit, including after module unload, so keep the set of patterns bounded. Length or allocation failures throw before dispatch. Validate the index and pattern against the selected SDK. `true` confirms dispatch. | With index 32 available for this map and a pattern valid for the selected SDK: `const bLightStyleSubmitted = ServerAPI.SetLightStyle(32, "mmamammmmammamamaaamammma");` |
| `PlaceStaticDecal(Origin, nDecalIndex, nEntityIndex, nModelIndex, bLowPriority?)` | Requires a Vector-compatible origin and three index arguments; each index uses V8 `ToInt32` conversion, including coercion, truncation, and wrapping, before calling `IVEngineServer::StaticDecal()`. Omitted/nullish priority defaults to `false`; any other value must be a primitive boolean. The binding does not validate index ranges, resource availability, or entity/model correspondence. `true` reports the call, not confirmed client rendering; missing engine interface reports an error. | With an origin and indices verified for the current map, resources, and selected SDK: `const bStaticDecalSubmitted = ServerAPI.PlaceStaticDecal({ X: 0, Y: 0, Z: 0 }, 0, 1, 0, false);` |
| `SetClientViewEntity(ClientEntity, ViewEntity)` | Resolves both arguments through the entity-edict resolver, rejecting null results, then calls `IVEngineServer::SetView()`. When `ViewEntity` is an object, the callback copies the client's full entry/serial handle before looking up the view edict, then revalidates that identity and fetches a fresh client edict before `SetView()`. A missing initial identity or a removed/replaced client is rejected only after successful view lookup, preserving the original lookup error. Primitive view-entity inputs retain the original path without a new client-handle requirement. This is not a lifetime pin and does not separately establish a connected client. `true` reports the call, not client receipt or rendering; missing engine interface reports an error. | With a verified current client at index 1 and a live view entity at index 2: `const bClientViewSubmitted = ServerAPI.SetClientViewEntity(1, 2);` Keep the view entity valid for the engine's required lifetime. |
| `SetClientCrosshairAngle(ClientEntity, flPitch, flYaw)` | Resolves a non-null entity edict and converts both angles to finite native floats, then calls `IVEngineServer::CrosshairAngle()`. If either angle is object-valued, the callback copies the client's full entry/serial handle before numeric conversion, then revalidates that identity and fetches a fresh client edict after both conversions succeed. A missing initial identity or a removed/replaced client is rejected after conversion; original conversion errors and pitch-before-yaw order are preserved. Primitive arguments retain the original path without a new client-handle requirement. This is not a lifetime pin and does not separately verify a connected client or normalize/check SDK-specific angle ranges. `true` reports the call, not client receipt or displayed crosshair state; missing engine interface reports an error. | With a verified current client at index 1 and angles valid for the selected SDK: `const bCrosshairAngleSubmitted = ServerAPI.SetClientCrosshairAngle(1, 0, 90);` |
| `SetNetworkStringTablesLocked(bNetworkStringTablesLocked)` | Requires a primitive boolean. Calls `IVEngineServer::LockNetworkStringTables()` and returns the previous engine lock state. A missing interface or invalid argument throws. For a temporary change, restore the previous state on every exit. | `const bWereStringTablesLocked = ServerAPI.SetNetworkStringTablesLocked(true);` Restore it in `finally` with `ServerAPI.SetNetworkStringTablesLocked(bWereStringTablesLocked);`. |
| `PickSentenceFromGroup(nSentenceGroupIndex)` | Requires a group-index argument, converts it with V8 `ToInt32` (including coercion, truncation, and wrapping), and calls `IVEngineServer::SentenceGroupPick()` with a zero-initialized 256-byte name buffer. Rejects an unterminated buffer before constructing the result or reading the name as a C string. Otherwise returns an ordinary `{ Index, Name }` object, defining both fields in that order as own writable, enumerable, configurable data properties, bypassing inherited setters and non-writable properties. Native failure indices are not converted to `null` or an exception; an empty name remains empty. The binding does not validate group existence and does not play the selected sentence; missing engine interface reports an error. | For a verified current sentence group: `const Sentence = ServerAPI.PickSentenceFromGroup(1);` Check for an object and apply the SDK's failure sentinel before using its fields. |
| `PickSequentialSentenceFromGroup(nSentenceGroupIndex, nSentenceIndex, bResetSequence?)` | Requires two index arguments, converts both with V8 `ToInt32` (including coercion, truncation, and wrapping), and passes them to `IVEngineServer::SentenceGroupPickSequential()` with a zero-initialized 256-byte name buffer. Omitted/nullish `bResetSequence` defaults to `false`; other values must be primitive booleans. Rejects an unterminated buffer before constructing the result or reading the name as a C string. Otherwise returns an ordinary `{ Index, Name }` object, defining both fields in that order as own writable, enumerable, configurable data properties, bypassing inherited setters and non-writable properties. Native failure indices are not translated; an empty name remains empty. Group membership, cursor semantics, and sequence completion follow the selected SDK; the binding does not validate them or play audio. Missing engine interface reports an error. | With a verified group and sequence cursor: `const NextSentence = ServerAPI.PickSequentialSentenceFromGroup(1, 0, false);` Check for an object and interpret its fields using that SDK's sequence contract. |
| `GetSentenceIndexFromName(strSentenceName)` | Requires a primitive string with a nonempty native UTF-8 prefix before any NUL, then returns `IVEngineServer::SentenceIndexFromName()`'s signed result unchanged, including its failure sentinel. This lookup does not play a sentence; missing engine interface reports an error. | `const nSentenceIndex = ServerAPI.GetSentenceIndexFromName("CITIZEN_STOP");` Check the selected SDK's failure sentinel before using the index. |
| `GetSentenceNameFromIndex(nSentenceIndex)` | Requires an index argument, applies V8 `ToInt32` conversion (including coercion, truncation, and wrapping), and calls `IVEngineServer::SentenceNameFromIndex()` without validating sentence-table membership. Returns a copied string, or `null` when the native result is null; an empty native string remains empty. Missing engine interface reports an error. | With a verified current sentence index: `const strSentenceName = ServerAPI.GetSentenceNameFromIndex(0);` Require a string before using string methods. |
| `GetSentenceGroupIndexFromName(strSentenceGroupName)` | Requires a primitive string with a nonempty native UTF-8 prefix before any NUL, then returns `IVEngineServer::SentenceGroupIndexFromName()`'s signed result unchanged, including its failure sentinel. This looks up a group, not an individual sentence, and does not play audio; missing engine interface reports an error. | `const nSentenceGroupIndex = ServerAPI.GetSentenceGroupIndexFromName("CITIZEN");` Check the selected SDK's failure sentinel before using the group index. |
| `GetSentenceGroupNameFromIndex(nSentenceGroupIndex)` | Requires a group-index argument, applies V8 `ToInt32` conversion (including coercion, truncation, and wrapping), and calls `IVEngineServer::SentenceGroupNameFromIndex()` without validating group-table membership. Returns a copied string, or `null` when the native result is null; an empty native string remains empty. Missing engine interface reports an error. | With a verified current group index: `const strSentenceGroupName = ServerAPI.GetSentenceGroupNameFromIndex(1);` Require a string before using string methods. |
| `GetSentenceDuration(nSentenceIndex)` | Requires an index argument, applies V8 `ToInt32` conversion (including coercion, truncation, and wrapping), and returns the native float from `IVEngineServer::SentenceLength()` unchanged. The binding does not validate sentence-table membership, result finiteness, or positivity. This is a duration lookup, not remaining playback time or a completion signal; missing engine interface reports an error. | With a verified current sentence index: `const flSentenceDuration = ServerAPI.GetSentenceDuration(0);` Validate the result against the selected SDK's duration contract before using it for timing. |

Result construction for `GetTextMessage()`, the sentence-picking calls and the
sentence-name queries can propagate a pending JavaScript exception or return
`undefined`. Check for the expected object or string before using it. In
particular, a sentence selection may take effect before wrapping fails.

The sound option object and channel and flag constants are documented in
[`engines/sound`](engines-sound.md).

## Platform and branch capabilities

These exports require the corresponding method in the selected SDK. Check
for a function before calling it, as in
`typeof ServerAPI.IsEngineLogEnabled === "function"`. A missing runtime engine
interface throws. Some old-console builds have additional restrictions.

| Export | Contract | Concrete use |
| --- | --- | --- |
| `IsLevelMainMenuBackground()` | Returns the engine's current main-menu background-level flag. | `const bMainMenuBackground = ServerAPI.IsLevelMainMenuBackground();` |
| `IsAnyClientLowViolence()` | Returns the engine's boolean query for whether any client is low-violence, not a client list or permission decision. | `const bAnyClientLowViolence = ServerAPI.IsAnyClientLowViolence();` |
| `IsOverrideLoadGameEntitiesEnabled()` | Returns `IVEngineServer::IsOverrideLoadGameEntsOn()` without changing the override state. | `const bLoadGameEntitiesOverrideEnabled = ServerAPI.IsOverrideLoadGameEntitiesEnabled();` |
| `IsCreatingResourceList()` | Returns `IVEngineServer::IsCreatingReslist()` without starting generation or waiting for completion. | `const bCreatingResourceList = ServerAPI.IsCreatingResourceList();` |
| `IsCreatingXboxResourceList()` | Returns `IVEngineServer::IsCreatingXboxReslist()` without starting generation or waiting for completion. | `const bCreatingXboxResourceList = ServerAPI.IsCreatingXboxResourceList();` |
| `IsDedicatedServerForXbox()` | Returns the engine's Xbox dedicated-server flag without changing server mode. | `const bDedicatedServerForXbox = ServerAPI.IsDedicatedServerForXbox();` |
| `IsDedicatedServerForPS3()` | Returns the engine's PS3 dedicated-server flag without changing server mode. | `const bDedicatedServerForPS3 = ServerAPI.IsDedicatedServerForPS3();` |
| `IsLowViolence()` | Returns the engine's own low-violence flag. On builds with `SOURCEJS_OLD_CONSOLE_API`, an installed callback throws an unsupported-operation error. | `const bLowViolence = ServerAPI.IsLowViolence();` |
| `IsEngineLogEnabled()` | Returns `IVEngineServer::IsLogEnabled()` without enabling logging or confirming that any particular message was written. | `const bEngineLogEnabled = ServerAPI.IsEngineLogEnabled();` |
| `IsApplicationActive()` | Returns `IVEngineServer::IsActiveApp()` without changing application state. This is the engine's application flag, not a server-readiness or client-connectivity check. | `const bApplicationActive = ServerAPI.IsApplicationActive();` |
| `SetDedicatedServerBenchmarkMode(bBenchmarkModeEnabled)` | Requires a primitive boolean and calls `IVEngineServer::SetDedicatedServerBenchmarkMode()`. Missing/nullish/non-boolean arguments are rejected. `true` reports the call, not a benchmark result or mode readback. An installed old-console callback throws an unsupported-operation error. | In a controlled benchmark session with an explicit restoration plan: `const bBenchmarkModeSubmitted = ServerAPI.SetDedicatedServerBenchmarkMode(true);` The return value is not the previous mode. |
| `SetNoClipEnabled(bNoClipEnabled)` | Requires a primitive boolean and calls `IVEngineServer::SetNoClipEnabled()`; missing/nullish/non-boolean arguments are rejected. `true` reports the call, not the previous state or a particular player's movement mode. | When intentionally changing engine no-clip availability: `const bNoClipChangeSubmitted = ServerAPI.SetNoClipEnabled(false);` Temporary changes need an explicit restoration plan; the return value does not provide the previous setting. |
| `GetAchievementManager()` | Calls `IVEngineServer::GetAchievementMgr()` and returns `null` for a null native result, otherwise an ordinary `{ Address, Kind: "IAchievementMgr" }` wrapper whose `Address` is an exact `bigint`. The native manager is borrowed: this wrapper neither owns it nor keeps it alive. Neither the address nor the `Kind` label proves continued validity or ownership. | `const AchievementManager = ServerAPI.GetAchievementManager();` Require a non-nullish object; checked wrapper-construction failure can return `undefined` without a pending exception; do not free the borrowed manager or retain its address beyond its native lifetime. |
| `SetAchievementManager(unAchievementManagerAddress?)` | Passes a nonzero `bigint` address fitting native address width to `IVEngineServer::SetAchievementMgr()`. Omission, `null`, and `undefined` pass native null. For a nonzero address, the caller must verify that it denotes a live `IAchievementMgr` and follow the selected SDK's ownership and lifetime rules. `true` confirms dispatch. | With a verified live `unAchievementManagerAddress`: `const bAchievementManagerSubmitted = ServerAPI.SetAchievementManager(unAchievementManagerAddress);` Pass `null` only to intentionally clear the manager. |
| `HasPaintMap()` | Returns the current `IVEngineServer::HasPaintmap()` boolean. This is a map-level query. | `const bHasPaintMap = ServerAPI.HasPaintMap();` |
| `RemoveAllPaint()` | Calls `IVEngineServer::RemoveAllPaint()` for all paint covered by the engine operation. `true` confirms dispatch. The binding supplies no undo state. | When intentionally clearing the whole paint map: `const bPaintRemovalSubmitted = ServerAPI.RemoveAllPaint();` |
| `PaintAllSurfaces(unPaintColorValue)` | Applies V8 `ToUint32`, including coercion, truncation and wrapping. The converted value must be in `0`–`255` before dispatch to `IVEngineServer::PaintAllSurfaces()` as an unsigned byte. Conversion exceptions propagate before dispatch. The selected SDK defines the meaning of the color value. `true` confirms dispatch. | When intentionally painting all surfaces on an SDK where `128` is the intended color value: `const bSurfacePaintingSubmitted = ServerAPI.PaintAllSurfaces(128);` |
| `GetPaintMapDataRLE()` | Copies the encoded output of `IVEngineServer::GetPaintmapDataRLE()` into an array of unsigned 32-bit integers. Each index is an own writable, enumerable, configurable data property. Construction bypasses inherited setters and non-writable prototype fields. An empty native vector produces `[]`. A negative native count or a checked V8 result-construction failure can produce `undefined`. | `const vecPaintData = ServerAPI.GetPaintMapDataRLE();` Check for an array. Preserve the originating map and SDK context if retaining the data for later use. |
| `LoadPaintMapDataRLE(vecPaintMapDataRLE)` | Requires a JavaScript array whose length fits the SDK's signed `int` count and whose byte size fits native storage. It reserves and checks the native buffer, then applies V8 `ToUint32` to each entry. Entry-getter or conversion exceptions propagate before the loader. An empty array reaches the loader. The caller must supply trusted RLE with a valid structure and decoded size for the current map and SDK. The SDK allocator or V8 can report fatal out-of-memory errors. `true` confirms dispatch to `IVEngineServer::LoadPaintmapDataRLE()`. | To load the engine's own output while the same map and SDK context are active: `const vecPaintData = ServerAPI.GetPaintMapDataRLE(); const bPaintDataLoadSubmitted = Array.isArray(vecPaintData) ? ServerAPI.LoadPaintMapDataRLE(vecPaintData) : false;` |
| `GetChoreographySoundLatency()` | Returns the native float from `IVEngineServer::GetLatencyForChoreoSounds()` without validating finiteness or range. The result describes the engine's choreography sound latency. | `const flChoreographySoundLatency = ServerAPI.GetChoreographySoundLatency();` Check the selected SDK's units and result range before using it for timing. |

## Returned object contracts

The player-information and SteamID snapshots below contain own writable,
enumerable, configurable data properties on ordinary objects in the listed
order. Construction bypasses inherited setters and non-writable prototype
fields. A checked result-construction failure can propagate a pending
JavaScript exception or return `undefined`. Check for an object before
reading its fields.

### Player information

`GetPlayerInformation(Player)` returns `null` or a snapshot with `Name`,
`UserID`, `GUID`, `FriendsID`, `FriendsName`, `IsFakePlayer`, `IsHLTV`,
`FilesDownloaded`, and `CustomFiles`. `CustomFiles` is an ordinary array of
numbers copied from the SDK's `customFiles` field. Its indices have the same
data-property attributes as the snapshot's fields.

The binding adds `XUID` as an unsigned 64-bit `bigint` if the SDK record has
`xuid`, and `IsReplay` as a boolean if it has `isreplay`. Treat these fields
as a sample of player state at lookup time.

### Steam IDs

`GetClientSteamID(PlayerOrIndex, bValidatedOnly?)` and
`GetGameServerSteamID()` return `null` or a snapshot with integer `AccountID`,
`AccountInstance`, `AccountType`, and `Universe`, `bigint`
`StaticAccountKey` and `Value`, and boolean `Valid`. Retain the 64-bit values
as `bigint` to preserve precision. `Valid` reports `CSteamID::IsValid()`.
Use the engine's authentication result when an operation requires a currently
authenticated client. For account types, universes and construction, see
[`steam`](steam.md).

Both callbacks copy `CSteamID` before allocating the JavaScript result. An
`Index` getter exception in the client call propagates before edict lookup.
The [clients and identity](#clients-and-identity) table covers the client
index and overload requirements. An installed callback throws if the build
lacks `steam/steamclientpublic.h` support.

### Network information

`GetPlayerNetworkChannelInformation(nPlayerIndex)` returns `null` or a live
native view with the following fields:

- Copied metadata: `PlayerIndex` and `Address`.
- Live accessors: `Name`, `RemoteAddress`, `Time`, `TimeConnected`,
  `BufferSize`, writable `DataRate`, `Loopback`, `TimingOut`, and `Playback`.
- Traffic accessors: `LatencyOutgoing`, `LatencyIncoming`,
  `AverageLatencyOutgoing`, `AverageLatencyIncoming`, `AverageLossOutgoing`,
  `AverageLossIncoming`, `AverageChokeOutgoing`, `AverageChokeIncoming`,
  `AverageDataOutgoing`, `AverageDataIncoming`, `AveragePacketsOutgoing`,
  `AveragePacketsIncoming`, `TotalDataOutgoing`, `TotalDataIncoming`,
  `SequenceOutgoing`, `SequenceIncoming`, and `TimeSinceLastReceived`.
- `NetworkChannelAddress`: the live concrete channel's native address.
- `TotalPacketsOutgoing` and `TotalPacketsIncoming`: available when declared
  by the selected SDK.

The native accessors resolve the receiver's current address on each read.
If view construction fails, the callback reports an error unless a JavaScript
exception is already pending or execution is terminating.

Import `NetChannel` and `NetChannelInfo` from [`netchannel`](netchannel.md).
With a live `PlayerNetworkInformation` view,
`NetChannelInfo.CreateNetChannelInfoFromAddress(PlayerNetworkInformation.Address)`
wraps its `INetChannelInfo` address, and
`NetChannel.CreateNetChannelFromAddress(PlayerNetworkInformation.NetworkChannelAddress)`
wraps the concrete channel. Both address fields are nonzero `bigint` values.
The factories validate positivity. The caller must establish native width,
type, ownership and lifetime. Discard these borrowed wrappers after
disconnect, native destruction or slot reuse.

Assigning `DataRate` to the server-returned view resolves its address before
converting the new value to a finite native float. Conversion can execute
JavaScript. Keep the original channel alive throughout conversion and dispatch,
since the binding uses the resolved address for the write.

### Text messages

`GetTextMessage(strTextMessageName)` copies the native message into the fields
listed under [resources, sound, and presentation](#resources-sound-and-presentation).
`ColorOne`, `ColorTwo`, and `BoxColor` when present are ordinary objects with
`Red`, `Green`, `Blue`, and `Alpha` components. Treat the result as a detached
snapshot and check that it is an object before reading its fields.

### Transmission and PVS records

Use the [entities and transmission table](#entities-transmission-and-spatial-partitions)
for the exact fields and array bounds. These records copy scalars and arrays.
Each native `Address` is borrowed. A `Client` nested in
`GetPreviousCheckTransmitInformation()` describes an edict with `Kind`,
`Address`, `Index`, and `ClassName`.

Pass a positive player entity index resolving to a nonfree edict to
`GetPreviousCheckTransmitInformation()`. The `Index` on an `IClient` wrapper
is a zero-based client slot. Query the corresponding API again to sample
current transmission state.

When reading `BuildEntityClusterList()` results, use `Clusters.length` to
bound iteration. The copied array can have fewer entries than the reported
`ClusterCount`. When the native owner's lifecycle requires cleanup, pass the
wrapper's `bigint` `Address` or the networkable entity to `CleanUpEntityClusterList()`.
Treat the copied fields as historical data after cleanup and discard native
aliases whose lifetime has ended.

## Practical workflows

### Inspect realtime server and client state

Run this example synchronously on the game thread while client slot 0 is
connected. Reacquire the client and channel wrappers for each inspection.

```js
const { GetGlobalVariables, GetServer } = require("engines/server");
const { LogInfo } = require("loggers");
const { NET_FLOW, NetChannel } = require("netchannel");

if (typeof GetServer !== "function") {
	throw new Error("This SDK does not expose the native IServer wrapper.");
}

const GlobalVariables = GetGlobalVariables();
if (!GlobalVariables) {
	throw new Error("The native global-variables view is not available.");
}

const Server = GetServer();
if (!Server) {
	throw new Error("The native IServer wrapper is not available.");
}

if (Server.GetAllocatedClientCount() <= 0) {
	throw new Error("Client slot 0 is not allocated.");
}

const Client = Server.GetClient(0);
if (!Client || !Client.Connected) {
	throw new Error("Client slot 0 is not connected.");
}

const unNetworkChannelAddress = Client.NetworkChannelAddress;
if ((typeof unNetworkChannelAddress !== "bigint") || (unNetworkChannelAddress <= 0n)) {
	throw new Error("Client slot 0 does not expose a valid network-channel address.");
}

const ClientChannel = NetChannel.CreateNetChannelFromAddress(unNetworkChannelAddress);
LogInfo("%j", {
	CurrentTime: GlobalVariables.CurrentTime,
	IncomingLatency: ClientChannel.GetNetChannelLatency(NET_FLOW.Incoming),
	TickCount: GlobalVariables.TickCount,
	UserID: Client.UserID,
	ClientName: Client.Name,
	MapName: GlobalVariables.MapName,
	ServerName: Server.GetServerName(),
});
```

### Apply and restore writable native state

`IServer` wrappers expose `GetServerTimescale()` and `SetServerTimescale()`.
Each call throws if the selected interface lacks its corresponding native
method. Run this example in a controlled test on the game thread. Keep the
server and client alive through cleanup. A write to `CurrentTime` changes the
engine clock field, and calls made during the change can have lasting effects.

```js
const { GetGlobalVariables, GetServer } = require("engines/server");

if (typeof GetServer !== "function") {
	throw new Error("This SDK does not expose the native IServer wrapper.");
}

const GlobalVariables = GetGlobalVariables();
if (!GlobalVariables) {
	throw new Error("The native global-variables view is not available.");
}

const Server = GetServer();
if (!Server) {
	throw new Error("The native IServer wrapper is not available.");
}

if (Server.GetAllocatedClientCount() <= 0) {
	throw new Error("Client slot 0 is not allocated.");
}

const Client = Server.GetClient(0);
if (!Client || !Client.Connected) {
	throw new Error("Client slot 0 is not connected.");
}

const flPreviousCurrentTime = GlobalVariables.CurrentTime;
const nPreviousRate = Client.Rate;
const flPreviousTimescale = Server.GetServerTimescale();
if (!Number.isFinite(flPreviousCurrentTime) || !Number.isFinite(flPreviousTimescale)) {
	throw new Error("The current engine time or timescale cannot be restored by this example.");
}

const vecRestorations = [];
const vecStateErrors = [];

try {
	// Register cleanup before each write, which may take effect before an error.
	vecRestorations.push(() => {
		GlobalVariables.CurrentTime = flPreviousCurrentTime;
	});
	GlobalVariables.CurrentTime = 0;

	vecRestorations.push(() => {
		if (!Client.SetNetworkRate(nPreviousRate, true)) {
			throw new Error("Network-rate restoration call did not report success.");
		}
	});
	if (!Client.SetNetworkRate(30000, true)) {
		throw new Error("SetNetworkRate() did not report success.");
	}

	vecRestorations.push(() => {
		if (!Server.SetServerTimescale(flPreviousTimescale)) {
			throw new Error("Timescale restoration call did not report success.");
		}
	});
	if (!Server.SetServerTimescale(0.5)) {
		throw new Error("SetServerTimescale() did not report success.");
	}
} catch (ErrorValue) {
	vecStateErrors.push(ErrorValue);
} finally {
	for (const Restore of vecRestorations.reverse()) {
		try {
			Restore();
		} catch (ErrorValue) {
			vecStateErrors.push(ErrorValue);
		}
	}
}

if (vecStateErrors.length > 0) {
	throw new AggregateError(vecStateErrors, "State update or restoration failed.");
}
```

### Build a visibility set for two players

Run on the game thread with both players verified for the current map. The
selected game must expose the named netprops. Adding an origin to local bounds
requires an unparented, world-aligned entity. Account for parent transforms and
rotation before using this pattern with other entities.

```js
const {
	AddOriginToPVS,
	CheckBoxInPVS,
	GetAreaBits,
	GetAreaForOrigin,
	GetClusterForOrigin,
	GetPVSForCluster,
	ResetPVS,
} = require("engines/server");
const { LogInfo } = require("loggers");
const { Player } = require("players/entity");

function AddVectors(LeftVector, RightVector) {
	return {
		X: LeftVector.X + RightVector.X,
		Y: LeftVector.Y + RightVector.Y,
		Z: LeftVector.Z + RightVector.Z,
	};
}

if ((typeof AddOriginToPVS !== "function") || (typeof GetAreaBits !== "function") || (typeof ResetPVS !== "function")) {
	throw new Error("This SDK does not expose the PVS accumulator and area-bit operations used by this example.");
}

const FirstPlayer = Player(1);
const SecondPlayer = Player(2);
if (!FirstPlayer || !SecondPlayer) {
	throw new Error("Both player entities must be available.");
}

const FirstOrigin = FirstPlayer.GetEntityPropertyVector("m_vecOrigin");
const SecondOrigin = SecondPlayer.GetEntityPropertyVector("m_vecOrigin");
const SecondMinimums = SecondPlayer.GetEntityPropertyVector("m_vecMins");
const SecondMaximums = SecondPlayer.GetEntityPropertyVector("m_vecMaxs");
if (!FirstOrigin || !SecondOrigin || !SecondMinimums || !SecondMaximums) {
	throw new Error("Player origins and bounds must be available.");
}

const SecondWorldMinimums = AddVectors(SecondOrigin, SecondMinimums);
const SecondWorldMaximums = AddVectors(SecondOrigin, SecondMaximums);

const nClusterIndex = GetClusterForOrigin(FirstOrigin);
if (!Number.isInteger(nClusterIndex) || (nClusterIndex < 0)) {
	throw new Error("The first player origin does not resolve to a valid cluster.");
}

const ClusterPVS = GetPVSForCluster(nClusterIndex);
if (!ClusterPVS || !Number.isSafeInteger(ClusterPVS.RequiredBytes) || (ClusterPVS.RequiredBytes <= 0)) {
	throw new Error("GetPVSForCluster() did not return a usable PVS size.");
}

const nAreaNumber = GetAreaForOrigin(SecondOrigin);
if (!Number.isInteger(nAreaNumber) || (nAreaNumber < 0)) {
	throw new Error("The second player origin does not resolve to a valid area.");
}

const arrAreaBits = GetAreaBits(nAreaNumber);
if (!(arrAreaBits instanceof Uint8Array)) {
	throw new Error("GetAreaBits() did not return an area-state byte array.");
}

// Use the shared SDK accumulator only during a phase that permits replacing it.
const arrResetPVS = ResetPVS(ClusterPVS.RequiredBytes);
if (!(arrResetPVS instanceof Uint8Array) || (arrResetPVS.byteLength < ClusterPVS.RequiredBytes)) {
	throw new Error("ResetPVS() did not return sufficient byte storage.");
}

const arrFirstOriginPVS = AddOriginToPVS(FirstOrigin);
if (!(arrFirstOriginPVS instanceof Uint8Array) || (arrFirstOriginPVS.byteLength < ClusterPVS.RequiredBytes)) {
	throw new Error("The first PVS accumulation did not return sufficient byte storage.");
}

const arrCombinedPVS = AddOriginToPVS(SecondOrigin);
if (!(arrCombinedPVS instanceof Uint8Array) || (arrCombinedPVS.byteLength < ClusterPVS.RequiredBytes)) {
	throw new Error("The combined PVS accumulation did not return sufficient byte storage.");
}

// Test the second player's bounds against the PVS accumulated for both origins.
const bInCombinedPVS = CheckBoxInPVS(SecondWorldMinimums, SecondWorldMaximums, arrCombinedPVS);

LogInfo("%j", {
	InCombinedPVS: bInCombinedPVS,
	Area: nAreaNumber,
	AreaByteCount: arrAreaBits.byteLength,
});
```

### Inspect transmission without retaining snapshots

Run synchronously for a verified current player during the relevant engine
transmission phase. The counts describe entities flagged for transmission.
A `null` count means the snapshot was unavailable, while zero means the
snapshot contained no flagged entities.

```js
const {
	GetEntityTransmitBitsForClient,
	GetPlayerNetworkChannelInformation,
	GetPreviousCheckTransmitInformation,
} = require("engines/server");
const { LogInfo } = require("loggers");

function LogTransmissionSnapshot(nPlayerIndex) {
	// Copy the live metric immediately while the borrowed channel view is current.
	const flOutgoingLatency = GetPlayerNetworkChannelInformation(nPlayerIndex)?.LatencyOutgoing ?? null;

	const TransmitBits = GetEntityTransmitBitsForClient(nPlayerIndex);
	const PreviousTransmitInformation = GetPreviousCheckTransmitInformation(nPlayerIndex);

	LogInfo("%j", {
		OutgoingLatency: flOutgoingLatency,
		PreviousTransmitBitCount: PreviousTransmitInformation?.TransmitEdicts.length ?? null,
		TransmitBitCount: TransmitBits?.Indexes.length ?? null,
	});
}

if ((typeof GetEntityTransmitBitsForClient !== "function") || (typeof GetPreviousCheckTransmitInformation !== "function")) {
	throw new Error("This SDK does not expose transmission snapshots.");
}

LogTransmissionSnapshot(1);
```

### Own a temporary spatial partition correctly

Use bounds validated for the current map and SDK. A successful creation
transfers responsibility for one destruction call to the caller. Keep the
original address and release it on the game thread after its final use.

```js
const {
	CreateSpatialPartition,
	DestroySpatialPartition,
} = require("engines/server");
const { LogInfo } = require("loggers");
const { Vector } = require("mathlib");

function UseTemporarySpatialPartition() {
	const unPartitionExtent = 16384;
	const WorldMinimum = new Vector(-unPartitionExtent, -unPartitionExtent, -unPartitionExtent);
	const WorldMaximum = new Vector(unPartitionExtent, unPartitionExtent, unPartitionExtent);
	const vecPartitionErrors = [];

	const SpatialPartition = CreateSpatialPartition(WorldMinimum, WorldMaximum);
	if (!SpatialPartition) {
		throw new Error("Unable to create a temporary spatial partition.");
	}

	const unSpatialPartitionAddress = SpatialPartition.Address;
	try {
		LogInfo("%j", { Operation: "CreateSpatialPartition", Kind: SpatialPartition.Kind });
	} catch (ErrorValue) {
		vecPartitionErrors.push(ErrorValue);
	} finally {
		try {
			if (!DestroySpatialPartition(unSpatialPartitionAddress)) {
				throw new Error("Temporary spatial-partition destruction call did not report success.");
			}
		} catch (ErrorValue) {
			vecPartitionErrors.push(ErrorValue);
		}
	}

	if (vecPartitionErrors.length > 0) {
		throw new AggregateError(vecPartitionErrors, "Temporary spatial-partition use or cleanup failed.");
	}
}

if ((typeof CreateSpatialPartition !== "function") || (typeof DestroySpatialPartition !== "function")) {
	throw new Error("This SDK does not expose temporary spatial partitions.");
}

UseTemporarySpatialPartition();
```

### Precache, play, and stop a sound resource

Run in a controlled game-thread test with a verified connected recipient.
Reserve the entity, channel and sample combination for the test, since
`StopSound()` matches that combination. An emission error can occur after
the native call takes effect.

```js
const {
	EmitSound,
	IsSoundPrecached,
	PrecacheSound,
	StopSound,
} = require("engines/server");
const { LogInfo } = require("loggers");

const nSoundEntityIndex = 1;
const nSoundChannel = 0;
const strSample = "ui/buttonclick.wav";

function PlayTemporarySound(strSample, nEntityIndex, nChannel) {
	const bPreload = true;
	const bUISound = true;
	if (!IsSoundPrecached(strSample) && !PrecacheSound(strSample, bPreload, bUISound)) {
		throw new Error(`Unable to precache sound: ${strSample}.`);
	}

	let bSoundEmissionSubmitted = false;
	const vecSoundErrors = [];

	try {
		bSoundEmissionSubmitted = EmitSound({
			Recipients: [nEntityIndex],
			Volume: 0.8,
			Channel: nChannel,
			Sample: strSample,
			Entity: nEntityIndex,
		});
		if (!bSoundEmissionSubmitted) {
			throw new Error(`Sound emission call did not report success: ${strSample}.`);
		}

		LogInfo("%j", { Operation: "EmitSound", Sample: strSample });
	} catch (ErrorValue) {
		vecSoundErrors.push(ErrorValue);
	} finally {
		if (bSoundEmissionSubmitted) {
			try {
				if (!StopSound({ Channel: nChannel, Sample: strSample, Entity: nEntityIndex })) {
					throw new Error(`Sound stop call did not report success: ${strSample}.`);
				}
			} catch (ErrorValue) {
				vecSoundErrors.push(ErrorValue);
			}
		}
	}

	if (vecSoundErrors.length > 0) {
		throw new AggregateError(vecSoundErrors, "Sound submission or stop failed.");
	}
}

// Run during the SDK's precache phase. Cleanup submits the stop immediately.
PlayTemporarySound(strSample, nSoundEntityIndex, nSoundChannel);
```

### Preserve string-table lock state

Run on the game thread during the selected SDK's precache phase. The lock
affects engine-wide string tables. The helper uses the state returned by the
first lock call for cleanup and returns the native precache index unchanged.
Check the selected SDK's failure sentinel before using that index.

```js
const {
	PrecacheGeneric,
	SetNetworkStringTablesLocked,
} = require("engines/server");
const { LogInfo } = require("loggers");

const strGenericResourcePath = "scripts/sourcejs/runtime.txt";

function PrecacheGenericWithUnlockedStringTables(strResourcePath) {
	const bPreload = true;
	const vecPrecacheErrors = [];
	let nGenericIndex = 0;

	const bPreviousLockState = SetNetworkStringTablesLocked(false);

	try {
		nGenericIndex = PrecacheGeneric(strResourcePath, bPreload);
	} catch (ErrorValue) {
		vecPrecacheErrors.push(ErrorValue);
	} finally {
		try {
			// This returns the state just before restoration.
			SetNetworkStringTablesLocked(bPreviousLockState);
		} catch (ErrorValue) {
			vecPrecacheErrors.push(ErrorValue);
		}
	}

	if (vecPrecacheErrors.length > 0) {
		throw new AggregateError(vecPrecacheErrors, "Generic precache or string-table lock restoration failed.");
	}

	return nGenericIndex;
}

const nGenericIndex = PrecacheGenericWithUnlockedStringTables(strGenericResourcePath);
LogInfo("%j", { Operation: "PrecacheGeneric", GenericIndex: nGenericIndex });
```

### Keep destructive operations behind confirmation

Call this helper from a game-thread administration handler. Require an
authorized administrator to confirm the exact action and, for a level
change, the map name before dispatch.

```js
const {
	ChangeLevel,
	EndMultiplayerGame,
	IsMapValid,
	RemoveAllPaint,
} = require("engines/server");

function RunConfirmedServerMaintenance(strAction, strMapName) {
	if (strAction === "ClearPaint") {
		if (typeof RemoveAllPaint !== "function") {
			throw new Error("This SDK does not expose paint-map removal.");
		}

		if (!RemoveAllPaint()) {
			throw new Error("RemoveAllPaint() did not report success.");
		}

		return true;
	}

	if (strAction === "EndGame") {
		if (typeof EndMultiplayerGame !== "function") {
			throw new Error("This SDK does not expose EndMultiplayerGame().");
		}

		if (!EndMultiplayerGame()) {
			throw new Error("EndMultiplayerGame() did not report success.");
		}

		return true;
	}

	if (strAction === "ChangeLevel") {
		if ((typeof strMapName !== "string") || (strMapName.length === 0) || strMapName.includes("\0") || !IsMapValid(strMapName)) {
			throw new Error("ChangeLevel() requires a valid map name.");
		}

		if (!ChangeLevel(strMapName)) {
			throw new Error("ChangeLevel() did not report success.");
		}

		return true;
	}

	throw new Error("Unknown maintenance action.");
}
```

## Lifecycle and ownership

- `GetGlobalVariables()` creates a fresh live view of `CGlobalVars`. The
  server, client, and netchannel views also borrow native storage. Verify
  the owner before accessing a view. Discard client and channel views after
  disconnection, slot reuse, or native destruction.
- `GetLaunchOptions()` returns a borrowed engine `KeyValues` handle. Leave
  destruction to the engine.
- `ExecuteClientCommandKeyValues(Client, KeyValues)` collects the owned
  hierarchy, then revalidates the original client identity and connection.
  Rejection before transfer leaves a still-valid hierarchy with the caller.
  Once transferred, stop using the handle, including if native dispatch throws.
- A partition returned by `CreateSpatialPartition()` is caller-managed.
  Call `DestroySpatialPartition(SpatialPartition.Address)` once after its
  final use. Check for successful dispatch and discard all aliases afterward.
  During wrapper construction, the binding guards partitions still under
  temporary ownership as described in the operation contract.
- `BuildEntityClusterList()` may allocate cluster storage. Follow the
  native owner's cleanup protocol and check the returned boolean. The
  copied fields remain historical data after cleanup.
- `CreateEdict()` and `CreateFakeClient()` can change the world before wrapping
  the new edict. Respect the applicable entity or client lifecycle, including
  when the call returns no usable wrapper.
- Network statistics, PVS bytes, paint-map RLE and area bits are sampled
  results. Request fresh results when you need current state.
- Check SDK-gated functions before invoking them. An installed callback
  or wrapper method may throw an unsupported-operation error when its native
  method is unavailable.
