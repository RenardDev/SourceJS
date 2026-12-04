# `require("engines/trace")`

> Check the SDK capabilities before choosing an export. See [trace results](#trace-results) for field and native lifetime contracts.

The [`engines/trace` package](../../packages/sourcejs/engines/trace.js) directly
exports `GetModule("engines/trace")`. The binding in
[`ModuleBindings.cpp`](../../src/sourcejs/modules/ModuleBindings.cpp) translates
rays, filters, enumerators, collideables, and results for the selected Source
SDK's `IEngineTrace`.

Use this module for line-of-sight queries, bullet and hull traces, point-content
tests, collideable sweeps, and broad-phase entity enumeration. Native calls
and filter or enumerator callbacks run synchronously on the server's game
thread. For work initiated by Redis, HTTP, SQL or socket requests, dispatch
the trace from a game-thread callback.

## Table of contents

- [Import and capabilities](#import-and-capabilities)
- [Exports](#exports)
- [Constants](#constants)
- [Ray input](#ray-input)
- [Trace filters](#trace-filters)
- [Entity enumerators](#entity-enumerators)
- [Trace results](#trace-results)
- [Point and collideable queries](#point-and-collideable-queries)
- [Ray and hull traces](#ray-and-hull-traces)
- [Entity enumeration](#entity-enumeration)
- [World queries](#world-queries)
- [Practical workflows](#practical-workflows)
- [Lifecycle and safety](#lifecycle-and-safety)
- [Common mistakes](#common-mistakes)
- [Related modules](#related-modules)

## Import and capabilities

Import the exports you need directly.

```js
const { MAX_TRACE_LENGTH } = require("engines/trace");
const { LogInfo } = require("loggers");

LogInfo("%j", { Operation: "ImportTrace", MaximumTraceLength: MAX_TRACE_LENGTH });
```

Native module installation requires `SOURCEJS_HAS_ENGINE_TRACE`. A trace
call also requires an available runtime interface. Builds with
`SOURCEJS_OLD_CONSOLE_API` omit these members.

- `CONTENTS_BLOCKLOS` and `ContentFlags.BlockLineOfSight`.
- `CONTENTS_UNUSED` and `ContentFlags.Unused`.
- `MASK_BLOCKLOS` and `ContentMasks.BlockLineOfSight`.
- `MASK_BLOCKLOS_AND_NPCS` and `ContentMasks.BlockLineOfSightAndNPCs`.
- `SurfaceFlags.Sky2D` and `SurfaceFlags.NoPortal`.

Check a branch-dependent property before using it.

```js
const { ContentMasks } = require("engines/trace");
const { LogInfo } = require("loggers");

if (!Object.hasOwn(ContentMasks, "BlockLineOfSight")) {
	throw new Error("This SDK does not expose MASK_BLOCKLOS.");
}

const unLineOfSightMask = ContentMasks.BlockLineOfSight;
LogInfo("%j", { Operation: "SelectTraceMask", Mask: `0x${unLineOfSightMask.toString(16).toUpperCase().padStart(8, "0")}` });
```

## Exports

The native module can export 78 properties across SDK branches, including
11 functions, five namespaces, 33 standalone content constants, nine
coordinate constants, and 20 standalone masks. Old-console SDKs expose
fewer constants. Mask arguments accept primitive numbers representing
unsigned 32-bit integers.

| Export | Signature | Result |
| --- | --- | --- |
| [`GetPointContents`](#getpointcontentsposition-uncontentsmask--mask_all) | `GetPointContents(Position, unContentsMask = MASK_ALL)` | New `{ Contents, Mask, Entity, Entities }` object: signed contents, unsigned mask, an `{ Index, Handle, Exists }` entity record or `null`, and zero or one nonnegative entity index. Omitted/nullish mask uses `MASK_ALL`; other masks require Uint32. SDK overloads without mask support reject a non-`MASK_ALL` mask. |
| `GetPointContentsOfCollideable` | `GetPointContentsOfCollideable(EntityValue, Position)` | Engine-returned signed content flags. Pass an entity index or index-bearing object resolving to a nonfree edict with `ICollideable`, and a position with accepted vector components. An unavailable collideable throws. |
| [`TraceRay`](#tracerayray-uncontentsmask--mask_all-filtervalue--null-tracetarget--null) | `TraceRay(Ray, unContentsMask = MASK_ALL, FilterValue = null, TraceTarget = null)` | Trace result object. `Ray` requires accepted `Start` and `End` vectors; optional `Minimums` and `Maximums` must be present together. Omitted/nullish mask selects `MASK_ALL`; other masks require Uint32. Filters may call JavaScript synchronously; a failed filter invalidates the operation instead of returning a successful trace. Omitted/nullish target creates an object; a supplied non-array object is populated in place and returned after tracing. Target writes are sequential and can leave partial changes on failure. |
| [`ClipRayToEntity`](#clipraytoentityray-uncontentsmask-entityvalue-tracetarget--null) | `ClipRayToEntity(Ray, unContentsMask, EntityValue, TraceTarget = null)` | Trace result against an entity resolved by index. Requires three argument positions; a nullish mask selects `MASK_ALL`, otherwise Uint32 is required. Missing entity resolution is an error. Uses the same ray conversion and optional in-place result target as `TraceRay`, but no trace filter. |
| [`ClipRayToCollideable`](#clipraytocollideableray-uncontentsmask-entityvalue-tracetarget--null) | `ClipRayToCollideable(Ray, unContentsMask, EntityValue, TraceTarget = null)` | Trace result against an entity's `ICollideable`, resolved by index rather than raw address. Requires three argument positions; a nullish mask selects `MASK_ALL`, otherwise Uint32 is required. Missing collideable resolution is an error. Uses `TraceRay`'s ray conversion and optional in-place result target, without a filter. |
| [`EnumerateEntities`](#enumerateentitiesray-bincludetriggers--false-enumeratorvalue--null) | `EnumerateEntities(Ray, bIncludeTriggers = false, EnumeratorValue = null)` | Visited nonnegative entity-index array, without deduplication. Omitted/`undefined` trigger flag uses `false`; `null` and other non-booleans are rejected. Enumerator callbacks run synchronously and must return a boolean; each valid index is recorded before the callback. A callback failure invalidates the result. |
| [`EnumerateEntitiesInBox`](#enumerateentitiesinboxminimumbounds-maximumbounds-enumeratorvalue--null) | `EnumerateEntitiesInBox(MinimumBounds, MaximumBounds, EnumeratorValue = null)` | New visited nonnegative entity-index array. Requires two accepted vectors; the binding orders their components into minimum/maximum bounds before the SDK call. Uses the same synchronous enumerator and pre-callback index collection as `EnumerateEntities`, without a trigger flag or deduplication. |
| [`GetCollideable`](#getcollideableentityvalue-and-getpointcontentsofcollideableentityvalue-position) | `GetCollideable(EntityValue)` | Returns `{ EntityIndex, Address, Entity }` with a borrowed native `Address` as a `bigint` and an `{ Index, Handle, Exists }` entity record. Invalid entity indexes and missing or free edicts throw. A valid edict without a collideable returns `null`. |
| [`IsPointOutsideWorld`](#ispointoutsideworldposition) | `IsPointOutsideWorld(Position)` | Engine's boolean `PointOutsideWorld` result after required vector conversion. An unavailable interface or invalid position throws. |
| [`GetLeafContainingPoint`](#getleafcontainingpointposition) | `GetLeafContainingPoint(Position)` | Returns the engine's signed BSP leaf index after vector conversion. Check the index against the active map's leaf count before using it as an array index. An unavailable interface or invalid position throws. |
| [`SweepCollideable`](#sweepcollideableentityvalue-startposition-endposition-sweepangles-uncontentsmask-filtervalue--null-tracetarget--null) | `SweepCollideable(EntityValue, StartPosition, EndPosition, SweepAngles, unContentsMask, FilterValue = null, TraceTarget = null)` | Sweeps the `ICollideable` resolved from an entity index. Requires five argument positions with start, end, and angle vectors. A nullish mask selects `MASK_ALL`. Filters run synchronously, and a supplied target is populated in place as in `TraceRay()`. A missing collideable or failed filter throws. |
| [`TraceType`](#tracetype) | Namespace | Native `TraceType_t` values. |
| [`DisplacementFlags`](#displacementflags) | Namespace | Displacement-surface result bits. |
| [`SurfaceFlags`](#surfaceflags) | Namespace | BSP surface bits. |
| `ContentFlags` | Namespace | PascalCase content bits. |
| `ContentMasks` | Namespace | PascalCase trace masks. |

Use `GetCollideable().Address` only during the collideable's native lifetime.
Mask validation rejects strings, boxed numbers, and `bigint` values.

If result creation or a property write fails, the callback can propagate the
pending JavaScript exception or return `undefined`. Check for the expected
object or array before reading it. A supplied `TraceTarget` can contain
partial updates after a write failure.

## Constants

Top-level constants, the five constant records, and their entries are own
writable, enumerable, configurable data properties. The records have ordinary
object prototypes. Installation bypasses inherited setters. Values and
availability come from the selected SDK.

### `TraceType`

| Member | Value | Filter scope |
| --- | ---: | --- |
| `Everything` | `0` | World and entities. |
| `WorldOnly` | `1` | World geometry, excluding static props. |
| `EntitiesOnly` | `2` | Entities, excluding static props. |
| `EverythingFilterProperties` | `3` | The SDK's `TRACE_EVERYTHING_FILTER_PROPS` mode traces world and entities and passes static-prop handles through the filter. |

### `DisplacementFlags`

| Member | Value | Meaning |
| --- | ---: | --- |
| `Surface` | `0x01` | The result surface is a displacement. |
| `Walkable` | `0x02` | The displacement is walkable. |
| `Buildable` | `0x04` | The displacement is buildable. |
| `SurfaceProperty1` | `0x08` | First displacement surface-property bit. |
| `SurfaceProperty2` | `0x10` | Second displacement surface-property bit. |

### `SurfaceFlags`

| Member | Value | Member | Value |
| --- | ---: | --- | ---: |
| `Light` | `0x0001` | `Sky2D` | `0x0002`, capability |
| `Sky` | `0x0004` | `Warp` | `0x0008` |
| `Translucent` | `0x0010` | `NoPortal` | `0x0020`, capability |
| `Trigger` | `0x0040` | `NoDraw` | `0x0080` |
| `Hint` | `0x0100` | `Skip` | `0x0200` |
| `NoLight` | `0x0400` | `BumpLight` | `0x0800` |
| `NoShadows` | `0x1000` | `NoDecals` | `0x2000` |
| `NoChop` | `0x4000` | `Hitbox` | `0x8000` |

### Content flags

Each `ContentFlags` member exposes the same value as its standalone SDK
constant in the table.

| `ContentFlags` member | Standalone constant | Value |
| --- | --- | ---: |
| `Empty` | `CONTENTS_EMPTY` | `0x00000000` |
| `Solid` | `CONTENTS_SOLID` | `0x00000001` |
| `Window` | `CONTENTS_WINDOW` | `0x00000002` |
| `Auxiliary` | `CONTENTS_AUX` | `0x00000004` |
| `Grate` | `CONTENTS_GRATE` | `0x00000008` |
| `Slime` | `CONTENTS_SLIME` | `0x00000010` |
| `Water` | `CONTENTS_WATER` | `0x00000020` |
| `BlockLineOfSight` | `CONTENTS_BLOCKLOS` | `0x00000040`, capability |
| `Opaque` | `CONTENTS_OPAQUE` | `0x00000080` |
| `LastVisible` | `LAST_VISIBLE_CONTENTS` | `0x00000080` |
| `AllVisible` | `ALL_VISIBLE_CONTENTS` | `0x000000FF` |
| `TestFogVolume` | `CONTENTS_TESTFOGVOLUME` | `0x00000100` |
| `Unused` | `CONTENTS_UNUSED` | `0x00000200`, capability |
| `Team1` | `CONTENTS_TEAM1` | `0x00000800` |
| `Team2` | `CONTENTS_TEAM2` | `0x00001000` |
| `IgnoreNoDrawOpaque` | `CONTENTS_IGNORE_NODRAW_OPAQUE` | `0x00002000` |
| `Moveable` | `CONTENTS_MOVEABLE` | `0x00004000` |
| `AreaPortal` | `CONTENTS_AREAPORTAL` | `0x00008000` |
| `PlayerClip` | `CONTENTS_PLAYERCLIP` | `0x00010000` |
| `MonsterClip` | `CONTENTS_MONSTERCLIP` | `0x00020000` |
| `Current0` | `CONTENTS_CURRENT_0` | `0x00040000` |
| `Current90` | `CONTENTS_CURRENT_90` | `0x00080000` |
| `Current180` | `CONTENTS_CURRENT_180` | `0x00100000` |
| `Current270` | `CONTENTS_CURRENT_270` | `0x00200000` |
| `CurrentUp` | `CONTENTS_CURRENT_UP` | `0x00400000` |
| `CurrentDown` | `CONTENTS_CURRENT_DOWN` | `0x00800000` |
| `Origin` | `CONTENTS_ORIGIN` | `0x01000000` |
| `Monster` | `CONTENTS_MONSTER` | `0x02000000` |
| `Debris` | `CONTENTS_DEBRIS` | `0x04000000` |
| `Detail` | `CONTENTS_DETAIL` | `0x08000000` |
| `Translucent` | `CONTENTS_TRANSLUCENT` | `0x10000000` |
| `Ladder` | `CONTENTS_LADDER` | `0x20000000` |
| `Hitbox` | `CONTENTS_HITBOX` | `0x40000000` |

Combine content bits with `|`, then use `>>> 0` to produce the unsigned
mask accepted by the trace functions.

```js
const { ContentFlags } = require("engines/trace");
const { LogInfo } = require("loggers");

const unWaterOrSlimeMask = (ContentFlags.Water | ContentFlags.Slime) >>> 0;
const unSolidOrPlayerClipMask = (ContentFlags.Solid | ContentFlags.PlayerClip) >>> 0;

LogInfo("%j", {
	Operation: "CombineContentMasks",
	SolidOrPlayerClipMask: `0x${unSolidOrPlayerClipMask.toString(16).toUpperCase().padStart(8, "0")}`,
	WaterOrSlimeMask: `0x${unWaterOrSlimeMask.toString(16).toUpperCase().padStart(8, "0")}`,
});
```

### Content masks

Each `ContentMasks` entry exposes the value of the corresponding SDK mask.

| `ContentMasks` member | Standalone constant | L4D2 value | Intended query |
| --- | --- | ---: | --- |
| `All` | `MASK_ALL` | `0xFFFFFFFF` | Every content bit. |
| `Solid` | `MASK_SOLID` | `0x0200400B` | Normally solid world and entities. |
| `PlayerSolid` | `MASK_PLAYERSOLID` | `0x0201400B` | Player movement. |
| `NPCSolid` | `MASK_NPCSOLID` | `0x0202400B` | NPC movement. |
| `Water` | `MASK_WATER` | `0x00004030` | Water, slime, and moveable water. |
| `Opaque` | `MASK_OPAQUE` | `0x00004081` | Lighting blockers. |
| `OpaqueAndNPCs` | `MASK_OPAQUE_AND_NPCS` | `0x02004081` | Lighting blockers plus NPCs. |
| `BlockLineOfSight` | `MASK_BLOCKLOS` | `0x00004041`, capability | AI line of sight. |
| `BlockLineOfSightAndNPCs` | `MASK_BLOCKLOS_AND_NPCS` | `0x02004041`, capability | AI line of sight plus NPCs. |
| `Visible` | `MASK_VISIBLE` | `0x00006081` | Player-visible blockers. |
| `VisibleAndNPCs` | `MASK_VISIBLE_AND_NPCS` | `0x02006081` | Player-visible blockers plus NPCs. |
| `Shot` | `MASK_SHOT` | `0x46004003` | Raycast bullets and hitboxes. |
| `ShotHull` | `MASK_SHOT_HULL` | `0x0600400B` | Hull weapons, including grates. |
| `ShotPortal` | `MASK_SHOT_PORTAL` | `0x02004003` | Portal-style solid test. |
| `SolidBrushOnly` | `MASK_SOLID_BRUSHONLY` | `0x0000400B` | World and solid brushes, no monsters. |
| `PlayerSolidBrushOnly` | `MASK_PLAYERSOLID_BRUSHONLY` | `0x0001400B` | Player movement against brushes. |
| `NPCWorldStatic` | `MASK_NPCWORLDSTATIC` | `0x0002000B` | Static NPC route world. |
| `SplitAreaPortal` | `MASK_SPLITAREAPORTAL` | `0x00000030` | Water and slime area-portal splitters. |
| `Current` | `MASK_CURRENT` | `0x00FC0000` | Every directional current. |
| `DeadSolid` | `MASK_DEADSOLID` | `0x0001000B` | Corpse movement. |

Import named masks to use the values from the selected SDK.

### Coordinate limits

| Export | Common Source 1 value | Meaning |
| --- | ---: | --- |
| `MAX_COORD_INTEGER` | `16384` | Maximum integer coordinate. |
| `MIN_COORD_INTEGER` | `-16384` | Minimum integer coordinate. |
| `MAX_COORD_FRACTION` | `0.9375` | SDK world-coordinate fraction constant computed as `1 - (1 / 16)`. |
| `MIN_COORD_FRACTION` | `-0.9375` | Negative counterpart of `MAX_COORD_FRACTION`. |
| `MAX_COORD_FLOAT` | `16384` | Maximum floating coordinate. |
| `MIN_COORD_FLOAT` | `-16384` | Minimum floating coordinate. |
| `COORD_EXTENT` | `32768` | Full coordinate span. |
| `MAX_TRACE_LENGTH` | Approximately `sqrt(3) * COORD_EXTENT` | Longest diagonal trace through the coordinate cube; the SDK uses a decimal approximation of `sqrt(3)`. |
| `MAX_COORD_RANGE` | `16384` | Maximum coordinate magnitude. |

## Ray input

A ray is an object with required `Start` and `End` vectors. Build this view
ray on the game thread using the verified current player at index 1.

```js
const { MAX_TRACE_LENGTH } = require("engines/trace");
const { LogInfo } = require("loggers");
const { Player } = require("players/entity");

const PlayerEntity = Player(1);
if (!PlayerEntity) {
	throw new Error("Player 1 is unavailable.");
}

const StartPosition = PlayerEntity.GetEyeLocation();
const ViewDisplacement = PlayerEntity.GetViewVector().MultiplyScalar(MAX_TRACE_LENGTH);
const EndPosition = StartPosition.AddVector(ViewDisplacement);
const ViewRay = { Start: StartPosition, End: EndPosition };
LogInfo("%j", {
	Operation: "CreateViewRay",
	Start: [ViewRay.Start.X, ViewRay.Start.Y, ViewRay.Start.Z],
	End: [ViewRay.End.X, ViewRay.End.Y, ViewRay.End.Z],
});
```

An axis-aligned swept hull also has `Minimums` and `Maximums` vectors with
at least one accepted component each. Nullish, primitive, or component-free
bounds count as absent. Supplying only one bound throws.

```js
const { LogInfo } = require("loggers");
const { Vector } = require("mathlib");

const HullRay = {
	Start: new Vector(0, 0, 64),
	End: new Vector(256, 0, 64),
	Minimums: new Vector(-16, -16, -36),
	Maximums: new Vector(16, 16, 36),
};
LogInfo("%j", {
	Operation: "CreateHullRay",
	Start: [HullRay.Start.X, HullRay.Start.Y, HullRay.Start.Z],
	End: [HullRay.End.X, HullRay.End.Y, HullRay.End.Z],
	Minimums: [HullRay.Minimums.X, HullRay.Minimums.Y, HullRay.Minimums.Z],
	Maximums: [HullRay.Maximums.X, HullRay.Maximums.Y, HullRay.Maximums.Z],
});
```

The examples log numeric component snapshots. A `mathlib.Vector` keeps its
native `bigint` address in private storage. Component reads, including reads
during serialization, require valid backing storage for an address-backed view.

Vectors accept arrays or objects. Array indexes `0`, `1`, and `2` map to `X`,
`Y`, and `Z`. In objects, a nullish component falls back to the corresponding
`Pitch`, `Yaw`, or `Roll` value. Missing components become zero. Each required
endpoint needs at least one component. Present components undergo JavaScript
numeric conversion and must produce finite native floats. Conversion or
getter exceptions propagate and stop parsing.

Before calling the SDK, the binding checks that endpoint differences, hull
bound differences and sums, and the centered start fit the finite float range.
Centering uses the SDK's rounded float sum before halving. Supply map-valid
endpoints and ordered hull bounds. Ray classification follows the SDK.

## Trace filters

The filter argument accepted by `TraceRay` and `SweepCollideable` has four exact forms.

### No filter

Use `null`, `undefined`, or omit the argument to use the default `TraceType.Everything` behavior.

### Ignore entity or entities

Pass an array of entity objects or nonnegative entity indexes to ignore them.
This example excludes the shooter from a game trace.

```js
const { ContentMasks, TraceRay } = require("engines/trace");
const { LogInfo } = require("loggers");
const { Player } = require("players/entity");

const flTraceDistance = 2048;

const Shooter = Player(1);
if (!Shooter) {
	throw new Error("Player 1 is unavailable.");
}

const StartPosition = Shooter.GetEyeLocation();
const ViewDisplacement = Shooter.GetViewVector().MultiplyScalar(flTraceDistance);
const EndPosition = StartPosition.AddVector(ViewDisplacement);
const TraceResult = TraceRay({ Start: StartPosition, End: EndPosition }, ContentMasks.Shot, [Shooter]);
if (!TraceResult) {
	throw new Error("TraceRay() did not return a trace result.");
}

LogInfo("%j", { Operation: "IgnoreTraceEntity", EntityIndex: TraceResult.EntityIndex });
```

The object form accepts one entity value or an array in `Ignore`. Each
value must resolve to a nonnegative signed 32-bit index. Use current entity
indexes. A nullish `Ignore` uses an empty list. Nullish or invalid array
entries throw.

The binding reads array entries and entity `Index` getters during
collection. Their exceptions propagate. The resulting list preserves
input order and duplicates and is published after all entries succeed.

### Callback filter

A callback receives a fresh `{ Index, Handle, Exists }` record and the
engine's signed content mask. The record has an ordinary object prototype.
Its fields are own writable, enumerable, configurable data properties
installed without invoking inherited setters.

`Index` is the handle's entry index, with `-1` for a missing or invalid
handle. `Handle` is the packed signed 32-bit value, with `-1` when the SDK
supplies no handle entity. `Exists` is true when the entry index is
nonnegative. Verify liveness separately before accessing entity state.
The callback must return a primitive boolean.

```js
const { ContentMasks, TraceRay } = require("engines/trace");
const { LogInfo } = require("loggers");

const Ray = {
	Start: { X: 0, Y: 0, Z: 64 },
	End: { X: 1024, Y: 0, Z: 64 },
};
const ShouldHitSelectedIndexes = (EntityInformation, nContentsMask) => {
	const unContentsMask = nContentsMask >>> 0;
	LogInfo("%j", { Operation: "EvaluateTraceFilter", EntityIndex: EntityInformation.Index, Mask: `0x${unContentsMask.toString(16).toUpperCase().padStart(8, "0")}` });

	return (EntityInformation.Index >= 1) && (EntityInformation.Index <= 2);
};

const TraceResult = TraceRay(Ray, ContentMasks.Shot, ShouldHitSelectedIndexes);
if (!TraceResult) {
	throw new Error("TraceRay() did not return a trace result.");
}

LogInfo("%j", { Operation: "FilteredTrace", EntityIndex: TraceResult.EntityIndex });
```

### Filter object

The filter object accepts these optional properties.

- `Ignore` accepts one entity value or an array of entity values.
- `TraceType` accepts one of the four exported integer trace types.
- `GetTraceType()` returns one of those trace types.
- `ShouldHitEntity(EntityInformation, nContentsMask)` returns a primitive boolean.

A non-nullish `TraceType` skips the `GetTraceType` lookup. The binding
reads each selected property once per initialization and validates the
captured value. It checks the integer against the four allowed types
before conversion to the native enum. Methods use the filter object as
their receiver.

Getter and callback exceptions propagate, including through C++ unwinding.
A caught C++ failure without a pending JavaScript exception becomes an
operation-specific error and invalidates the filter.

```js
const { ContentMasks, TraceType, TraceRay } = require("engines/trace");
const { LogInfo } = require("loggers");
const { Player } = require("players/entity");

const IgnoredPlayer = Player(2);
if (!IgnoredPlayer) {
	throw new Error("Player 2 is unavailable.");
}

const Ray = {
	Start: { X: 0, Y: 0, Z: 64 },
	End: { X: 1024, Y: 0, Z: 64 },
};
const TraceFilter = {
	Ignore: IgnoredPlayer,
	GetTraceType() {
		return TraceType.EverythingFilterProperties;
	},
	ShouldHitEntity(EntityInformation) {
		return EntityInformation.Exists;
	},
};

const TraceResult = TraceRay(Ray, ContentMasks.Solid, TraceFilter);
if (!TraceResult) {
	throw new Error("TraceRay() did not return a trace result.");
}

LogInfo("%j", { Operation: "ObjectTraceFilter", EntityIndex: TraceResult.EntityIndex });
```

Returning `false` rejects the current entity and keeps the filter valid.
A non-boolean result throws. A callback error invalidates the filter, and
later SDK calls to that filter return `false` immediately. The binding
reports the original JavaScript exception and translates caught C++
preparation failures into JavaScript errors.

## Entity enumerators

The optional enumerator for `EnumerateEntities()` and `EnumerateEntitiesInBox()`
accepts these forms.

- `null`, `undefined`, or omission to collect every visited nonnegative index.
- A function `(EntityInformation) => boolean`.
- An object method `EnumEntity(EntityInformation)` returning a boolean.

The callback receives a fresh `{ Index, Handle, Exists }` descriptor.
The binding appends a nonnegative index before calling it. Returning
`false` stops enumeration and keeps that index in the result. Object methods
use the enumerator object as their receiver.

A non-boolean return throws. Getter and callback exceptions propagate and
stop collection. Caught C++ collection or preparation failures become
JavaScript errors. The result uses `Array.prototype` with own indexed data
properties installed without invoking inherited setters.

## Trace results

`TraceRay()`, `ClipRayToEntity()`, `ClipRayToCollideable()`, and
`SweepCollideable()` produce the same fields. A nullish or omitted target
creates a new object. A supplied non-array target object is populated and
returned by identity. Other target values throw.

New results and the nested `Plane` and `Surface` records have ordinary
prototypes and own writable, enumerable, configurable data properties.
Their construction bypasses inherited setters. Top-level writes on a supplied
target use ordinary assignment, including own or inherited setters and proxy
set traps. The writes run sequentially, so a failure may leave partial
updates. Check for an object before reading the result.

| Property | Type | Meaning |
| --- | --- | --- |
| `StartPosition` | Plain `{ X, Y, Z }` record | Effective start position. |
| `EndPosition` | Plain `{ X, Y, Z }` record | Position reached at `Fraction`. |
| `Plane.Normal` | Plain `{ X, Y, Z }` record | Collision-plane normal. |
| `Plane.Distance` | Number | Plane distance. |
| `Plane.Type` | Integer | Engine plane type. |
| `Plane.SignBits` | Integer | Plane-normal sign mask. |
| `Fraction` | Number | SDK travel fraction, normally from `0` to `1`. |
| `Contents` | Signed integer | Content bits at the hit. |
| [`DisplacementFlags`](#displacementflags) | Integer | `DisplacementFlags` bits. |
| `AllSolid` | Boolean | Ray remained completely in solid. |
| `StartSolid` | Boolean | Ray began in solid. |
| `Hit` | Boolean | Any hit occurred. |
| `HitWorld` | Boolean | `Hit` is true and `EntityIndex` is zero. |
| `HitNonWorldEntity` | Boolean | `Hit` is true and `EntityIndex` is greater than zero. |
| `EntityIndex` | Integer | Hit entity index, or `-1` when no hit entity is available. |
| `FractionLeftSolid` | Number | Fraction at which the trace left solid. |
| `Surface.Name` | String | Engine-provided surface name; an absent native name becomes an empty string. |
| `Surface.SurfaceProperties` | Integer | Surface-property index. |
| `Surface.Flags` | Unsigned integer | `SurfaceFlags` bits. |
| `HitGroup` | Integer | Player/NPC hit group. |
| `PhysicsBone` | Integer | Physics-bone index. |
| `Hitbox` | Integer | Studio hitbox index. |
| `Entity` | Entity or `null` | SourceJS entity wrapper for a nonnegative `EntityIndex`, or `null` for a negative index. |

Run with a verified current player at index 1. Check the returned result
and its `Hit` flag before using hit-specific fields.

```js
const { ContentMasks, TraceRay } = require("engines/trace");
const { LogInfo } = require("loggers");
const { Player } = require("players/entity");

const flTraceDistance = 4096;

const Shooter = Player(1);
if (!Shooter) {
	throw new Error("Player 1 is unavailable.");
}

const StartPosition = Shooter.GetEyeLocation();
const ViewDisplacement = Shooter.GetViewVector().MultiplyScalar(flTraceDistance);
const EndPosition = StartPosition.AddVector(ViewDisplacement);
const TraceResult = TraceRay({ Start: StartPosition, End: EndPosition }, ContentMasks.Shot, [Shooter]);
if (!TraceResult) {
	throw new Error("TraceRay() did not return a trace result.");
}

if (TraceResult.Hit) {
	LogInfo("%j", {
		Operation: "InspectTraceHit",
		Fraction: TraceResult.Fraction,
		EntityIndex: TraceResult.EntityIndex,
		Hitbox: TraceResult.Hitbox,
		HitGroup: TraceResult.HitGroup,
		SurfaceName: TraceResult.Surface.Name,
		EndPosition: TraceResult.EndPosition,
	});
}
```

Use `TraceTarget` to reuse the outer result object and keep fields such as
`RequestID`. Each trace creates fresh nested vector, plane, and surface records.

```js
const { ContentMasks, TraceRay } = require("engines/trace");
const { LogInfo } = require("loggers");

const Ray = {
	Start: { X: 0, Y: 0, Z: 64 },
	End: { X: 512, Y: 0, Z: 64 },
};
const ReusableResult = { RequestID: 42 };
const TraceResult = TraceRay(Ray, ContentMasks.Visible, null, ReusableResult);
if (TraceResult !== ReusableResult) {
	throw new Error("TraceRay() did not return the supplied result object.");
}

LogInfo("%j", { Operation: "ReuseTraceResult", Reused: true, RequestID: TraceResult.RequestID, Fraction: TraceResult.Fraction });
```

`StartPosition`, `EndPosition`, and `Plane.Normal` are plain `{ X, Y, Z }`
records. The plane and surface are snapshots. Run a fresh trace to sample
changed engine state.

The binding copies the native surface name and captures the hit entity
index before result construction can invoke target setters. If a target
setter throws, the exception propagates and earlier writes can remain.
`Entity` gives a live index-based view. Verify the entity before reading
its current state.

## Point and collideable queries

### `GetPointContents(Position, unContentsMask = MASK_ALL)`

The result has these fields in order.

- `Contents` contains the SDK's raw signed content bits.
- `Mask` contains the unsigned mask used for the query.
- `Entity` contains the SDK entity as an `{ Index, Handle, Exists }` snapshot, or `null`.
- `Entities` contains the same nonnegative index when available, or is empty.

Use `ContentMasks.Water` with SDKs that expose the masked overload. Test the
water bit in the result. SDKs without the overload accept `MASK_ALL` and
throw for narrower masks.

Getter and conversion exceptions from `Position` propagate unchanged.
Invalid components keep their parser diagnostic. Caught C++ failures in
interface lookup, the query, or result construction become operation-specific
JavaScript errors.

The binding captures the native index and handle before constructing the
outer result. The result and `Entity` descriptor have ordinary prototypes
and own writable, enumerable, configurable data properties. `Entities`
uses `Array.prototype` with own indexed data properties. Construction
bypasses inherited setters.

```js
const { ContentFlags, ContentMasks, GetPointContents } = require("engines/trace");
const { LogInfo } = require("loggers");

const FeetPosition = { X: 64, Y: 32, Z: -16 };
const PointContents = GetPointContents(FeetPosition, ContentMasks.Water);
if (!PointContents) {
	throw new Error("GetPointContents() did not return a result.");
}

const bInWater = (PointContents.Contents & ContentFlags.Water) !== 0;
LogInfo("%j", {
	Operation: "QueryPointContents",
	InWater: bInWater,
	EntityIndex: PointContents.Entity?.Index ?? null,
});
```

### `GetCollideable(EntityValue)` and `GetPointContentsOfCollideable(EntityValue, Position)`

`EntityValue` accepts an entity object or a nonnegative entity index.
`GetCollideable()` returns `null` for a valid entity without an
`ICollideable`. A successful result has `EntityIndex`, the native address
as a `bigint` in `Address`, and an `{ Index, Handle, Exists }` descriptor
in `Entity`. Discard the borrowed address after collideable replacement,
entity deletion, or map changes.

The binding captures the address and entity data before defining the outer
fields, in the order listed above. Both records have ordinary prototypes
and own writable, enumerable, configurable data properties installed
without invoking inherited setters. `Entity.Exists` describes the captured
handle index. Check native liveness separately.

`GetPointContentsOfCollideable()` requires a live entity with a valid handle
and `ICollideable`. It returns signed content flags for the point. Use
`GetCollideable()` first when absence is expected.

The point query reads the supplied index once and copies the handle index
and serial before reading `Position`. After vector conversion, it resolves
the current collideable for the same identity. If the entity was removed,
its slot has been reused, its handle is invalid, or the collideable is
missing, the binding throws before dispatch. A collideable replacement
with the same entity identity uses the replacement.

Trace callbacks preserve original getter and conversion exceptions.
Invalid ray or vector input keeps its parser diagnostic. Caught C++
preparation, lookup, dispatch, or result-construction failures become
operation-specific JavaScript errors.

```js
const { ContentFlags, GetCollideable, GetPointContentsOfCollideable } = require("engines/trace");
const { Entity } = require("entities/entity");
const { LogInfo } = require("loggers");

const Prop = Entity(7);
if (!Prop) {
	throw new Error("Entity 7 is unavailable.");
}

const Collideable = GetCollideable(Prop);
if (Collideable === undefined) {
	throw new Error("GetCollideable() did not return a result.");
}

if (Collideable) {
	const nContents = GetPointContentsOfCollideable(Prop, { X: 320, Y: 0, Z: 0 });
	const bInsideSolid = (nContents & ContentFlags.Solid) !== 0;
	LogInfo("%j", { Operation: "QueryCollideableContents", InsideSolid: bInsideSolid, Address: `0x${Collideable.Address.toString(16).toUpperCase()}` });
}
```

The diagnostic formats the `bigint` address as hexadecimal text to retain
all bits in JSON.

## Ray and hull traces

### `TraceRay(Ray, unContentsMask = MASK_ALL, FilterValue = null, TraceTarget = null)`

Traces against world geometry and entities. Choose a contents mask for the
intended query and a filter for the desired entity scope.

### `ClipRayToEntity(Ray, unContentsMask, EntityValue, TraceTarget = null)`

Clips against one entity. Pass a live entity with a valid native handle.

The binding reads the supplied index once and captures the handle index and
serial before reading `Ray`. After validating the ray, mask and target, it
resolves the current entity address for that identity. Removal, a freed
edict, an invalid handle, missing entity data or a changed serial throws
before SDK dispatch. Getter exceptions propagate unchanged.

Use the example with the verified current entity at index 7.

```js
const { ClipRayToEntity, ContentMasks } = require("engines/trace");
const { Entity } = require("entities/entity");
const { LogInfo } = require("loggers");

const Prop = Entity(7);
if (!Prop) {
	throw new Error("Entity 7 is unavailable.");
}

const Ray = {
	Start: { X: 0, Y: 0, Z: 64 },
	End: { X: 512, Y: 0, Z: 64 },
};
const TraceResult = ClipRayToEntity(Ray, ContentMasks.Shot, Prop);
if (!TraceResult) {
	throw new Error("ClipRayToEntity() did not return a trace result.");
}

LogInfo("%j", { Operation: "ClipEntityRay", Hit: TraceResult.Hit, Fraction: TraceResult.Fraction });
```

### `ClipRayToCollideable(Ray, unContentsMask, EntityValue, TraceTarget = null)`

Pass a live entity with a valid native handle and an `ICollideable`.

The binding reads the supplied index once and captures the handle index
and serial before reading `Ray`. After input validation it resolves the
current collideable for the same identity, including any replacement
collideable. Removal, a changed serial, an invalid handle, or a missing
collideable throws before dispatch. Getter exceptions propagate unchanged.

Use the example with the verified current player at index 2.

```js
const { ClipRayToCollideable, ContentMasks } = require("engines/trace");
const { LogInfo } = require("loggers");
const { Player } = require("players/entity");

const TargetPlayer = Player(2);
if (!TargetPlayer) {
	throw new Error("Player 2 is unavailable.");
}

const Ray = {
	Start: { X: 0, Y: 0, Z: 64 },
	End: { X: 512, Y: 0, Z: 64 },
};
const TraceResult = ClipRayToCollideable(Ray, ContentMasks.Shot, TargetPlayer);
if (!TraceResult) {
	throw new Error("ClipRayToCollideable() did not return a trace result.");
}

if (TraceResult.Hit) {
	LogInfo("%j", { Operation: "ClipCollideableRay", Hitbox: TraceResult.Hitbox, HitGroup: TraceResult.HitGroup });
}
```

### `SweepCollideable(EntityValue, StartPosition, EndPosition, SweepAngles, unContentsMask, FilterValue = null, TraceTarget = null)`

Sweeps a live entity's `ICollideable` between positions at the supplied
`QAngle`-compatible rotation. Use it to validate a planned move before
changing the entity origin.

The binding reads the supplied index once and captures the native handle
index and serial before reading the position or angle components. After
input and filter preparation it resolves the current collideable for the
same identity immediately before dispatch. A collideable replacement with
the same owner uses the replacement. Removal, a changed serial, an invalid
handle, or a missing collideable throws before dispatch. Preparation
exceptions propagate unchanged.

Keep the entity and collideable alive throughout the SDK query, including
inside filter callbacks. Run the example with the verified current entity
at index 7 and positions valid for the active map.

```js
const { ContentMasks, GetCollideable, SweepCollideable } = require("engines/trace");
const { Entity } = require("entities/entity");
const { LogInfo } = require("loggers");

const Prop = Entity(7);
if (!Prop) {
	throw new Error("Entity 7 is unavailable.");
}

const PropCollideable = GetCollideable(Prop);
if (PropCollideable === undefined) {
	throw new Error("GetCollideable() did not return a result.");
}

if (!PropCollideable) {
	throw new Error("Entity 7 has no ICollideable.");
}

const StartPosition = { X: 320, Y: 0, Z: 0 };
const EndPosition = { X: 512, Y: 0, Z: 0 };
const SweepAngles = { Pitch: 0, Yaw: 90, Roll: 0 };
const TraceResult = SweepCollideable(Prop, StartPosition, EndPosition, SweepAngles, ContentMasks.Solid);
if (!TraceResult) {
	throw new Error("SweepCollideable() did not return a trace result.");
}

LogInfo("%j", { Operation: "SweepCollideable", Blocked: TraceResult.Hit, StopPosition: TraceResult.EndPosition });
```

Angles use the same array and object conversion as positions, with
`Pitch`, `Yaw`, and `Roll` for rotation components. Filters and result
targets follow the `TraceRay()` contract.

## Entity enumeration

Enumerator lookup and callback exceptions propagate through C++ unwinding.
A caught C++ failure without a pending JavaScript exception throws an
operation-specific error.

### `EnumerateEntities(Ray, bIncludeTriggers = false, EnumeratorValue = null)`

Collects broad-phase entity candidates along a ray or swept hull.
`bIncludeTriggers` accepts a primitive boolean. Omission or `undefined`
uses `false`.

```js
const { EnumerateEntities } = require("engines/trace");
const { LogInfo } = require("loggers");

const unStopEntityIndex = 7;

const Ray = {
	Start: { X: 0, Y: 0, Z: 0 },
	End: { X: 512, Y: 0, Z: 0 },
};
const ShouldContinueEnumeration = (EntityInformation) => {
	LogInfo("%j", { Operation: "VisitRayEntity", EntityIndex: EntityInformation.Index });

	return EntityInformation.Index !== unStopEntityIndex;
};

const bIncludeTriggers = true;
const vecVisitedEntityIndexes = EnumerateEntities(Ray, bIncludeTriggers, ShouldContinueEnumeration);
if (!Array.isArray(vecVisitedEntityIndexes)) {
	throw new Error("EnumerateEntities() did not return an index array.");
}

LogInfo("%j", { Operation: "EnumerateRayEntities", EntityIndexes: vecVisitedEntityIndexes });
```

### `EnumerateEntitiesInBox(MinimumBounds, MaximumBounds, EnumeratorValue = null)`

Collects broad-phase candidates in an axis-aligned world-space box. The
binding orders the lower and upper bounds per component.

```js
const { EnumerateEntitiesInBox } = require("engines/trace");
const { LogInfo } = require("loggers");

const MinimumBounds = { X: -32, Y: -32, Z: -32 };
const MaximumBounds = { X: 200, Y: 32, Z: 96 };
const LoggingEntityEnumerator = {
	EnumEntity(EntityInformation) {
		LogInfo("%j", { Operation: "VisitBoxEntity", EntityIndex: EntityInformation.Index });

		return true;
	},
};

const vecCandidateEntityIndexes = EnumerateEntitiesInBox(MinimumBounds, MaximumBounds, LoggingEntityEnumerator);
if (!Array.isArray(vecCandidateEntityIndexes)) {
	throw new Error("EnumerateEntitiesInBox() did not return an index array.");
}

LogInfo("%j", { Operation: "EnumerateBoxEntities", EntityIndexes: vecCandidateEntityIndexes });
```

When the operation needs exact geometry, check each candidate with a ray
clip or a collideable test.

## World queries

### `IsPointOutsideWorld(Position)`

Calls `IEngineTrace::PointOutsideWorld` and returns a boolean.

### `GetLeafContainingPoint(Position)`

Returns the SDK's signed BSP leaf index for the point. Use a leaf index
only with the map where it was obtained.

```js
const { GetLeafContainingPoint, IsPointOutsideWorld } = require("engines/trace");
const { LogInfo } = require("loggers");

const Position = { X: 64, Y: 32, Z: 16 };
const bOutsideWorld = IsPointOutsideWorld(Position);
LogInfo("%j", { Operation: "QueryWorldBounds", OutsideWorld: bOutsideWorld });

if (!bOutsideWorld) {
	const nLeafIndex = GetLeafContainingPoint(Position);
	LogInfo("%j", { Operation: "QueryBSPLeaf", LeafIndex: nLeafIndex });
}
```

## Practical workflows

### World-only visibility

Use `TraceType.WorldOnly` for line of sight against world geometry. The
SDK excludes entities and static props in this mode.

```js
const { ContentMasks, TraceType, TraceRay } = require("engines/trace");
const { LogInfo } = require("loggers");

const Ray = {
	Start: { X: 0, Y: 0, Z: 64 },
	End: { X: 1024, Y: 0, Z: 64 },
};
const TraceResult = TraceRay(Ray, ContentMasks.Visible, { TraceType: TraceType.WorldOnly });
if (!TraceResult) {
	throw new Error("TraceRay() did not return a trace result.");
}

LogInfo("%j", { Operation: "WorldVisibility", BlockedByWorld: TraceResult.HitWorld, Fraction: TraceResult.Fraction });
```

### Decode a player hitbox surface

After confirming `Hit`, use bitwise AND to test each flag in `Surface.Flags`
or `Contents`. Run with the verified current player at index 2.

```js
const { ContentFlags, ContentMasks, ClipRayToEntity, SurfaceFlags } = require("engines/trace");
const { LogInfo } = require("loggers");
const { Player } = require("players/entity");

const TargetPlayer = Player(2);
if (!TargetPlayer) {
	throw new Error("Player 2 is unavailable.");
}

const Ray = {
	Start: { X: 0, Y: 0, Z: 64 },
	End: { X: 512, Y: 0, Z: 64 },
};
const TraceResult = ClipRayToEntity(Ray, ContentMasks.Shot, TargetPlayer);
if (!TraceResult) {
	throw new Error("ClipRayToEntity() did not return a trace result.");
}

if (TraceResult.Hit) {
	const bHitboxSurface = (TraceResult.Surface.Flags & SurfaceFlags.Hitbox) !== 0;
	const bHitboxContents = (TraceResult.Contents & ContentFlags.Hitbox) !== 0;
	LogInfo("%j", {
		Operation: "DecodeHitboxSurface",
		HitboxContents: bHitboxContents,
		StudioHitbox: bHitboxSurface,
		Hitbox: TraceResult.Hitbox,
	});
}
```

### Decode displacement properties

Choose a ray through the map geometry you want to inspect. After confirming
`Hit`, test the `Surface` and `Walkable` bits independently.

```js
const { ContentMasks, DisplacementFlags, TraceType, TraceRay } = require("engines/trace");
const { LogInfo } = require("loggers");

const Ray = {
	Start: { X: 0, Y: 0, Z: 256 },
	End: { X: 0, Y: 0, Z: -256 },
};
const TraceResult = TraceRay(Ray, ContentMasks.Solid, { TraceType: TraceType.WorldOnly });
if (!TraceResult) {
	throw new Error("TraceRay() did not return a trace result.");
}

if (TraceResult.Hit) {
	const bIsDisplacement = (TraceResult.DisplacementFlags & DisplacementFlags.Surface) !== 0;
	const bIsWalkable = (TraceResult.DisplacementFlags & DisplacementFlags.Walkable) !== 0;
	LogInfo("%j", { Operation: "DecodeDisplacement", IsDisplacement: bIsDisplacement, IsWalkable: bIsWalkable });
}
```

### Broad phase followed by collideable resolution

Resolve collideables by entity index for the current operation. The
`Address` field contains a borrowed native address as a `bigint`. Format
that value as hexadecimal text for JSON diagnostics.

```js
const { EnumerateEntitiesInBox, GetCollideable } = require("engines/trace");
const { Entity } = require("entities/entity");
const { LogInfo } = require("loggers");

const MinimumBounds = { X: -64, Y: -64, Z: -64 };
const MaximumBounds = { X: 384, Y: 64, Z: 128 };
const vecCandidateEntityIndexes = EnumerateEntitiesInBox(MinimumBounds, MaximumBounds);
if (!Array.isArray(vecCandidateEntityIndexes)) {
	throw new Error("EnumerateEntitiesInBox() did not return an index array.");
}

const vecCollideables = [];
for (const unEntityIndex of vecCandidateEntityIndexes) {
	const ResolvedEntity = Entity(unEntityIndex);
	if (!ResolvedEntity) {
		continue;
	}

	const Collideable = GetCollideable(ResolvedEntity);
	if (Collideable === undefined) {
		throw new Error("GetCollideable() did not return a result.");
	}

	if (Collideable !== null) {
		vecCollideables.push(Collideable);
	}
}

const FormatCollideable = (Collideable) => ({ EntityIndex: Collideable.EntityIndex, Address: `0x${Collideable.Address.toString(16).toUpperCase()}` });
LogInfo("%j", { Operation: "ResolveCollideables", Collideables: vecCollideables.map(FormatCollideable) });
```

## Lifecycle and safety

Argument lookup or conversion failures stop the query before dispatch.
The binding preserves pending JavaScript exceptions during C++ unwinding.

- Run trace operations on the server's game thread.
- Resolve entity objects, handles, and collideables again after deletion,
  disconnection, or a map change. Use BSP leaf indexes only with the map
  that produced them.
- The engine owns the collideable returned by `GetCollideable()`. Use its
  borrowed address only during the collideable's lifetime.
- Run a fresh query to sample changed geometry.
- Filter and enumerator callbacks run synchronously. Defer changes to the
  entity list until enumeration returns.
- Reuse a trace target within its plugin context.

## Common mistakes

- Use `{ Start, End }` for a ray. Provide both component-bearing hull bounds
  or leave both absent.
- Return primitive booleans from filters and enumerators.
- Pass a current nonnegative entity index or entity object for `EntityValue`.
- Use the exact field names, including `Plane.SignBits`, `HitGroup`, and
  `PhysicsBone`.
- Check the `GetPointContents()` result before reading its integer `Contents`.
- `GetCollideable()` returns `null` for a valid entity without a collideable.
  An `undefined` result indicates failed result construction.
- Test individual mask and flag bits with `&`.
- Check branch-dependent constants before using them on old-console SDKs.

## Related modules

- [`engines`](engines.md) exposes the smaller root trace surface.
- [`entities/entity`](entities-entity.md) and [`players/entity`](players-entity.md) provide lookup helpers and entity objects accepted wherever `EntityValue` is documented.
- [`mathlib`](mathlib.md) provides `Vector` objects accepted as ray and hull
  inputs.
