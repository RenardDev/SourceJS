# `require("engines")`

> Use the table of contents for root exports and the linked module pages for specialized operations.

The [`engines` package](../../packages/sourcejs/engines.js) directly exports the
native module registered in
[`ModuleBindings.cpp`](../../src/sourcejs/modules/ModuleBindings.cpp).
It provides a subset of `IVEngineServer`, `IEngineSound`, and `IEngineTrace`
operations.

`IsLoopingSound` is available on SDKs with that method. Other root functions
are registered on all supported builds. Each call requires its underlying
interface and any compile-time support listed in its contract. Map-dependent
operations require an active level.

Import specialized modules by their own paths.

- [`engines/server`](engines-server.md) for the extended server API exposed by the selected SDK binding.
- [`engines/precache`](engines-precache.md) for managed resource classes.
- [`engines/sound`](engines-sound.md) for sound constants and the extended sound API.
- [`engines/trace`](engines-trace.md) for trace constants and specialized queries.
- [`engines/gamerules`](engines-gamerules.md) for live game-rules memory.

## Table of contents

- [Import](#import)
- [API](#api)
- [Server State](#server-state)
- [Server Commands](#server-commands)
- [Client CVars](#client-cvars)
- [Resource Precache](#resource-precache)
- [Sound State](#sound-state)
- [Emit And Stop Sound](#emit-and-stop-sound)
- [Point Contents](#point-contents)
- [Ray Traces](#ray-traces)
- [Entity Enumeration](#entity-enumeration)
- [Lifecycle Notes](#lifecycle-notes)

## Import

```js
const { ServerCommand, EmitSound, TraceRay } = require("engines");
const { LogInfo } = require("loggers");

LogInfo("%j", {
	Operation: "ImportEngines",
	ServerCommandExported: typeof ServerCommand === "function",
	EmitSoundExported: typeof EmitSound === "function",
	TraceRayExported: typeof TraceRay === "function",
});
```

The exported object belongs to the current plugin context. Import constants
from their specialized modules.

`PrecacheModel()`, `PrecacheGeneric()`, and `PrecacheDecal()` use the same
native callbacks as [`engines/precache`](engines-precache.md). Caught C++
preparation, lookup, dispatch, and result-construction failures become
operation-specific JavaScript errors. Interpret returned integer values
using the selected SDK's precache contract.

## API

| Function | Result | Purpose |
| --- | --- | --- |
| `ServerCommand(strCommand)` | `boolean` | Appends a newline to nonempty command text, submits it to the engine buffer, then calls `ServerExecute`. Returns `true` after dispatch. Invalid input or an unavailable `IVEngineServer` throws. |
| `QueueServerCommand(strCommand)` | `boolean` | Appends a semicolon to nonempty command text and queues it at the back of the engine buffer. `true` confirms submission. Invalid input or an unavailable interface throws. |
| `InsertServerCommand(strCommand)` | `boolean` | Appends a semicolon to nonempty command text and inserts it at the front of the engine buffer. `true` confirms submission. Invalid input or an unavailable interface throws. |
| `GameDescription()` | `string` | Read `IServerGameDLL::GetGameDescription()` as UTF-8; a null native string becomes an empty string. An unavailable `IServerGameDLL` throws. |
| `IsDedicatedServer()` | `boolean` | Returns `IVEngineServer::IsDedicatedServer()`. An unavailable interface throws. |
| `EntityCount()` | `number` | Returns the engine's full entity count from `IVEngineServer::GetEntityCount()`. An unavailable interface throws. |
| `GameDirectory()` | `string` | Reads `IVEngineServer::GetGameDir()` through a 260-byte buffer and converts it to UTF-8. The result can be truncated. An unavailable interface throws. |
| `GetClientCVarValue(PlayerOrIndex, strCVarName)` | `string` | Read a client CVar using an integral `Number` within the native `int` range or an object's matching `Index`. Requires a non-empty string name and `IVEngineServer`; missing arguments, invalid names, or an unavailable interface throw. Unresolved/nonpositive indices and null native strings produce an empty string, which is not a distinct success indicator. Positive indices are passed to the engine without a client-range or connection check; supply a valid connected client. |
| `PrecacheModel(strModelPath, bPreload = false)` | `number` | Calls `IVEngineServer::PrecacheModel()` with the nonempty native UTF-8 prefix of a primitive string. Returns the SDK integer unchanged. Omission or `undefined` defaults preload to `false`. A supplied value other than `undefined` must be a primitive boolean. Invalid arguments or an unavailable interface throw. |
| `PrecacheGeneric(strFilePath, bPreload = false)` | `number` | Calls `IVEngineServer::PrecacheGeneric()` and returns the SDK integer unchanged. The path and preload validation follow `PrecacheModel()`. |
| `PrecacheDecal(strDecalName, bPreload = false)` | `number` | Calls `IVEngineServer::PrecacheDecal()` and returns the SDK integer unchanged. The name and preload validation follow `PrecacheModel()`. |
| `PrecacheSound(strSample, bPreload = false, bUISound = false)` | `boolean` | Return `IEngineSound::PrecacheSound`'s result. Requires a string with a non-empty UTF-8 C-string prefix; both optional flags accept only booleans or omitted/`undefined` (default `false`). Old-console SDK bindings validate but do not pass `bUISound` to the engine. Invalid arguments, missing compile-time sound support, or an unavailable interface throw. |
| `IsSoundPrecached(strSample)` | `boolean` / `undefined` | Return `IEngineSound::IsSoundPrecached`'s result for a non-empty string sample. With sound support and an available interface, no argument returns `undefined`; explicitly supplied `undefined`, non-string, or empty values throw. Missing compile-time sound support or an unavailable interface throws, not `false`. |
| `PrefetchSound(strSample)` | `boolean` / `undefined` | Calls `IEngineSound::PrefetchSound()`. `true` confirms dispatch. With an available interface, omission returns `undefined`. An invalid supplied sample, missing sound support, or an unavailable interface throws. |
| `IsLoopingSound(strSample)` | `boolean` / `undefined` | Returns the SDK looping state when the selected SDK exposes the operation. With an available interface, omission returns `undefined`. An invalid supplied sample or unavailable interface throws. |
| `SoundDuration(strSample)` | `number` / `undefined` | Returns the SDK's raw duration in seconds. With an available interface, omission returns `undefined`. An invalid supplied sample, missing sound support, or an unavailable interface throws. |
| `EmitSound(Options)` | `boolean` | Requires exactly one non-array options object with a nonempty native `Sample` prefix. `true` confirms dispatch. Invalid arguments, an unavailable interface, or an unsupported SDK emission signature throw. |
| `StopSound(Options)` | `boolean` | Requires exactly one non-array options object with a nonempty native `Sample` prefix. `Entity` and `Channel` identify the source and channel. SDK overloads with a sound-entry hash receive zero. `true` confirms dispatch. Invalid arguments or unavailable sound support or interface throw. |
| `GetPointContents(Position, unContentsMask = MASK_ALL)` | `PointContentsResult` / `undefined` | Returns `{ Contents, Mask, Entity, Entities }`. `Entities` has at most one nonnegative index. Omitted or nullish masks use `MASK_ALL`. Other masks must be unsigned 32-bit integers. SDKs with only the maskless overload accept `MASK_ALL`. Invalid inputs or unavailable trace support or interface throw. |
| `TraceRay(Ray, unContentsMask = MASK_ALL, FilterValue = null, TraceTarget = null)` | `TraceResult` / `undefined` | Traces a line or swept box with the supplied filter. Omitted or nullish masks use `MASK_ALL`. Other masks must be unsigned 32-bit integers. Populates and returns a supplied non-array target object or creates a new result for a nullish target. Invalid inputs or unavailable trace support or interface throw. |
| `ClipRayToEntity(Ray, unContentsMask, EntityValue, TraceTarget = null)` | `TraceResult` / `undefined` | Requires three argument positions and clips only against the resolved entity. Pass an integer entity index or an object with `Index` resolving to a nonfree edict with a server entity. Mask and target handling follow `TraceRay()`. Invalid inputs or unavailable trace support or interface throw. |
| `EnumerateEntities(Ray, bIncludeTriggers = false, EnumeratorValue = null)` | `number[]` / `undefined` | Collects visited nonnegative indexes in engine order, including duplicates. Omission or `undefined` defaults the trigger flag to `false`. Other supplied values must be primitive booleans. A function or `EnumEntity` method must return a boolean. `false` stops after recording the current valid index. Callback exceptions propagate. Invalid inputs or unavailable trace support or interface throw. |
| `IsPointOutsideWorld(Position)` | `boolean` | Returns `IEngineTrace::PointOutsideWorld()` for the supplied vector. Invalid input or unavailable trace support or interface throws. |

`Ray` requires `{ Start, End }`. A swept box also supplies `Minimums` and
`Maximums`. Each required vector needs at least one component. Arrays
use indexes `0`–`2`. Objects use `X`, `Y`, and `Z` with `Pitch`, `Yaw`, and
`Roll` as fallbacks for nullish components. Missing components become zero.
Present values must convert to finite native floats.

The binding checks whether the derived direction, hull extent, bounds sum,
and centered start fit the finite float range. Supply ordered bounds and
coordinates valid for the current map. Getters and conversion hooks can
execute JavaScript.

Failed trace-result or enumeration-array construction can return `undefined`
or propagate a pending exception. Check the result before reading fields or
iterating. A supplied trace target can retain partial writes after an error.

## Server State

Read the current server state for the diagnostic.

```js
const { GameDescription, IsDedicatedServer, EntityCount, GameDirectory } = require("engines");
const { LogInfo } = require("loggers");

LogInfo("%j", {
	Operation: "QueryServerState",
	Description: GameDescription(),
	Dedicated: IsDedicatedServer(),
	EntityCount: EntityCount(),
	GameDirectory: GameDirectory(),
});
```

`EntityCount()` is the current count. For the map-wide limit, call
`GetMaximumEntities()` from [`engines/server`](engines-server.md).

## Server Commands

`ServerCommand()` asks the engine to execute buffered commands immediately.
`QueueServerCommand()` appends to the buffer and `InsertServerCommand()` inserts
at the front for later execution.

```js
const { ServerCommand, QueueServerCommand, InsertServerCommand } = require("engines");

const bCommandDispatched = ServerCommand("echo [SourceJS] command executed immediately");
const bCommandQueued = QueueServerCommand("echo [SourceJS] queued after existing buffered commands");
const bCommandInserted = InsertServerCommand("echo [SourceJS] inserted before existing buffered commands");
if (!bCommandDispatched || !bCommandQueued || !bCommandInserted) {
	throw new Error("One or more SourceJS example commands were not accepted by the engine.");
}
```

Commands must be nonempty primitive strings. Invalid input or an unavailable
interface throws. A successful handoff returns `true`.

The engine consumes the UTF-8 prefix up to the first NUL. Semicolons and
newlines retain their engine syntax. Use trusted command text without NUL
characters.

## Client CVars

`GetClientCVarValue(PlayerOrIndex, strCVarName)` accepts a primitive integer
in the SDK's native `int` range or an object whose `Index` meets that contract.
Verify that the positive index refers to a connected client before querying.
The result is the SDK's CVar string.

```js
const { GetClientCVarValue } = require("engines");
const { LogInfo } = require("loggers");
const { Player } = require("players/entity");

const nPlayerIndex = 1;
const FirstPlayer = Player(nPlayerIndex);
if (!FirstPlayer.IsConnected()) {
	throw new Error(`Player slot ${nPlayerIndex} is not connected.`);
}

const strCVarName = "cl_language";
const strFirstPlayerLanguage = GetClientCVarValue(FirstPlayer, strCVarName);
LogInfo("%j", { Operation: "QueryClientCVar", PlayerIndex: nPlayerIndex, CVarName: strCVarName, Value: strFirstPlayerLanguage });
```

`Player()` throws if the slot fails to resolve. The CVar binding returns an
empty string for an unresolved or nonpositive index, a null native result,
or an empty value. Use names without NUL characters because the engine reads
the UTF-8 prefix up to the first NUL. The binding checks the name's type,
reads `Index`, and then validates the UTF-8 string. A getter exception
propagates before native lookup.

## Resource Precache

Use existing resources during the selected SDK's precache phase, before
an entity or message references them. Install the example's custom text file
before running it.

```js
const { PrecacheModel, PrecacheGeneric, PrecacheDecal, PrecacheSound } = require("engines");
const { LogInfo } = require("loggers");

const ResourcePrecacheResults = {
	SoundReady: PrecacheSound("ambient/alarms/klaxon1.wav", true, false),
	DecalIndex: PrecacheDecal("decals/blood1", true),
	GenericIndex: PrecacheGeneric("scripts/sourcejs/example.txt", true),
	ModelIndex: PrecacheModel("models/props_junk/wood_crate001a.mdl", true),
};
if ((ResourcePrecacheResults.DecalIndex < 0) || (ResourcePrecacheResults.GenericIndex < 0) || (ResourcePrecacheResults.ModelIndex <= 0) || !ResourcePrecacheResults.SoundReady) {
	throw new Error("One or more SourceJS example resources could not be precached.");
}

LogInfo("%j", { Operation: "PrecacheResources", Results: ResourcePrecacheResults });
```

The pinned L4D2 and TF2 SDKs use one-based model indices, with zero for
failure, and zero-based generic and decal indices. Resource names and paths
must have a nonempty UTF-8 prefix before the first NUL. Register custom
client downloads through [`stringtables/downloads`](stringtables-downloads.md).

## Sound State

Run with an available sample during the selected SDK's precache phase.
This example requires the optional `IsLoopingSound()` query.

```js
const {
	PrecacheSound,
	IsSoundPrecached,
	PrefetchSound,
	IsLoopingSound,
	SoundDuration,
} = require("engines");
const { LogInfo } = require("loggers");

const strAlarmSoundSample = "ambient/alarms/klaxon1.wav";

if (typeof IsLoopingSound !== "function") {
	throw new Error("This SDK does not expose IEngineSound::IsLoopingSound.");
}

if (!IsSoundPrecached(strAlarmSoundSample) && !PrecacheSound(strAlarmSoundSample, true, false)) {
	throw new Error(`Unable to precache sound: ${strAlarmSoundSample}.`);
}

if (!PrefetchSound(strAlarmSoundSample)) {
	throw new Error(`Unable to prefetch sound: ${strAlarmSoundSample}.`);
}

LogInfo("%j", {
	Operation: "QuerySoundState",
	Looping: IsLoopingSound(strAlarmSoundSample),
	Precached: IsSoundPrecached(strAlarmSoundSample),
	DurationSeconds: SoundDuration(strAlarmSoundSample),
});
```

`PrefetchSound()` reports native dispatch. Precaching and completion of
loading are separate. Treat `SoundDuration()` as SDK metadata.

## Emit And Stop Sound

Use an available sample and a connected client during the SDK's permitted
precache phase. The example uses the same source, channel, and sample when
emitting and stopping the sound.

```js
const { EmitSound, StopSound, IsSoundPrecached, PrecacheSound } = require("engines");
const { Channel, Attenuation, SoundFlags, Pitch } = require("engines/sound");
const { Player } = require("players/entity");

const FirstPlayer = Player(1);
const strButtonSoundSample = "buttons/button14.wav";

if (!FirstPlayer.IsConnected()) {
	throw new Error("Player slot 1 is not connected.");
}

if (!IsSoundPrecached(strButtonSoundSample) && !PrecacheSound(strButtonSoundSample, true, false)) {
	throw new Error(`Unable to precache sound: ${strButtonSoundSample}.`);
}

const ButtonSoundOptions = {
	Recipients: [FirstPlayer.Index],
	Sample: strButtonSoundSample,
	Entity: FirstPlayer,
	Channel: Channel.ITEM,
	Volume: 0.8,
	Attenuation: Attenuation.NORMAL,
	Flags: SoundFlags.NO_FLAGS,
	Pitch: Pitch.NORMAL,
	UpdatePositions: true,
	Reliable: true,
};

const nSoundPlayerUserID = FirstPlayer.UserID;
if (nSoundPlayerUserID < 0) {
	throw new Error("Player slot 1 has no valid user ID.");
}

if (!EmitSound(ButtonSoundOptions)) {
	throw new Error(`Unable to emit sound: ${strButtonSoundSample}.`);
}

function UnloadPlugin() {
	if ((FirstPlayer.UserID !== nSoundPlayerUserID) || !FirstPlayer.IsConnected()) {
		return;
	}

	const StopOptions = { Sample: ButtonSoundOptions.Sample, Entity: ButtonSoundOptions.Entity, Channel: ButtonSoundOptions.Channel };
	if (!StopSound(StopOptions)) {
		throw new Error(`Unable to stop sound: ${ButtonSoundOptions.Sample}.`);
	}
}

module.exports = { Unload: UnloadPlugin };
```

Unload this example before changing maps. The player wrapper resolves the
current slot on each `UserID` read. The cleanup checks the original user ID
and current connection before stopping the sound. Plugins that survive level
changes need level-lifecycle cleanup and fresh player and resource state.

SourceJS looks up the case-sensitive `Unload` export. The handler propagates
stop errors to the runtime. See [`engines/sound`](engines-sound.md) for additional
options such as `Origin`, `Direction`, `Origins`, `SoundTime`, and `SpeakerEntity`.

## Point Contents

`GetPointContents()` returns signed `Contents` and the effective unsigned
`Mask`. `Entity` is a copied `{ Index, Handle, Exists }` descriptor or `null`,
and `Entities` holds zero or one nonnegative entity index. The all-content
mask in this example works with both native overloads.

```js
const { GetPointContents, IsPointOutsideWorld } = require("engines");
const { ContentMasks } = require("engines/trace");
const { LogInfo } = require("loggers");

const Position = { X: 0, Y: 0, Z: 64 };
const PointContentsResult = GetPointContents(Position, ContentMasks.All);
if (!PointContentsResult) {
	throw new Error("GetPointContents() did not return a result.");
}

LogInfo("%j", {
	Operation: "QueryPointContents",
	Contents: PointContentsResult.Contents,
	PrimaryEntityIndex: PointContentsResult.Entity?.Index ?? -1,
	EntityIndexes: PointContentsResult.Entities,
	OutsideWorld: IsPointOutsideWorld(Position),
});
```

Use bitwise tests against `ContentFlags` or `CONTENTS_*` values from
[`engines/trace`](engines-trace.md) to interpret `Contents`. A supplied
mask must be a primitive unsigned 32-bit integer.

## Ray Traces

A `TraceResult` contains `StartPosition`, `EndPosition`, `Plane`, `Fraction`,
`Contents`, `DisplacementFlags`, `AllSolid`, `StartSolid`, `Hit`, `HitWorld`,
`HitNonWorldEntity`, `EntityIndex`, `FractionLeftSolid`, `Surface`, `HitGroup`,
`PhysicsBone`, `Hitbox`, and `Entity`.

Measurements and nested geometry records are snapshots. `StartPosition`,
`EndPosition`, and `Plane.Normal` are plain `{ X, Y, Z }` records. `Entity`
is a live entity wrapper by index or `null`. Verify the entity before
reading its current state.

```js
const { TraceRay, ClipRayToEntity } = require("engines");
const { ContentMasks } = require("engines/trace");
const { Entity } = require("entities/entity");
const { LogInfo } = require("loggers");

const Ray = {
	Start: { X: 0, Y: 0, Z: 64 },
	End: { X: 1024, Y: 0, Z: 64 },
};
const TargetEntity = Entity(1);
if (!TargetEntity) {
	throw new Error("Entity index 1 is unavailable.");
}

const SceneTraceResult = TraceRay(Ray, ContentMasks.Shot);
if (!SceneTraceResult) {
	throw new Error("TraceRay() did not return a trace result.");
}

const EntityTraceResult = ClipRayToEntity(Ray, ContentMasks.Shot, TargetEntity);
if (!EntityTraceResult) {
	throw new Error("ClipRayToEntity() did not return a trace result.");
}

LogInfo("%j", {
	Operation: "TraceSceneAndEntity",
	EntityWasHit: EntityTraceResult.Hit,
	EntityTraceFraction: EntityTraceResult.Fraction,
	SceneTraceFraction: SceneTraceResult.Fraction,
	SceneSurfaceName: SceneTraceResult.Surface.Name,
	SceneEntityIndex: SceneTraceResult.EntityIndex,
});
```

The scene query uses the default filter and includes eligible world geometry
and entities. Pass a plain `TraceTarget` object as the fourth argument to
fill and return that object. Sequential writes can leave partial updates
after a failure. See the [trace filter contract](engines-trace.md#trace-filters)
for callback and object forms.

## Entity Enumeration

`EnumerateEntities()` collects broad-phase candidates in engine order,
including duplicates. The binding records a nonnegative index before
calling the optional enumerator. Returning `false` stops and keeps that index.
The enumerator can be a function or an object with
`EnumEntity(EntityInformation)`. It receives a copied `{ Index, Handle, Exists }`
descriptor and must return a primitive boolean. Callback effects can persist
after a later failure.

```js
const { EnumerateEntities } = require("engines");
const { LogInfo } = require("loggers");

const unMaximumObservedEntityCount = 32;

const EnumerationRay = {
	Start: { X: -256, Y: -256, Z: 0 },
	End: { X: 256, Y: 256, Z: 128 },
	Minimums: { X: -16, Y: -16, Z: -16 },
	Maximums: { X: 16, Y: 16, Z: 16 },
};

const vecObservedEntityIndexes = [];
const vecEnumeratedEntityIndexes = EnumerateEntities(EnumerationRay, false, {
	EnumEntity(EntityInformation) {
		if (!EntityInformation.Exists) {
			return true;
		}

		vecObservedEntityIndexes.push(EntityInformation.Index);

		return vecObservedEntityIndexes.length < unMaximumObservedEntityCount;
	},
});
if (!Array.isArray(vecEnumeratedEntityIndexes)) {
	throw new Error("EnumerateEntities() did not return an index array.");
}

LogInfo("%j", {
	Operation: "EnumerateTraceEntities",
	EnumeratedEntityIndexes: vecEnumeratedEntityIndexes,
	ObservedEntityIndexes: vecObservedEntityIndexes,
});
```

Set `bIncludeTriggers` to `true` only when trigger volumes should participate.

## Lifecycle Notes

- Run engine operations on the server's game thread. Dispatch from a game-thread
  callback when work starts on a Redis, HTTP, SQL, or socket worker. Trace
  filters and enumerators run synchronously, so keep callbacks short.
- Queue commands for the desired execution order and stop long-running sounds
  owned by the plugin during unload.
- Precache before first use. Register map-owned resources during the permitted
  phase of each level.
- Point queries and enumerators copy their entity descriptors. A trace
  result's `Entity` resolves live state by index. Verify current identity
  before using either result later, and discard map-dependent state at
  level transitions.
