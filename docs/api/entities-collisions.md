# `require("entities/collisions")`

> Navigation: start with the module contract for SDK requirements and accepted entity references. The sections below cover constants, live state, bounds, and the `CollisionRules` wrapper.

The [`entities/collisions` package](../../packages/sourcejs/entities/collisions.js) extends the native module in [`ModuleBindings.cpp`](../../src/sourcejs/modules/ModuleBindings.cpp) and reads and writes the selected SDK's collision sendprops. It exposes collision groups, solid types, solid flags, live bounding vectors, and one entity-bound convenience class.

The package requires an SDK with sendprop support and the three native constant getters enabled by `SOURCEJS_HAS_CONST_H`. `require("entities/collisions")` throws if either dependency is missing. Resolve live entity indices while a map is running.

## Table of contents

- [Module contract](#module-contract)
- [Constant groups](#constant-groups)
- [Inspecting collision state](#inspecting-collision-state)
- [Collision groups](#collision-groups)
- [Solid types and flags](#solid-types-and-flags)
- [Collision enabled state](#collision-enabled-state)
- [Live bounds](#live-bounds)
- [CollisionRules](#collisionrules)
- [Lifecycle and common mistakes](#lifecycle-and-common-mistakes)
- [Export reference](#export-reference)

## Module contract

When package initialization succeeds, the complete module has exactly 24 exports:

```js
const Collisions = require("entities/collisions");
const { LogInfo } = require("loggers");

const vecExpectedExports = [
	"GetCollisionGroupConstants",
	"GetSolidFlagConstants",
	"GetSolidTypeConstants",
	"AddEntitySolidFlags",
	"CollisionGroup",
	"CollisionRules",
	"GetEntityCollisionBounds",
	"GetEntityCollisionGroup",
	"GetEntityCollisionMaximums",
	"GetEntityCollisionMinimums",
	"GetEntitySolidFlags",
	"GetEntitySolidType",
	"HasEntitySolidFlags",
	"IsEntityCollisionEnabled",
	"RemoveEntitySolidFlags",
	"SetEntityCollisionBounds",
	"SetEntityCollisionEnabled",
	"SetEntityCollisionGroup",
	"SetEntityCollisionMaximums",
	"SetEntityCollisionMinimums",
	"SetEntitySolidFlags",
	"SetEntitySolidType",
	"SolidFlags",
	"SolidType",
];

const vecActualExports = Object.keys(Collisions).sort();
if (vecActualExports.length !== vecExpectedExports.length) {
	throw new Error(`Unexpected entities/collisions export count: ${vecActualExports.length}.`);
}

vecExpectedExports.sort();
for (let unExportIndex = 0; unExportIndex < vecExpectedExports.length; ++unExportIndex) {
	if (vecActualExports[unExportIndex] !== vecExpectedExports[unExportIndex]) {
		throw new Error(`Unexpected entities/collisions export at index ${unExportIndex}: ${vecActualExports[unExportIndex]}.`);
	}
}

LogInfo("%j", { Operation: "InspectCollisionExports", ExportCount: vecActualExports.length, Exports: vecActualExports });
```

The export audit imports the whole module to check its keys. The examples below
import the functions and constants they use directly.

Each entity API accepts the following `EntityReference` forms:

- An entity index as a signed 32-bit integer `number`.
- An object whose `Index` is a signed 32-bit integer `number`.
- A current edict or `CBaseEntity` address as a nonnegative `bigint` that fits
  `uintptr_t`.

Use a current native Entity object from `entities/entity`, `entities`, or an
entity iterator when available. Resolve the intended entity again after removal
or index reuse. An old wrapper may refer to a recycled slot. Use addresses only
from a current native lookup.

The scalar setters require an integer `number` or `bigint` in the range of the
native field. Collision groups use signed 32-bit storage, solid types use
unsigned 8-bit storage (`0`–`255`), and solid flags use unsigned 16-bit storage
(`0`–`65535`). An invalid value or failed entity resolution leaves the native
field unchanged. Exceptions from an entity reference's `Index` getter propagate
with their JavaScript identity intact.

`SetEntityCollisionEnabled()` requires a `boolean`. Vector setters accept an
array in `[X, Y, Z]` order or an object with `X`, `Y`, and `Z`. For each absent
or nullish object component they try the corresponding `Pitch`, `Yaw`, or `Roll`
field. Omitted components default to zero when at least one is present. Returned
live views expose `X`, `Y`, and `Z`.

Use finite `number` components within the native `float` range. The setter
applies JavaScript numeric conversion to present components, so numeric strings
and booleans can also convert. Failed conversion or range validation throws.

## Constant groups

### `CollisionGroup`

`CollisionGroup` maps member names to numeric `COLLISION_GROUP_*` values from
the selected SDK. The package supplies non-enumerable uppercase aliases where
the spelling differs. `NPCScripted` is available only on SDK builds with
`SOURCEJS_HAS_COLLISION_GROUP_NPC_SCRIPTED`.

| Member | Uppercase spelling | Engine constant |
| --- | --- | --- |
| `None` | `NONE` | `COLLISION_GROUP_NONE` |
| `Debris` | `DEBRIS` | `COLLISION_GROUP_DEBRIS` |
| `DebrisTrigger` | `DEBRIS_TRIGGER` | `COLLISION_GROUP_DEBRIS_TRIGGER` |
| `InteractiveDebris` | `INTERACTIVE_DEBRIS` | `COLLISION_GROUP_INTERACTIVE_DEBRIS` |
| `Interactive` | `INTERACTIVE` | `COLLISION_GROUP_INTERACTIVE` |
| `Player` | `PLAYER` | `COLLISION_GROUP_PLAYER` |
| `BreakableGlass` | `BREAKABLE_GLASS` | `COLLISION_GROUP_BREAKABLE_GLASS` |
| `Vehicle` | `VEHICLE` | `COLLISION_GROUP_VEHICLE` |
| `PlayerMovement` | `PLAYER_MOVEMENT` | `COLLISION_GROUP_PLAYER_MOVEMENT` |
| `NPC` | `NPC` | `COLLISION_GROUP_NPC` |
| `InVehicle` | `IN_VEHICLE` | `COLLISION_GROUP_IN_VEHICLE` |
| `Weapon` | `WEAPON` | `COLLISION_GROUP_WEAPON` |
| `VehicleClip` | `VEHICLE_CLIP` | `COLLISION_GROUP_VEHICLE_CLIP` |
| `Projectile` | `PROJECTILE` | `COLLISION_GROUP_PROJECTILE` |
| `DoorBlocker` | `DOOR_BLOCKER` | `COLLISION_GROUP_DOOR_BLOCKER` |
| `PassableDoor` | `PASSABLE_DOOR` | `COLLISION_GROUP_PASSABLE_DOOR` |
| `Dissolving` | `DISSOLVING` | `COLLISION_GROUP_DISSOLVING` |
| `PushAway` | `PUSH_AWAY` | `COLLISION_GROUP_PUSHAWAY` |
| `NPCActor` | `NPC_ACTOR` | `COLLISION_GROUP_NPC_ACTOR` |
| `NPCScripted` | `NPC_SCRIPTED` | `COLLISION_GROUP_NPC_SCRIPTED` |

### `SolidType`

`SolidType` maps the SDK's `SOLID_*` constants used to select an entity's
collision representation.

| Member | Uppercase spelling | Engine constant |
| --- | --- | --- |
| `None` | `NONE` | `SOLID_NONE` |
| `BSP` | `BSP` | `SOLID_BSP` |
| `BoundingBox` | `BOUNDING_BOX` | `SOLID_BBOX` |
| `OBB` | `OBB` | `SOLID_OBB` |
| `OBBYaw` | `OBB_YAW` | `SOLID_OBB_YAW` |
| `Custom` | `CUSTOM` | `SOLID_CUSTOM` |
| `VPhysics` | `VPHYSICS` | `SOLID_VPHYSICS` |

### `SolidFlags`

`SolidFlags` maps individual SDK flag bits. `TriggerTouchDebris` is available
only on SDK builds with `SOURCEJS_HAS_FSOLID_TRIGGER_TOUCH_DEBRIS`.

| Member | Uppercase spelling | Engine constant |
| --- | --- | --- |
| `CustomRayTest` | `CUSTOM_RAY_TEST` | `FSOLID_CUSTOMRAYTEST` |
| `CustomBoxTest` | `CUSTOM_BOX_TEST` | `FSOLID_CUSTOMBOXTEST` |
| `NotSolid` | `NOT_SOLID` | `FSOLID_NOT_SOLID` |
| `Trigger` | `TRIGGER` | `FSOLID_TRIGGER` |
| `NotStandable` | `NOT_STANDABLE` | `FSOLID_NOT_STANDABLE` |
| `VolumeContents` | `VOLUME_CONTENTS` | `FSOLID_VOLUME_CONTENTS` |
| `ForceWorldAligned` | `FORCE_WORLD_ALIGNED` | `FSOLID_FORCE_WORLD_ALIGNED` |
| `UseTriggerBounds` | `USE_TRIGGER_BOUNDS` | `FSOLID_USE_TRIGGER_BOUNDS` |
| `RootParentAligned` | `ROOT_PARENT_ALIGNED` | `FSOLID_ROOT_PARENT_ALIGNED` |
| `TriggerTouchDebris` | `TRIGGER_TOUCH_DEBRIS` | `FSOLID_TRIGGER_TOUCH_DEBRIS` |

The package also retains historical aliases `N_P_C`, `N_P_C_ACTOR`, optional
`N_P_C_SCRIPTED`, `B_S_P`, `O_B_B`, and `O_B_B_YAW`. It adds generated aliases
only when the property does not already exist. These aliases are writable,
configurable, non-enumerable own properties. `Object.keys()` lists the primary
members when the objects are unmodified.

The constant getters return the same shared objects exposed as `CollisionGroup`,
`SolidType`, and `SolidFlags`. Treat them as read-only. Changing a member or an
alias changes what other callers see and can affect helpers that read it, such
as those that use `SolidFlags.NOT_SOLID`.

```js
const { GetCollisionGroupConstants, GetSolidFlagConstants, GetSolidTypeConstants } = require("entities/collisions");
const { LogInfo } = require("loggers");

const CollisionGroupConstants = GetCollisionGroupConstants();
const SolidFlagConstants = GetSolidFlagConstants();
const SolidTypeConstants = GetSolidTypeConstants();

const vecRequiredMembers = [
	CollisionGroupConstants.Player,
	SolidFlagConstants.NotSolid,
	SolidFlagConstants.Trigger,
	SolidTypeConstants.BoundingBox,
	SolidTypeConstants.VPhysics,
];
if (!vecRequiredMembers.every(Number.isInteger)) {
	throw new Error("The selected SDK has an incomplete collision constant surface.");
}

LogInfo("%j", {
	Operation: "InspectCollisionConstants",
	CollisionGroups: Object.keys(CollisionGroupConstants),
	SolidTypes: Object.keys(SolidTypeConstants),
	SolidFlags: Object.keys(SolidFlagConstants),
});
```

## Inspecting collision state

The five scalar/vector getters read the entity's current backing properties:

- `GetEntityCollisionGroup(EntityReference)` returns a collision-group integer.
- `GetEntitySolidType(EntityReference)` returns a solid-type integer.
- `GetEntitySolidFlags(EntityReference)` returns a bit mask.
- `GetEntityCollisionMinimums(EntityReference)` returns the live minimum-bounds vector.
- `GetEntityCollisionMaximums(EntityReference)` returns the live maximum-bounds vector.

Each native getter or setter resolves the entity, its send table, and the first
available SDK property name on every call. An unresolved entity, missing send
table, or missing property raises a JavaScript error. Native C++ failures also
surface as JavaScript errors.

A native getter can return `undefined` if property-name or live-view construction
fails without a pending exception. Validate any values that you intend to restore
after a temporary mutation.

`GetEntityCollisionBounds(EntityReference)` returns `{ Minimums, Maximums }` with
two live vectors. Each has a borrowed process-local `Address` as a `bigint` and
numeric `X`, `Y`, and `Z` properties. A component assignment writes to the captured
native range. The view checks storage at that address and does not resolve the
entity again. Fetch new views while working with a live entity on the server thread
and discard them before removal or map teardown.

```js
const {
	GetEntityCollisionBounds,
	GetEntityCollisionGroup,
	GetEntitySolidFlags,
	GetEntitySolidType,
} = require("entities/collisions");
const { Entity } = require("entities/entity");
const { LogInfo } = require("loggers");

const EntityReference = Entity(1);
if (!EntityReference) {
	throw new Error("Expected entity 1 to exist.");
}

const Bounds = GetEntityCollisionBounds(EntityReference);
if (!Bounds || !Bounds.Minimums || !Bounds.Maximums
	|| (typeof Bounds.Minimums.Address !== "bigint") || (typeof Bounds.Maximums.Address !== "bigint")) {
	throw new Error("Collision bounds must expose native addresses as bigint.");
}

LogInfo("%j", {
	Operation: "InspectEntityCollision",
	Maximums: [Bounds.Maximums.X, Bounds.Maximums.Y, Bounds.Maximums.Z],
	Minimums: [Bounds.Minimums.X, Bounds.Minimums.Y, Bounds.Minimums.Z],
	CollisionGroup: GetEntityCollisionGroup(EntityReference),
	SolidType: GetEntitySolidType(EntityReference),
	EntityIndex: EntityReference.Index,
	SolidFlags: GetEntitySolidFlags(EntityReference),
});
```

## Collision groups

### `GetEntityCollisionGroup(EntityReference)` and `SetEntityCollisionGroup(EntityReference, nCollisionGroup)`

Collision groups influence how the game handles traces, touches, movement, and
damage between entities. The getter returns the current group as an integer.
The setter accepts a signed 32-bit integer and returns `true` after the write.
Use a group from the selected SDK's `CollisionGroup` object to select a known
game rule.

This example saves the group, writes `CollisionGroup.PlayerMovement`, then
restores the saved value after a successful write.

```js
const { CollisionGroup, GetEntityCollisionGroup, SetEntityCollisionGroup } = require("entities/collisions");
const { Entity } = require("entities/entity");
const { LogInfo } = require("loggers");

const EntityReference = Entity(1);
if (!EntityReference) {
	throw new Error("Expected entity 1 to exist.");
}

const nPreviousCollisionGroup = GetEntityCollisionGroup(EntityReference);
if (!Number.isInteger(nPreviousCollisionGroup)) {
	throw new Error("Unable to read the current collision group.");
}

if (!SetEntityCollisionGroup(EntityReference, CollisionGroup.PlayerMovement)) {
	throw new Error("The collision group write failed.");
}

try {
	LogInfo("%j", { Operation: "InspectTemporaryCollisionGroup", CollisionGroup: GetEntityCollisionGroup(EntityReference) });
} finally {
	if (!SetEntityCollisionGroup(EntityReference, nPreviousCollisionGroup)) {
		throw new Error("The collision group restore failed.");
	}
}
```

## Solid types and flags

### `GetEntitySolidType(EntityReference)` and `SetEntitySolidType(EntityReference, unSolidType)`

The solid type selects the entity's collision representation. The getter returns
the numeric type. The setter accepts an integer `number` or `bigint` in the
range `0`–`255` and returns `true` after the write. Use a numeric `SolidType`
member to select a representation defined by the SDK.

### `GetEntitySolidFlags(EntityReference)` and `SetEntitySolidFlags(EntityReference, unSolidFlags)`

The getter returns an unsigned 16-bit mask. `SetEntitySolidFlags()` replaces the
entire mask with an integer `number` or `bigint` in the range `0`–`65535` and
returns `true` after the write.

The helpers take an integer `number` and use JavaScript's 32-bit bitwise
operations. Pass a mask assembled from `SolidFlags` members.

- `AddEntitySolidFlags(EntityReference, nSolidFlags)` sets the supplied bits
  using bitwise OR and returns the native setter's result.
- `RemoveEntitySolidFlags(EntityReference, nSolidFlags)` clears the supplied bits
  and returns the native setter's result.
- `HasEntitySolidFlags(EntityReference, nSolidFlags)` returns `true` when every
  supplied bit is set. A zero mask returns `true` after a successful read.

```js
const {
	AddEntitySolidFlags,
	GetEntitySolidFlags,
	GetEntitySolidType,
	HasEntitySolidFlags,
	RemoveEntitySolidFlags,
	SetEntitySolidFlags,
	SetEntitySolidType,
	SolidFlags,
	SolidType,
} = require("entities/collisions");
const { Entity } = require("entities/entity");
const { LogInfo } = require("loggers");

const EntityReference = Entity(1);
if (!EntityReference) {
	throw new Error("Expected entity 1 to exist.");
}

const unPreviousSolidFlags = GetEntitySolidFlags(EntityReference);
const unPreviousSolidType = GetEntitySolidType(EntityReference);
if (!Number.isInteger(unPreviousSolidFlags) || !Number.isInteger(unPreviousSolidType)) {
	throw new Error("Unable to read the current solid collision state.");
}

if (!SetEntitySolidType(EntityReference, SolidType.BoundingBox)) {
	throw new Error("The solid type write failed.");
}

try {
	if (!SetEntitySolidFlags(EntityReference, unPreviousSolidFlags & ~SolidFlags.NotSolid)) {
		throw new Error("The solid flags write failed.");
	}

	const unTriggerFlags = SolidFlags.Trigger | SolidFlags.UseTriggerBounds;
	if (!AddEntitySolidFlags(EntityReference, unTriggerFlags)) {
		throw new Error("The trigger flags write failed.");
	}

	if (!HasEntitySolidFlags(EntityReference, unTriggerFlags)) {
		throw new Error("The trigger flags were not applied.");
	}

	if (!RemoveEntitySolidFlags(EntityReference, SolidFlags.UseTriggerBounds)) {
		throw new Error("The trigger-bounds flag removal failed.");
	}

	LogInfo("%j", { Operation: "InspectTemporarySolidFlags", SolidFlags: GetEntitySolidFlags(EntityReference) });
} finally {
	try {
		if (!SetEntitySolidFlags(EntityReference, unPreviousSolidFlags)) {
			throw new Error("The solid flags restore failed.");
		}
	} finally {
		if (!SetEntitySolidType(EntityReference, unPreviousSolidType)) {
			throw new Error("The solid type restore failed.");
		}
	}
}
```

Each bit helper validates the mask, then reads the current flags once. A missing
result or a result outside the integer `number` range `0`–`65535` raises a
`TypeError` before any write. Native getter and setter errors propagate unchanged.
Each call resolves the supplied reference independently. Keep the entity live
for the entire sequence.

## Collision enabled state

### `IsEntityCollisionEnabled(EntityReference)` and `SetEntityCollisionEnabled(EntityReference, bCollisionEnabled)`

`IsEntityCollisionEnabled()` returns `true` when the `SolidFlags.NOT_SOLID` bit
is clear. The result describes that flag. Actual contact still depends on the
entity's solid type and the game's collision rules.

`SetEntityCollisionEnabled(EntityReference, bCollisionEnabled)` clears the bit
for `true` or sets it for `false`, preserving the other solid flags. It returns
the native flag setter's result. Both operations use the checked flag read
described above.

```js
const {
	GetEntitySolidFlags,
	IsEntityCollisionEnabled,
	SetEntityCollisionEnabled,
	SetEntitySolidFlags,
} = require("entities/collisions");
const { Entity } = require("entities/entity");
const { LogInfo } = require("loggers");

const EntityReference = Entity(1);
if (!EntityReference) {
	throw new Error("Expected entity 1 to exist.");
}

const unPreviousSolidFlags = GetEntitySolidFlags(EntityReference);
if (!Number.isInteger(unPreviousSolidFlags)) {
	throw new Error("Unable to read the current solid flags.");
}

if (!SetEntityCollisionEnabled(EntityReference, false)) {
	throw new Error("Unable to disable collision.");
}

try {
	if (IsEntityCollisionEnabled(EntityReference)) {
		throw new Error("Expected the collision flag to report disabled.");
	}

	if (!SetEntityCollisionEnabled(EntityReference, true)) {
		throw new Error("Unable to enable collision.");
	}

	if (!IsEntityCollisionEnabled(EntityReference)) {
		throw new Error("Expected the collision flag to report enabled.");
	}

	LogInfo("%j", { Operation: "VerifyCollisionEnabledToggle", EntityIndex: EntityReference.Index });
} finally {
	if (!SetEntitySolidFlags(EntityReference, unPreviousSolidFlags)) {
		throw new Error("Unable to restore the collision flags.");
	}
}
```

The example restores the entire saved flag mask after its checks. The entity
keeps its selected `SolidType` while the `SolidFlags.NOT_SOLID` bit is set.

## Live bounds

### `GetEntityCollisionMinimums(EntityReference)`, `GetEntityCollisionMaximums(EntityReference)`, `SetEntityCollisionMinimums(EntityReference, MinimumBounds)`, and `SetEntityCollisionMaximums(EntityReference, MaximumBounds)`

`ModuleBindings.cpp` supplies the exact native adapter names `GetMinimumBounds`,
`GetMaximumBounds`, `SetMinimumBounds`, and `SetMaximumBounds`.

`GetEntityCollisionBounds()` reads the maximum and then the minimum vector. Both
individual getters use that combined read, so both native properties must be
available. Assigning to the returned view writes to native storage. Save the
numeric components before changing the bounds if you plan to restore them.

The setters accept arrays and vector-like objects using the component rules
above. A valid live view or a `mathlib.Vector` instance can be a setter input.
Any component getter, `Index` getter, or number conversion that runs during the
operation must leave borrowed input storage valid. Use plain numeric snapshots
when a caller-provided getter could change entity state.

Before converting the components, the native whole-vector setter captures the
destination entity handle, including its serial, and its base address. It uses
those values to revalidate the destination before writing. If the entity was
removed or replaced during conversion, the write throws even when the new
entity uses the same address. Each native write validates its own destination.

### `SetEntityCollisionBounds(EntityReference, MinimumBounds, MaximumBounds)`

The package calls `SetMinimumBounds` and then `SetMaximumBounds`. An exception
from the minimum write stops the sequence. A falsy result still allows the
maximum write to run. When both calls return, the result is the minimum result
if falsy and the maximum result otherwise. Both writes are required for
`true`. Earlier writes remain applied if a later call fails.

The individual `SetEntityCollisionMinimums()` and `SetEntityCollisionMaximums()`
adapters first copy the opposite bound's components and then use the same
two-write operation. A failure while reading the preserved bound happens before
either write. A subsequent write failure can leave a partial update.

Each bound setter writes directly to backing sendprop storage. A successful
write gives no guarantee that the engine refreshed derived collision caches or
replicated the change.

```js
const {
	GetEntityCollisionMaximums,
	GetEntityCollisionMinimums,
	SetEntityCollisionBounds,
	SetEntityCollisionMaximums,
	SetEntityCollisionMinimums,
} = require("entities/collisions");
const { Entity } = require("entities/entity");
const { LogInfo } = require("loggers");
const { Vector } = require("mathlib");

const flXExpansionDistance = 4;

const EntityReference = Entity(1);
if (!EntityReference) {
	throw new Error("Expected entity 1 to exist.");
}

const LiveMinimums = GetEntityCollisionMinimums(EntityReference);
const LiveMaximums = GetEntityCollisionMaximums(EntityReference);
if (!LiveMinimums || !LiveMaximums) {
	throw new Error("Unable to read the live collision bounds.");
}

const vecPreviousMinimums = [LiveMinimums.X, LiveMinimums.Y, LiveMinimums.Z];
const vecPreviousMaximums = [LiveMaximums.X, LiveMaximums.Y, LiveMaximums.Z];
if (!vecPreviousMinimums.every(Number.isFinite) || !vecPreviousMaximums.every(Number.isFinite)) {
	throw new Error("Unable to snapshot finite collision bounds.");
}

try {
	LiveMinimums.X -= flXExpansionDistance;
	LiveMaximums.X += flXExpansionDistance;

	if (!SetEntityCollisionMinimums(EntityReference, [-20, -20, 0])) {
		throw new Error("The collision minimums write failed.");
	}

	if (!SetEntityCollisionMaximums(EntityReference, [20, 20, 72])) {
		throw new Error("The collision maximums write failed.");
	}

	if (!SetEntityCollisionBounds(EntityReference, LiveMinimums, LiveMaximums)) {
		throw new Error("The live collision-bound inputs were rejected.");
	}

	const MinimumBounds = new Vector(-24, -24, 0);
	const MaximumBounds = new Vector(24, 24, 84);
	if (!SetEntityCollisionBounds(EntityReference, MinimumBounds, MaximumBounds)) {
		throw new Error("The collision bounds write failed.");
	}

	const flHeight = GetEntityCollisionMaximums(EntityReference).Z - GetEntityCollisionMinimums(EntityReference).Z;
	LogInfo("%j", { Operation: "InspectTemporaryCollisionBounds", Height: flHeight });
} finally {
	if (!SetEntityCollisionBounds(EntityReference, vecPreviousMinimums, vecPreviousMaximums)) {
		throw new Error("The collision bounds restore failed.");
	}
}
```

Collision bounds belong to the entity. Use [`studio`](studio.md) to inspect
the shared model hitbox definitions, which are independent of these bounds.

## `CollisionRules`

`new CollisionRules(EntityReference)` stores the supplied value unchanged in the
public field `Entity`. Each operation validates and resolves the current field
value when called. Assign a new reference to `Entity` to retarget subsequent
calls.

### Methods

| Method | Result |
| --- | --- |
| `AddSolidFlags(nSolidFlags)` | Native setter result after setting the supplied bits |
| `RemoveSolidFlags(nSolidFlags)` | Native setter result after clearing the supplied bits |
| `HasSolidFlags(nSolidFlags)` | Boolean indicating whether every supplied bit is set |
| `GetEntityCollisionBounds()` | Live `{ Minimums, Maximums }` views |
| [`SetEntityCollisionBounds(MinimumBounds, MaximumBounds)`](#setentitycollisionboundsentityreference-minimumbounds-maximumbounds) | Native results combined with `&&`, after the minimum and maximum writes |

The bounds method accepts the same inputs and can leave the same partial update
as the standalone setter. Save numeric components separately before changing
values that you intend to restore.

### Live properties

| Property | Read | Write |
| --- | --- | --- |
| `Entity` | Current target `EntityReference` | Retargets later operations |
| [`CollisionGroup`](#collisiongroup) | `GetEntityCollisionGroup(Entity)` | `SetEntityCollisionGroup(Entity, nCollisionGroup)` |
| [`SolidType`](#solidtype) | `GetEntitySolidType(Entity)` | `SetEntitySolidType(Entity, unSolidType)` |
| [`SolidFlags`](#solidflags) | `GetEntitySolidFlags(Entity)` | `SetEntitySolidFlags(Entity, unSolidFlags)` |
| `CollisionEnabled` | `IsEntityCollisionEnabled(Entity)` | `SetEntityCollisionEnabled(Entity, bCollisionEnabled)` |

JavaScript property assignment evaluates to the assigned value. Read the
property back if you need to verify the write. Use the standalone setter when
you need the native return value.

```js
const { CollisionGroup, CollisionRules, SolidFlags, SolidType } = require("entities/collisions");
const { Entity } = require("entities/entity");
const { LogInfo } = require("loggers");

const EntityReference = Entity(1);
if (!EntityReference) {
	throw new Error("Expected entity 1 to exist.");
}

const Rules = new CollisionRules(EntityReference);
const LiveBounds = Rules.GetEntityCollisionBounds();
if (!LiveBounds || !LiveBounds.Minimums || !LiveBounds.Maximums) {
	throw new Error("Unable to read the current CollisionRules bounds.");
}

const vecPreviousMinimums = [LiveBounds.Minimums.X, LiveBounds.Minimums.Y, LiveBounds.Minimums.Z];
const vecPreviousMaximums = [LiveBounds.Maximums.X, LiveBounds.Maximums.Y, LiveBounds.Maximums.Z];
if (!vecPreviousMinimums.every(Number.isFinite) || !vecPreviousMaximums.every(Number.isFinite)) {
	throw new Error("Unable to snapshot finite CollisionRules bounds.");
}

const PreviousState = {
	CollisionEnabled: Rules.CollisionEnabled,
	CollisionGroup: Rules.CollisionGroup,
	SolidType: Rules.SolidType,
	SolidFlags: Rules.SolidFlags,
};
if (!Number.isInteger(PreviousState.CollisionGroup) || !Number.isInteger(PreviousState.SolidType) || !Number.isInteger(PreviousState.SolidFlags)) {
	throw new Error("Unable to read the current CollisionRules state.");
}

try {
	Rules.CollisionGroup = CollisionGroup.Interactive;
	Rules.SolidType = SolidType.BoundingBox;
	Rules.SolidFlags = PreviousState.SolidFlags;
	Rules.CollisionEnabled = true;

	if ((Rules.CollisionGroup !== CollisionGroup.Interactive) || (Rules.SolidType !== SolidType.BoundingBox) || !Rules.CollisionEnabled) {
		throw new Error("CollisionRules property writes were not visible in native state.");
	}

	if (!Rules.AddSolidFlags(SolidFlags.Trigger)) {
		throw new Error("CollisionRules could not add the trigger flag.");
	}

	if (!Rules.HasSolidFlags(SolidFlags.Trigger)) {
		throw new Error("CollisionRules did not retain the trigger flag.");
	}

	if (!Rules.RemoveSolidFlags(SolidFlags.Trigger)) {
		throw new Error("CollisionRules could not remove the trigger flag.");
	}

	if (!Rules.SetEntityCollisionBounds([-12, -12, 0], [12, 12, 32])) {
		throw new Error("CollisionRules could not write the bounds.");
	}

	LogInfo("%j", { Operation: "VerifyTemporaryCollisionRules", EntityIndex: EntityReference.Index });
} finally {
	let bBoundsRestored = false;
	try {
		bBoundsRestored = Rules.SetEntityCollisionBounds(vecPreviousMinimums, vecPreviousMaximums);
	} finally {
		Rules.SolidFlags = PreviousState.SolidFlags;
		Rules.SolidType = PreviousState.SolidType;
		Rules.CollisionGroup = PreviousState.CollisionGroup;
		Rules.CollisionEnabled = PreviousState.CollisionEnabled;
	}

	const RestoredBounds = Rules.GetEntityCollisionBounds();
	if (!RestoredBounds || !RestoredBounds.Minimums || !RestoredBounds.Maximums) {
		throw new Error("Unable to read the restored CollisionRules bounds.");
	}

	const bScalarStateRestored = (Rules.SolidFlags === PreviousState.SolidFlags)
		&& (Rules.SolidType === PreviousState.SolidType)
		&& (Rules.CollisionGroup === PreviousState.CollisionGroup)
		&& (Rules.CollisionEnabled === PreviousState.CollisionEnabled);
	const bMinimumsRestored = (RestoredBounds.Minimums.X === vecPreviousMinimums[0])
		&& (RestoredBounds.Minimums.Y === vecPreviousMinimums[1])
		&& (RestoredBounds.Minimums.Z === vecPreviousMinimums[2]);
	const bMaximumsRestored = (RestoredBounds.Maximums.X === vecPreviousMaximums[0])
		&& (RestoredBounds.Maximums.Y === vecPreviousMaximums[1])
		&& (RestoredBounds.Maximums.Z === vecPreviousMaximums[2]);

	if (!bBoundsRestored || !bScalarStateRestored || !bMinimumsRestored || !bMaximumsRestored) {
		throw new Error("CollisionRules did not restore the native collision state.");
	}
}
```

`CollisionRules.Entity` is a borrowed reference. Resolve a fresh entity after
removal or index reuse, then assign it to `Entity` or construct another instance.

## Lifecycle and common mistakes

- Run live collision queries and writes on the server thread.
- Resolve an `EntityReference` after the map has created the target. Load-time code can import the supported module before a target exists.
- Treat `CollisionGroup`, `SolidType`, and `SolidFlags` as selected-SDK objects. Optional members may be absent.
- Pass numeric enum values to setters.
- Save the complete flag mask before a temporary edit. Restore it within the same controlled sequence to avoid overwriting a later update from another plugin.
- Copy numeric vector components before mutation. A retained live view continues to read the current backing storage.
- Pass bounds as arrays or vector-like objects. A returned live view is valid input while its backing storage remains valid.
- `SetEntityCollisionBounds()` runs the maximum write after a falsy minimum result. Snapshot both bounds before a temporary change because a failed write can leave a partial update.
- Use [`studio`](studio.md) for shared model hitboxes.
- Treat live-view `Address` values and address-form `EntityReference` inputs as borrowed addresses that can expire or be reused.
- Collision writes affect active engine state. Restore temporary changes only while the same entity is still valid, including on plugin unload and before releasing owned entities.
- See [`entities/props`](entities-props.md) when you need the underlying sendprop metadata or another collision-related property.

## Export reference

The package exposes these 24 exports after wrapping the native bindings.

| Export | Signature | Result |
| --- | --- | --- |
| `AddEntitySolidFlags` | `AddEntitySolidFlags(EntityReference, nSolidFlags)` | Native solid-flag setter result |
| [`CollisionGroup`](#collisiongroup) | Constant object | Selected-SDK collision-group integers |
| [`CollisionRules`](#collisionrules) | `new CollisionRules(EntityReference)` | Wrapper with a mutable borrowed entity reference |
| `GetCollisionGroupConstants` | `GetCollisionGroupConstants()` | Shared selected-SDK collision-group object |
| [`GetEntityCollisionBounds`](#inspecting-collision-state) | `GetEntityCollisionBounds(EntityReference)` | `{ Minimums, Maximums }` live views |
| [`GetEntityCollisionGroup`](#getentitycollisiongroupentityreference-and-setentitycollisiongroupentityreference-ncollisiongroup) | `GetEntityCollisionGroup(EntityReference)` | Integer collision group |
| [`GetEntityCollisionMaximums`](#live-bounds) | `GetEntityCollisionMaximums(EntityReference)` | Live maximum-bounds view |
| [`GetEntityCollisionMinimums`](#getentitycollisionminimumsentityreference-getentitycollisionmaximumsentityreference-setentitycollisionminimumsentityreference-minimumbounds-and-setentitycollisionmaximumsentityreference-maximumbounds) | `GetEntityCollisionMinimums(EntityReference)` | Live minimum-bounds view |
| [`GetEntitySolidFlags`](#getentitysolidflagsentityreference-and-setentitysolidflagsentityreference-unsolidflags) | `GetEntitySolidFlags(EntityReference)` | Integer solid-flag mask |
| [`GetEntitySolidType`](#getentitysolidtypeentityreference-and-setentitysolidtypeentityreference-unsolidtype) | `GetEntitySolidType(EntityReference)` | Integer solid type |
| `GetSolidFlagConstants` | `GetSolidFlagConstants()` | Shared selected-SDK solid-flag object |
| `GetSolidTypeConstants` | `GetSolidTypeConstants()` | Shared selected-SDK solid-type object |
| `HasEntitySolidFlags` | `HasEntitySolidFlags(EntityReference, nSolidFlags)` | Boolean indicating whether every requested bit is set |
| [`IsEntityCollisionEnabled`](#isentitycollisionenabledentityreference-and-setentitycollisionenabledentityreference-bcollisionenabled) | `IsEntityCollisionEnabled(EntityReference)` | Boolean indicating whether `NOT_SOLID` is clear |
| `RemoveEntitySolidFlags` | `RemoveEntitySolidFlags(EntityReference, nSolidFlags)` | Native solid-flag setter result |
| [`SetEntityCollisionBounds`](#setentitycollisionboundsentityreference-minimumbounds-maximumbounds) | `SetEntityCollisionBounds(EntityReference, MinimumBounds, MaximumBounds)` | Native minimum result if falsy, otherwise native maximum result |
| `SetEntityCollisionEnabled` | `SetEntityCollisionEnabled(EntityReference, bCollisionEnabled)` | Native solid-flag setter result |
| `SetEntityCollisionGroup` | `SetEntityCollisionGroup(EntityReference, nCollisionGroup)` | Native collision-group setter result |
| [`SetEntityCollisionMaximums`](#live-bounds) | `SetEntityCollisionMaximums(EntityReference, MaximumBounds)` | Combined result for preserved minimum and new maximum |
| [`SetEntityCollisionMinimums`](#live-bounds) | `SetEntityCollisionMinimums(EntityReference, MinimumBounds)` | Combined result for new minimum and preserved maximum |
| `SetEntitySolidFlags` | `SetEntitySolidFlags(EntityReference, unSolidFlags)` | Native solid-flag setter result |
| `SetEntitySolidType` | `SetEntitySolidType(EntityReference, unSolidType)` | Native solid-type setter result |
| [`SolidFlags`](#solidflags) | Constant object | Selected-SDK `FSOLID_*` mask values |
| [`SolidType`](#solidtype) | Constant object | Selected-SDK `SOLID_*` values |
