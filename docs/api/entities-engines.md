# `require("entities/engines")`

> Navigation: SDK ownership and capabilities explains which exports a build supplies. API reference covers shared operations. SDK-specific operations covers the CS:GO properties.

Use `entities/engines` to report the selected HL2SDK branch, resolve current
entities, or create an entity on a build with `IServerTools` support. The
[package facade](../../packages/sourcejs/entities/engines.js) returns the native
module registered by [ModuleBindings.cpp](../../src/sourcejs/modules/ModuleBindings.cpp).

## Table of contents

- [Import](#import)
- [SDK ownership and capabilities](#sdk-ownership-and-capabilities)
- [Returned entity objects](#returned-entity-objects)
- [API reference](#api-reference)
- [Practical workflows](#practical-workflows)
- [Errors and common mistakes](#errors-and-common-mistakes)
- [Related modules](#related-modules)
- [SDK-specific operations](#sdk-specific-operations)

## Import

Import the shared operations by name. `CreateEntityByClassName` requires a
build with server-tools support.

```js
const {
	BRANCH,
	CreateEntityByClassName,
	FindEntityByClassName,
	GetEntitiesByClassName,
	GetEntityByIndex,
} = require("entities/engines");
```

CS:GO builds with sendprop support also export the item-definition constant and
accessors. [CS:GO operations](#csgo)

## SDK ownership and capabilities

`BRANCH` reports the Source 1 HL2SDK branch compiled into the binary, such as
`l4d2`, `tf2`, `css`, or `csgo`. Read it to select branch-specific code at
runtime. [SDK support](../sdk-support.md)

Each build installs the branch constant and three lookup functions.

- `BRANCH`
- `GetEntityByIndex`
- `GetEntitiesByClassName`
- `FindEntityByClassName`

`CreateEntityByClassName` requires `SOURCEJS_HAS_SERVER_TOOLS`. Check for a
function before calling it. It calls `IServerTools::CreateEntityByName` and
throws if the server-tools interface is unavailable at runtime.

Each scan reads the current edict array. The resulting array captures
membership at that moment and its Entity values remain live native views.
Re-run `GetEntitiesByClassName()` for fresh membership.

Run these synchronous operations on the server thread. Entity wrappers borrow
engine state. Resolve and validate the entity again after deferred work because
the engine can reuse its index.

## Returned entity objects

The lookup and creation functions return native Entity objects with the same
shape as the direct Entity API. [`entities/entity`](entities-entity.md)

### Live fields

| Field | Access | Meaning |
| --- | --- | --- |
| `Index` | read-only integer | Edict index represented by the wrapper. |
| `Valid` | read-only boolean | Whether the edict is currently occupied. |
| `Free` | writable boolean | Current edict free flag managed by the engine. |
| `ClassName` | read-only string | Current engine class name, or `""` after invalidation. |
| `StateFlags` | live integer | Writable `edict_t::m_fStateFlags`. |
| `NetworkSerialNumber` | writable integer | Edict serial number managed by the engine. |
| `Edict` | read-only object or `null` | Point-in-time address record for the current `edict_t`. |
| `BaseEntity` | read-only object or `null` | Point-in-time address record for the current `CBaseEntity`. |
| `Address` | read-only `bigint` | Native `CBaseEntity*` address, or `0n` when unavailable. |
| `BaseHandle` | read-only object or `null` | Point-in-time SDK handle record. |
| `HandleValue` | read-only integer | Packed handle as a signed 32-bit value, or `-1` when unavailable. |

Each read of `Edict`, `BaseEntity`, or `BaseHandle` creates a JavaScript
snapshot. Editing it changes only the JavaScript object. Reacquire addresses
and handles after deletion or index reuse.

Every returned Entity exposes `RemoveEntity()`. SDKs with
`CBaseEntity::AcceptInput` also expose `SlayEntity()` and
`CallEntityInput(strInputName, InputValue?, flInputDelay?)`. Sendprop and
datamap methods depend on the selected SDK. [`entities`](entities.md)

## API reference

### `BRANCH`

```text
BRANCH: string
```

The HL2SDK identifier selected when building the binary. The same identifier
selects the branch in packaged data routing.

### `GetEntityByIndex(nEntityIndex)`

```text
GetEntityByIndex(nEntityIndex) -> Entity | null
```

Pass the edict index as a signed 32-bit integer `number`. Missing and invalid
arguments throw. A successful lookup returns a live Entity. A negative,
absent, or free index returns `null`.

### `GetEntitiesByClassName(strClassName)`

```text
GetEntitiesByClassName(strClassName) -> Entity[]
```

Pass a nonempty class name string. Returns all occupied edicts with that exact
case-sensitive class name as live Entity objects. No match returns `[]`.

### `FindEntityByClassName(strClassName)`

```text
FindEntityByClassName(strClassName) -> Entity | null
```

Pass a nonempty, exact class name. The scan returns the first matching live
Entity in edict-index order, or `null` when no match exists.

### `CreateEntityByClassName(strClassName, Options?)`

```text
CreateEntityByClassName(strClassName, Options?) -> Entity | null
```

Pass a nonempty class name string without NUL bytes. The function returns the
entity created by `IServerTools`, or `null` if the SDK factory cannot create it.

The optional object accepts two forms.

| Form | Meaning |
| --- | --- |
| `{ DispatchSpawn?, KeyValues? }` | Set a boolean `DispatchSpawn` flag and supply a `KeyValues` object. The flag defaults to `false`. |
| `{ targetname: "...", origin: { X, Y, Z }, ... }` | Treat the whole object as direct KeyValues; `DispatchSpawn` defaults to `false`. |

Omitting `Options` or passing `undefined` uses the defaults. Supply an object
for either form. Arrays, functions, and `null` throw. An own `DispatchSpawn`
or `KeyValues` key selects the wrapped form, which rejects other enumerated
own option names. An explicit `KeyValues: undefined` represents an empty list.

KeyValues accept strings, numbers, arrays with exactly three numeric elements,
or objects with own numeric `X`, `Y`, and `Z` properties. Numbers and vector
components must be finite and fit the native `float` range. The SDK receives
them through its float or vector overload. Keys must be nonempty and both
keys and string values must be free of NUL bytes. Preserve engine names such
as `origin` and `targetname`.

SourceJS validates the options and KeyValues before allocation. The engine owns
the created entity. Remove temporary entities when the operation is done.

## Practical workflows

### Report the selected SDK and inspect one class

Run the example on a map with a `prop_physics` entity. It resolves the first
match again by index and checks its packed handle before reporting it.

```js
const {
	BRANCH,
	FindEntityByClassName,
	GetEntitiesByClassName,
	GetEntityByIndex,
} = require("entities/engines");
const { LogInfo } = require("loggers");

const g_strPhysicsPropClassName = "prop_physics";
const g_vecPhysicsProps = GetEntitiesByClassName(g_strPhysicsPropClassName);
const g_FirstPhysicsProp = FindEntityByClassName(g_strPhysicsPropClassName);
if (!g_FirstPhysicsProp) {
	throw new Error("The current map has no prop_physics entity.");
}

const g_nFirstPhysicsPropHandleValue = g_FirstPhysicsProp.HandleValue;
if (g_nFirstPhysicsPropHandleValue === -1) {
	throw new Error("The prop_physics entity has no valid packed handle.");
}

const g_ResolvedPhysicsProp = GetEntityByIndex(g_FirstPhysicsProp.Index);
if (!g_ResolvedPhysicsProp || (g_ResolvedPhysicsProp.HandleValue !== g_nFirstPhysicsPropHandleValue)) {
	throw new Error("The prop_physics identity changed during resolution.");
}

LogInfo("InspectEngineEntities Result=%j", {
	SDKBranch: BRANCH,
	FirstEntityIndex: g_FirstPhysicsProp.Index,
	PhysicsPropCount: g_vecPhysicsProps.length,
	ResolvedEntityIndex: g_ResolvedPhysicsProp.Index,
});
```

Save `HandleValue` before the second lookup. Reading both live wrappers after
the lookup can observe the same replacement at the reused index. Only `-1`
is the unavailable sentinel. A valid packed handle can have its sign bit set.

### Read live entity state

After the world entity becomes available, read its live fields and serialize
the borrowed address as hexadecimal text for the diagnostic.

```js
const { GetEntityByIndex } = require("entities/engines");
const { LogInfo } = require("loggers");

const g_WorldEntity = GetEntityByIndex(0);
if (!g_WorldEntity) {
	throw new Error("The world entity is not available yet.");
}

LogInfo("ReadEngineEntity Result=%j", {
	Valid: g_WorldEntity.Valid,
	HandleValue: g_WorldEntity.HandleValue,
	Address: `0x${g_WorldEntity.Address.toString(16).toUpperCase()}`,
	ClassName: g_WorldEntity.ClassName,
	EntityIndex: g_WorldEntity.Index,
	StateFlags: g_WorldEntity.StateFlags,
});
```

### Create, spawn, use, and remove an entity

Check that the creation function is available. The example saves the marker's
handle before dispatching an input so cleanup can identify the same entity.

```js
const { BRANCH, CreateEntityByClassName } = require("entities/engines");
const { LogInfo } = require("loggers");

function CreateUseAndRemoveEntity() {
	if (typeof CreateEntityByClassName !== "function") {
		throw new Error(`Entity creation is unavailable on ${BRANCH}.`);
	}

	const MarkerEntity = CreateEntityByClassName("info_target", {
		DispatchSpawn: true,
		KeyValues: {
			origin: { X: 0, Y: 0, Z: 64 },
			targetname: "sourcejs_engine_marker",
		},
	});
	if (!MarkerEntity) {
		throw new Error("The selected SDK could not create info_target.");
	}

	const nMarkerHandle = MarkerEntity.HandleValue;
	try {
		if (nMarkerHandle === -1) {
			throw new Error("The temporary marker has no valid packed handle.");
		}

		if (typeof MarkerEntity.CallEntityInput !== "function") {
			throw new Error("The selected SDK does not expose CBaseEntity::AcceptInput.");
		}

		if (!MarkerEntity.CallEntityInput("FireUser1")) {
			throw new Error("The temporary marker rejected FireUser1.");
		}

		if (MarkerEntity.HandleValue !== nMarkerHandle) {
			throw new Error("The temporary marker was removed or replaced during input dispatch.");
		}

		LogInfo("CreateEngineMarker Result=%j", { ClassName: MarkerEntity.ClassName, EntityIndex: MarkerEntity.Index });
	} finally {
		if (MarkerEntity.Valid && (MarkerEntity.HandleValue === nMarkerHandle) && !MarkerEntity.RemoveEntity()) {
			throw new Error("Unable to remove the temporary marker.");
		}
	}
}

CreateUseAndRemoveEntity();
```

For standalone dispatch, Hammer ID, or KeyValue operations, use the factory
module. [`entities/factories`](entities-factories.md)

## Errors and common mistakes

- `GetEntityByIndex(nEntityIndex)` requires a JavaScript `number` integer in the signed 32-bit range. Strings such as `"1"` and integers outside that range are invalid.
- `GetEntitiesByClassName(strClassName)` and `FindEntityByClassName(strClassName)` require a non-empty string.
- A scan with no matches returns `[]` from `GetEntitiesByClassName(strClassName)` or `null` from `FindEntityByClassName(strClassName)`.
- Check that the optional `CreateEntityByClassName` export is a function before calling it.
- `CreateEntityByClassName(strClassName, { DispatchSpawn: false })` returns an unspawned engine entity on success. Dispatch it later through the factory module or remove it. [`entities/factories`](entities-factories.md)
- `GetEntitiesByClassName(strClassName)` returns an array with the matches at the time of the scan. Its Entity objects resolve live state.
- An Entity can become invalid or resolve a different entity after Source reuses its index. Save a valid `HandleValue` before retaining an index for later use and compare it with the live handle before acting.
- `BRANCH` reports the SDK selected at build time. SDK-specific APIs are determined by the compiled native module.

## Related modules

- [`entities`](entities.md) provides the complete cross-SDK entity and decoration API.
- [`entities/entity`](entities-entity.md) is the direct decorated Entity factory.
- [`entities/factories`](entities-factories.md) exposes the complete server-tools lifecycle when available.
- [`entities/dictionary`](entities-dictionary.md) provides listener-backed lazy and synchronized caches.
- [CS:GO entity operations](#csgo) describes the conditional item-definition exports.

## SDK-specific operations

### CS:GO

> AI navigation: the CS:GO item-definition methods are conditional exports of the [shared entity engine module](#import).

On supported CS:GO builds, `entities/engines` can read and write a weapon's
`m_iItemDefinitionIndex` send-property. Use these operations to inspect or
temporarily change the economy item definition associated with the entity.

The package facade exports the native object that SourceJS registers for the
selected SDK. [engines.js](../../packages/sourcejs/entities/engines.js) · [ModuleBindings.cpp](../../src/sourcejs/modules/ModuleBindings.cpp)

#### CS:GO: Table of contents

- [Import](#csgo-import)
- [Availability and ownership](#csgo-availability-and-ownership)
- [Returned entity objects](#csgo-returned-entity-objects)
- [API reference](#csgo-api-reference)
- [Practical workflows](#csgo-practical-workflows)
- [Errors and common mistakes](#csgo-errors-and-common-mistakes)
- [Related modules](#csgo-related-modules)

#### CS:GO: Import

The import below includes the factory and item-definition operations. The
factory export requires native server-tools support.

```js
const {
	BRANCH,
	GetEntityByIndex,
	GetEntitiesByClassName,
	FindEntityByClassName,
	CreateEntityByClassName,
	ITEM_DEFINITION_PROPERTY,
	GetEntityItemDefinitionIndex,
	SetEntityItemDefinitionIndex,
} = require("entities/engines");
```

The item-definition exports require both the CS:GO SDK and native send-property
support.

#### CS:GO: Availability and ownership

Builds with both `ENGINE_CSGO` and `SOURCEJS_HAS_SENDPROPS` export the
item-definition constant and methods. `BRANCH` is `"csgo"` for a CS:GO build.
Check that the optional method you intend to call is a function.

`CreateEntityByClassName` is available on builds with `SOURCEJS_HAS_SERVER_TOOLS`.
Even when the function is exported, it can throw if the running server has no
server-tools interface. To check for the export, run this example.

```js
const { CreateEntityByClassName } = require("entities/engines");
const { LogInfo } = require("loggers");

LogInfo("InspectCSGOEntityCreation Result=%j", { CanCreateNativeEntities: typeof CreateEntityByClassName === "function" });
```

The item-definition functions resolve the named send-property on every call.
Call these synchronous operations on the server thread. Returned Entity
wrappers borrow live state from the engine. If you defer work, save the packed
handle before deferring, resolve the index again and compare `HandleValue`
before acting.

#### CS:GO: Returned entity objects

The lookup and creation functions return the live Entity wrappers described
above. On builds with send-property support, those wrappers also expose the
property accessors. [Returned entity objects](#returned-entity-objects) · [`entities/props`](entities-props.md)

#### CS:GO: API reference

Lookup and optional creation use the shared contracts. [API reference](#api-reference)

##### `ITEM_DEFINITION_PROPERTY`

```text
ITEM_DEFINITION_PROPERTY: "m_AttributeManager.m_Item.m_iItemDefinitionIndex"
```

The exact CS:GO send-property path used by both item-definition helpers. Pass
the constant to a generic Entity accessor to access the same field.

##### `GetEntityItemDefinitionIndex(Entity)`

```text
GetEntityItemDefinitionIndex(Entity) -> number | bigint
```

Reads `ITEM_DEFINITION_PROPERTY` from a live networked Entity. SourceJS uses
the engine's standard native proxy to determine the integer storage width and
signedness. The result is a `number` for widths up to 32 bits and a `bigint`
for 64-bit storage. An invalid Entity or edict, a missing property, or an
unknown or unavailable standard proxy causes an exception.

##### `SetEntityItemDefinitionIndex(Entity, nValue)`

```text
SetEntityItemDefinitionIndex(Entity, nValue) -> true
```

Writes `nValue` to the live send-property and returns `true` after the native
write. Storage up to 32 bits accepts an in-range integer `number` or `bigint`.
64-bit storage requires an in-range `bigint`. Use the range of the inferred
signed or unsigned native integer type. The setter throws for incompatible
values and for the entity, property, and proxy failures listed for the getter.
The caller is responsible for choosing an item definition valid for the
entity class. [Integer inference](entities-props.md)

#### CS:GO: Practical workflows

Run these examples on the CS:GO server thread. The item-definition examples
check their optional exports before calling them.

##### CS:GO: Inspect the selected weapon classes

This example scans for `weapon_ak47` and logs the current item definition and
entity identity for each match. Converting the definition to a string allows
the same structured diagnostic to carry either integer result type.

```js
const { GetEntitiesByClassName, GetEntityItemDefinitionIndex } = require("entities/engines");
const { LogInfo } = require("loggers");

function InspectSelectedWeaponClasses() {
	if (typeof GetEntityItemDefinitionIndex !== "function") {
		throw new Error("The selected SDK build does not expose CS:GO item definitions.");
	}

	const vecWeapons = GetEntitiesByClassName("weapon_ak47");
	if (vecWeapons.length === 0) {
		throw new Error("The current server has no weapon_ak47 entity.");
	}

	for (const Weapon of vecWeapons) {
		LogInfo("InspectCSGOWeapon Result=%j", {
			ItemDefinitionIndexText: String(GetEntityItemDefinitionIndex(Weapon)),
			Address: `0x${Weapon.Address.toString(16).toUpperCase()}`,
			ClassName: Weapon.ClassName,
			EntityIndex: Weapon.Index,
		});
	}
}

InspectSelectedWeaponClasses();
```

##### CS:GO: Resolve an entity again by index

Capture the original `HandleValue` before resolving the index again. The
sentinel `-1` indicates an unavailable handle. Other negative values can be
valid packed handles. Comparing two live getters after the lookup can miss
index reuse because both wrappers may already resolve the replacement.

```js
const { FindEntityByClassName, GetEntityByIndex } = require("entities/engines");
const { LogInfo } = require("loggers");

function ResolveEntityAgainByIndex() {
	const FirstKnife = FindEntityByClassName("weapon_knife");
	if (!FirstKnife) {
		throw new Error("The current server has no weapon_knife entity.");
	}

	const nFirstKnifeHandleValue = FirstKnife.HandleValue;
	if (nFirstKnifeHandleValue === -1) {
		throw new Error("The weapon_knife entity has no valid packed handle.");
	}

	const ResolvedKnife = GetEntityByIndex(FirstKnife.Index);
	if (!ResolvedKnife || (ResolvedKnife.HandleValue !== nFirstKnifeHandleValue)) {
		throw new Error("The weapon_knife identity changed during resolution.");
	}

	LogInfo("ResolveCSGOEntity Result=%j", {
		Valid: ResolvedKnife.Valid,
		FirstEntityIndex: FirstKnife.Index,
		ResolvedEntityIndex: ResolvedKnife.Index,
	});
}

ResolveEntityAgainByIndex();
```

The saved handle is a numeric identity check. The engine still owns the
entity's lifetime.

##### CS:GO: Use the property constant with the generic accessor

Pass the constant as the property path and omit the type argument to use the
same native integer inference as `GetEntityItemDefinitionIndex(Entity)`.

```js
const { ITEM_DEFINITION_PROPERTY, FindEntityByClassName, GetEntityItemDefinitionIndex } = require("entities/engines");

function CompareItemDefinitionAccessors() {
	if ((typeof ITEM_DEFINITION_PROPERTY !== "string") || (typeof GetEntityItemDefinitionIndex !== "function")) {
		throw new Error("The selected SDK build does not expose CS:GO item definitions.");
	}

	const Weapon = FindEntityByClassName("weapon_ak47");
	if (!Weapon || (typeof Weapon.GetEntityProperty !== "function")) {
		throw new Error("The current server has no weapon_ak47 with sendprop access.");
	}

	const nGenericItemDefinitionIndex = Weapon.GetEntityProperty(ITEM_DEFINITION_PROPERTY);
	const nShortcutItemDefinitionIndex = GetEntityItemDefinitionIndex(Weapon);

	if (nGenericItemDefinitionIndex !== nShortcutItemDefinitionIndex) {
		throw new Error("The item-definition accessors disagree.");
	}
}

CompareItemDefinitionAccessors();
```

##### CS:GO: Change an item definition temporarily

Run the write, verification, and restoration in one synchronous server-thread
scope while the same entity is live. Choose the temporary value in the integer
representation returned by the getter and save the original for restoration.

```js
const { FindEntityByClassName, GetEntityItemDefinitionIndex, SetEntityItemDefinitionIndex } = require("entities/engines");

function ChangeItemDefinitionTemporarily() {
	if ((typeof GetEntityItemDefinitionIndex !== "function") || (typeof SetEntityItemDefinitionIndex !== "function")) {
		throw new Error("The selected SDK build does not expose CS:GO item definitions.");
	}

	const Weapon = FindEntityByClassName("weapon_ak47");
	if (!Weapon) {
		throw new Error("The current server has no weapon_ak47 entity.");
	}

	const nPreviousItemDefinitionIndex = GetEntityItemDefinitionIndex(Weapon);
	const nTemporaryItemDefinitionIndex = (typeof nPreviousItemDefinitionIndex === "bigint") ? 7n : 7;

	try {
		if (!SetEntityItemDefinitionIndex(Weapon, nTemporaryItemDefinitionIndex)) {
			throw new Error("Unable to write the temporary item definition.");
		}

		if (GetEntityItemDefinitionIndex(Weapon) !== nTemporaryItemDefinitionIndex) {
			throw new Error("The temporary item definition was not visible in native memory.");
		}
	} finally {
		if (!SetEntityItemDefinitionIndex(Weapon, nPreviousItemDefinitionIndex)) {
			throw new Error("Unable to restore the item definition.");
		}
	}
}

ChangeItemDefinitionTemporarily();
```

`finally` attempts to restore the saved property value even when the write or
readback throws. Keep operations that can remove or replace the weapon outside
this scope. A restoration exception propagates and can replace an earlier
exception from the write or readback.

##### CS:GO: Create, initialize, and remove a weapon entity

Run this example on a build that supports both native creation and CS:GO
item-definition access. It spawns a temporary weapon, sets its item definition
and removes the same entity after the readback.

```js
const { CreateEntityByClassName, GetEntityItemDefinitionIndex, SetEntityItemDefinitionIndex } = require("entities/engines");
const { LogInfo } = require("loggers");

function CreateInitializeAndRemoveWeaponEntity() {
	if ((typeof GetEntityItemDefinitionIndex !== "function") || (typeof SetEntityItemDefinitionIndex !== "function")) {
		throw new Error("The selected SDK build does not expose CS:GO item definitions.");
	}

	if (typeof CreateEntityByClassName !== "function") {
		throw new Error("This CS:GO build does not expose native entity creation.");
	}

	const Weapon = CreateEntityByClassName("weapon_ak47", { DispatchSpawn: true, KeyValues: { targetname: "sourcejs_temporary_ak47" } });
	if (!Weapon) {
		throw new Error("CS:GO rejected weapon_ak47 creation.");
	}

	const nWeaponHandle = Weapon.HandleValue;
	try {
		if (nWeaponHandle === -1) {
			throw new Error("The temporary CS:GO weapon has no valid packed handle.");
		}

		const nCurrentItemDefinitionIndex = GetEntityItemDefinitionIndex(Weapon);
		const nTemporaryItemDefinitionIndex = (typeof nCurrentItemDefinitionIndex === "bigint") ? 7n : 7;
		if (!SetEntityItemDefinitionIndex(Weapon, nTemporaryItemDefinitionIndex)) {
			throw new Error("Unable to initialize the temporary weapon item definition.");
		}

		LogInfo("InitializeCSGOWeapon Result=%j", { ItemDefinitionIndexText: String(GetEntityItemDefinitionIndex(Weapon)), EntityIndex: Weapon.Index });
	} finally {
		if (Weapon.Valid && (Weapon.HandleValue === nWeaponHandle) && !Weapon.RemoveEntity()) {
			throw new Error("Unable to remove the temporary CS:GO weapon.");
		}
	}
}

CreateInitializeAndRemoveWeaponEntity();
```

Use the factory module when an unspawned entity needs separate KeyValue and
dispatch phases. [`entities/factories`](entities-factories.md)

#### CS:GO: Errors and common mistakes

- Check the optional item-definition exports before calling them. The shared
  lookup and creation rules apply on every supported SDK. [Errors and common mistakes](#errors-and-common-mistakes)
- Use `GetEntityItemDefinitionIndex(Entity)` with a live networked entity whose
  send table contains `ITEM_DEFINITION_PROPERTY`. A world, player, or prop
  entity can lack the property.
- Choose an economy item definition valid for the entity class before calling
  `SetEntityItemDefinitionIndex(Entity, nValue)`. The setter writes immediately.
- Missing arguments report the corresponding
  `entities/engines.GetEntityItemDefinitionIndex(Entity)` or
  `entities/engines.SetEntityItemDefinitionIndex(Entity, nValue)` operation.
  The weapon module reports its own operation names.
- Use exact engine class names such as `weapon_ak47` in lookup calls.

#### CS:GO: Related modules

- Shared lookup and optional creation. [API reference](#api-reference)
- Decorated Entity factory. [`entities/entity`](entities-entity.md)
- Send-property accessors and reflection records. [`entities/props`](entities-props.md)
- Creation, dispatch, and removal through server tools. [`entities/factories`](entities-factories.md)
- Weapon item definitions and reserve ammunition. [`weapons/engines`](weapons-engines.md#csgo)
- Weapon profiles with item-definition indexes and parent classes. [`weapons/data`](weapons-data.md)
