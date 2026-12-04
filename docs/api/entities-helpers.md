# `require("entities/helpers")`

> AI navigation: start with entity representations and their lifetimes, then use the conversion matrix to choose the API for the representation you have.

Use `entities/helpers` when an SDK callback, datamap field, or extension
supplies a live entity in a different representation from the one another
API expects. The engine owns the entity and its native storage.
[Package facade](../../packages/sourcejs/entities/helpers.js) · [Native bindings](../../src/sourcejs/modules/ModuleBindings.cpp)

## Table of contents

- [Import and capabilities](#import-and-capabilities)
- [Entity representations](#entity-representations)
- [Queries](#queries)
- [Conversion matrix](#conversion-matrix)
- [Output names](#output-names)
- [Practical workflows](#practical-workflows)
- [Lifetime and errors](#lifetime-and-errors)
- [Related modules](#related-modules)

## Import and capabilities

Supported Source 1 builds expose 32 query and conversion functions.
`FindEntityOutputNameByAddress` is an additional export on builds with native
datamap support. Import the whole module to inventory exports as shown here.
Use named imports when calling specific functions.

```js
const EntityHelpers = require("entities/helpers");
const { LogInfo } = require("loggers");

function ReportEntityHelperCapabilities() {
	LogInfo("ReportEntityHelperCapabilities Result=%j", {
		FindEntityOutputNameByAddressAvailable: typeof EntityHelpers.FindEntityOutputNameByAddress === "function",
		ExportNames: Object.keys(EntityHelpers).sort(),
	});
}

ReportEntityHelperCapabilities();
```

Pass native addresses directly as nonnegative JavaScript `bigint` values
within the native `uintptr_t` range.

Run conversions on the game thread. World-dependent conversions require an
active map and entity list. Records, addresses, and handles borrow engine
state. Resolve them against the live entity before each delayed operation.

## Entity representations

The conversion functions accept and produce the following representations of
a live entity.

| Representation | JavaScript shape | Meaning |
| --- | --- | --- |
| Index | signed 32-bit `number` | Current engine edict index. |
| Edict | object | Snapshot of an `edict_t` address, index, and class name. |
| Base entity | object | Snapshot of a `CBaseEntity` address, index, and class name. |
| Base handle | object | Snapshot of a `CBaseHandle`, including its entry index and serial. |
| Integer handle | unsigned 32-bit `number` | Packed `CBaseHandle::ToInt()` bits interpreted as an unsigned integer. |
| Address | nonnegative `bigint` | Current `CBaseEntity*` address within the native `uintptr_t` range. |

### Edict record

| Field | Type | Meaning |
| --- | --- | --- |
| `Kind` | string | Always `"edict"`. |
| `Address` | `bigint` | Native `edict_t*` address. |
| `Index` | signed 32-bit `number` | Entity index at conversion time. |
| `ClassName` | string | Snapshot of `IServerNetworkable::GetClassName()`, or `""` when unavailable. |

### Base-entity record

| Field | Type | Meaning |
| --- | --- | --- |
| `Kind` | string | Always `"baseentity"`. |
| `Address` | `bigint` | Native `CBaseEntity*` address. |
| `Index` | signed 32-bit `number` | Entity index at conversion time. |
| `ClassName` | string | Snapshot of `IServerNetworkable::GetClassName()`, or `""` when unavailable. |

### Base-handle record

| Field | Type | Meaning |
| --- | --- | --- |
| `Kind` | string | Always `"basehandle"`. |
| `Value` | unsigned 32-bit `number` | Packed handle value. |
| `EntryIndex` | `number` | Entity-slot portion of the handle. |
| `SerialNumber` | `number` | Serial portion used to reject index reuse. |
| `Valid` | boolean | Result of `CBaseHandle::IsValid()` when the record was created. |

Each property is an own writable, enumerable, configurable data property.
Construction defines the fields directly, bypassing inherited setters and
read-only prototype fields. A construction failure propagates any pending
JavaScript exception and discards the partial record.

`BaseHandle.Value` and integer-handle results are unsigned values from
`0` through `0xFFFFFFFF`. The Entity wrapper's `HandleValue` represents the
packed bits as a signed 32-bit integer. Use the conversion helpers to obtain
the unsigned representation and resolve a saved handle against the live
entity before use.

Changes to a record affect only its JavaScript fields. The representation
conversions resolve `Address` or packed `Value` against the current engine
world. They ignore the descriptive `Index`, `ClassName`, `EntryIndex`,
`SerialNumber`, and `Valid` fields. `GetEntityIndex()` reads the `Index`
field for its general query.

When an edict or base-entity address is reused, an old address record can
resolve to the replacement entity. For deferred work within one map, save a
base handle or integer handle so resolution checks its packed serial. Serial
values can wrap. Discard saved identities at map changes.

For record input, use an object with an own `Kind` property containing the
exact string from the table and an own `Address` or `Value` property. Arrays
are rejected. `Address` must be a primitive nonnegative `bigint` within the
native `uintptr_t` range, and `Value` must be an unsigned 32-bit `number`
integer. Index, integer-handle, and address conversion inputs take the
primitive value directly.

Run the example with a live entity at index `1`. The diagnostic formats
addresses as uppercase hexadecimal strings. Keep the original `bigint`
values for native conversion calls.

```js
const {
	IsEntityValid,
	GetBaseEntityFromEntityIndex,
	GetBaseHandleFromEntityIndex,
	GetEdictFromEntityIndex,
	GetEntityAddressFromEntityIndex,
	GetIntegerHandleFromEntityIndex,
} = require("entities/helpers");
const { LogInfo } = require("loggers");

function FormatEntityIdentityRecord(IdentityRecord) {
	return { Kind: IdentityRecord.Kind, Address: `0x${IdentityRecord.Address.toString(16).toUpperCase()}`, Index: IdentityRecord.Index, ClassName: IdentityRecord.ClassName };
}

function ReportEntityIdentities() {
	const nEntityIndex = 1;
	if (!IsEntityValid(nEntityIndex)) {
		throw new Error(`Entity index ${nEntityIndex} is not live.`);
	}

	const EntityIdentities = {
		BaseEntity: FormatEntityIdentityRecord(GetBaseEntityFromEntityIndex(nEntityIndex)),
		BaseHandle: GetBaseHandleFromEntityIndex(nEntityIndex),
		Edict: FormatEntityIdentityRecord(GetEdictFromEntityIndex(nEntityIndex)),
		EntityAddress: `0x${GetEntityAddressFromEntityIndex(nEntityIndex).toString(16).toUpperCase()}`,
		IntegerHandle: GetIntegerHandleFromEntityIndex(nEntityIndex),
	};
	LogInfo("ReportEntityIdentities Result=%j", EntityIdentities);
}

ReportEntityIdentities();
```

## Queries

### `GetEntityIndex(EntityReference?)`

Returns a signed 32-bit integer supplied directly as a `number` or through
an object's `Index` property. A missing or malformed input returns `-1`.
Use `IsEntityValid()` to check occupancy before using the index.

### `IsEntityValid(EntityReference?)`

Uses the same index input rules and checks the current edict slot. It
returns `true` for an existing occupied edict. Missing, malformed, out-of-range,
and free slots return `false`.

Run the example with an occupied edict at index `1`.

```js
const { Entity } = require("entities/entity");
const { GetEntityIndex, IsEntityValid } = require("entities/helpers");
const { LogInfo } = require("loggers");

function ReportEntityQueries() {
	const nEntityIndex = 1;
	const EntityInstance = Entity(nEntityIndex);
	if (EntityInstance === null) {
		throw new Error(`Entity index ${nEntityIndex} is not live.`);
	}

	LogInfo("ReportEntityQueries Result=%j", {
		EntityIndexValid: IsEntityValid(EntityInstance.Index),
		MissingEntityValid: IsEntityValid(),
		EntityIndex: GetEntityIndex(EntityInstance),
		MissingEntityIndex: GetEntityIndex(),
	});
}

ReportEntityQueries();
```

If the input object's `Index` getter throws, the query propagates the same
exception. `IsEntityValid()` stops before the native edict lookup in that
case.

Native queries and conversions translate C++ exceptions to JavaScript
errors and preserve existing JavaScript exceptions. A failed conversion
discards any partial result.

## Conversion matrix

Pass the representation named after `From`. An invalid input, free edict,
stale handle, or missing base entity throws. An address that has been reused
can resolve the current occupant.

### Convert to an index

| Function | Required input | Result |
| --- | --- | --- |
| `GetEntityIndexFromEdict(Edict)` | Edict record | Current signed 32-bit edict index. |
| `GetEntityIndexFromBaseEntity(BaseEntity)` | Base-entity record | Current signed 32-bit edict index. |
| `GetEntityIndexFromBaseHandle(BaseHandle)` | Base-handle record | Current signed 32-bit edict index. |
| `GetEntityIndexFromIntegerHandle(unIntegerHandle)` | Integer handle | Current signed 32-bit edict index. |
| `GetEntityIndexFromEntityAddress(unEntityAddress)` | `bigint` `CBaseEntity*` address | Current signed 32-bit edict index. |

The example converts one live entity to each representation, then resolves
each result back to its index in the same game-thread call.

```js
const {
	GetBaseEntityFromEntityIndex,
	GetBaseHandleFromEntityIndex,
	GetEdictFromEntityIndex,
	GetEntityIndexFromBaseEntity,
	GetEntityIndexFromBaseHandle,
	GetEntityIndexFromEdict,
	GetEntityIndexFromEntityAddress,
	GetEntityIndexFromIntegerHandle,
	GetEntityAddressFromEntityIndex,
	GetIntegerHandleFromEntityIndex,
	IsEntityValid,
} = require("entities/helpers");

function VerifyEntityIndexConversions() {
	const nExpectedEntityIndex = 1;
	if (!IsEntityValid(nExpectedEntityIndex)) {
		throw new Error(`Entity index ${nExpectedEntityIndex} is not live.`);
	}

	const vecResolvedEntityIndices = [
		GetEntityIndexFromEdict(GetEdictFromEntityIndex(nExpectedEntityIndex)),
		GetEntityIndexFromBaseEntity(GetBaseEntityFromEntityIndex(nExpectedEntityIndex)),
		GetEntityIndexFromBaseHandle(GetBaseHandleFromEntityIndex(nExpectedEntityIndex)),
		GetEntityIndexFromIntegerHandle(GetIntegerHandleFromEntityIndex(nExpectedEntityIndex)),
		GetEntityIndexFromEntityAddress(GetEntityAddressFromEntityIndex(nExpectedEntityIndex)),
	];
	for (const nResolvedEntityIndex of vecResolvedEntityIndices) {
		if (nResolvedEntityIndex !== nExpectedEntityIndex) {
			throw new Error("Entity identities resolved to different slots.");
		}
	}
}

VerifyEntityIndexConversions();
```

### Convert to an edict

| Function | Required input | Result |
| --- | --- | --- |
| `GetEdictFromEntityIndex(nEntityIndex)` | Current signed 32-bit edict index | Edict record. |
| `GetEdictFromBaseEntity(BaseEntity)` | Base-entity record | Edict record. |
| `GetEdictFromBaseHandle(BaseHandle)` | Base-handle record | Edict record. |
| `GetEdictFromIntegerHandle(unIntegerHandle)` | Integer handle | Edict record. |
| `GetEdictFromEntityAddress(unEntityAddress)` | `bigint` `CBaseEntity*` address | Edict record. |

Each call returns a fresh snapshot of the current edict. The example uses
the same live entity to compare the five input forms.

```js
const {
	GetBaseEntityFromEntityIndex,
	GetBaseHandleFromEntityIndex,
	GetEdictFromBaseEntity,
	GetEdictFromBaseHandle,
	GetEdictFromEntityIndex,
	GetEdictFromEntityAddress,
	GetEdictFromIntegerHandle,
	GetIntegerHandleFromEntityIndex,
	GetEntityAddressFromEntityIndex,
	IsEntityValid,
} = require("entities/helpers");
const { LogInfo } = require("loggers");

function FormatEdictSummary(Edict) {
	return { Address: `0x${Edict.Address.toString(16).toUpperCase()}`, ClassName: Edict.ClassName, Index: Edict.Index };
}

function ReportEdictConversions() {
	const nEntityIndex = 1;
	if (!IsEntityValid(nEntityIndex)) {
		throw new Error(`Entity index ${nEntityIndex} is not live.`);
	}

	const vecEdicts = [
		GetEdictFromEntityIndex(nEntityIndex),
		GetEdictFromBaseEntity(GetBaseEntityFromEntityIndex(nEntityIndex)),
		GetEdictFromBaseHandle(GetBaseHandleFromEntityIndex(nEntityIndex)),
		GetEdictFromIntegerHandle(GetIntegerHandleFromEntityIndex(nEntityIndex)),
		GetEdictFromEntityAddress(GetEntityAddressFromEntityIndex(nEntityIndex)),
	];
	LogInfo("ReportEdictConversions Result=%j", vecEdicts.map(FormatEdictSummary));
}

ReportEdictConversions();
```

### Convert to a base entity

| Function | Required input | Result |
| --- | --- | --- |
| `GetBaseEntityFromEntityIndex(nEntityIndex)` | Current signed 32-bit edict index | Base-entity record. |
| `GetBaseEntityFromEdict(Edict)` | Edict record | Base-entity record. |
| `GetBaseEntityFromBaseHandle(BaseHandle)` | Base-handle record | Base-entity record. |
| `GetBaseEntityFromIntegerHandle(unIntegerHandle)` | Integer handle | Base-entity record. |
| `GetBaseEntityFromEntityAddress(unEntityAddress)` | `bigint` `CBaseEntity*` address | Base-entity record. |

Each call returns a fresh snapshot of the current base entity. The example
logs its address obtained through each input form.

```js
const {
	GetBaseEntityFromBaseHandle,
	GetBaseEntityFromEdict,
	GetBaseEntityFromEntityIndex,
	GetBaseEntityFromEntityAddress,
	GetBaseEntityFromIntegerHandle,
	GetBaseHandleFromEntityIndex,
	GetEdictFromEntityIndex,
	GetEntityAddressFromEntityIndex,
	GetIntegerHandleFromEntityIndex,
	IsEntityValid,
} = require("entities/helpers");
const { LogInfo } = require("loggers");

function FormatBaseEntityAddress(BaseEntity) {
	return `0x${BaseEntity.Address.toString(16).toUpperCase()}`;
}

function ReportBaseEntityConversions() {
	const nEntityIndex = 1;
	if (!IsEntityValid(nEntityIndex)) {
		throw new Error(`Entity index ${nEntityIndex} is not live.`);
	}

	const vecBaseEntities = [
		GetBaseEntityFromEntityIndex(nEntityIndex),
		GetBaseEntityFromEdict(GetEdictFromEntityIndex(nEntityIndex)),
		GetBaseEntityFromBaseHandle(GetBaseHandleFromEntityIndex(nEntityIndex)),
		GetBaseEntityFromIntegerHandle(GetIntegerHandleFromEntityIndex(nEntityIndex)),
		GetBaseEntityFromEntityAddress(GetEntityAddressFromEntityIndex(nEntityIndex)),
	];
	LogInfo("ReportBaseEntityConversions Result=%j", vecBaseEntities.map(FormatBaseEntityAddress));
}

ReportBaseEntityConversions();
```

### Convert to a base handle

| Function | Required input | Result |
| --- | --- | --- |
| `GetBaseHandleFromEntityIndex(nEntityIndex)` | Current signed 32-bit edict index | Base-handle record. |
| `GetBaseHandleFromEdict(Edict)` | Edict record | Base-handle record. |
| `GetBaseHandleFromBaseEntity(BaseEntity)` | Base-entity record | Base-handle record. |
| `GetBaseHandleFromIntegerHandle(unIntegerHandle)` | Integer handle | Base-handle record. |
| `GetBaseHandleFromEntityAddress(unEntityAddress)` | `bigint` `CBaseEntity*` address | Base-handle record. |

The diagnostic reports the entry index, serial, and unsigned packed value
from each returned handle record.

```js
const {
	GetBaseEntityFromEntityIndex,
	GetBaseHandleFromBaseEntity,
	GetBaseHandleFromEdict,
	GetBaseHandleFromEntityIndex,
	GetBaseHandleFromEntityAddress,
	GetBaseHandleFromIntegerHandle,
	GetEdictFromEntityIndex,
	GetEntityAddressFromEntityIndex,
	GetIntegerHandleFromEntityIndex,
	IsEntityValid,
} = require("entities/helpers");
const { LogInfo } = require("loggers");

function FormatBaseHandleSummary(BaseHandle) {
	return { EntryIndex: BaseHandle.EntryIndex, SerialNumber: BaseHandle.SerialNumber, Value: BaseHandle.Value };
}

function ReportBaseHandleConversions() {
	const nEntityIndex = 1;
	if (!IsEntityValid(nEntityIndex)) {
		throw new Error(`Entity index ${nEntityIndex} is not live.`);
	}

	const vecBaseHandles = [
		GetBaseHandleFromEntityIndex(nEntityIndex),
		GetBaseHandleFromEdict(GetEdictFromEntityIndex(nEntityIndex)),
		GetBaseHandleFromBaseEntity(GetBaseEntityFromEntityIndex(nEntityIndex)),
		GetBaseHandleFromIntegerHandle(GetIntegerHandleFromEntityIndex(nEntityIndex)),
		GetBaseHandleFromEntityAddress(GetEntityAddressFromEntityIndex(nEntityIndex)),
	];
	LogInfo("ReportBaseHandleConversions Result=%j", vecBaseHandles.map(FormatBaseHandleSummary));
}

ReportBaseHandleConversions();
```

### Convert to an integer handle

| Function | Required input | Result |
| --- | --- | --- |
| `GetIntegerHandleFromEntityIndex(nEntityIndex)` | Current signed 32-bit edict index | Unsigned 32-bit `number` in `0..0xFFFFFFFF`. |
| `GetIntegerHandleFromEdict(Edict)` | Edict record | Unsigned 32-bit `number` in `0..0xFFFFFFFF`. |
| `GetIntegerHandleFromBaseEntity(BaseEntity)` | Base-entity record | Unsigned 32-bit `number` in `0..0xFFFFFFFF`. |
| `GetIntegerHandleFromBaseHandle(BaseHandle)` | Base-handle record | Unsigned 32-bit `number` in `0..0xFFFFFFFF`. |
| `GetIntegerHandleFromEntityAddress(unEntityAddress)` | `bigint` `CBaseEntity*` address | Unsigned 32-bit `number` in `0..0xFFFFFFFF`. |

The example checks every integer-handle result against the complete packed
value in the base-handle record, including the serial bits.

```js
const {
	GetBaseEntityFromEntityIndex,
	GetBaseHandleFromEntityIndex,
	GetEdictFromEntityIndex,
	GetEntityAddressFromEntityIndex,
	GetIntegerHandleFromBaseEntity,
	GetIntegerHandleFromBaseHandle,
	GetIntegerHandleFromEdict,
	GetIntegerHandleFromEntityIndex,
	GetIntegerHandleFromEntityAddress,
	IsEntityValid,
} = require("entities/helpers");

function VerifyIntegerHandleConversions() {
	const nEntityIndex = 1;
	if (!IsEntityValid(nEntityIndex)) {
		throw new Error(`Entity index ${nEntityIndex} is not live.`);
	}

	const BaseHandle = GetBaseHandleFromEntityIndex(nEntityIndex);
	const vecIntegerHandles = [
		GetIntegerHandleFromEntityIndex(nEntityIndex),
		GetIntegerHandleFromEdict(GetEdictFromEntityIndex(nEntityIndex)),
		GetIntegerHandleFromBaseEntity(GetBaseEntityFromEntityIndex(nEntityIndex)),
		GetIntegerHandleFromBaseHandle(BaseHandle),
		GetIntegerHandleFromEntityAddress(GetEntityAddressFromEntityIndex(nEntityIndex)),
	];
	for (const unIntegerHandle of vecIntegerHandles) {
		if (unIntegerHandle !== BaseHandle.Value) {
			throw new Error("Entity handle conversion changed the packed value.");
		}
	}
}

VerifyIntegerHandleConversions();
```

### Convert to an address

| Function | Required input | Result |
| --- | --- | --- |
| `GetEntityAddressFromEntityIndex(nEntityIndex)` | Current signed 32-bit edict index | `bigint` representing the live `CBaseEntity*` address. |
| `GetEntityAddressFromEdict(Edict)` | Edict record | `bigint` representing the live `CBaseEntity*` address. |
| `GetEntityAddressFromBaseEntity(BaseEntity)` | Base-entity record | `bigint` representing the live `CBaseEntity*` address. |
| `GetEntityAddressFromBaseHandle(BaseHandle)` | Base-handle record | `bigint` representing the live `CBaseEntity*` address. |
| `GetEntityAddressFromIntegerHandle(unIntegerHandle)` | Integer handle | `bigint` representing the live `CBaseEntity*` address. |

The example compares every result with the base-entity record's exact
`bigint` address.

```js
const {
	GetBaseEntityFromEntityIndex,
	GetBaseHandleFromEntityIndex,
	GetEdictFromEntityIndex,
	GetEntityAddressFromBaseEntity,
	GetEntityAddressFromBaseHandle,
	GetEntityAddressFromEdict,
	GetEntityAddressFromEntityIndex,
	GetEntityAddressFromIntegerHandle,
	GetIntegerHandleFromEntityIndex,
	IsEntityValid,
} = require("entities/helpers");

function VerifyAddressConversions() {
	const nEntityIndex = 1;
	if (!IsEntityValid(nEntityIndex)) {
		throw new Error(`Entity index ${nEntityIndex} is not live.`);
	}

	const BaseEntity = GetBaseEntityFromEntityIndex(nEntityIndex);
	const vecEntityAddresses = [
		GetEntityAddressFromEntityIndex(nEntityIndex),
		GetEntityAddressFromEdict(GetEdictFromEntityIndex(nEntityIndex)),
		GetEntityAddressFromBaseEntity(BaseEntity),
		GetEntityAddressFromBaseHandle(GetBaseHandleFromEntityIndex(nEntityIndex)),
		GetEntityAddressFromIntegerHandle(GetIntegerHandleFromEntityIndex(nEntityIndex)),
	];
	for (const unEntityAddress of vecEntityAddresses) {
		if (unEntityAddress !== BaseEntity.Address) {
			throw new Error("Entity address conversion changed the native address.");
		}
	}
}

VerifyAddressConversions();
```

## Output names

### `FindEntityOutputNameByAddress(Entity, unOutputAddress)`

On builds with datamaps, pass a live entity as a signed 32-bit edict index
or an object with that `Index` value. Pass `unOutputAddress` as a nonzero
`bigint` in the native `uintptr_t` range. The expected address is the
`CBaseEntityOutput` storage in the entity. A reflected field's `Address`
points to the `typedescription_t` metadata. Use the entity's address and the
field's byte offset to locate its storage.

The search covers direct fields in the current datamap and its base chain.
It skips negative offsets, empty names, and overflowing address sums. The
first matching field's `ExternalName` is returned, or `null` when no field
matches. A named field at the address can match regardless of its output
flag. Select a reflected output before calling the helper.

Invalid arguments or an unresolved entity throw. A failure during entity
resolution propagates the original JavaScript exception before output-address
validation or datamap lookup. A native C++ failure is translated to a
JavaScript error when the binding has no pending exception.

Run the example with an occupied edict `1` exposing a named direct output.

```js
const { Entity } = require("entities/entity");
const { FindEntityOutputNameByAddress } = require("entities/helpers");
const { LogInfo } = require("loggers");

function VerifyEntityOutputName() {
	if (typeof FindEntityOutputNameByAddress !== "function") {
		throw new Error("The selected SDK does not expose datamap output lookup.");
	}

	const nEntityIndex = 1;
	const EntityInstance = Entity(nEntityIndex);
	if (EntityInstance === null) {
		throw new Error(`Entity index ${nEntityIndex} is not live.`);
	}

	const OutputField = EntityInstance.GetEntityOutputs().find((Field) => (Field.Path === Field.Name) && (Field.Offset >= 0) && (Field.ExternalName.length > 0));
	if (OutputField === undefined) {
		throw new Error(`Entity ${EntityInstance.Index} has no named reflected output fields.`);
	}

	const unOutputAddress = EntityInstance.Address + BigInt(OutputField.Offset);
	const strEntityOutputName = FindEntityOutputNameByAddress(EntityInstance, unOutputAddress);
	if (strEntityOutputName !== OutputField.ExternalName) {
		throw new Error("Datamap output lookup returned a different field name.");
	}

	LogInfo("VerifyEntityOutputName Result=%j", { EntityOutputAddress: `0x${unOutputAddress.toString(16).toUpperCase()}`, EntityOutputName: strEntityOutputName });
}

VerifyEntityOutputName();
```

## Practical workflows

### Keep a serial-aware reference across callbacks

Save an integer handle for later work within the same map. Resolve it
immediately before use. The example uses a live entity at index `1` and
checks the handle again after constructing its Entity wrapper.

```js
const { Entity } = require("entities/entity");
const {
	GetEntityIndexFromIntegerHandle,
	GetIntegerHandleFromEntityIndex,
	IsEntityValid,
} = require("entities/helpers");
const { LogInfo } = require("loggers");

function TryResolveEntityFromIntegerHandle(unIntegerHandle) {
	try {
		const nResolvedEntityIndex = GetEntityIndexFromIntegerHandle(unIntegerHandle);
		const ResolvedEntity = Entity(nResolvedEntityIndex);
		if ((ResolvedEntity === null) || (GetIntegerHandleFromEntityIndex(nResolvedEntityIndex) !== unIntegerHandle)) {
			return null;
		}

		return ResolvedEntity;
	} catch {
		return null;
	}
}

function ReportTrackedEntity() {
	const nEntityIndex = 1;
	if (!IsEntityValid(nEntityIndex)) {
		throw new Error(`Entity index ${nEntityIndex} is not live.`);
	}

	const unTrackedIntegerHandle = GetIntegerHandleFromEntityIndex(nEntityIndex);
	const EntityInstance = TryResolveEntityFromIntegerHandle(unTrackedIntegerHandle);
	LogInfo("ReportTrackedEntity Result=%j", {
		Resolved: EntityInstance !== null,
		EntityIndex: EntityInstance ? EntityInstance.Index : null,
		ClassName: EntityInstance ? EntityInstance.ClassName : null,
	});
}

ReportTrackedEntity();
```

When a slot is reused, its serial number changes. `GetEntityIndexFromIntegerHandle()`
throws while the packed serial differs from the live one. Discard these saved
handles when the map changes.

The example returns `null` for a failed lookup, identity mismatch, or
exception from either API. Preserve the original exception when the caller
needs to diagnose the failure.

### Inspect every identity from a server command

Run `sjs_entity_identity 1` from the server console. The command accepts one
decimal edict index and defaults to `1` when the argument is omitted.

```js
const { Command, HANDLED } = require("commands");
const { RegisterCommand, UnregisterCommand } = require("commands/server");
const {
	GetBaseEntityFromEntityIndex,
	GetBaseHandleFromEntityIndex,
	GetEdictFromEntityIndex,
	GetEntityAddressFromEntityIndex,
	GetIntegerHandleFromEntityIndex,
	IsEntityValid,
} = require("entities/helpers");
const { LogInfo, LogWarning } = require("loggers");

const g_strCommandName = "sjs_entity_identity";

function FormatCommandEntityIdentityRecord(IdentityRecord) {
	return { Kind: IdentityRecord.Kind, Address: `0x${IdentityRecord.Address.toString(16).toUpperCase()}`, Index: IdentityRecord.Index, ClassName: IdentityRecord.ClassName };
}

function InspectEntityCommand(CommandInput) {
	const strDefaultEntityIndex = "1";
	const nMaximumEntityIndex = 0x7FFFFFFF;
	const unEntityIndexArgumentPosition = 1;
	const ParsedCommand = new Command(CommandInput);
	const strEntityIndexArgument = ParsedCommand.GetArgument(unEntityIndexArgumentPosition) ?? strDefaultEntityIndex;
	const nEntityIndex = ((strEntityIndexArgument.length > 0) && !/[^0-9]/.test(strEntityIndexArgument)) ? Number(strEntityIndexArgument) : -1;
	if ((ParsedCommand.Length > 2) || !Number.isInteger(nEntityIndex) || (nEntityIndex < 0) || (nEntityIndex > nMaximumEntityIndex) || !IsEntityValid(nEntityIndex)) {
		LogWarning("InspectEntityCommand Result=%j", { Valid: false, EntityIndexArgument: strEntityIndexArgument });
		return HANDLED;
	}

	LogInfo("InspectEntityCommand Result=%j", {
		BaseEntity: FormatCommandEntityIdentityRecord(GetBaseEntityFromEntityIndex(nEntityIndex)),
		BaseHandle: GetBaseHandleFromEntityIndex(nEntityIndex),
		Edict: FormatCommandEntityIdentityRecord(GetEdictFromEntityIndex(nEntityIndex)),
		EntityAddress: `0x${GetEntityAddressFromEntityIndex(nEntityIndex).toString(16).toUpperCase()}`,
		IntegerHandle: GetIntegerHandleFromEntityIndex(nEntityIndex),
	});

	return HANDLED;
}

function UnloadPlugin() {
	if (!UnregisterCommand(g_strCommandName, InspectEntityCommand)) {
		throw new Error("Unable to unregister the entity-identity command.");
	}
}

if (!RegisterCommand(g_strCommandName, InspectEntityCommand)) {
	throw new Error("Unable to register the entity-identity command.");
}

module.exports.Unload = UnloadPlugin;
```

The handler checks syntax and argument count before looking up the entity.
The case-sensitive `Unload` export unregisters the original callback.

## Lifetime and errors

- Match the representation in the function name and preserve the exact
  case-sensitive record `Kind`. Edict and base-entity records require an own
  `Address`. A base-handle record requires an own `Value`.
- Record reads can invoke getters or proxy traps. If one throws, the binding
  propagates the original exception and stops reading further fields.
- A handle conversion validates the packed entry index and serial against the
  current entity. Resolve saved handles immediately before use on the game
  thread and discard them at map teardown.
- An address lookup checks the current entity list. It throws for an address
  with no live match. Refresh borrowed addresses after deletion or a map
  change, since the current occupant can differ from the original.

## Related modules

- Live Entity construction and decoration. [`entities/entity`](entities-entity.md)
- Field metadata and effective offsets. [`entities/datamaps`](entities-datamaps.md)
- Output ABI descriptors and hooks. [`entities/outputs`](entities-outputs.md)
- Player-specific conversions. [`players/helpers`](players-helpers.md)
- Detours used by entity-aware hooks. [`memory/hooks`](memory-hooks.md)
