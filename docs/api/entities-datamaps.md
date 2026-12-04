# `require("entities/datamaps")`

> Navigation: read Availability and ownership before using a native address. Selectors describes accepted inputs. Errors and memory safety covers lifetime and bounds for property access.

The [`entities/datamaps` facade](../../packages/sourcejs/entities/datamaps.js)
exposes the native API in [`ModuleBindings.cpp`](../../src/sourcejs/modules/ModuleBindings.cpp).
Use it to inspect Source 1 datamap metadata for fields, KeyValues, and inputs,
create variant records, or access typed datamap fields on a live entity.

## Table of contents

- [Import](#import)
- [Availability and ownership](#availability-and-ownership)
- [Datamap records](#datamap-records)
- [Field records](#field-records)
- [Constants](#constants)
- [Selectors](#selectors)
- [Reflection API](#reflection-api)
- [Variant and interval records](#variant-and-interval-records)
- [Input functions](#input-functions)
- [Generic property API](#generic-property-api)
- [Typed property API](#typed-property-api)
- [Live structured values](#live-structured-values)
- [Practical workflows](#practical-workflows)
- [Errors and memory safety](#errors-and-memory-safety)

## Import

The largest SDK export set contains two constant objects and 52 functions.
Import the specific names your script uses from this inventory.

```js
const {
	FieldType,
	TypeDescriptionFlags,
	CallEntityInputFunction,
	CreateEntityDataMapInterval,
	CreateEntityDataMapVariant,
	CreateEntityDataMapVariantFromAddress,
	FindEntityDataMapField,
	FindEntityDataMapFieldOffset,
	GetEntityDataMap,
	GetEntityDataMapField,
	GetEntityDataMapFields,
	GetEntityDataMapProperty,
	GetEntityDataMapPropertyBoolean,
	GetEntityDataMapPropertyCharacter,
	GetEntityDataMapPropertyColor,
	GetEntityDataMapPropertyDouble,
	GetEntityDataMapPropertyEntity,
	GetEntityDataMapPropertyFloat,
	GetEntityDataMapPropertyInteger,
	GetEntityDataMapPropertyInterval,
	GetEntityDataMapPropertyLong,
	GetEntityDataMapPropertyLongLong,
	GetEntityDataMapPropertyAddress,
	GetEntityDataMapPropertyShort,
	GetEntityDataMapPropertyString,
	GetEntityDataMapPropertyStringArray,
	GetEntityDataMapPropertyUnsignedCharacter,
	GetEntityDataMapPropertyUnsignedInteger,
	GetEntityDataMapPropertyUnsignedLong,
	GetEntityDataMapPropertyUnsignedLongLong,
	GetEntityDataMapPropertyUnsignedShort,
	GetEntityDataMapPropertyVector,
	GetEntityInputFunction,
	SetEntityDataMapProperty,
	SetEntityDataMapPropertyBoolean,
	SetEntityDataMapPropertyCharacter,
	SetEntityDataMapPropertyColor,
	SetEntityDataMapPropertyDouble,
	SetEntityDataMapPropertyEntity,
	SetEntityDataMapPropertyFloat,
	SetEntityDataMapPropertyInteger,
	SetEntityDataMapPropertyInterval,
	SetEntityDataMapPropertyLong,
	SetEntityDataMapPropertyLongLong,
	SetEntityDataMapPropertyAddress,
	SetEntityDataMapPropertyShort,
	SetEntityDataMapPropertyString,
	SetEntityDataMapPropertyStringArray,
	SetEntityDataMapPropertyUnsignedCharacter,
	SetEntityDataMapPropertyUnsignedInteger,
	SetEntityDataMapPropertyUnsignedLong,
	SetEntityDataMapPropertyUnsignedLongLong,
	SetEntityDataMapPropertyUnsignedShort,
	SetEntityDataMapPropertyVector,
} = require("entities/datamaps");
```

## Availability and ownership

The module is native and context-local. The selected SDK must enable
`SOURCEJS_HAS_DATAMAPS`. `require("entities/datamaps")` throws when the module
is unavailable.

Perform native reflection, property access, and input dispatch on the server
thread.

Dark Messiah's supported layout omits the input member required by
`CallEntityInputFunction`, so the function is unavailable there. `FieldType.Vector2D`
and the extended type-description flags depend on SDK definitions. Check each
required export before using it.

```js
const { CallEntityInputFunction, FieldType } = require("entities/datamaps");
const { LogInfo } = require("loggers");

const Capabilities = {
	DirectInputDispatchSupported: typeof CallEntityInputFunction === "function",
	Vector2DSupported: Object.hasOwn(FieldType, "Vector2D"),
};

LogInfo("%j", { Operation: "InspectDataMapCapabilities", Capabilities });
```

Datamap and field records are JavaScript snapshots. Editing their copied fields
changes only the JavaScript object. Their address fields are borrowed from the
engine. `GetEntityDataMapPropertyVector`, `GetEntityDataMapPropertyColor`, and
`GetEntityDataMapPropertyInterval` return write-through views. Discard these
views before the entity or field storage goes away.

Color snapshots contain own integer-valued `Red`, `Green`, `Blue`, and `Alpha`
fields. Interval snapshots contain own numeric `Start` and `Range` fields.
Datamap and field snapshots also use own properties. The module defines these
fields and its exported functions directly, preserving callback data and
bypassing inherited setters.

Live color, vector, and interval views expose an own `Address` and native
component properties. Vector and interval view creation checks alignment before
component arithmetic or typed access. Floating-component access rejects null
or misaligned addresses. Vector layout checks run at compile time, and vector
address calculations check for overflow. The caller must establish the field's
lifetime and storage extent before accessing the view.

## Datamap records

`GetEntityDataMap(Value)` returns `null` when no map resolves.
`Entity.GetEntityDataMap()` throws for an invalid receiver and returns `null`
when a valid entity has no map.

A getter exception during selection stops address fallback and record creation.
Both entry points preserve the JavaScript exception even during native unwinding.
Native-only failures become an operation-specific JavaScript error. The bindings
check the last resolved map's alignment and address range before building the
snapshot. The preceding lookup and class-name scan require live entities and
valid engine metadata.

A successful snapshot contains the following fields.

| Field | Type | Meaning |
| --- | --- | --- |
| `Address` | bigint | Native `datamap_t*` address. |
| `ClassName` | string | SDK data-class name. |
| `FieldCount` | number | Number of fields declared directly by this map. |
| `PackedSize` | number | SDK packed data size. |
| `ChainsValidated` | boolean | Current SDK chain-validation state. |
| `PackedOffsetsComputed` | boolean | Whether packed offsets were computed. |
| `BaseAddress` | bigint | Base `datamap_t*` address, or `0n`. |

Use a nonzero `BaseAddress` from the current snapshot to resolve its base map.

```js
const { GetEntityDataMap } = require("entities/datamaps");
const { LogInfo } = require("loggers");
const { Player } = require("players/entity");

const PlayerEntity = Player(1);
if (!PlayerEntity) {
	throw new Error("Expected player 1 to exist.");
}

const PlayerDataMap = GetEntityDataMap(PlayerEntity);
if (!PlayerDataMap) {
	throw new Error("The selected player has no datamap on this SDK.");
}

let BaseDataMap = null;
if (PlayerDataMap.BaseAddress !== 0n) {
	BaseDataMap = GetEntityDataMap(PlayerDataMap.BaseAddress);
	if (!BaseDataMap) {
		throw new Error("The base datamap address could not be resolved.");
	}
}

LogInfo("%j", {
	Operation: "InspectDataMapInheritance",
	ClassName: PlayerDataMap.ClassName,
	FieldCount: PlayerDataMap.FieldCount,
	BaseClassName: BaseDataMap ? BaseDataMap.ClassName : null,
});
```

## Field records

Field lookups return `typedescription_t` snapshots. `GetEntityDataMapField()`
and `FindEntityDataMapField()` return one record, and `GetEntityDataMapFields()`
returns an array of records.

| Field | Type | Meaning |
| --- | --- | --- |
| `Address` | bigint | Native `typedescription_t*` address. |
| `OwnerClassName` | string | Class name of the owning datamap, or `""` when unavailable. |
| `Index` | number | Index in the owning map, or `-1` for an address-only input record. |
| `Offset` | number | Effective byte offset, including embedded parents. |
| `LocalOffset` | number | Byte offset declared by this field. |
| `FlatOffset` | number | SDK flat byte offset. Falls back to `LocalOffset` on layouts without `flatOffset`. |
| `PackedOffset` | number | SDK packed byte offset, or `-1` when the layout lacks it. |
| `TypeID` | number | Numeric `fieldtype_t`. |
| `Type` | string | Canonical compact lowercase field-type name. |
| `Name` | string | Internal field name. |
| `Path` | string | Dot-separated embedded-field path. |
| `ElementCount` | number | Element count from `fieldSize`. |
| `Flags` | number | Combined `TypeDescriptionFlags` mask. |
| `ExternalName` | string | Key/input/output name, or an empty string. |
| `SizeInBytes` | number | Declared storage size. |
| `OverrideCount` | number | SDK override count. |
| `Tolerance` | number | Prediction/network tolerance. |
| `Input` | boolean | Whether `TypeDescriptionFlags.Input` is set. |
| `Output` | boolean | Whether `TypeDescriptionFlags.Output` is set. |
| `Key` | boolean | Whether `TypeDescriptionFlags.Key` is set. |
| `Embedded` | boolean | Whether the field type is `FIELD_EMBEDDED`. |
| `SaveRestoreAddress` | bigint | Native save/restore operations address, or `0n`. |
| `OverrideFieldAddress` | bigint | Overridden field address, or `0n`. |
| `InputFunctionAddress` | bigint | Descriptive word from the SDK input member-function representation, or `0n`. Use the input APIs for dispatch. |
| `EmbeddedDatamapAddress` | bigint | Embedded `datamap_t*` address, or `0n`. |

Reacquire these snapshots after a map transition or a native layout change.

## Constants

### `FieldType`

`FieldType` maps PascalCase members to the selected SDK's `FIELD_*` values.
Check the property's accessor contract before choosing a type for an operation.

| Members | Meaning |
| --- | --- |
| `Void`, `Float`, `String`, `Vector`, `Quaternion` | Basic value types. |
| `Integer`, `Boolean`, `Short`, `Character`, `Color32` | Scalar and color storage. |
| `Embedded`, `Custom`, `ClassAddress`, `EntityHandle`, `Edict` | Compound and custom storage, `FIELD_CLASSPTR` addresses, entity handles, and edicts. |
| `PositionVector`, `Time`, `Tick` | Engine-specialized numeric/vector types. |
| `ModelName`, `SoundName`, `ModelIndex`, `MaterialIndex` | Engine resource identifiers. |
| `Input`, `Function` | Callable/function metadata. |
| `VMatrix`, `VMatrixWorldSpace`, `Matrix3x4WorldSpace` | Matrix storage. |
| `Interval` | `interval_t`. |
| `Vector2D` | Two-component vector storage on builds with `SOURCEJS_HAS_FIELD_VECTOR2D`. |
| `TypeCount` | SDK field-type count sentinel. |

### `TypeDescriptionFlags`

Use `TypeDescriptionFlags` to interpret a field record's `Flags` mask. The
extended members require `SOURCEJS_HAS_EXTENDED_FTYPEDESC_FLAGS`.

| Members | HL2SDK flags |
| --- | --- |
| `Global`, `Save`, `Key`, `Input`, `Output` | `FTYPEDESC_GLOBAL`, `FTYPEDESC_SAVE`, `FTYPEDESC_KEY`, `FTYPEDESC_INPUT`, `FTYPEDESC_OUTPUT`. |
| `FunctionTable`, `Address`, `Override`, `InSendTable`, `Private` | `FTYPEDESC_FUNCTIONTABLE`, `FTYPEDESC_PTR`, `FTYPEDESC_OVERRIDE`, `FTYPEDESC_INSENDTABLE`, `FTYPEDESC_PRIVATE`. |
| `NoErrorCheck`, `ModelIndex` | `FTYPEDESC_NOERRORCHECK`, `FTYPEDESC_MODELINDEX`. |
| `Index`, `ViewOtherPlayer`, `ViewOwnTeam`, `ViewNever` | Optional `FTYPEDESC_INDEX`, `FTYPEDESC_VIEW_OTHER_PLAYER`, `FTYPEDESC_VIEW_OWN_TEAM`, `FTYPEDESC_VIEW_NEVER`. |

This example tests the save and KeyValue bits independently of the field type.

```js
const {
	FieldType,
	FindEntityDataMapField,
	GetEntityDataMap,
	TypeDescriptionFlags,
} = require("entities/datamaps");
const { LogInfo } = require("loggers");
const { Player } = require("players/entity");

const PlayerEntity = Player(1);
if (!PlayerEntity) {
	throw new Error("Expected player 1 to exist.");
}

const PlayerDataMap = GetEntityDataMap(PlayerEntity);
if (!PlayerDataMap) {
	throw new Error("The selected player has no datamap on this SDK.");
}

const HealthDataMapField = FindEntityDataMapField(PlayerDataMap, "m_iHealth");
if (!HealthDataMapField) {
	throw new Error("This SDK does not expose m_iHealth in the player datamap.");
}

LogInfo("%j", {
	Operation: "InspectDataMapFieldFlags",
	Integer: HealthDataMapField.TypeID === FieldType.Integer,
	Saved: (HealthDataMapField.Flags & TypeDescriptionFlags.Save) !== 0,
	Key: (HealthDataMapField.Flags & TypeDescriptionFlags.Key) !== 0,
});
```

## Selectors

### Datamap selectors

Reflection functions accept these map selectors.

- An `Entity` or native `CBaseEntity` object.
- An entity index as a signed 32-bit integer `number`.
- An exact datamap class-name string such as `"CBasePlayer"`.
- A datamap record containing `ClassName` or a `bigint` `Address`.
- A live `datamap_t*` address as a `bigint`.

Use addresses from current engine-owned records. The address must fit
`uintptr_t` and meet the SDK's alignment for the selected `datamap_t` or
`typedescription_t`. The caller must establish the lifetime and storage extent.

Resolution first tries the entity selector. If an entity resolves, its current
map is the result, including an absent map. Otherwise the resolver checks a
class-name string or the object's string-valued `ClassName`. It searches live
entities' datamap chains for an exact name. For an object with a missing or
unresolved class name, it then checks the `bigint` `Address`.

A getter exception stops the search. If native C++ code also unwinds during
entity resolution, the binding preserves the original JavaScript exception.

### Property selectors

Property functions accept these field selectors.

- An internal field name, embedded path, or `ExternalName` as a string.
- A nonnegative byte offset as a signed 32-bit integer `number`.
- A field record containing `Offset`, `Path`, `Name`, or `ExternalName`.

Selection by name retains the reflected type metadata. A numeric offset or
an accepted record `Offset` selects the field by byte offset. With that form,
the generic accessor defaults to native `int` when the type is omitted, and
the string-array accessor uses a 256-byte default capacity. Validate the
reflected metadata before choosing an accessor. Pass the field's `Path` string
when the operation depends on vector dimensions, entity representation, or
buffer extent.

The entity selector must resolve to a live `CBaseEntity`. Supply an entity
object, an entity index as a signed 32-bit integer `number`, or the entity's
current address as a nonnegative `bigint` within the `uintptr_t` range.

For an object selector, a signed 32-bit integer `number` in `Offset` takes
precedence. Otherwise, the resolver selects the first primitive string among
`Path`, `Name`, and `ExternalName`. A selected negative offset or empty string
is rejected immediately.

A getter exception stops selection and propagates unchanged, including during
native unwinding. After invoking property selector getters, the binding
revalidates the entity handle and address before committing the resolved field.

## Reflection API

| Function | Result |
| --- | --- |
| `GetEntityDataMap(Value)` | Datamap record or `null`. |
| `GetEntityDataMapField(DataMap, nFieldIndex)` | Direct field by zero-based index, or `null`. |
| `FindEntityDataMapField(DataMap, strFieldName)` | Field record or `null` from a recursive lookup by internal name, path, or external name. |
| `FindEntityDataMapFieldOffset(DataMap, strFieldName)` | Effective byte offset or `-1`. |
| `GetEntityDataMapFields(DataMap, bRecursive = true)` | Array of field records. Recursive mode includes embedded and base maps. |

Index lookup requires a signed 32-bit integer `number`. The finding functions
require a nonempty string. `GetEntityDataMapFields()` returns `[]` for an
unresolved map. With a resolved map it accepts a primitive boolean for
`bRecursive` when supplied.

Reflection preserves selector getter exceptions and translates native-only
failures to operation-specific JavaScript errors. Field traversal checks record
and table alignment, address ranges, and multiplication overflow. The finding
functions stop on a repeated map in the root's base chain. Recursive collection
uses the depth limit below. The entire metadata graph must remain valid during
lookup and traversal.

This example inspects the player's direct and inherited fields.

```js
const {
	FindEntityDataMapField,
	FindEntityDataMapFieldOffset,
	GetEntityDataMap,
	GetEntityDataMapField,
	GetEntityDataMapFields,
} = require("entities/datamaps");
const { LogInfo } = require("loggers");
const { Player } = require("players/entity");

const PlayerEntity = Player(1);
if (!PlayerEntity) {
	throw new Error("Expected player 1 to exist.");
}

const PlayerDataMap = GetEntityDataMap(PlayerEntity);
if (!PlayerDataMap) {
	throw new Error("The selected player has no datamap on this SDK.");
}

function GetEntityDataMapFieldExternalName(EntityDataMapField) {
	return EntityDataMapField.ExternalName;
}

function IsEntityDataMapInputField(EntityDataMapField) {
	return EntityDataMapField.Input;
}

const strHealthFieldName = "m_iHealth";
const DirectFirstDataMapField = GetEntityDataMapField(PlayerDataMap, 0);
const HealthDataMapField = FindEntityDataMapField(PlayerDataMap, strHealthFieldName);
const nHealthOffset = FindEntityDataMapFieldOffset(PlayerDataMap, strHealthFieldName);
const vecEntityDataMapFields = GetEntityDataMapFields(PlayerDataMap, true);
if (!DirectFirstDataMapField || !HealthDataMapField || (nHealthOffset < 0)) {
	throw new Error("The player datamap reflection is incomplete.");
}

LogInfo("%j", {
	Operation: "InspectDataMapFields",
	InputNames: vecEntityDataMapFields.filter(IsEntityDataMapInputField).map(GetEntityDataMapFieldExternalName),
	HealthOffset: nHealthOffset,
	DataMapClassName: PlayerDataMap.ClassName,
	DirectFirstFieldName: DirectFirstDataMapField.Name,
	FieldCount: vecEntityDataMapFields.length,
});

if (HealthDataMapField.Offset !== nHealthOffset) {
	throw new Error("Datamap offset lookup is inconsistent.");
}
```

`GetEntityDataMapFields(DataMap, false)` returns only fields declared directly by the selected map.

Recursive collection visits embedded and base maps from depth `0` through
depth `32`. Deeper branches are omitted, so the returned list can be partial.
A cycle can produce duplicate records before the limit.

Field finding visits each map in the root's base chain and searches its
declared embedded fields through depth `32`. It only follows the base chain of
the root. A missing result can therefore mean that an embedded base lies
outside the search.

## Variant and interval records

### `CreateEntityDataMapVariant(ValueFieldType?, Value?)`

Returns a JavaScript metadata record with `TypeID`, `Type`, and `Value`.

`ValueFieldType` accepts an integer from `FieldType.Void` up to but excluding
`FieldType.TypeCount`. The accepted strings are `void`, `bool`,
`color32`, `float`, `int`, `string`, `vector`, `positionvector`, and `classaddress`.

The factory stores the supplied value unchanged, including object and array
references. The caller is responsible for matching it to `TypeID`. Omitting
`Value` stores `null`. Passing `undefined` explicitly stores `undefined`.
Omitting the type selects `void`. Passing `undefined` as the type throws.

```js
const { CreateEntityDataMapVariant, FieldType } = require("entities/datamaps");
const { LogInfo } = require("loggers");

const IntegerVariant = CreateEntityDataMapVariant(FieldType.Integer, 25);
const VectorVariant = CreateEntityDataMapVariant("positionvector", { X: 128, Y: 64, Z: 32 });
const EmptyVariant = CreateEntityDataMapVariant();
LogInfo("%j", {
	Operation: "CreateDataMapVariants",
	IntegerVariant,
	VectorType: VectorVariant.Type,
	VectorZ: VectorVariant.Value.Z,
	EmptyType: EmptyVariant.Type,
});
```

### `CreateEntityDataMapVariantFromAddress(unVariantAddress)`

Reads a live SDK `variant_t` and returns a snapshot with `Address` as a
`bigint`, `TypeID`, `Type`, and the decoded `Value`.

For `FIELD_EHANDLE`, `Value` is a borrowed entity address as a `bigint`, or
`0n` when the handle is unresolved. `FIELD_CLASSPTR`, `FIELD_EDICT`, and other
unsupported payload kinds yield `null`. Use `TypeID` or `Type` to distinguish
a void variant from an unsupported payload.

Supply a positive `bigint` in range for `uintptr_t`. The address must satisfy
the SDK's `variant_t` alignment and leave room for the complete record in the
address space. The binding uses the SDK copy constructor. The caller must pass
live, readable engine storage. Use a callback-owned address synchronously
within that callback. Native C++ exceptions become operation-specific
JavaScript errors.

Entity output hooks supply a `variant_t` address for the duration of the callback.

```js
const { CreateEntityDataMapVariantFromAddress } = require("entities/datamaps");
const {
	CreateEntityFireOutputHook,
	GetEntityFireOutputContext,
	RemoveEntityFireOutputHook,
} = require("entities/outputs");
const { LogInfo } = require("loggers");

function OnEntityOutputFired(Payload) {
	const EntityFireOutputContext = GetEntityFireOutputContext(Payload);
	if (EntityFireOutputContext.ValueAddress === 0n) {
		throw new Error("The FireOutput callback did not provide a variant address.");
	}

	const Variant = CreateEntityDataMapVariantFromAddress(EntityFireOutputContext.ValueAddress);
	const strVariantValueText = (typeof Variant.Value === "bigint") ? `0x${Variant.Value.toString(16).toUpperCase()}` : String(Variant.Value);
	LogInfo("%j", {
		Operation: "InspectOutputVariant",
		OutputName: EntityFireOutputContext.OutputName,
		Type: Variant.Type,
		ValueText: strVariantValueText,
	});
}

function UnloadPlugin() {
	if (!RemoveEntityFireOutputHook()) {
		throw new Error("Unable to remove the FireOutput hook.");
	}
}

const EntityFireOutputHook = CreateEntityFireOutputHook(OnEntityOutputFired);
if ((typeof EntityFireOutputHook.Address !== "bigint") || (EntityFireOutputHook.Address === 0n)) {
	throw new Error("The FireOutput hook did not expose a non-zero bigint address.");
}

module.exports.Unload = UnloadPlugin;
```

The runtime calls the case-sensitive `module.exports.Unload` lifecycle export.
The diagnostic serializes an entity-valued variant address as hexadecimal text
to preserve the value in JSON.

### `CreateEntityDataMapInterval(flStart?, flRange?)`

Returns a `{ Start, Range }` value record. With no arguments, both components
are zero. In the scalar form, the first value sets `Start` and the optional
second value sets `Range`, which defaults to zero. Each value must convert to
a finite number in the native `float` range.

You can also pass a single `{ Start, Range }` object or `[Start, Range]` array.
In this form the first argument supplies both components. The decoder reads
and validates `Start` before `Range` and rejects missing or nullish components.
A getter or conversion exception propagates unchanged and stops later reads.
The factory returns the record after successfully decoding both components.

```js
const { CreateEntityDataMapInterval } = require("entities/datamaps");
const { LogInfo } = require("loggers");

const RespawnInterval = CreateEntityDataMapInterval(5, 10);
const CopiedInterval = CreateEntityDataMapInterval(RespawnInterval);
const ArrayInterval = CreateEntityDataMapInterval([2.5, 7.5]);
LogInfo("%j", { Operation: "CreateDataMapIntervals", CopiedStart: CopiedInterval.Start, ArrayRange: ArrayInterval.Range });
```

## Input functions

`GetEntityInputFunction(Entity, Field)` returns the following record for a
resolved input.

| Field | Type | Meaning |
| --- | --- | --- |
| `Address` | bigint | Borrowed input `typedescription_t*` address. |
| `Entity` | bigint | Borrowed native address of the resolved target entity. |
| `Description` | object | Full field record. |

An unresolved target, missing input, or invalid description storage throws.

Select the target by live Entity object, signed 32-bit entity index, or its
current `CBaseEntity*` address as a `bigint`. Select the field by internal or
external name, current field record, or its live `typedescription_t*` address
as a `bigint`. Use metadata from the target's own datamap hierarchy or a
compatible native class. The returned entity and field addresses are borrowed
from the engine and expire with their native owners.

After reading the field selector, the binding checks the target's handle serial
and base address before accessing native metadata. It checks description
alignment and address-range overflow. The caller must establish the record's
lifetime and storage extent.

`CallEntityInputFunction(Entity, Field, Value?, Activator?, Caller?)` invokes
the native input on the game thread and returns `true` after dispatch. An
omitted `Activator` or `Caller` defaults to the target. For supplied values,
Entity and index selectors resolve participants. Nullish or unresolved values,
including bare `bigint` addresses, become null native addresses.

The binding captures the input member and type before reading participants or
converting `Value`. A supplied non-nullish `Value` is converted using the input
field type. Omitted, `undefined`, and `null` values leave the SDK-default
variant. Before dispatch, the binding revalidates the serial and address of each
resolved participant. The caller supplies a descriptor compatible with the
target's declaring class.

Both functions preserve original selector or conversion exceptions, including
during native unwinding. Native-only failures become operation-specific
JavaScript errors.

This example creates a temporary game entity, inspects its `Kill` input, and
dispatches that input.

```js
const { CallEntityInputFunction, GetEntityInputFunction } = require("entities/datamaps");
const { CreateAndSpawnEntityByClassName } = require("entities/factories");
const { LogInfo } = require("loggers");

if (typeof CallEntityInputFunction !== "function") {
	throw new Error("This SDK does not expose direct datamap input dispatch.");
}

const TargetEntity = CreateAndSpawnEntityByClassName("info_target");
if (!TargetEntity) {
	throw new Error("The selected SDK could not create info_target.");
}

try {
	const InputFunction = GetEntityInputFunction(TargetEntity, "Kill");
	const Description = InputFunction.Description;
	LogInfo("%j", { Operation: "InspectEntityInput", ExternalName: Description.ExternalName, Type: Description.Type });

	if (!CallEntityInputFunction(TargetEntity, Description)) {
		throw new Error("The direct Kill input call failed.");
	}
} finally {
	if (TargetEntity.Valid && !TargetEntity.RemoveEntity()) {
		throw new Error("Unable to remove the temporary info_target.");
	}
}
```

Input-value conversion depends on the native field type.

| Native field type | Accepted JavaScript value |
| --- | --- |
| `FIELD_BOOLEAN` | A `boolean` primitive. |
| `FIELD_FLOAT`, `FIELD_TIME` | A value that V8 can convert to a finite `number` within the native `float` range. |
| `FIELD_INTEGER`, `FIELD_TICK`, `FIELD_MODELINDEX`, `FIELD_MATERIALINDEX` | A value that V8 can convert with its signed 32-bit integer conversion. |
| `FIELD_STRING`, `FIELD_MODELNAME`, `FIELD_SOUNDNAME` | A `string` primitive. The game must provide string-pool allocation. |
| `FIELD_VECTOR`, `FIELD_POSITION_VECTOR` | An array `[X, Y, Z]`, an object with `X`/`Y`/`Z`, or an object with `Pitch`/`Yaw`/`Roll`. At least one component is required; omitted components become zero. |
| `FIELD_COLOR32` | An array `[Red, Green, Blue, Alpha?]` or an object with `Red`, `Green`, `Blue`, and optional `Alpha`. Each component must be a primitive integer `number` from `0` to `255`. Omitted or nullish alpha becomes `255`. |
| `FIELD_CLASSPTR` | An Entity object or integer entity index. An unresolved value becomes a null entity handle. |

Float, time, and integer conversions follow V8 numeric coercion. Color decoding
reads and validates each component without coercion, then commits the complete
color. A getter exception stops later reads and propagates unchanged. A supplied
value for an unsupported native field type throws.

## Generic property API

`GetEntityDataMapProperty(Entity, Property, strType?)` and
`SetEntityDataMapProperty(Entity, Property, Value, strType?)` use field metadata
to infer the type when the field is selected by name. A numeric offset or a
record selected by `Offset` defaults to native `int`. Omit `strType` or pass
`undefined` to use these defaults. An explicit type must match one of these
strings exactly and takes precedence over inference.

```text
bool, char, uchar, short, ushort, int, uint,
long, ulong, longlong, ulonglong, float, double,
string, stringarray, address, vector, color, interval, entity
```

For embedded, custom, input/function, and matrix fields, the inferred getter
returns the field's borrowed address. The inferred setter falls back to native
`int` for those fields. Use the owning structured API to work with them.
Unhandled types such as quaternions use the native `int` fallback for both
reads and writes.

Use fresh metadata to check the field's extent and exact storage type before
reading or writing. The caller must establish that an offset and storage type
match a live field within the entity.

This example checks the reflected health type, then saves and restores the
value using the field name.

```js
const {
	FindEntityDataMapField,
	GetEntityDataMap,
	GetEntityDataMapProperty,
	SetEntityDataMapProperty,
} = require("entities/datamaps");
const { LogInfo } = require("loggers");
const { Player } = require("players/entity");

const strHealthDataMapFieldName = "m_iHealth";
const PlayerEntity = Player(1);
if (!PlayerEntity) {
	throw new Error("Expected player 1 to exist.");
}

const PlayerDataMap = GetEntityDataMap(PlayerEntity);
if (!PlayerDataMap) {
	throw new Error("The selected player has no datamap on this SDK.");
}

const HealthDataMapField = FindEntityDataMapField(PlayerDataMap, strHealthDataMapFieldName);
if (!HealthDataMapField || (HealthDataMapField.Type !== "int")
	|| (HealthDataMapField.ElementCount !== 1) || (HealthDataMapField.SizeInBytes !== 4)) {
	throw new Error("This SDK does not expose m_iHealth as a scalar native int.");
}

const nPreviousHealth = GetEntityDataMapProperty(PlayerEntity, strHealthDataMapFieldName);
if (!Number.isInteger(nPreviousHealth)) {
	throw new Error("Unable to read a restorable native integer health value.");
}

const nTemporaryHealth = (nPreviousHealth === 100) ? 99 : 100;

try {
	if (!SetEntityDataMapProperty(PlayerEntity, strHealthDataMapFieldName, nTemporaryHealth)) {
		throw new Error("Unable to write the temporary health value.");
	}

	if (GetEntityDataMapProperty(PlayerEntity, strHealthDataMapFieldName) !== nTemporaryHealth) {
		throw new Error("The temporary health write was not visible in native memory.");
	}

	// An offset selector requires an explicit type to select a codec reliably.
	const nHealthAtOffset = GetEntityDataMapProperty(PlayerEntity, HealthDataMapField.Offset, "int");
	LogInfo("%j", { Operation: "InspectTemporaryDataMapHealth", Health: nHealthAtOffset });
} finally {
	if (!SetEntityDataMapProperty(PlayerEntity, strHealthDataMapFieldName, nPreviousHealth)) {
		throw new Error("Unable to restore the health value.");
	}
}
```

The setter returns `true` after a successful write. Unknown type strings and
explicit `null` type arguments throw.

## Typed property API

Each typed accessor interprets storage according to its declared type. Setters
return `true` after a successful write.

Scalar accessors copy native representations as bytes, including inferred
generic scalar operations. Edict and class-address setters copy the native
address representation. Vector setters copy SDK float components. Color and
interval setters copy their verified trivially copyable representations.
Live vector and interval getters and SDK `CBaseHandle` access require storage
aligned for the native type.

The binding checks the field address and selected range for arithmetic
overflow. The caller supplies live storage of the matching native type and
width. Accessors preserve JavaScript getter exceptions and translate native-only
failures to JavaScript errors naming the operation. Inferred scalar writes and
entity-valued writes revalidate the destination's serial and base address after
value resolution or conversion and before writing.

| Getter / setter | JavaScript contract | Native storage |
| --- | --- | --- |
| `GetEntityDataMapPropertyBoolean` / `SetEntityDataMapPropertyBoolean` | Getter returns a `boolean`; setter requires a `boolean` primitive. | one-byte boolean representation |
| `GetEntityDataMapPropertyCharacter` / `SetEntityDataMapPropertyCharacter` | Getter converts the stored byte to a `string`, with NUL becoming an empty `string`. Setter accepts an in-range integer `number` or any `string`, writes its first encoded byte, and writes NUL for an empty `string`. | `char` |
| `GetEntityDataMapPropertyUnsignedCharacter` / `SetEntityDataMapPropertyUnsignedCharacter` | Getter returns a `number`; setter accepts an in-range integer `number` or `bigint`. | `unsigned char` |
| `GetEntityDataMapPropertyShort` / `SetEntityDataMapPropertyShort` | Getter returns a `number`; setter accepts an in-range integer `number` or `bigint`. | `short` |
| `GetEntityDataMapPropertyUnsignedShort` / `SetEntityDataMapPropertyUnsignedShort` | Getter returns a `number`; setter accepts an in-range integer `number` or `bigint`. | `unsigned short` |
| `GetEntityDataMapPropertyInteger` / `SetEntityDataMapPropertyInteger` | Getter returns a `number`; setter accepts an in-range integer `number` or `bigint`. | `int` |
| `GetEntityDataMapPropertyUnsignedInteger` / `SetEntityDataMapPropertyUnsignedInteger` | Getter returns a `number`; setter accepts an in-range integer `number` or `bigint`. | `unsigned int` |
| `GetEntityDataMapPropertyLong` / `SetEntityDataMapPropertyLong` | Getter returns a `number` when `long` is no wider than `int`, otherwise a `bigint`. A 32-bit setter accepts an in-range integer `number` or `bigint`; a 64-bit setter requires an in-range `bigint`, even for small values. | C++ `long` |
| `GetEntityDataMapPropertyUnsignedLong` / `SetEntityDataMapPropertyUnsignedLong` | Getter returns a `number` when `unsigned long` is no wider than `unsigned int`, otherwise a `bigint`. A 32-bit setter accepts an in-range integer `number` or `bigint`; a 64-bit setter requires an in-range non-negative `bigint`, even for small values. | C++ `unsigned long` |
| `GetEntityDataMapPropertyLongLong` / `SetEntityDataMapPropertyLongLong` | Getter returns a `bigint`; setter requires an in-range `bigint`, even for small values. | `long long` |
| `GetEntityDataMapPropertyUnsignedLongLong` / `SetEntityDataMapPropertyUnsignedLongLong` | Getter returns a `bigint`; setter requires an in-range non-negative `bigint`, even for small values. | `unsigned long long` |
| `GetEntityDataMapPropertyFloat` / `SetEntityDataMapPropertyFloat` | Getter returns a `number`; setter uses V8 conversion and requires a finite value in the native `float` range. | `float` |
| `GetEntityDataMapPropertyDouble` / `SetEntityDataMapPropertyDouble` | Getter returns a `number`; setter uses V8 conversion and requires a finite value. | `double` |
| `GetEntityDataMapPropertyString` / `SetEntityDataMapPropertyString` | Getter returns a `string`; setter requires a `string` primitive. | Source `string_t` |
| `GetEntityDataMapPropertyStringArray` / `SetEntityDataMapPropertyStringArray` | Getter requires a NUL terminator within the selected capacity and throws if absent; setter requires a `string` primitive and writes a terminated, capacity-limited copy. A positive reflected `SizeInBytes` supplies capacity; otherwise both accessors assume 256 bytes. | inline `char[]` |
| `GetEntityDataMapPropertyAddress` / `SetEntityDataMapPropertyAddress` | Getter returns a `bigint`; setter requires a non-negative `bigint` within `uintptr_t`, including `0n`. | native address |
| `GetEntityDataMapPropertyVector` / `SetEntityDataMapPropertyVector` | Getter returns a live `X`/`Y`/optional `Z` view. Setter accepts `[X, Y, Z]`, an object with `X`/`Y`/`Z`, or an object with `Pitch`/`Yaw`/`Roll`. | `Vector` or optional `Vector2D` |
| `GetEntityDataMapPropertyColor` / `SetEntityDataMapPropertyColor` | Getter returns a live color view. Setter accepts `[Red, Green, Blue, Alpha?]` or an object with `Red`/`Green`/`Blue`/optional `Alpha`. | `color32` |
| `GetEntityDataMapPropertyInterval` / `SetEntityDataMapPropertyInterval` | Getter returns a live interval view. Setter accepts `[Start, Range]` or an object with `Start` and `Range`. | `interval_t` |
| `GetEntityDataMapPropertyEntity` / `SetEntityDataMapPropertyEntity` | Getter returns an Entity or `null`. Named reflection metadata selects edict, class-address, or handle storage; unresolved edict/class-address setter values become null, while handle storage requires a resolvable Entity, index, or handle. | entity handle/address field |

Use a field name or path to retain metadata for string arrays, vectors, and
entity values. With a raw offset or a field record selected by `Offset`, the
accessors assume a 256-byte string array, three vector components, or
`CBaseHandle` storage, respectively. The entire selected string-array capacity
must be readable. Vector setters convert components before resolving the target
and write only `X` and `Y` for a reflected `Vector2D`. Handle reads use the SDK
copy constructor, and handle writes call `Init` on the existing SDK object.

`string_t` setters and string-valued variants allocate through the game-thread
SDK string pool. A nonempty string requires a live world entity and a usable
pool. Allocation failure throws before the field or variant is written. An
empty string or leading NUL becomes `NULL_STRING`. An embedded NUL terminates
the native value. String setters revalidate the destination after pool
insertion. The game retains pooled strings until level shutdown, so avoid
repeated writes of unbounded transient text.

Entity-valued setters capture the destination representation before running
value selector getters. A selector exception stops resolution and propagates
unchanged, including during native unwinding. SDK variant entity conversion
uses the same checked class selector. A failed conversion preserves the variant,
and an unresolved target sets a null entity value.

The example below selects an accessor after validating the reflected field.

The temporary-write helper requires a synchronous callback and a value that the
setter can restore. Restoration runs as soon as the callback returns, including
when it returns a Promise. The helper rejects missing or null snapshots and
non-finite components before writing. Keep the destination and referenced
entities live, with the same field layout, throughout the callback.

Text restoration preserves the interpreted value and requires text that round
trips through UTF-8. Use the `char` codec for ASCII and NUL, and the unsigned
character codec for arbitrary byte values in a verified one-byte field.

```js
const {
	FindEntityDataMapField,
	GetEntityDataMap,
	GetEntityDataMapPropertyBoolean,
	GetEntityDataMapPropertyCharacter,
	GetEntityDataMapPropertyColor,
	GetEntityDataMapPropertyDouble,
	GetEntityDataMapPropertyEntity,
	GetEntityDataMapPropertyFloat,
	GetEntityDataMapPropertyInteger,
	GetEntityDataMapPropertyInterval,
	GetEntityDataMapPropertyLong,
	GetEntityDataMapPropertyLongLong,
	GetEntityDataMapPropertyAddress,
	GetEntityDataMapPropertyShort,
	GetEntityDataMapPropertyString,
	GetEntityDataMapPropertyStringArray,
	GetEntityDataMapPropertyUnsignedCharacter,
	GetEntityDataMapPropertyUnsignedInteger,
	GetEntityDataMapPropertyUnsignedLong,
	GetEntityDataMapPropertyUnsignedLongLong,
	GetEntityDataMapPropertyUnsignedShort,
	GetEntityDataMapPropertyVector,
	SetEntityDataMapPropertyBoolean,
	SetEntityDataMapPropertyCharacter,
	SetEntityDataMapPropertyColor,
	SetEntityDataMapPropertyDouble,
	SetEntityDataMapPropertyEntity,
	SetEntityDataMapPropertyFloat,
	SetEntityDataMapPropertyInteger,
	SetEntityDataMapPropertyInterval,
	SetEntityDataMapPropertyLong,
	SetEntityDataMapPropertyLongLong,
	SetEntityDataMapPropertyAddress,
	SetEntityDataMapPropertyShort,
	SetEntityDataMapPropertyString,
	SetEntityDataMapPropertyStringArray,
	SetEntityDataMapPropertyUnsignedCharacter,
	SetEntityDataMapPropertyUnsignedInteger,
	SetEntityDataMapPropertyUnsignedLong,
	SetEntityDataMapPropertyUnsignedLongLong,
	SetEntityDataMapPropertyUnsignedShort,
	SetEntityDataMapPropertyVector,
} = require("entities/datamaps");
const { LogInfo } = require("loggers");
const { Player } = require("players/entity");

const TypedAccessors = Object.freeze({
	bool: { Get: GetEntityDataMapPropertyBoolean, Set: SetEntityDataMapPropertyBoolean },
	char: { Get: GetEntityDataMapPropertyCharacter, Set: SetEntityDataMapPropertyCharacter },
	uchar: { Get: GetEntityDataMapPropertyUnsignedCharacter, Set: SetEntityDataMapPropertyUnsignedCharacter },
	short: { Get: GetEntityDataMapPropertyShort, Set: SetEntityDataMapPropertyShort },
	ushort: { Get: GetEntityDataMapPropertyUnsignedShort, Set: SetEntityDataMapPropertyUnsignedShort },
	int: { Get: GetEntityDataMapPropertyInteger, Set: SetEntityDataMapPropertyInteger },
	uint: { Get: GetEntityDataMapPropertyUnsignedInteger, Set: SetEntityDataMapPropertyUnsignedInteger },
	long: { Get: GetEntityDataMapPropertyLong, Set: SetEntityDataMapPropertyLong },
	ulong: { Get: GetEntityDataMapPropertyUnsignedLong, Set: SetEntityDataMapPropertyUnsignedLong },
	longlong: { Get: GetEntityDataMapPropertyLongLong, Set: SetEntityDataMapPropertyLongLong },
	ulonglong: { Get: GetEntityDataMapPropertyUnsignedLongLong, Set: SetEntityDataMapPropertyUnsignedLongLong },
	float: { Get: GetEntityDataMapPropertyFloat, Set: SetEntityDataMapPropertyFloat },
	double: { Get: GetEntityDataMapPropertyDouble, Set: SetEntityDataMapPropertyDouble },
	string: { Get: GetEntityDataMapPropertyString, Set: SetEntityDataMapPropertyString },
	stringarray: { Get: GetEntityDataMapPropertyStringArray, Set: SetEntityDataMapPropertyStringArray },
	address: { Get: GetEntityDataMapPropertyAddress, Set: SetEntityDataMapPropertyAddress },
	vector: { Get: GetEntityDataMapPropertyVector, Set: SetEntityDataMapPropertyVector },
	color: { Get: GetEntityDataMapPropertyColor, Set: SetEntityDataMapPropertyColor },
	interval: { Get: GetEntityDataMapPropertyInterval, Set: SetEntityDataMapPropertyInterval },
	entity: { Get: GetEntityDataMapPropertyEntity, Set: SetEntityDataMapPropertyEntity },
});

const CaptureEntityDataMapPropertyValue = function CaptureEntityDataMapPropertyValue(strCodecName, ValueEntityDataMapProperty) {
	if ((ValueEntityDataMapProperty === undefined) || (ValueEntityDataMapProperty === null)) {
		throw new TypeError("A non-null datamap property snapshot is required before a temporary write.");
	}

	switch (strCodecName) {
		case "vector": {
			const bHasZComponent = Object.hasOwn(ValueEntityDataMapProperty, "Z");
			const VectorSnapshot = { X: ValueEntityDataMapProperty.X, Y: ValueEntityDataMapProperty.Y };
			if (bHasZComponent) {
				VectorSnapshot.Z = ValueEntityDataMapProperty.Z;
			}

			if (!Number.isFinite(VectorSnapshot.X) || !Number.isFinite(VectorSnapshot.Y) || (bHasZComponent && !Number.isFinite(VectorSnapshot.Z))) {
				throw new RangeError("A finite vector snapshot is required before a temporary write.");
			}

			return VectorSnapshot;
		}

		case "color": {
			function IsColorComponentValid(unComponent) {
				return Number.isInteger(unComponent) && (unComponent >= 0) && (unComponent <= 0xFF);
			}

			const ColorSnapshot = {
				Red: ValueEntityDataMapProperty.Red,
				Green: ValueEntityDataMapProperty.Green,
				Blue: ValueEntityDataMapProperty.Blue,
				Alpha: ValueEntityDataMapProperty.Alpha,
			};
			const vecComponents = [ColorSnapshot.Red, ColorSnapshot.Green, ColorSnapshot.Blue, ColorSnapshot.Alpha];
			if (!vecComponents.every(IsColorComponentValid)) {
				throw new RangeError("An unsigned-byte color snapshot is required before a temporary write.");
			}

			return ColorSnapshot;
		}

		case "interval": {
			const IntervalSnapshot = { Start: ValueEntityDataMapProperty.Start, Range: ValueEntityDataMapProperty.Range };
			if (!Number.isFinite(IntervalSnapshot.Start) || !Number.isFinite(IntervalSnapshot.Range)) {
				throw new RangeError("A finite interval snapshot is required before a temporary write.");
			}

			return IntervalSnapshot;
		}

		default:
			if ((typeof ValueEntityDataMapProperty === "number") && !Number.isFinite(ValueEntityDataMapProperty)) {
				throw new RangeError("A finite numeric snapshot is required before a temporary write.");
			}

			if ((strCodecName === "char") && ((typeof ValueEntityDataMapProperty !== "string") || !/^[\u0000-\u007F]?$/.test(ValueEntityDataMapProperty))) {
				throw new RangeError("An ASCII/NUL character snapshot is required before a temporary write.");
			}

			return ValueEntityDataMapProperty;
	}
};

function LogTemporaryHealth(nCurrentHealth) {
	LogInfo("%j", { Operation: "InspectTypedDataMapHealth", Health: nCurrentHealth });
}

function TemporarilySetEntityDataMapProperty(EntityValue, EntityDataMapField, strCodecName, ValueEntityDataMapProperty, Callback) {
	if (!Object.hasOwn(TypedAccessors, strCodecName)) {
		throw new TypeError(`Unknown datamap codec: ${strCodecName}`);
	}

	if (typeof Callback !== "function") {
		throw new TypeError("A synchronous callback is required before a temporary datamap write.");
	}

	const Codec = TypedAccessors[strCodecName];
	const strEntityDataMapFieldPath = EntityDataMapField && EntityDataMapField.Path;
	if ((typeof strEntityDataMapFieldPath !== "string") || (strEntityDataMapFieldPath.length === 0)) {
		throw new TypeError("A reflected datamap field path is required.");
	}

	const ValuePreviousEntityDataMapProperty = CaptureEntityDataMapPropertyValue(strCodecName, Codec.Get(EntityValue, strEntityDataMapFieldPath));

	try {
		if (!Codec.Set(EntityValue, strEntityDataMapFieldPath, ValueEntityDataMapProperty)) {
			throw new Error(`Unable to write datamap field with codec: ${strCodecName}`);
		}

		return Callback(Codec.Get(EntityValue, strEntityDataMapFieldPath));
	} finally {
		if (!Codec.Set(EntityValue, strEntityDataMapFieldPath, ValuePreviousEntityDataMapProperty)) {
			throw new Error(`Unable to restore datamap field with codec: ${strCodecName}`);
		}
	}
}

function RunTypedAccessorExample() {
	const PlayerValue = Player(1);
	if (!PlayerValue) {
		throw new Error("Expected player 1 to exist.");
	}

	const PlayerDataMap = GetEntityDataMap(PlayerValue);
	if (!PlayerDataMap) {
		throw new Error("The selected player has no datamap on this SDK.");
	}

	const HealthDataMapField = FindEntityDataMapField(PlayerDataMap, "m_iHealth");
	if (!HealthDataMapField || (HealthDataMapField.Type !== "int")
		|| (HealthDataMapField.ElementCount !== 1) || (HealthDataMapField.SizeInBytes !== 4)) {
		throw new Error("m_iHealth is not a scalar four-byte integer on this SDK.");
	}

	TemporarilySetEntityDataMapProperty(PlayerValue, HealthDataMapField, "int", 100, LogTemporaryHealth);
}

RunTypedAccessorExample();
```

## Live structured values

`GetEntityDataMapPropertyVector()`, `GetEntityDataMapPropertyColor()`, and
`GetEntityDataMapPropertyInterval()` return live views. Component getters read
the native field and component assignments write it immediately.

| View | Fields |
| --- | --- |
| Vector | `Address` (`bigint`), `X`, and `Y`. A reflected `Vector2D` ends at `Y`. Other selectors include `Z`. |
| Color | `Address` (`bigint`), `Red`, `Green`, `Blue`, `Alpha`. |
| Interval | `Address` (`bigint`), `Start`, `Range`. |

Color component assignments require primitive integer `number` values from
`0` to `255`. The setter checks the input before native access or numeric
coercion. Vector and interval assignments accept values that convert to finite
numbers in the native `float` range. A failed conversion stops the write.

Component access preserves a pending JavaScript exception. Native-only failures
become operation-specific JavaScript errors.

Each object borrows the component addresses captured when the view is created.
The caller is responsible for keeping the entity and field storage live.
Discard the view before entity removal, a map change, or SDK teardown.

The getters check address arithmetic and reject null storage. Vector views
check component alignment for `float`, and interval views check alignment for
`interval_t`. Resolve the field, verify its type and storage extent, then pass
its `Path` string so `Vector2D` metadata remains available.

This example temporarily edits a live velocity vector and restores its saved
components.

```js
const {
	FindEntityDataMapField,
	GetEntityDataMap,
	GetEntityDataMapPropertyVector,
} = require("entities/datamaps");
const { LogInfo } = require("loggers");
const { Player } = require("players/entity");

const PlayerEntity = Player(1);
if (!PlayerEntity) {
	throw new Error("Expected player 1 to exist.");
}

const PlayerDataMap = GetEntityDataMap(PlayerEntity);
if (!PlayerDataMap) {
	throw new Error("The selected player has no datamap on this SDK.");
}

const VelocityDataMapField = FindEntityDataMapField(PlayerDataMap, "m_vecAbsVelocity");
if (!VelocityDataMapField || (VelocityDataMapField.Type !== "vector")
	|| (VelocityDataMapField.ElementCount !== 1) || (VelocityDataMapField.SizeInBytes !== 12)) {
	throw new Error("This SDK does not expose m_vecAbsVelocity as a scalar three-float Vector field.");
}

const strVelocityDataMapFieldPath = VelocityDataMapField.Path;
const Velocity = GetEntityDataMapPropertyVector(PlayerEntity, strVelocityDataMapFieldPath);
if (!Velocity) {
	throw new Error("Unable to resolve the current velocity view.");
}

const VelocitySnapshot = { X: Velocity.X, Y: Velocity.Y, Z: Velocity.Z };
if (!Number.isFinite(VelocitySnapshot.X) || !Number.isFinite(VelocitySnapshot.Y) || !Number.isFinite(VelocitySnapshot.Z)) {
	throw new Error("The current velocity is not finite and cannot be restored safely.");
}

const flTemporaryVelocityZ = Math.fround(VelocitySnapshot.Z + 25);
if (!Number.isFinite(flTemporaryVelocityZ)) {
	throw new Error("The temporary velocity is outside the native float range.");
}

try {
	Velocity.Z = flTemporaryVelocityZ;
	if (Velocity.Z !== flTemporaryVelocityZ) {
		throw new Error("The live velocity view did not expose the native write.");
	}

	LogInfo("%j", {
		Operation: "InspectLiveDataMapVelocity",
		Address: `0x${Velocity.Address.toString(16).toUpperCase()}`,
		Z: Velocity.Z,
	});
} finally {
	Velocity.X = VelocitySnapshot.X;
	Velocity.Y = VelocitySnapshot.Y;
	Velocity.Z = VelocitySnapshot.Z;
}
```

Whole-value setters accept arrays or objects and write the same field storage.

```js
const {
	FindEntityDataMapField,
	GetEntityDataMap,
	GetEntityDataMapPropertyColor,
	SetEntityDataMapPropertyColor,
} = require("entities/datamaps");
const { LogInfo } = require("loggers");
const { Player } = require("players/entity");

const PlayerEntity = Player(1);
if (!PlayerEntity) {
	throw new Error("Expected player 1 to exist.");
}

const PlayerDataMap = GetEntityDataMap(PlayerEntity);
if (!PlayerDataMap) {
	throw new Error("The selected player has no datamap on this SDK.");
}

const ColorDataMapField = FindEntityDataMapField(PlayerDataMap, "m_clrRender");
if (!ColorDataMapField || (ColorDataMapField.Type !== "color32")
	|| (ColorDataMapField.ElementCount !== 1) || (ColorDataMapField.SizeInBytes !== 4)) {
	throw new Error("This SDK does not expose m_clrRender as a scalar four-byte color32 field.");
}

const strColorDataMapFieldPath = ColorDataMapField.Path;
const Color = GetEntityDataMapPropertyColor(PlayerEntity, strColorDataMapFieldPath);
if (!Color) {
	throw new Error("Unable to resolve the current render color view.");
}

const vecPreviousColor = [Color.Red, Color.Green, Color.Blue, Color.Alpha];

try {
	if (!SetEntityDataMapPropertyColor(PlayerEntity, strColorDataMapFieldPath, [80, 160, 255, vecPreviousColor[3]])) {
		throw new Error("Unable to write the render color.");
	}

	// The view captured before the write reads the updated field.
	LogInfo("%j", { Operation: "InspectLiveDataMapColor", Red: Color.Red, Green: Color.Green, Blue: Color.Blue });
} finally {
	if (!SetEntityDataMapPropertyColor(PlayerEntity, strColorDataMapFieldPath, vecPreviousColor)) {
		throw new Error("Unable to restore the render color.");
	}
}
```

## Practical workflows

### Enumerate inputs and keys

Enumerate the current map and its embedded and base maps. Keep records with
either the input or KeyValue bit set.

```js
const {
	GetEntityDataMap,
	GetEntityDataMapFields,
	TypeDescriptionFlags,
} = require("entities/datamaps");
const { LogInfo } = require("loggers");
const { Player } = require("players/entity");

const PlayerEntity = Player(1);
if (!PlayerEntity) {
	throw new Error("Expected player 1 to exist.");
}

const PlayerDataMap = GetEntityDataMap(PlayerEntity);
if (!PlayerDataMap) {
	throw new Error("The selected player has no datamap on this SDK.");
}

const vecEntityDataMapFields = GetEntityDataMapFields(PlayerDataMap, true);
for (const EntityDataMapField of vecEntityDataMapFields) {
	if ((EntityDataMapField.Flags & (TypeDescriptionFlags.Input | TypeDescriptionFlags.Key)) === 0) {
		continue;
	}

	LogInfo("%j", {
		Operation: "InspectDataMapInputOrKey",
		Path: EntityDataMapField.Path,
		ExternalName: EntityDataMapField.ExternalName,
		Type: EntityDataMapField.Type,
		Offset: EntityDataMapField.Offset,
	});
}
```

### Resolve a field by external name

After the map has loaded, look up the class and use the external KeyValue name
to locate its field record.

```js
const { FindEntityDataMapField, GetEntityDataMap } = require("entities/datamaps");
const { LogInfo } = require("loggers");

const BaseEntityDataMap = GetEntityDataMap("CBaseEntity");
if (!BaseEntityDataMap) {
	throw new Error("This SDK does not expose the CBaseEntity datamap.");
}

const TargetNameDataMapField = FindEntityDataMapField(BaseEntityDataMap, "targetname");
if (!TargetNameDataMapField) {
	throw new Error("CBaseEntity has no targetname key on this SDK.");
}

LogInfo("%j", {
	Operation: "InspectDataMapExternalName",
	Name: TargetNameDataMapField.Name,
	ExternalName: TargetNameDataMapField.ExternalName,
	Key: TargetNameDataMapField.Key,
});
```

### Read an entity handle safely

Check that the reflected field is a single SDK handle. Pass its path to keep
the storage metadata. An unresolved handle produces a `null` entity result.

```js
const {
	FindEntityDataMapField,
	GetEntityDataMap,
	GetEntityDataMapPropertyEntity,
} = require("entities/datamaps");
const { Entity } = require("entities/entity");
const { LogInfo } = require("loggers");

const EntityValue = Entity(1);
if (!EntityValue) {
	throw new Error("Expected entity 1 to exist.");
}

const EntityDataMap = GetEntityDataMap(EntityValue);
if (!EntityDataMap) {
	throw new Error("The selected entity has no datamap on this SDK.");
}

const OwnerDataMapField = FindEntityDataMapField(EntityDataMap, "m_hOwnerEntity");
if (!OwnerDataMapField || (OwnerDataMapField.Type !== "entityhandle")
	|| (OwnerDataMapField.ElementCount !== 1) || (OwnerDataMapField.SizeInBytes !== 4)) {
	throw new Error("This SDK does not expose m_hOwnerEntity as a scalar four-byte entity handle.");
}

const strOwnerDataMapFieldPath = OwnerDataMapField.Path;
const OwnerEntity = GetEntityDataMapPropertyEntity(EntityValue, strOwnerDataMapFieldPath);
LogInfo("%j", { Operation: "InspectDataMapOwnerEntity", EntityIndex: OwnerEntity ? OwnerEntity.Index : null });
```

### Inspect character-array metadata and intervals

`FIELD_CHARACTER` metadata with multiple elements identifies an inline byte
array. The string-array getter requires a NUL byte within its selected capacity.
A name selector retains a positive reflected `SizeInBytes` value for that
capacity. An offset selector assumes a readable 256-byte buffer.

This example reports character-array metadata and reads the interval only
after matching its reflected type and size.

```js
const {
	GetEntityDataMap,
	GetEntityDataMapFields,
	GetEntityDataMapPropertyInterval,
} = require("entities/datamaps");
const { Entity } = require("entities/entity");
const { LogInfo } = require("loggers");

function IsCharacterArrayEntityDataMapField(EntityDataMapField) {
	return (EntityDataMapField.Type === "char") && (EntityDataMapField.ElementCount > 1) && (EntityDataMapField.SizeInBytes > 1) && (EntityDataMapField.Path.length > 0);
}

function IsIntervalEntityDataMapField(EntityDataMapField) {
	return (EntityDataMapField.Type === "interval") && (EntityDataMapField.ElementCount === 1) && (EntityDataMapField.SizeInBytes === 8) && (EntityDataMapField.Path.length > 0);
}

const RunStructuredFieldInspection = function RunStructuredFieldInspection() {
	const EntityValue = Entity(1);
	if (!EntityValue) {
		throw new Error("Expected entity 1 to exist.");
	}

	const EntityDataMap = GetEntityDataMap(EntityValue);
	if (!EntityDataMap) {
		throw new Error("The selected entity has no datamap on this SDK.");
	}

	const vecEntityDataMapFields = GetEntityDataMapFields(EntityDataMap, true);
	const CharacterArrayDataMapField = vecEntityDataMapFields.find(IsCharacterArrayEntityDataMapField);
	const IntervalDataMapField = vecEntityDataMapFields.find(IsIntervalEntityDataMapField);
	if (CharacterArrayDataMapField) {
		LogInfo("%j", { Operation: "InspectCharacterArrayMetadata", Path: CharacterArrayDataMapField.Path, SizeInBytes: CharacterArrayDataMapField.SizeInBytes });
	}

	if (IntervalDataMapField) {
		const Interval = GetEntityDataMapPropertyInterval(EntityValue, IntervalDataMapField.Path);
		if (!Interval) {
			throw new Error("Unable to resolve the current interval view.");
		}

		LogInfo("%j", {
			Operation: "InspectLiveDataMapInterval",
			Path: IntervalDataMapField.Path,
			StartText: String(Interval.Start),
			RangeText: String(Interval.Range),
			Address: `0x${Interval.Address.toString(16).toUpperCase()}`,
		});
	}
};

RunStructuredFieldInspection();
```

## Errors and memory safety

- Choose the accessor after checking `Type`, `ElementCount`, `SizeInBytes`, and
  the current SDK layout. Setters write engine memory immediately. Restore
  temporary changes in `finally` while the field remains live.
- `long` follows the C++ ABI. It is 32-bit on Windows and may be 64-bit on
  64-bit Linux. Values wider than 32 bits use `bigint`.
- `longlong`, `ulonglong`, and address access use `bigint` on all supported
  architectures. Address inputs must be nonnegative and fit `uintptr_t`.
- A numeric selector or a field record selected by `Offset` supplies only a
  byte offset. The caller is responsible for allocation bounds. Use a name or
  path to retain reflected type metadata.
- For an inline character array, verify that the entire selected capacity
  belongs to the field. The getter requires a NUL byte inside that capacity.
  See [Typed property API](#typed-property-api) for capacity selection.
- Keep borrowed views and addresses within the lifetime of their engine-owned
  storage. Reacquire them after removal, storage changes, or index reuse.
- Use `CreateEntityDataMapVariant()` for a JavaScript record. Pass an
  engine-supplied native variant address to `CreateEntityDataMapVariantFromAddress()`.
- Input dispatch runs synchronously and can remove or mutate the target before
  returning. Check whether the entity is still valid before using it again.
- Check the required export before calling an SDK-dependent operation.

See [`entities`](entities.md), [`entities/classes`](entities-classes.md),
[`entities/props`](entities-props.md), [`entities/outputs`](entities-outputs.md),
and [`entities/factories`](entities-factories.md) for related entity operations.
Native storage and hook contracts are documented in [`memory`](memory.md) and
[`memory/hooks`](memory-hooks.md).
