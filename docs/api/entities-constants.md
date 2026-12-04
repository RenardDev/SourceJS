# `require("entities/constants")`

> Navigation: check SDK capabilities before using a name across games. Runtime limits covers count queries. The remaining sections list constant groups and show how to apply them.

The [package facade](../../packages/sourcejs/entities/constants.js) returns the
module installed by [`ModuleBindings.cpp`](../../src/sourcejs/modules/ModuleBindings.cpp).
The module exposes fixed sentinels, selected-SDK constants in PascalCase groups,
and two functions that query the running server.

The installer defines root constants, groups, group members, and count functions
as own data properties. It skips a group entry when its native value is
`undefined`. If reading the native property throws, the original JavaScript
exception propagates before the group is attached.

The constants are snapshots from module installation. Treat the shared module
and its group objects as read-only. JavaScript property assignments affect later
imports of those objects and leave the compiled SDK values and engine state
unchanged.

## Table of contents

- [Import](#import)
- [SDK capabilities](#sdk-capabilities)
- [Runtime limits](#runtime-limits)
- [DamageTypes](#damagetypes)
- [EntityStates](#entitystates)
- [EntityEffects](#entityeffects)
- [DissolveType](#dissolvetype)
- [TakeDamage](#takedamage)
- [EntityFlags](#entityflags)
- [MoveType](#movetype)
- [MoveCollide](#movecollide)
- [SolidType](#solidtype)
- [SolidFlags](#solidflags)
- [RenderMode](#rendermode)
- [RenderEffects](#rendereffects)
- [CollisionGroup](#collisiongroup)
- [Practical workflows](#practical-workflows)
- [Common mistakes](#common-mistakes)

## Import

Use named imports for the groups your script reads. This example reports the
number of members available in five groups on the selected SDK.

```js
const {
	CollisionGroup,
	DamageTypes,
	EntityStates,
	SolidFlags,
	SolidType,
} = require("entities/constants");
const { LogInfo } = require("loggers");

LogInfo("%j", {
	Operation: "ImportEntityConstants",
	CollisionGroupCount: Object.keys(CollisionGroup).length,
	DamageTypeCount: Object.keys(DamageTypes).length,
	EntityStateCount: Object.keys(EntityStates).length,
	SolidFlagCount: Object.keys(SolidFlags).length,
	SolidTypeCount: Object.keys(SolidType).length,
});
```

## SDK capabilities

- Root constants are JavaScript `number` values with `UPPER_SNAKE_CASE` names.
- Group members have PascalCase names and signed 32-bit integer values. A flag
  with bit 31 set is negative. Use `>>> 0` to display the same bits as an unsigned
  32-bit value.
- The module exposes every group object. A group can be empty, and branch-specific
  members such as `SolidFlags.TriggerTouchDebris` and `CollisionGroup.NPCScripted`
  appear only where supported.
- The root constant `BASEDAMAGE_NOT_SPECIFIED` appears only when the selected SDK
  defines it.

The tables identify the SDK names for source lookup. For example, on SDK builds
that supply `DMG_BLAST`, access it as `DamageTypes.Blast`. This example checks
that the SDK spelling is absent from both the top-level exports and the group.

```js
const Constants = require("entities/constants");
const { LogInfo } = require("loggers");

const strSDKName = "DMG_BLAST";
if (Object.hasOwn(Constants, strSDKName) || Object.hasOwn(Constants.DamageTypes, strSDKName)) {
	throw new Error("The native SDK identifier leaked as a duplicate export.");
}

LogInfo("%j", { Operation: "VerifyEntityConstantExports", NativeDamageAliasAbsent: true });
```

Import `DamageTypes` by name when your script needs its members. Check optional
members with `Object.hasOwn(Namespace, strMemberName)` before using them.

## Runtime limits

### Fixed and selected SDK constants

| Export | Meaning |
| --- | --- |
| `INVALID_ENTITY_INDEX` | `-1`, the invalid entity-index sentinel. |
| `WORLD_ENTITY_INDEX` | `0`, the world edict index. |
| `FIRST_ENTITY_INDEX` | `0`, the first index in the complete edict range. |
| `FIRST_PLAYER_INDEX` | `1`, the first possible client slot. Resolve the slot to check whether a player is connected. |
| `MAX_EDICTS` | Compile-time edict ceiling from the selected SDK. |
| `INVALID_ENTITY_INTHANDLE` | Selected SDK invalid packed entity handle value. |
| `BASEDAMAGE_NOT_SPECIFIED` | Optional SDK sentinel for an unspecified base-damage value. |

Use the first helper on a packed 32-bit handle supplied as a signed or unsigned
integer. A handle that passes the sentinel check still needs a live-entity
lookup. Use the second helper on a numeric base-damage field. It returns `false`
when the SDK does not expose a sentinel.

```js
const { BASEDAMAGE_NOT_SPECIFIED, INVALID_ENTITY_INTHANDLE } = require("entities/constants");

function IsInvalidPackedEntityHandle(nPackedHandle) {
	return (nPackedHandle >>> 0) === (INVALID_ENTITY_INTHANDLE >>> 0);
}

function IsBaseDamageUnspecified(flBaseDamage) {
	return (typeof BASEDAMAGE_NOT_SPECIFIED === "number") && (flBaseDamage === BASEDAMAGE_NOT_SPECIFIED);
}
```

### Live functions

| Function | Result |
| --- | --- |
| `GetEntityCount()` | Current `IVEngineServer::GetEntityCount()` result as a `number`. |
| `GetMaximumEntityCount()` | Current `CGlobalVars::maxEntities` value as a `number`. |

Call these queries on the server thread. `GetEntityCount()` reports occupancy at
the time of the call and throws if `IVEngineServer` is unavailable.
`GetMaximumEntityCount()` reports the current server limit and throws if
`CGlobalVars` is unavailable. `MAX_EDICTS` remains the compiled ceiling.

## `DamageTypes`

Combine nonzero `DamageTypes` flags with `|` and test them with `&`. Check for
`Generic` by comparing the entire mask to zero.

The SDK defines the classifications below. The game decides how it handles
each one. `LastGenericFlag` marks the SDK's generic damage range and can alias
another flag. In L4D2 it has the same value as `Buckshot`.

| Member | HL2SDK constant | Meaning |
| --- | --- | --- |
| `Generic` | `DMG_GENERIC` | No more specific damage classification. |
| `Crush` | `DMG_CRUSH` | Physics-collision crushing without an additional damage force. |
| `Bullet` | `DMG_BULLET` | Bullet impact. |
| `Slash` | `DMG_SLASH` | Cutting or slashing damage. |
| `Burn` | `DMG_BURN` | Fire damage. |
| `Vehicle` | `DMG_VEHICLE` | Vehicle impact. |
| `Fall` | `DMG_FALL` | Falling damage. |
| `Blast` | `DMG_BLAST` | Explosion damage. |
| `Club` | `DMG_CLUB` | Blunt melee damage. |
| `Shock` | `DMG_SHOCK` | Electrical shock. |
| `Sonic` | `DMG_SONIC` | Sonic damage. |
| `EnergyBeam` | `DMG_ENERGYBEAM` | Energy-beam damage. |
| `PreventPhysicsForce` | `DMG_PREVENT_PHYSICS_FORCE` | Suppresses the normal damage force. |
| `NeverGib` | `DMG_NEVERGIB` | Prevents gibbing. |
| `AlwaysGib` | `DMG_ALWAYSGIB` | Forces gibbing when allowed by the game. |
| `Drown` | `DMG_DROWN` | Drowning damage. |
| `Paralyze` | `DMG_PARALYZE` | Paralysis classification. |
| `NerveGas` | `DMG_NERVEGAS` | Nerve-gas classification. |
| `Poison` | `DMG_POISON` | Poison damage. |
| `Radiation` | `DMG_RADIATION` | Radiation damage. |
| `DrownRecover` | `DMG_DROWNRECOVER` | Drowning-health recovery. |
| `Acid` | `DMG_ACID` | Acid damage. |
| `SlowBurn` | `DMG_SLOWBURN` | Slow-burning damage. |
| `RemoveNoRagdoll` | `DMG_REMOVENORAGDOLL` | Removes the target without creating a ragdoll. |
| `PhysicsGun` | `DMG_PHYSGUN` | Physics-gun damage. |
| `Plasma` | `DMG_PLASMA` | Plasma damage. |
| `Airboat` | `DMG_AIRBOAT` | Airboat weapon damage. |
| `Dissolve` | `DMG_DISSOLVE` | Dissolve damage. |
| `BlastSurface` | `DMG_BLAST_SURFACE` | Water-surface blast classification that excludes underwater targets. |
| `Direct` | `DMG_DIRECT` | Direct damage classification. |
| `Buckshot` | `DMG_BUCKSHOT` | Buckshot damage. |
| `LastGenericFlag` | `DMG_LASTGENERICFLAG` | SDK boundary marker for generic damage flags. |
| `Headshot` | `DMG_HEADSHOT` | Optional branch-specific headshot flag. |

## `EntityStates`

These are `FL_*` bit flags used by the engine's entity-state field, commonly `m_fFlags`.

| Member | HL2SDK constant |
| --- | --- |
| `Fly` | `FL_FLY` |
| `Swim` | `FL_SWIM` |
| `Conveyor` | `FL_CONVEYOR` |
| `NPC` | `FL_NPC` |
| `GodMode` | `FL_GODMODE` |
| `NoTarget` | `FL_NOTARGET` |
| `AimTarget` | `FL_AIMTARGET` |
| `PartialGround` | `FL_PARTIALGROUND` |
| `StaticProp` | `FL_STATICPROP` |
| `Graphed` | `FL_GRAPHED` |
| `Grenade` | `FL_GRENADE` |
| `StepMovement` | `FL_STEPMOVEMENT` |
| `DoNotTouch` | `FL_DONTTOUCH` |
| `BaseVelocity` | `FL_BASEVELOCITY` |
| `WorldBrush` | `FL_WORLDBRUSH` |
| `Object` | `FL_OBJECT` |
| `KillMe` | `FL_KILLME` |
| `OnFire` | `FL_ONFIRE` |
| `Dissolving` | `FL_DISSOLVING` |
| `TransRagdoll` | `FL_TRANSRAGDOLL` |
| `UnblockableByPlayer` | `FL_UNBLOCKABLE_BY_PLAYER` |

Use [`EntityFlags`](#entityflags) for the separate `EFL_*` family. An edict's
[`StateFlags`](entities-entity.md) field stores `edict_t::m_fStateFlags`.

## `EntityEffects`

These `EF_*` bits control visual and interpolation behavior through the entity's
`m_fEffects` field. Optional members require the corresponding SDK macro.

| Member | HL2SDK constant | Capability |
| --- | --- | --- |
| `BoneMerge` | `EF_BONEMERGE` | Common |
| `BrightLight` | `EF_BRIGHTLIGHT` | Common |
| `DimLight` | `EF_DIMLIGHT` | Common |
| `NoInterpolation` | `EF_NOINTERP` | Common |
| `NoShadow` | `EF_NOSHADOW` | Common |
| `NoDraw` | `EF_NODRAW` | Common |
| `NoReceiveShadow` | `EF_NORECEIVESHADOW` | Common |
| `BoneMergeFastCull` | `EF_BONEMERGE_FASTCULL` | Common |
| `ItemBlink` | `EF_ITEM_BLINK` | Common |
| `ParentAnimates` | `EF_PARENT_ANIMATES` | Common |
| `MarkedForFastReflection` | `EF_MARKED_FOR_FAST_REFLECTION` | Optional |
| `NoShadowDepth` | `EF_NOSHADOWDEPTH` | Optional |
| `NoFlashlight` | `EF_NOFLASHLIGHT` | Optional |

## `DissolveType`

These values select the visual style of an entity dissolve effect. On the
`darkm` SDK branch, `DissolveType` is an empty object.

| Member | HL2SDK constant |
| --- | --- |
| `Normal` | `ENTITY_DISSOLVE_NORMAL` |
| `Electrical` | `ENTITY_DISSOLVE_ELECTRICAL` |
| `ElectricalLight` | `ENTITY_DISSOLVE_ELECTRICAL_LIGHT` |
| `Core` | `ENTITY_DISSOLVE_CORE` |

## `TakeDamage`

Select one mode when interpreting the entity's `m_takedamage` field. On the
`darkm` SDK branch, `TakeDamage` is an empty object.

| Member | HL2SDK constant | Meaning |
| --- | --- | --- |
| `No` | `DAMAGE_NO` | Entity does not take normal damage. |
| `EventsOnly` | `DAMAGE_EVENTS_ONLY` | Damage events run without normal health damage. |
| `Yes` | `DAMAGE_YES` | Entity takes damage. |
| `Aim` | `DAMAGE_AIM` | SDK damage mode for aim-related behavior. |

## `EntityFlags`

These are the `EFL_*` bits for `CBaseEntity::m_iEFlags`. On L4D2,
`KeepOnRecreateEntities` and `HasPlayerChild` share bit 4, and `NoDamageForces`
uses bit 31, so it appears as a negative `number`.

| Member | HL2SDK constant | Member | HL2SDK constant |
| --- | --- | --- | --- |
| `KillMe` | `EFL_KILLME` | `Dormant` | `EFL_DORMANT` |
| `NoClipActive` | `EFL_NOCLIP_ACTIVE` | `SettingUpBones` | `EFL_SETTING_UP_BONES` |
| `KeepOnRecreateEntities` | `EFL_KEEP_ON_RECREATE_ENTITIES` | `DirtyShadowUpdate` | `EFL_DIRTY_SHADOWUPDATE` |
| `Notify` | `EFL_NOTIFY` | `ForceCheckTransmit` | `EFL_FORCE_CHECK_TRANSMIT` |
| `BotFrozen` | `EFL_BOT_FROZEN` | `ServerOnly` | `EFL_SERVER_ONLY` |
| `NoAutoEdictAttach` | `EFL_NO_AUTO_EDICT_ATTACH` | `DirtyAbsoluteTransform` | `EFL_DIRTY_ABSTRANSFORM` |
| `DirtyAbsoluteVelocity` | `EFL_DIRTY_ABSVELOCITY` | `DirtyAbsoluteAngularVelocity` | `EFL_DIRTY_ABSANGVELOCITY` |
| `DirtySurroundingCollisionBounds` | `EFL_DIRTY_SURROUNDING_COLLISION_BOUNDS` | `DirtySpatialPartition` | `EFL_DIRTY_SPATIAL_PARTITION` |
| `HasPlayerChild` | `EFL_HAS_PLAYER_CHILD` | `InSkybox` | `EFL_IN_SKYBOX` |
| `UsePartitionWhenNotSolid` | `EFL_USE_PARTITION_WHEN_NOT_SOLID` | `TouchingFluid` | `EFL_TOUCHING_FLUID` |
| `IsBeingLiftedByBarnacle` | `EFL_IS_BEING_LIFTED_BY_BARNACLE` | `NoRotorWashPush` | `EFL_NO_ROTORWASH_PUSH` |
| `NoThinkFunction` | `EFL_NO_THINK_FUNCTION` | `NoGamePhysicsSimulation` | `EFL_NO_GAME_PHYSICS_SIMULATION` |
| `CheckUntouch` | `EFL_CHECK_UNTOUCH` | `DoNotBlockLineOfSight` | `EFL_DONTBLOCKLOS` |
| `DoNotWalkOn` | `EFL_DONTWALKON` | `NoDissolve` | `EFL_NO_DISSOLVE` |
| `NoMegaPhysicsCannonRagdoll` | `EFL_NO_MEGAPHYSCANNON_RAGDOLL` | `NoWaterVelocityChange` | `EFL_NO_WATER_VELOCITY_CHANGE` |
| `NoPhysicsCannonInteraction` | `EFL_NO_PHYSCANNON_INTERACTION` | `NoDamageForces` | `EFL_NO_DAMAGE_FORCES` |

On the `darkm` SDK branch, `EntityFlags` is empty. On builds with
`SOURCEJS_OLD_CONSOLE_API`, `NoWaterVelocityChange` is omitted.

## `MoveType`

These values identify the entity movement mode returned by
`CBaseEntity::GetMoveType()`. Select one mode when comparing the current value.

| Member | HL2SDK constant |
| --- | --- |
| `None` | `MOVETYPE_NONE` |
| `Isometric` | `MOVETYPE_ISOMETRIC` |
| `Walk` | `MOVETYPE_WALK` |
| `Step` | `MOVETYPE_STEP` |
| `Fly` | `MOVETYPE_FLY` |
| `FlyGravity` | `MOVETYPE_FLYGRAVITY` |
| `VPhysics` | `MOVETYPE_VPHYSICS` |
| `Push` | `MOVETYPE_PUSH` |
| `NoClip` | `MOVETYPE_NOCLIP` |
| `Ladder` | `MOVETYPE_LADDER` |
| `Observer` | `MOVETYPE_OBSERVER` |
| `Custom` | `MOVETYPE_CUSTOM` |

## `MoveCollide`

`CBaseEntity::GetMoveCollide()` reports the collision response for movement.
Choose a supported response from the table. `Count` marks the SDK enum boundary.

| Member | HL2SDK constant |
| --- | --- |
| `Default` | `MOVECOLLIDE_DEFAULT` |
| `FlyBounce` | `MOVECOLLIDE_FLY_BOUNCE` |
| `FlyCustom` | `MOVECOLLIDE_FLY_CUSTOM` |
| `FlySlide` | `MOVECOLLIDE_FLY_SLIDE` |
| `Count` | `MOVECOLLIDE_COUNT` |

## `SolidType`

Select one collision representation for `SetEntitySolidType()` in
[`entities/collisions`](entities-collisions.md#solid-types-and-flags).

| Member | HL2SDK constant |
| --- | --- |
| `None` | `SOLID_NONE` |
| `BSP` | `SOLID_BSP` |
| `BoundingBox` | `SOLID_BBOX` |
| `OBB` | `SOLID_OBB` |
| `OBBYaw` | `SOLID_OBB_YAW` |
| `Custom` | `SOLID_CUSTOM` |
| `VPhysics` | `SOLID_VPHYSICS` |

## `SolidFlags`

Combine these `FSOLID_*` bits into a mask for the flag helpers in
[`entities/collisions`](entities-collisions.md#solid-types-and-flags).

| Member | HL2SDK constant | Capability |
| --- | --- | --- |
| `CustomRayTest` | `FSOLID_CUSTOMRAYTEST` | Common |
| `CustomBoxTest` | `FSOLID_CUSTOMBOXTEST` | Common |
| `NotSolid` | `FSOLID_NOT_SOLID` | Common |
| `Trigger` | `FSOLID_TRIGGER` | Common |
| `NotStandable` | `FSOLID_NOT_STANDABLE` | Common |
| `VolumeContents` | `FSOLID_VOLUME_CONTENTS` | Common |
| `ForceWorldAligned` | `FSOLID_FORCE_WORLD_ALIGNED` | Common |
| `UseTriggerBounds` | `FSOLID_USE_TRIGGER_BOUNDS` | Common |
| `RootParentAligned` | `FSOLID_ROOT_PARENT_ALIGNED` | Common |
| `TriggerTouchDebris` | `FSOLID_TRIGGER_TOUCH_DEBRIS` | Optional |

In this module, `TriggerTouchDebris` is omitted on builds with
`SOURCEJS_OLD_CONSOLE_API`.

## `RenderMode`

These values identify the entity's rendering mode in `m_nRenderMode`. Use the
group member when comparing a rendering mode in JavaScript.

| Member | HL2SDK constant |
| --- | --- |
| `Normal` | `kRenderNormal` |
| `TranslucentColor` | `kRenderTransColor` |
| `TranslucentTexture` | `kRenderTransTexture` |
| `Glow` | `kRenderGlow` |
| `TranslucentAlpha` | `kRenderTransAlpha` |
| `TranslucentAdd` | `kRenderTransAdd` |
| `Environmental` | `kRenderEnvironmental` |
| `TranslucentAddFrameBlend` | `kRenderTransAddFrameBlend` |
| `TranslucentAlphaAdd` | `kRenderTransAlphaAdd` |
| `WorldGlow` | `kRenderWorldGlow` |
| `None` | `kRenderNone` |

## `RenderEffects`

These values identify the effect selected in `m_nRenderFX`. The legacy entries
require `SOURCEJS_HAS_LEGACY_RENDER_FX`. `FadeOut` and `FadeIn` require
`SOURCEJS_HAS_RENDER_FADE_FX`.

| Member | HL2SDK constant | Capability |
| --- | --- | --- |
| `None` | `kRenderFxNone` | Common |
| `PulseSlow` | `kRenderFxPulseSlow` | Common |
| `PulseFast` | `kRenderFxPulseFast` | Common |
| `PulseSlowWide` | `kRenderFxPulseSlowWide` | Common |
| `PulseFastWide` | `kRenderFxPulseFastWide` | Common |
| `FadeSlow` | `kRenderFxFadeSlow` | Common |
| `FadeFast` | `kRenderFxFadeFast` | Common |
| `SolidSlow` | `kRenderFxSolidSlow` | Common |
| `SolidFast` | `kRenderFxSolidFast` | Common |
| `StrobeSlow` | `kRenderFxStrobeSlow` | Common |
| `StrobeFast` | `kRenderFxStrobeFast` | Common |
| `StrobeFaster` | `kRenderFxStrobeFaster` | Common |
| `FlickerSlow` | `kRenderFxFlickerSlow` | Common |
| `FlickerFast` | `kRenderFxFlickerFast` | Common |
| `NoDissipation` | `kRenderFxNoDissipation` | Common |
| `Distort` | `kRenderFxDistort` | Legacy render API |
| `Hologram` | `kRenderFxHologram` | Legacy render API |
| `Explode` | `kRenderFxExplode` | Legacy render API |
| `GlowShell` | `kRenderFxGlowShell` | Common |
| `ClampMinimumScale` | `kRenderFxClampMinScale` | Legacy render API |
| `EnvironmentRain` | `kRenderFxEnvRain` | Legacy render API |
| `EnvironmentSnow` | `kRenderFxEnvSnow` | Legacy render API |
| `Spotlight` | `kRenderFxSpotlight` | Legacy render API |
| `Ragdoll` | `kRenderFxRagdoll` | Legacy render API |
| `PulseFastWider` | `kRenderFxPulseFastWider` | Common |
| `FadeOut` | `kRenderFxFadeOut` | Optional render-fade API |
| `FadeIn` | `kRenderFxFadeIn` | Optional render-fade API |

## `CollisionGroup`

Select one group when calling `SetEntityCollisionGroup()` in
[`entities/collisions`](entities-collisions.md#collision-groups).

| Member | HL2SDK constant | Capability |
| --- | --- | --- |
| `None` | `COLLISION_GROUP_NONE` | Common |
| `Debris` | `COLLISION_GROUP_DEBRIS` | Common |
| `DebrisTrigger` | `COLLISION_GROUP_DEBRIS_TRIGGER` | Common |
| `InteractiveDebris` | `COLLISION_GROUP_INTERACTIVE_DEBRIS` | Common |
| `Interactive` | `COLLISION_GROUP_INTERACTIVE` | Common |
| `Player` | `COLLISION_GROUP_PLAYER` | Common |
| `BreakableGlass` | `COLLISION_GROUP_BREAKABLE_GLASS` | Common |
| `Vehicle` | `COLLISION_GROUP_VEHICLE` | Common |
| `PlayerMovement` | `COLLISION_GROUP_PLAYER_MOVEMENT` | Common |
| `NPC` | `COLLISION_GROUP_NPC` | Common |
| `InVehicle` | `COLLISION_GROUP_IN_VEHICLE` | Common |
| `Weapon` | `COLLISION_GROUP_WEAPON` | Common |
| `VehicleClip` | `COLLISION_GROUP_VEHICLE_CLIP` | Common |
| `Projectile` | `COLLISION_GROUP_PROJECTILE` | Common |
| `DoorBlocker` | `COLLISION_GROUP_DOOR_BLOCKER` | Common |
| `PassableDoor` | `COLLISION_GROUP_PASSABLE_DOOR` | Common |
| `Dissolving` | `COLLISION_GROUP_DISSOLVING` | Common |
| `PushAway` | `COLLISION_GROUP_PUSHAWAY` | Common |
| `NPCActor` | `COLLISION_GROUP_NPC_ACTOR` | Common |
| `NPCScripted` | `COLLISION_GROUP_NPC_SCRIPTED` | Optional |

In this module, `NPCScripted` is omitted on builds with `SOURCEJS_OLD_CONSOLE_API`.

## Practical workflows

### Inspect the selected-SDK surface

This example lists the root constants and the group members installed for the
current SDK.

```js
const Constants = require("entities/constants");
const { LogInfo } = require("loggers");

const vecNamespaceNames = [
	"CollisionGroup",
	"DamageTypes",
	"DissolveType",
	"EntityEffects",
	"EntityFlags",
	"EntityStates",
	"MoveCollide",
	"MoveType",
	"RenderEffects",
	"RenderMode",
	"SolidFlags",
	"SolidType",
	"TakeDamage",
];

const Namespaces = Object.fromEntries(vecNamespaceNames.map((strNamespaceName) => [strNamespaceName, Object.keys(Constants[strNamespaceName])]));

const vecStandaloneConstants = [];
for (const [strExportName, ExportValue] of Object.entries(Constants)) {
	if (typeof ExportValue === "number") {
		vecStandaloneConstants.push(strExportName);
	}
}

LogInfo("%j", { Operation: "InventoryEntityConstants", Namespaces, StandaloneConstants: vecStandaloneConstants });
```

The whole-object import is intentional for this dynamic export inventory. Operational workflows import the exact constants and functions they use.

### Compare current occupancy with server limits

Run this example on the server thread. It reads the live entity count and
current limit, then checks the limit against the selected SDK's edict ceiling.

```js
const {
	FIRST_ENTITY_INDEX,
	FIRST_PLAYER_INDEX,
	GetEntityCount,
	GetMaximumEntityCount,
	MAX_EDICTS,
	WORLD_ENTITY_INDEX,
} = require("entities/constants");
const { LogInfo } = require("loggers");

const unActiveCount = GetEntityCount();
const unCurrentLimit = GetMaximumEntityCount();
if (unCurrentLimit > MAX_EDICTS) {
	throw new Error("The runtime entity limit exceeds the selected SDK ceiling.");
}

LogInfo("%j", {
	Operation: "QueryEntityLimits",
	ActiveCount: unActiveCount,
	CurrentLimit: unCurrentLimit,
	FirstEntityIndex: FIRST_ENTITY_INDEX,
	FirstPlayerIndex: FIRST_PLAYER_INDEX,
	WorldEntityIndex: WORLD_ENTITY_INDEX,
});
```

### Validate an index before resolving an entity

Check the index against the current server limit before resolving it. An index
in range can still be absent or refer to a free edict. In either case `Entity()`
returns `null`.

```js
const { Entity } = require("entities/entity");
const { FIRST_ENTITY_INDEX, GetMaximumEntityCount, INVALID_ENTITY_INDEX } = require("entities/constants");
const { LogInfo } = require("loggers");

function IsEntityIndexInRange(nEntityIndex) {
	return Number.isInteger(nEntityIndex) && (nEntityIndex !== INVALID_ENTITY_INDEX)
		&& (nEntityIndex >= FIRST_ENTITY_INDEX) && (nEntityIndex < GetMaximumEntityCount());
}

const nRequestedIndex = 2;
if (!IsEntityIndexInRange(nRequestedIndex)) {
	throw new RangeError(`Entity index ${nRequestedIndex} is outside the current server range.`);
}

const EntityValue = Entity(nRequestedIndex);
if (!EntityValue) {
	throw new Error(`Edict ${nRequestedIndex} is currently unavailable.`);
}

LogInfo("%j", { Operation: "ResolveEntityWithinLimit", EntityIndex: EntityValue.Index, ClassName: EntityValue.ClassName });
```

### Build and inspect a damage mask

The helper takes an unsigned 32-bit mask and a signed SDK flag. It converts
the required bits and the intersection to unsigned numbers before comparison,
so the sign bit compares correctly. A zero flag returns `false`.

```js
const { DamageTypes } = require("entities/constants");
const { LogInfo } = require("loggers");

function HasDamageType(unDamageMask, nDamageType) {
	if (nDamageType === 0) {
		return false;
	}

	const unRequiredBits = nDamageType >>> 0;
	const unMatchingBits = (unDamageMask & nDamageType) >>> 0;

	return unMatchingBits === unRequiredBits;
}

if (!Object.hasOwn(DamageTypes, "Blast") || !Object.hasOwn(DamageTypes, "Burn")) {
	throw new Error("The selected SDK does not expose Blast and Burn damage flags.");
}

const unBlastAndBurnMask = (DamageTypes.Blast | DamageTypes.Burn) >>> 0;
LogInfo("%j", {
	Operation: "InspectDamageMask",
	Blast: HasDamageType(unBlastAndBurnMask, DamageTypes.Blast),
	Burn: HasDamageType(unBlastAndBurnMask, DamageTypes.Burn),
});
```

### Temporarily change `m_fFlags`

This example sets one `EntityStates` bit in `m_fFlags`, preserves the other
bits, and restores the original mask after a successful write.

```js
const { Entity } = require("entities/entity");
const { EntityStates } = require("entities/constants");
const { GetEntityPropertyInteger, SetEntityPropertyInteger } = require("entities/props");
const { LogInfo } = require("loggers");

const Player = Entity(1);
if (!Player) {
	throw new Error("Expected player entity 1 to exist.");
}

if (!Object.hasOwn(EntityStates, "NoTarget")) {
	throw new Error("The selected SDK does not expose FL_NOTARGET.");
}

const strStatePropertyName = "m_fFlags";
const nPreviousStateMask = GetEntityPropertyInteger(Player, strStatePropertyName);
if (!Number.isInteger(nPreviousStateMask)) {
	throw new Error("Unable to read m_fFlags as an integer.");
}

if (!SetEntityPropertyInteger(Player, strStatePropertyName, nPreviousStateMask | EntityStates.NoTarget)) {
	throw new Error("Unable to enable the temporary NoTarget state.");
}

try {
	LogInfo("%j", { Operation: "EnableTemporaryEntityState", EntityIndex: Player.Index, State: "NoTarget" });
} finally {
	if (!SetEntityPropertyInteger(Player, strStatePropertyName, nPreviousStateMask)) {
		throw new Error("Unable to restore m_fFlags.");
	}
}
```

### Apply a temporary collision configuration

Use the SDK constants with the live setters from `entities/collisions`. This
example applies a debris group, bounding-box type, and trigger flag to a live
entity, then restores its saved configuration.

```js
const { Entity } = require("entities/entity");
const { CollisionGroup, SolidFlags, SolidType } = require("entities/constants");
const {
	GetEntityCollisionGroup,
	GetEntitySolidFlags,
	GetEntitySolidType,
	SetEntityCollisionGroup,
	SetEntitySolidFlags,
	SetEntitySolidType,
} = require("entities/collisions");
const { LogInfo } = require("loggers");

const EntityValue = Entity(2);
if (!EntityValue) {
	throw new Error("Expected entity 2 to exist.");
}

const nPreviousCollisionGroup = GetEntityCollisionGroup(EntityValue);
const unPreviousSolidFlags = GetEntitySolidFlags(EntityValue);
const unPreviousSolidType = GetEntitySolidType(EntityValue);
if (!Number.isInteger(nPreviousCollisionGroup) || !Number.isInteger(unPreviousSolidFlags) || !Number.isInteger(unPreviousSolidType)) {
	throw new Error("Unable to read the current collision configuration as integers.");
}

try {
	if (!SetEntityCollisionGroup(EntityValue, CollisionGroup.Debris)
		|| !SetEntitySolidType(EntityValue, SolidType.BoundingBox)
		|| !SetEntitySolidFlags(EntityValue, unPreviousSolidFlags | SolidFlags.Trigger)) {
		throw new Error("Unable to apply the temporary collision configuration.");
	}

	LogInfo("%j", {
		Operation: "ApplyTemporaryCollisionConfiguration",
		EntityIndex: EntityValue.Index,
		CollisionGroup: CollisionGroup.Debris,
		SolidType: SolidType.BoundingBox,
	});
} finally {
	try {
		if (!SetEntitySolidFlags(EntityValue, unPreviousSolidFlags)) {
			throw new Error("Unable to restore the solid flags.");
		}
	} finally {
		try {
			if (!SetEntitySolidType(EntityValue, unPreviousSolidType)) {
				throw new Error("Unable to restore the solid type.");
			}
		} finally {
			if (!SetEntityCollisionGroup(EntityValue, nPreviousCollisionGroup)) {
				throw new Error("Unable to restore the collision group.");
			}
		}
	}
}
```

### Decode movement and rendering values in diagnostics

Use the group to turn a numeric SDK enum from a property or callback into a
diagnostic name. The helper returns the first matching member or throws if the
group has no match.

```js
const { MoveType, RenderEffects, RenderMode } = require("entities/constants");
const { LogInfo } = require("loggers");

function RequireEnumMemberName(Namespace, nValue) {
	const vecMatchingEntry = Object.entries(Namespace).find(([, nMemberValue]) => nMemberValue === nValue);
	if (!vecMatchingEntry) {
		throw new RangeError(`Unknown enum value: ${nValue}`);
	}

	return vecMatchingEntry[0];
}

LogInfo("%j", {
	Operation: "DecodeEntityEnums",
	MoveType: RequireEnumMemberName(MoveType, MoveType.VPhysics),
	RenderEffect: RequireEnumMemberName(RenderEffects, RenderEffects.GlowShell),
	RenderMode: RequireEnumMemberName(RenderMode, RenderMode.Normal),
});
```

### Report optional selected-SDK members

Check for an own property before using a branch-specific constant. A reported
`false` means that member is unavailable in the selected build.

```js
const { CollisionGroup, DamageTypes, EntityEffects, SolidFlags } = require("entities/constants");
const { LogInfo } = require("loggers");

const Capabilities = {
	HeadshotDamage: Object.hasOwn(DamageTypes, "Headshot"),
	NoFlashlightEffect: Object.hasOwn(EntityEffects, "NoFlashlight"),
	NPCScriptedCollision: Object.hasOwn(CollisionGroup, "NPCScripted"),
	TriggerTouchDebris: Object.hasOwn(SolidFlags, "TriggerTouchDebris"),
};

LogInfo("%j", { Operation: "ReportEntityConstantCapabilities", Capabilities });
```

## Common mistakes

- Query `GetEntityCount()` and `GetMaximumEntityCount()` again after a map transition. `MAX_EDICTS` describes the compiled ceiling.
- Resolve `FIRST_PLAYER_INDEX` before treating it as an occupied client slot.
- Test individual bits as shown in the [damage-mask example](#build-and-inspect-a-damage-mask). Compare the entire mask to zero to detect `DamageTypes.Generic`.
- Apply `EntityStates` to `m_fFlags`. Edict `StateFlags` belongs to a separate native field.
- Treat `MoveCollide.Count` as an enum boundary. Check for optional constants before using them.
- Restore temporary writes in `finally` while the same entity is still valid.

See [`entities`](entities.md) for lookup APIs, [`entities/collisions`](entities-collisions.md)
and [`entities/props`](entities-props.md) for live properties, and
[`globals`](globals.md) for other engine state.
