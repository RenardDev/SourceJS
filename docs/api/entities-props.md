# `require("entities/props")`

> AI navigation: start with Resolving metadata, then read the access and lifetime rules for the selected property type.

`entities/props` exposes Source's server-class and send-table reflection and
typed access to live entity network properties. It uses `ServerClass`,
`SendTable`, `SendProp`, and `CBaseHandle` from the selected HL2SDK.
[Package entry point](../../packages/sourcejs/entities/props.js) · [Native implementation](../../src/sourcejs/modules/ModuleBindings.cpp)

Call these APIs on the game thread while the referenced metadata and entities
are live. Validate the selected `SendProp` and storage width before reading
or writing. A width mismatch can read unrelated bytes or corrupt entity
storage. Restore temporary changes before the original entity is removed,
and discard reflection records and borrowed vector views when their storage
or metadata expires.

Selectors, component getters, and numeric conversions can execute JavaScript
during the operation. Keep the entity and its storage alive across those
callbacks and any temporary-value restoration.

Property resolution captures the entity handle with its serial and verifies
the handle and base-entity address after descriptor getters. Whole-vector,
`float`, and `double` setters also recheck the identity after component
getters or numeric conversion. This includes explicit generic dispatch and
inferred `float` properties. Those setters throw before writing if the entity
was removed or replaced, even if a replacement occupies the same address.
Conversion exceptions propagate. The recheck uses the captured identity.
Callers remain responsible for keeping borrowed source vectors
and returned views live and for preventing reentrant removal in other setters.

The module is available on SDKs that expose server send properties. On other
SDKs, `require("entities/props")` throws.

## Table of contents

- [Import](#import)
- [Export surface](#export-surface)
- [Reflection records](#reflection-records)
- [SendProp proxy hooks](#sendprop-proxy-hooks)
- [Resolving metadata](#resolving-metadata)
- [Property identifiers](#property-identifiers)
- [Generic access](#generic-access)
- [Typed access](#typed-access)
- [Live vectors](#live-vectors)
- [Entity handles](#entity-handles)
- [Strings and addresses](#strings-and-addresses)
- [Variants](#variants)
- [Send property constants](#send-property-constants)
- [Practical workflows](#practical-workflows)
- [Errors and ownership](#errors-and-ownership)
- [Related modules](#related-modules)

## Import

```js
const {
	GetEntityPropertyInteger,
	GetEntitySendProperty,
	SetEntityPropertyInteger,
} = require("entities/props");
const { LogInfo } = require("loggers");

function ReportEntityPropertyCapabilities() {
	LogInfo("ReportEntityPropertyCapabilities Result=%j", {
		GetEntityPropertyIntegerType: typeof GetEntityPropertyInteger,
		GetEntitySendPropertyType: typeof GetEntitySendProperty,
		SetEntityPropertyIntegerType: typeof SetEntityPropertyInteger,
	});
}

ReportEntityPropertyCapabilities();
```

`require("entities/props")` returns the native module object for the current
plugin context. The package adds `AddSendPropertyHook()` to that object. Use
named imports for the individual operations a plugin needs.

## Export surface

The installed module has 68 top-level exports. The native module contributes
49 functions, `SendPropType`, `SendPropFlags`, and sixteen `SPROP_*` constants.
The package contributes `AddSendPropertyHook()`. Native functions are installed
as own properties with their runtime callback data. `SendPropType.VECTOR_XY`
and the `PropertiesEncodedAgainstTickCount` record field depend on the SDK.

### Reflection

| Export and signature | Result |
| --- | --- |
| `GetServerClasses()` | Returns a point-in-time array of every `ServerClass` record. |
| `FindServerClassByName(strServerClassName)` | Returns the matching `ServerClass`, or `null`. |
| `GetEntityServerClass(Entity)` | Returns the entity's `ServerClass`, or `null`. |
| `GetEntitySendTable(Entity)` | Returns the entity's root `SendTable`, or `null`. |
| `GetSendTable(Value)` | Resolves an entity, server class, or send table and returns its `SendTable`; an unresolved value gives `null`. |
| `GetServerClassProperty(Reference, PropertySelector)` | Resolves an integer direct-property index or a direct/recursive property name and returns its `SendProp`; an unresolved property gives `null`. |
| `GetEntitySendProperty(Entity, strPropertyName)` | Resolves the property against the entity's actual server class, or returns `null`. |
| `GetServerClassProperties(Value)` | Returns a flattened recursive `SendProp[]`; an unresolved value gives `[]`. |
| `FindServerClassPropertyOffset(Reference, strPropertyName)` | Returns the property's complete byte offset relative to the supplied `SendTable`; for a root table or entity, this is relative to the entity base. Returns `-1` when the reference or property cannot be resolved. |

### Proxy hooks

| Export and signature | Result |
| --- | --- |
| `AddSendPropertyHook(nEntityIndex, strPropertyName, Callback)` | Returns a subscription to callbacks after the native value proxy, or `null` when it cannot hook the proxy. |
| `CreateSendPropertyProxyHook(HookDefinition)` | Low-level native factory used by `AddSendPropertyHook()`. Returns a native hook object on success, or `null` if called off the game thread or if the native hook cannot be created. |

### Property values

| Export family | Exact public signature |
| --- | --- |
| Generic read | `GetEntityProperty(Entity, PropertyReference, strPropertyType = undefined)` |
| Generic write | `SetEntityProperty(Entity, PropertyReference, Value, strPropertyType = undefined)` |
| Typed reads | `GetEntityPropertyBoolean`, `GetEntityPropertyCharacter`, `GetEntityPropertyUnsignedCharacter`, `GetEntityPropertyShort`, `GetEntityPropertyUnsignedShort`, `GetEntityPropertyInteger`, `GetEntityPropertyUnsignedInteger`, `GetEntityPropertyLong`, `GetEntityPropertyUnsignedLong`, `GetEntityPropertyLongLong`, `GetEntityPropertyUnsignedLongLong`, `GetEntityPropertyFloat`, `GetEntityPropertyDouble`, `GetEntityPropertyStringAddress`, `GetEntityPropertyStringArray`, `GetEntityPropertyAddress`, `GetEntityPropertyVector`, and `GetEntityPropertyEntity` |
| Typed writes | The matching `SetEntityProperty*` operation for every typed read. |
| Variant descriptor | `CreateEntityPropertyVariant()`, `CreateEntityPropertyVariant(strType)`, or `CreateEntityPropertyVariant(strType, Value)` |

Every successful typed setter returns `true`. Failed validation throws before the write.

### Constants

- `SendPropType` contains `INT`, `FLOAT`, `VECTOR`, optional `VECTOR_XY`,
  `STRING`, `ARRAY`, and `DATA_TABLE` type IDs.
- `SendPropFlags` contains `UNSIGNED`, `COORD`, `NO_SCALE`, `ROUND_DOWN`,
  `ROUND_UP`, `NORMAL`, `EXCLUDE`, `XYZE`, `INSIDE_ARRAY`, `PROXY_ALWAYS_YES`,
  `IS_VECTOR_ELEMENT`, `COLLAPSIBLE`, `COORD_MP`, `COORD_MP_LOW_PRECISION`,
  `COORD_MP_INTEGRAL`, and `CHANGES_OFTEN`.
- Sixteen standalone `SPROP_*` constants use their HL2SDK names.

## Reflection records

Reflection calls return metadata snapshots with borrowed native addresses
as `bigint`. The engine owns the native objects. Reacquire metadata after
a level or server DLL transition.

The native bindings define `Kind`, `Address`, and other metadata fields as
own properties. Constant dictionaries and reflection array entries also use
own properties, so construction bypasses inherited setters. Class-name and
table-name lookup stop at repeated server-class links. Recursive send-table
traversal applies a depth limit.

`GetServerClasses()` checks each class record and rejects invalid or cyclic
links. Numeric property lookup checks send-table and property storage before
reading SDK metadata. Callers must still use live engine objects.

An exception from a selector getter stops fallback reads and lookups. The
binding preserves the original JavaScript exception through native unwinding.
If native code fails without a pending JavaScript exception, the binding
reports a JavaScript error. Resolution writes its native output parameters
only on success, and typed setters leave the property untouched if selection
fails.

### `ServerClass`

| Field | Type | Meaning |
| --- | --- | --- |
| `Kind` | `"serverclass"` | Record discriminator. |
| `Address` | `bigint` | Borrowed native address of the server class. |
| `Name` | `string` | Network class name reported by the active server DLL, or `""` if the SDK supplies no name. |
| `ClassIndex` | `number` | Network class ID as reported by the SDK. |
| `InstanceBaselineIndex` | `number` | Instance-baseline string-table index reported by the SDK. |
| `Table` | `SendTable` | Root send table, including direct properties. |
| `NextAddress` | `bigint` | Borrowed address of the next native server class, or `0n` at the end of the list. |

### `SendTable`

| Field | Type | Meaning |
| --- | --- | --- |
| `Kind` | `"sendtable"` | Record discriminator. |
| `Address` | `bigint` | Borrowed native address of the send table. |
| `Name` | `string` | Table name such as `DT_BasePlayer`, or `""` when the SDK supplies no name. |
| `ServerClassName` | `string` | Owning class name, or `""` when the name is unavailable. |
| `PropertyCount` | `number` | Number of direct properties. |
| `Initialized` | `boolean` | Current SDK initialization flag at record creation. |
| `WriteFlag` | `boolean` | Current SDK write flag at record creation. |
| `PropertiesEncodedAgainstTickCount` | `boolean` | SDK tick-count encoding flag. Present on builds that expose this query. |
| `Properties` | `SendProp[]` | Direct properties. The nested table record on a `SendProp` has an empty array. |

Pass the nested table record to `GetSendTable()` for a new table record with
its direct properties, or to `GetServerClassProperties()` for a flattened
list of its descendant properties.

### `SendProp`

| Field | Type | Meaning |
| --- | --- | --- |
| `Kind` | `"sendprop"` | Record discriminator. |
| `Address` | `bigint` | Borrowed native address of the send property. |
| `ServerClassName` | `string` | Owning class name, or `""` when the name is unavailable. |
| `TableName` | `string` | Name of the table that directly owns this property, or `""` when the name is unavailable. |
| `Index` | `number` | Zero-based property index in the owning table. |
| `Name` | `string` | Direct property name, or `""` when the SDK supplies no name. |
| `Path` | `string` | Recursive path from the requested root table. |
| `Offset` | `number` | Cumulative byte offset from the requested root table; for an entity or server-class root, this is relative to the entity base. |
| `TypeID` | `number` | Selected-SDK `SendPropType` value. |
| `Type` | `string` | `"int"`, `"float"`, `"vector"`, `"string"`, `"array"`, `"datatable"`, or `"unknown"`. `"vectorxy"` is available on SDKs that expose `DPT_VectorXY`. |
| `Flags` | `number` | Bit mask of `SendPropFlags`. |
| `BitCount` | `number` | Network bit count. |
| `LowValue` | `number` | Lower network quantization bound. |
| `HighValue` | `number` | Upper network quantization bound. |
| `ArrayLength` | `number` | Array element count. |
| `ElementStride` | `number` | Array byte stride. |
| `ExcludeDataTableName` | `string` | Excluded table name, or `""`. |
| `ParentArrayPropertyName` | `string` | Parent array property name, or `""`. |
| `HighLowMultiplier` | `number` | SDK quantization multiplier. |
| `Signed` | `boolean` | Whether integer encoding is signed. |
| `ExcludedProperty` | `boolean` | Whether this is an exclusion record. |
| `InsideArray` | `boolean` | Whether this property describes an array element. |
| `ArrayPropertyAddress` | `bigint` | Borrowed address of the array-element send property, or `0n`. |
| `ProxyFunctionAddress` | `bigint` | Value proxy address. `0n` for data-table properties, excluded properties, or an absent value proxy. |
| `DataTableProxyFunctionAddress` | `bigint` | Data-table proxy address. `0n` for other types, excluded properties, or an absent proxy. |
| `ArrayLengthProxyFunctionAddress` | `bigint` | Array-length proxy address. `0n` for other types, excluded properties, or an absent proxy. |
| `DataTable` | `SendTable \| null` | Nested table metadata for `"datatable"` properties, with native address `0n` when the table is absent. Other types use `null`. |

Edits to these metadata snapshots stay in JavaScript. Property getters and
setters access live entity storage, and vector property getters return
borrowed live views. Reacquire metadata when the underlying engine state
changes.

## SendProp proxy hooks

`AddSendPropertyHook(nEntityIndex, strPropertyName, Callback)` takes a positive
entity index, a nonempty property name, and a function. Use the full reflected
path if the short name is ambiguous. It resolves `SendProp::GetProxyFn()` and
registers a post-hook for that property and entity index. An absent value proxy
or failed hook registration returns `null`. The SDK uses a separate proxy ABI
for send tables. [Native hook API](memory-hooks.md)

`Callback` receives `{ EntityIndex, ElementIndex, PropertyName, Value }`.
Return `undefined` or `null` to keep the value. For `"int"`, return an integer
within the property's signed or unsigned encoding range. For `"float"`, return
a finite value representable as a native float. For `"vectorxy"` or `"vector"`,
return an array of two or three such components respectively. The hook rejects
unsupported property types and validates a replacement before writing it.

The replacement applies to the outgoing value for normal recipients. Entity
storage, visibility, and snapshot scheduling remain under engine control. The
JavaScript hook runs on the game thread. Worker-thread calls use the original
proxy value, so complete interception requires a server configuration that
packs entities on the game thread.

Call `Remove()` on the returned handle to detach its callback. It returns
`true` on success or if previously removed, and `false` on failed removal.
Properties sharing a proxy share the underlying native hook until plugin
unload. Use the returned handle for cleanup so other subscriptions remain
active. Entity indices can be reused. Remove the subscription when the entity
leaves to keep it from affecting a later occupant of the slot.

Run this example while entity index `4` has a value proxy for `m_iHealth`.
It caps the transmitted health at `42` until the plugin unloads.

```js
const { AddSendPropertyHook } = require("entities/props");

function ReplaceOutgoingHealth(ProxyResult) {
	const nMaximumOutgoingHealth = 42;
	return (ProxyResult.Value > nMaximumOutgoingHealth) ? nMaximumOutgoingHealth : undefined;
}

const g_HealthHook = AddSendPropertyHook(4, "m_iHealth", ReplaceOutgoingHealth);
if (!g_HealthHook) {
	throw new Error("The entity has no available health proxy.");
}

function Unload() {
	if (!g_HealthHook.Remove()) {
		throw new Error("Could not detach the health proxy callback.");
	}
}

module.exports = { Unload };
```

## Resolving metadata

`GetSendTable()`, `GetServerClassProperties()`, `GetServerClassProperty()`,
and `FindServerClassPropertyOffset()` accept these references.

- A case-sensitive class name from `ServerClass.Name` or table name from
  `ServerClass.Table.Name` or `SendTable.Name`.
- A `ServerClass` or `SendTable` record.
- An entity selector. Use a signed 32-bit entity index as `number`, a live
  Entity wrapper, or a non-negative `bigint` address of a live edict or
  base entity. Entity-specific `GetEntity*` operations use this form.
- A native metadata address as `bigint` for extension integration. The
  resolver matches bare class addresses against registered server classes.
  Other bare metadata addresses are interpreted as send tables. Tag a
  class address explicitly with `{ Kind: "serverclass", Address: unAddress }`
  or a table address with `{ Kind: "sendtable", Address: unAddress }`.

For native addresses, the resolver checks alignment and property-array address
arithmetic. The caller must ensure that the engine object and the entire array
are still live and allocated at those addresses. A stale address can crash the
process. A selector getter that throws stops resolution immediately.

A class or table reference that fails to resolve, including an empty string
or unsupported representation, returns `null`, `[]`, or `-1` according to the
operation. Dedicated name arguments must be nonempty strings when evaluated.
Missing required arguments throw.

```js
const {
	GetServerClassProperties,
	GetServerClasses,
	FindServerClassByName,
	GetSendTable,
	GetServerClassProperty,
	FindServerClassPropertyOffset,
} = require("entities/props");
const { LogInfo } = require("loggers");

function HasServerClassProperties(ServerClass) {
	return GetServerClassProperties(ServerClass.Table).length > 0;
}

function ReportResolvedServerClassMetadata() {
	const vecServerClasses = GetServerClasses();
	const SelectedServerClass = vecServerClasses.find(HasServerClassProperties);
	if (SelectedServerClass === undefined) {
		throw new Error("The server exposes no class with reflected send properties.");
	}

	const ResolvedServerClass = FindServerClassByName(SelectedServerClass.Name);
	const SendTable = GetSendTable(SelectedServerClass);
	if ((ResolvedServerClass === null) || (SendTable === null) || (ResolvedServerClass.Address !== SelectedServerClass.Address)) {
		throw new Error("The reflected server class did not resolve to its native table.");
	}

	const vecServerClassProperties = GetServerClassProperties(SendTable);
	if (vecServerClassProperties.length === 0) {
		throw new Error("The resolved send table exposes no properties.");
	}

	const ServerClassProperty = vecServerClassProperties[0];
	const ResolvedServerClassProperty = GetServerClassProperty(SendTable, ServerClassProperty.Path);
	const nVerifiedPropertyOffset = FindServerClassPropertyOffset(SendTable, ServerClassProperty.Path);
	if ((ResolvedServerClassProperty === null) ||
		(ResolvedServerClassProperty.Offset !== ServerClassProperty.Offset) ||
		(nVerifiedPropertyOffset !== ServerClassProperty.Offset)) {
		throw new Error("Recursive SendProp resolution returned inconsistent metadata.");
	}

	LogInfo("ReportResolvedServerClassMetadata Result=%j", {
		VerifiedPropertyOffset: nVerifiedPropertyOffset,
		ClassName: ResolvedServerClass.Name,
		PropertyPath: ServerClassProperty.Path,
		TableName: SendTable.Name,
		ServerClassCount: vecServerClasses.length,
	});
}

ReportResolvedServerClassMetadata();
```

`GetServerClassProperty(Reference, nPropertyIndex)` looks up a direct property.
`GetServerClassProperty(Reference, strPropertyNameOrPath)` and
`FindServerClassPropertyOffset()` recurse through data tables, including the
conventional `baseclass` chain. `GetServerClassProperties()` includes each
nested property with its accumulated `Path` and `Offset`.

## Property identifiers

Property value accessors accept these forms for `PropertyReference`.

| Form | Example | Use |
| --- | --- | --- |
| Name/path | `"m_iHealth"`, `"baseclass.m_vecOrigin"` | Resolve through the entity's real send table. |
| Byte offset | `HealthProperty.Offset` | Use only after validating metadata for this exact class/SDK. |
| Reflection record | `HealthProperty` | Uses the record's `Offset`. |
| Minimal offset object | `{ Offset: GameData.HealthOffset }` | Extension/gamedata integration with a reviewed layout. |
| Name/path object | `{ Path: "baseclass.m_vecOrigin" }` or `{ Name: "m_iHealth" }` | Resolves against the live send table when the object supplies no usable `Offset`. |

Use the name or path to resolve against the live entity's server class. A
numeric offset or usable `Offset` field selects storage by signed byte offset.
The caller must validate the field type, class layout, and complete storage
range. Address calculation rejects native overflow, underflow, and a zero
address. If an `Offset`, `Path`, or `Name` getter throws, resolution stops
and propagates that exception.

Integer, native-address, floating-point, character, and boolean accessors
check address arithmetic for the entire scalar width and copy bytes with
support for unaligned fields. Boolean reads require the native ABI's one-byte
representation of `false` or `true`. Native C++ exceptions become JavaScript
errors. Callers must still ensure that the addressed storage is allocated,
belongs to the entity, and stays live throughout the operation.

Run the example with a live player at index `1` whose `m_iHealth` field
uses the native storage read by `GetEntityPropertyInteger()`.

```js
const { Entity } = require("entities/entity");
const {
	GetEntityServerClass,
	GetEntitySendTable,
	GetEntitySendProperty,
	GetEntityPropertyInteger,
} = require("entities/props");
const { LogInfo } = require("loggers");

function ReportEntityPropertyIdentifiers() {
	const strHealthPropertyName = "m_iHealth";
	const unPlayerEntityIndex = 1;
	const PlayerEntity = Entity(unPlayerEntityIndex);
	if (PlayerEntity === null) {
		throw new Error(`Entity index ${unPlayerEntityIndex} is not live.`);
	}

	const EntityServerClass = GetEntityServerClass(PlayerEntity);
	const EntitySendTable = GetEntitySendTable(PlayerEntity);
	const HealthProperty = GetEntitySendProperty(PlayerEntity, strHealthPropertyName);
	if ((EntityServerClass === null) || (EntitySendTable === null) || (HealthProperty === null)) {
		throw new Error("The live entity does not expose the expected health SendProp.");
	}

	const nHealthByPropertyName = GetEntityPropertyInteger(PlayerEntity, HealthProperty.Path);
	const nHealthByRecord = GetEntityPropertyInteger(PlayerEntity, HealthProperty);
	const nHealthByPropertyOffset = GetEntityPropertyInteger(PlayerEntity, HealthProperty.Offset);
	if ((nHealthByPropertyName !== nHealthByRecord) || (nHealthByRecord !== nHealthByPropertyOffset)) {
		throw new Error("SendProp identifiers resolved different storage.");
	}

	LogInfo("ReportEntityPropertyIdentifiers Result=%j", {
		HealthByRecord: nHealthByRecord,
		PropertyPath: HealthProperty.Path,
		ServerClassName: EntityServerClass.Name,
		TableName: EntitySendTable.Name,
	});
}

ReportEntityPropertyIdentifiers();
```

## Generic access

`GetEntityProperty(Entity, PropertyReference, strPropertyType = undefined)`
and `SetEntityProperty(Entity, PropertyReference, Value, strPropertyType = undefined)`
infer storage when `strPropertyType` is omitted, `undefined`, or `null`.
Name and path lookups provide metadata for inference. Raw offsets and
selectors with a usable `Offset` use a signed 32-bit integer by default.

| Resolved metadata | Inferred access |
| --- | --- |
| Standard engine integer send proxy | Native signed or unsigned 8-, 16-, 32-, or 64-bit field. The first three widths use `number`. A 64-bit read or write uses `bigint`. |
| `DPT_Float` | Native 32-bit float. |
| `DPT_Vector` or `DPT_VectorXY` | Reads return a live vector view. Writes assign vector components. |
| `DPT_String` | Inline NUL-terminated storage. Reads return a JavaScript string and writes follow the `stringarray` contract. |
| `DPT_DataTable` | Reads return the address of the nested storage as `bigint`. Writes throw because a data table has no scalar storage type. |
| Other metadata | Inference throws. Provide the canonical type for the known storage layout. |

Integer inference uses the engine's `GetStandardSendProxies()` table for
native width and signedness. The network bit count and `SPROP_UNSIGNED`
describe the wire encoding. Custom proxies and missing standard proxies
cannot supply the native storage type. Use explicit `"longlong"` or
`"ulonglong"` for known 64-bit fields on SDKs without standard 64-bit proxies.
Inferred integer access uses the resolved address without rereading selectors.

Inferred integers with metadata support unaligned fields and check the full
storage width. The default integer read for a raw offset requires native
`int` alignment, and inferred float reads require `float` alignment. Scalar
writes check the complete width before copying bytes. Native C++ exceptions
become JavaScript errors. The caller must ensure the field belongs to an
allocated, live entity.

The explicit type names are case-sensitive. Use `"bool"`, `"char"`, `"uchar"`,
`"short"`, `"ushort"`, `"int"`, `"uint"`, `"long"`, `"ulong"`, `"longlong"`,
`"ulonglong"`, `"float"`, `"double"`, `"stringaddress"`, `"stringarray"`,
`"address"`, `"vector"`, `"vectorxy"`, or `"entity"`. Explicit `"address"`
reads return the address value stored in the field as `bigint`. Inferred
data-table reads return the field storage address itself.

Explicit `"vectorxy"` exposes `Address` as `bigint` and components `X` and `Y`.
Writes set only the first two float components, including with a raw offset.
The vector parser reads array indices `0` through `2` or object fields `X`,
`Y`, and `Z`, with `Pitch`, `Yaw`, and `Roll` as the respective fallbacks.
At least one component is required, and omitted components become zero.

Run the example with a live player at index `1` and a verified native
`"int"` layout for `m_iHealth`. It reads, writes, verifies, and restores
the field synchronously while that player remains live.

```js
const { Entity } = require("entities/entity");
const {
	GetEntitySendProperty,
	GetEntityProperty,
	SetEntityProperty,
} = require("entities/props");

function VerifyGenericEntityPropertyAccess() {
	const unPlayerEntityIndex = 1;
	const strHealthPropertyName = "m_iHealth";
	const strHealthPropertyType = "int";
	const nPrimaryTemporaryHealth = 1;
	const nSecondaryTemporaryHealth = 2;

	const PlayerEntity = Entity(unPlayerEntityIndex);
	if (PlayerEntity === null) {
		throw new Error(`Entity index ${unPlayerEntityIndex} is not live.`);
	}

	const HealthProperty = GetEntitySendProperty(PlayerEntity, strHealthPropertyName);
	if (HealthProperty === null) {
		throw new Error("The live entity has no m_iHealth SendProp.");
	}

	const nPreviousHealth = GetEntityProperty(PlayerEntity, HealthProperty, strHealthPropertyType);
	const nTemporaryHealth = (nPreviousHealth === nPrimaryTemporaryHealth) ? nSecondaryTemporaryHealth : nPrimaryTemporaryHealth;

	try {
		if (!SetEntityProperty(PlayerEntity, HealthProperty, nTemporaryHealth, strHealthPropertyType)) {
			throw new Error("The temporary health write failed.");
		}

		if (GetEntityProperty(PlayerEntity, HealthProperty, strHealthPropertyType) !== nTemporaryHealth) {
			throw new Error("The temporary health value was not written to live entity memory.");
		}
	} finally {
		if (!SetEntityProperty(PlayerEntity, HealthProperty, nPreviousHealth, strHealthPropertyType)) {
			throw new Error("The original health value could not be restored.");
		}
	}
}

VerifyGenericEntityPropertyAccess();
```

## Typed access

Typed functions use the storage width selected by the function. Resolve the
property, confirm the actual SDK layout, and call the matching pair.

| Explicit type | Read / write | Getter result and setter input |
| --- | --- | --- |
| `bool` | `GetEntityPropertyBoolean` / `SetEntityPropertyBoolean` | strict `boolean` |
| `char` | `GetEntityPropertyCharacter` / `SetEntityPropertyCharacter` | Reads a string decoded from the stored byte, or `""` for a zero byte. Writes accept an integer `number` in the native `char` range or the first UTF-8 byte of a string. `""` writes zero. |
| `uchar` | `GetEntityPropertyUnsignedCharacter` / `SetEntityPropertyUnsignedCharacter` | Reads a non-negative integer `number`. Writes accept an in-range non-negative `number` or `bigint`. |
| `short` | `GetEntityPropertyShort` / `SetEntityPropertyShort` | Reads an integer `number`. Writes accept an in-range integer `number` or `bigint`. |
| `ushort` | `GetEntityPropertyUnsignedShort` / `SetEntityPropertyUnsignedShort` | Reads a non-negative integer `number`. Writes accept an in-range non-negative `number` or `bigint`. |
| `int` | `GetEntityPropertyInteger` / `SetEntityPropertyInteger` | Reads an integer `number`. Writes accept an in-range integer `number` or `bigint`. |
| `uint` | `GetEntityPropertyUnsignedInteger` / `SetEntityPropertyUnsignedInteger` | Reads a non-negative integer `number`. Writes accept an in-range non-negative `number` or `bigint`. |
| `long` | `GetEntityPropertyLong` / `SetEntityPropertyLong` | With a 32-bit native `long`, reads return `number` and writes accept an in-range integer `number` or `bigint`. With 64-bit `long`, reads and writes use `bigint`. |
| `ulong` | `GetEntityPropertyUnsignedLong` / `SetEntityPropertyUnsignedLong` | Same width-dependent rules as `long`, with non-negative values in the native unsigned range. |
| `longlong` | `GetEntityPropertyLongLong` / `SetEntityPropertyLongLong` | Reads `bigint`. Writes require an in-range `bigint`. |
| `ulonglong` | `GetEntityPropertyUnsignedLongLong` / `SetEntityPropertyUnsignedLongLong` | Reads non-negative `bigint`. Writes require an in-range non-negative `bigint`. |
| `float` | `GetEntityPropertyFloat` / `SetEntityPropertyFloat` | Reads `number`. Writes apply JavaScript numeric conversion and store a finite in-range result as a 32-bit float. |
| `double` | `GetEntityPropertyDouble` / `SetEntityPropertyDouble` | Reads `number`. Writes apply JavaScript numeric conversion and store a finite result as a 64-bit float. |
| `stringaddress` | `GetEntityPropertyStringAddress` / `SetEntityPropertyStringAddress` | Reads the C string at the stored address, or `""` for a null address. Writes require a string and retain its native copy until module shutdown. |
| `stringarray` | `GetEntityPropertyStringArray` / `SetEntityPropertyStringArray` | Reads a NUL-terminated buffer as a JavaScript string. Writes require a string and copy up to `ArrayLength - 1` bytes for a positive reflected `ArrayLength`, or 255 bytes otherwise. Copying stops at the first NUL and zero-pads the remaining buffer, including the final terminator. |
| `address` | `GetEntityPropertyAddress` / `SetEntityPropertyAddress` | Reads the stored address as `bigint`. Writes require a non-negative `bigint` in the native address range. |
| `vector` | `GetEntityPropertyVector` / `SetEntityPropertyVector` | Reads a live view with `Address` (`bigint`), `X`, and `Y`, plus `Z` for three-component storage. Writes accept the array or object component inputs described above. |
| `entity` | `GetEntityPropertyEntity` / `SetEntityPropertyEntity` | Reads a live `Entity` or `null`. Writes accept a live entity, an object with `Index` resolving to a live edict, or a valid packed `uint32` handle supplied directly or as `Handle`, `Value`, or `IntHandle`. A packed handle can be written before it resolves to an entity. |

The helper below maps storage types to their typed accessors. The example uses
the `int` pair for a verified native health property.

The helper rejects non-finite original floating-point values before a temporary
write because the public setters require finite values. It snapshots vector
components, raw entity-handle bits, string addresses, and character bytes.
Inline string arrays round-trip as text. Their padding and any invalid UTF-8
can change on restoration. Keep the callback synchronous and the target and
borrowed storage live throughout the operation. The restoration step can fail.

```js
const { Entity } = require("entities/entity");
const {
	GetEntityPropertyBoolean,
	SetEntityPropertyBoolean,
	GetEntityPropertyCharacter,
	SetEntityPropertyCharacter,
	GetEntityPropertyUnsignedCharacter,
	SetEntityPropertyUnsignedCharacter,
	GetEntityPropertyShort,
	SetEntityPropertyShort,
	GetEntityPropertyUnsignedShort,
	SetEntityPropertyUnsignedShort,
	GetEntityPropertyInteger,
	SetEntityPropertyInteger,
	GetEntityPropertyUnsignedInteger,
	SetEntityPropertyUnsignedInteger,
	GetEntityPropertyLong,
	SetEntityPropertyLong,
	GetEntityPropertyUnsignedLong,
	SetEntityPropertyUnsignedLong,
	GetEntityPropertyLongLong,
	SetEntityPropertyLongLong,
	GetEntityPropertyUnsignedLongLong,
	SetEntityPropertyUnsignedLongLong,
	GetEntityPropertyFloat,
	SetEntityPropertyFloat,
	GetEntityPropertyDouble,
	SetEntityPropertyDouble,
	GetEntityPropertyStringAddress,
	SetEntityPropertyStringAddress,
	GetEntityPropertyStringArray,
	SetEntityPropertyStringArray,
	GetEntityPropertyAddress,
	SetEntityPropertyAddress,
	GetEntityPropertyVector,
	SetEntityPropertyVector,
	GetEntityPropertyEntity,
	SetEntityPropertyEntity,
	GetEntitySendProperty,
} = require("entities/props");

const g_EntityPropertyAccessors = Object.freeze({
	bool: [GetEntityPropertyBoolean, SetEntityPropertyBoolean],
	char: [GetEntityPropertyCharacter, SetEntityPropertyCharacter],
	uchar: [GetEntityPropertyUnsignedCharacter, SetEntityPropertyUnsignedCharacter],
	short: [GetEntityPropertyShort, SetEntityPropertyShort],
	ushort: [GetEntityPropertyUnsignedShort, SetEntityPropertyUnsignedShort],
	int: [GetEntityPropertyInteger, SetEntityPropertyInteger],
	uint: [GetEntityPropertyUnsignedInteger, SetEntityPropertyUnsignedInteger],
	long: [GetEntityPropertyLong, SetEntityPropertyLong],
	ulong: [GetEntityPropertyUnsignedLong, SetEntityPropertyUnsignedLong],
	longlong: [GetEntityPropertyLongLong, SetEntityPropertyLongLong],
	ulonglong: [GetEntityPropertyUnsignedLongLong, SetEntityPropertyUnsignedLongLong],
	float: [GetEntityPropertyFloat, SetEntityPropertyFloat],
	double: [GetEntityPropertyDouble, SetEntityPropertyDouble],
	stringaddress: [GetEntityPropertyStringAddress, SetEntityPropertyStringAddress],
	stringarray: [GetEntityPropertyStringArray, SetEntityPropertyStringArray],
	address: [GetEntityPropertyAddress, SetEntityPropertyAddress],
	vector: [GetEntityPropertyVector, SetEntityPropertyVector],
	entity: [GetEntityPropertyEntity, SetEntityPropertyEntity],
});

function CopyEntityPropertyValue(strPropertyStorageType, EntityPropertyValue) {
	if (((strPropertyStorageType === "float") || (strPropertyStorageType === "double")) && !Number.isFinite(EntityPropertyValue)) {
		throw new RangeError("Temporary property access cannot restore a non-finite floating-point value.");
	}

	if (strPropertyStorageType === "vector") {
		const vecComponents = ("Z" in EntityPropertyValue) ? [EntityPropertyValue.X, EntityPropertyValue.Y, EntityPropertyValue.Z] : [EntityPropertyValue.X, EntityPropertyValue.Y];
		if (!vecComponents.every(Number.isFinite)) {
			throw new RangeError("Temporary property access cannot restore non-finite vector components.");
		}

		return vecComponents;
	}

	return EntityPropertyValue;
}

function WithTemporaryEntityProperty(EntityReference, EntityPropertyReference, strPropertyStorageType, TemporaryEntityPropertyValue, Callback) {
	if ((EntityReference === null) || (typeof EntityReference !== "object") || !EntityReference.Valid || (typeof Callback !== "function")) {
		throw new TypeError("Temporary property access requires a live Entity and a synchronous callback.");
	}

	const nEntityHandleValue = EntityReference.HandleValue;
	const nEntityNetworkSerialNumber = EntityReference.NetworkSerialNumber;
	if (!Number.isInteger(nEntityHandleValue) || !Number.isInteger(nEntityNetworkSerialNumber)) {
		throw new TypeError("The live Entity must expose its handle and network serial number.");
	}

	if ((typeof strPropertyStorageType !== "string") || !Object.hasOwn(g_EntityPropertyAccessors, strPropertyStorageType)) {
		throw new TypeError("Unknown property storage type; use a canonical storage-type string.");
	}

	const [ReadEntityProperty, WriteEntityProperty] = g_EntityPropertyAccessors[strPropertyStorageType];
	let ReadPreviousEntityProperty = ReadEntityProperty;
	let RestoreEntityProperty = WriteEntityProperty;

	if (strPropertyStorageType === "entity") {
		ReadPreviousEntityProperty = GetEntityPropertyUnsignedInteger;
		RestoreEntityProperty = SetEntityPropertyUnsignedInteger;

	} else if (strPropertyStorageType === "stringaddress") {
		ReadPreviousEntityProperty = GetEntityPropertyAddress;
		RestoreEntityProperty = SetEntityPropertyAddress;

	} else if (strPropertyStorageType === "char") {
		ReadPreviousEntityProperty = GetEntityPropertyUnsignedCharacter;
		RestoreEntityProperty = SetEntityPropertyUnsignedCharacter;
	}

	const CurrentEntityPropertyValue = ReadPreviousEntityProperty(EntityReference, EntityPropertyReference);
	const PreviousEntityPropertyValue = CopyEntityPropertyValue(strPropertyStorageType, CurrentEntityPropertyValue);

	try {
		if (!WriteEntityProperty(EntityReference, EntityPropertyReference, TemporaryEntityPropertyValue)) {
			throw new Error(`Unable to write temporary ${strPropertyStorageType} property value.`);
		}

		return Callback(ReadEntityProperty(EntityReference, EntityPropertyReference));
	} finally {
		if (EntityReference.Valid &&
			(EntityReference.HandleValue === nEntityHandleValue) &&
			(EntityReference.NetworkSerialNumber === nEntityNetworkSerialNumber)) {
			if (!RestoreEntityProperty(EntityReference, EntityPropertyReference, PreviousEntityPropertyValue)) {
				throw new Error(`Unable to restore ${strPropertyStorageType} property value.`);
			}
		}
	}
}

function VerifyTemporaryHealthProperty() {
	const unPlayerEntityIndex = 1;
	const strHealthPropertyName = "m_iHealth";
	const nPrimaryTemporaryHealth = 1;
	const nSecondaryTemporaryHealth = 2;

	const PlayerEntity = Entity(unPlayerEntityIndex);
	if (PlayerEntity === null) {
		throw new Error(`Entity index ${unPlayerEntityIndex} is not live.`);
	}

	const HealthProperty = GetEntitySendProperty(PlayerEntity, strHealthPropertyName);
	if (HealthProperty === null) {
		throw new Error("The live entity has no m_iHealth SendProp.");
	}

	const nCurrentHealth = GetEntityPropertyInteger(PlayerEntity, HealthProperty);
	const nTemporaryHealth = (nCurrentHealth === nPrimaryTemporaryHealth) ? nSecondaryTemporaryHealth : nPrimaryTemporaryHealth;

	function VerifyTemporaryHealth(nHealth) {
		if (nHealth !== nTemporaryHealth) {
			throw new Error("The typed health write was not visible in live memory.");
		}
	}

	WithTemporaryEntityProperty(PlayerEntity, HealthProperty, "int", nTemporaryHealth, VerifyTemporaryHealth);
}

VerifyTemporaryHealthProperty();
```

`g_EntityPropertyAccessors` is the example plugin's dispatch table.
`WithTemporaryEntityProperty()` saves the live entity's `HandleValue` and
`NetworkSerialNumber` before writing. It calls `Callback` synchronously and
attempts restoration on return or exception while the entity remains valid
and both identity fields match. Keep the target and borrowed values live
throughout the call. Review the active SDK's range, ownership, and lifetime
rules before applying the helper to a field other than the demonstrated `int`.

The helper copies finite vector components and saves the original entity
handle bits, string address, or character byte through the matching raw
accessor pair. That preserves every packed handle bit even when the typed
entity getter returns `null`. A temporary `"stringaddress"` write retains a
new string until module shutdown, while restoration reinstates the original
address, including `0n`.

A restoration error thrown from `finally` takes precedence over the callback's
result or exception. The separate entity-handle workflow below shows how to
restore a previously resolved valid handle through the typed API.

## Live vectors

`GetEntityPropertyVector()` returns a borrowed view. Reading or assigning a
component accesses entity memory immediately. The own `Address` field is the
address of the first float as `bigint`.

Both typed accessors use two components when a name or path resolves to
`DPT_VectorXY`. The view then exposes `X` and `Y`. The typed accessors use
three components for a numeric offset or a `SendProp` record's `Offset`.
For two-component storage, pass the record's `Path` or use the generic
accessors with explicit type `"vectorxy"`.

`SetEntityPropertyVector()` reads a component array or an object with `X`,
`Y`, and `Z`, with `Pitch`, `Yaw`, and `Roll` as fallbacks. It validates the
components, rechecks entity identity after those reads, and checks the full
native range and alignment before writing. JavaScript side effects during
selector or component evaluation persist if validation fails.

View creation checks float alignment and address arithmetic for all exposed
components. Keep the underlying storage allocated and live while the view is
in use.

```js
const { Entity } = require("entities/entity");
const {
	GetEntitySendProperty,
	GetEntityPropertyVector,
	SetEntityPropertyVector,
} = require("entities/props");
const { LogInfo } = require("loggers");

function VerifyLiveVectorAccess() {
	const unEntityIndex = 1;
	const EntityValue = Entity(unEntityIndex);
	if (EntityValue === null) {
		throw new Error(`Entity index ${unEntityIndex} is not live.`);
	}

	const OriginProperty = GetEntitySendProperty(EntityValue, "m_vecOrigin");
	if ((OriginProperty === null) || (OriginProperty.Type !== "vector")) {
		throw new Error("The live entity has no three-component m_vecOrigin SendProp.");
	}

	const Origin = GetEntityPropertyVector(EntityValue, OriginProperty);
	const flPreviousOriginZ = Origin.Z;
	const vecPreviousOrigin = [Origin.X, Origin.Y, flPreviousOriginZ];
	if (!vecPreviousOrigin.every(Number.isFinite)) {
		throw new RangeError("The original entity origin must be finite before a temporary write.");
	}

	const flTemporaryOriginDelta = 8;
	const flTemporaryOriginZ = Math.fround(flPreviousOriginZ + flTemporaryOriginDelta);

	try {
		Origin.Z = flTemporaryOriginZ;

		if (GetEntityPropertyVector(EntityValue, OriginProperty).Z !== flTemporaryOriginZ) {
			throw new Error("The live vector view did not update entity memory.");
		}
	} finally {
		if (!SetEntityPropertyVector(EntityValue, OriginProperty, vecPreviousOrigin)) {
			throw new Error("The original entity origin could not be restored.");
		}
	}

	LogInfo("VerifyLiveVectorAccess Address=0x%s Result=%j", Origin.Address.toString(16).toUpperCase(), { X: Origin.X, Y: Origin.Y, Z: Origin.Z });
}

VerifyLiveVectorAccess();
```

Release the vector view before the entity can be removed or its index reused.

## Entity handles

Entity-valued properties store a serial-aware `CBaseHandle`.
`GetEntityPropertyEntity()` returns the live `Entity` when its serial matches.
It returns `null` for an invalid or unresolved handle. Use the SDK's invalid
handle representation when interpreting stored bytes. The packed value `0`
can identify an entity.

`SetEntityPropertyEntity()` accepts a live `Entity` or an object whose
`Index` identifies a live edict. It also accepts a packed `uint32` directly
or through `Handle`, `Value`, or `IntHandle`. A packed value must pass the
SDK's handle validity check and can be written before it resolves to an
entity. Use the entity wrapper or `{ Index: nEntityIndex }` when starting
with an entity index so the setter can obtain the correct serial number.

The JavaScript handle is a `uint32`. The native field uses the selected
SDK's `CBaseHandle` width, which can be a 64-bit `unsigned long` on Linux x64.
The typed getter copies the full native field and supports unaligned storage.
The typed setter checks native `CBaseHandle` alignment, the full field
range, and the destination's identity after reading handle/reference
properties. The raw unsigned-integer restoration in the temporary-value
helper requires a verified 32-bit native field.

Selector getters that throw stop the setter and preserve the original
JavaScript exception. A recycled destination is rejected before the write.
The binding translates native C++ exceptions into JavaScript errors. Use
allocated, live entity storage throughout the operation.

Run the example with a verified 32-bit native `m_hOwnerEntity` field.

```js
const { GetAllEntities } = require("entities");
const {
	GetEntitySendProperty,
	GetEntityPropertyEntity,
	GetEntityPropertyUnsignedInteger,
	SetEntityPropertyEntity,
} = require("entities/props");

function VerifyEntityHandleAccess() {
	const strOwnerPropertyName = "m_hOwnerEntity";
	const vecLiveEntities = GetAllEntities();
	let OwnedEntity = null;
	let OwnerProperty = null;
	let PreviousOwnerEntity = null;

	for (const CandidateEntity of vecLiveEntities) {
		const CandidateOwnerProperty = GetEntitySendProperty(CandidateEntity, strOwnerPropertyName);
		if (CandidateOwnerProperty === null) {
			continue;
		}

		const CandidateOwnerEntity = GetEntityPropertyEntity(CandidateEntity, CandidateOwnerProperty);
		if (CandidateOwnerEntity !== null) {
			OwnedEntity = CandidateEntity;
			OwnerProperty = CandidateOwnerProperty;
			PreviousOwnerEntity = CandidateOwnerEntity;
			break;
		}
	}

	if ((OwnedEntity === null) || (OwnerProperty === null) || (PreviousOwnerEntity === null)) {
		throw new Error("No live entity currently has a resolvable m_hOwnerEntity handle.");
	}

	function IsReplacementOwnerCandidate(EntityValue) {
		return (EntityValue.Index !== OwnedEntity.Index) && (EntityValue.Index !== PreviousOwnerEntity.Index);
	}

	const ReplacementOwnerEntity = vecLiveEntities.find(IsReplacementOwnerCandidate);
	if (ReplacementOwnerEntity === undefined) {
		throw new Error("No distinct live entity is available for the handle write example.");
	}

	const nOwnedEntityHandleValue = OwnedEntity.HandleValue;
	const nOwnedEntityNetworkSerialNumber = OwnedEntity.NetworkSerialNumber;
	const unPreviousOwnerHandle = GetEntityPropertyUnsignedInteger(OwnedEntity, OwnerProperty);

	try {
		if (!SetEntityPropertyEntity(OwnedEntity, OwnerProperty, ReplacementOwnerEntity)) {
			throw new Error("The temporary owner handle write failed.");
		}

		const CurrentOwnerEntity = GetEntityPropertyEntity(OwnedEntity, OwnerProperty);
		if ((CurrentOwnerEntity === null) || (CurrentOwnerEntity.Index !== ReplacementOwnerEntity.Index)) {
			throw new Error("The temporary owner handle did not resolve to the replacement entity.");
		}
	} finally {
		if (OwnedEntity.Valid &&
			(OwnedEntity.HandleValue === nOwnedEntityHandleValue) &&
			(OwnedEntity.NetworkSerialNumber === nOwnedEntityNetworkSerialNumber)) {
			if (!SetEntityPropertyEntity(OwnedEntity, OwnerProperty, unPreviousOwnerHandle)) {
				throw new Error("The original owner handle could not be restored.");
			}
		}
	}
}

VerifyEntityHandleAccess();
```

`GetEntityPropertyUnsignedInteger()` captures the original packed owner
handle before the write. Restoring that value preserves the owner's index
and serial even if the old owner is removed. Reading a restored stale handle
returns `null`. The example restores only while the entity containing the
field is valid and its `HandleValue` and `NetworkSerialNumber` still match.

## Strings and addresses

`"stringarray"` accesses an inline NUL-terminated `char[]`. For a property
resolved by name or path, the setter uses the reflected `SendProp.ArrayLength`
when it is positive. Other selectors and metadata without a positive length
use a 256-byte capacity. Use that fallback only with a verified layout that
provides the full buffer. The setter checks the entire address range before
copying, truncates to leave room for the terminator, and zero-fills the rest.

`"stringaddress"` accesses a `char const*` field. The setter retains each
assigned string in game-thread-confined SourceJS storage until module shutdown,
including strings from prior assignments. Allocation failure throws before
writing the field. The accessors check the field's address range and copy the
stored address bytes with support for unaligned fields. A null address reads as
`""`. Clear native references to retained strings before module shutdown.

Both getters require a readable NUL-terminated sequence. For `"stringaddress"`,
that sequence must be at the stored address. Supply live storage with a
terminator within its allocation.

`"address"` accesses a native address-sized field. Reads return the complete
stored address as `bigint`. Writes require a non-negative `bigint` in the
selected platform's `uintptr_t` range.

```js
const {
	GetEntityPropertyAddress,
	GetEntityPropertyStringArray,
	GetEntityPropertyStringAddress,
	SetEntityPropertyStringArray,
	SetEntityPropertyStringAddress,
	SetEntityPropertyAddress,
} = require("entities/props");

function InspectReviewedNativeFields(EntityValue, NativeFieldLayout) {
	return {
		UserDataAddress: GetEntityPropertyAddress(EntityValue, NativeFieldLayout.UserDataAddressProperty),
		BufferText: GetEntityPropertyStringArray(EntityValue, NativeFieldLayout.BufferProperty),
		AddressText: GetEntityPropertyStringAddress(EntityValue, NativeFieldLayout.TextAddressProperty),
	};
}

function UpdateReviewedNativeFields(EntityValue, NativeFieldLayout, NativeFieldValues) {
	const BufferProperty = NativeFieldLayout.BufferProperty;
	const TextAddressProperty = NativeFieldLayout.TextAddressProperty;
	const UserDataAddressProperty = NativeFieldLayout.UserDataAddressProperty;

	if (!SetEntityPropertyStringArray(EntityValue, BufferProperty, NativeFieldValues.BufferText)) {
		throw new Error("The inline string write failed.");
	}

	if (!SetEntityPropertyStringAddress(EntityValue, TextAddressProperty, NativeFieldValues.AddressText)) {
		throw new Error("The string-address write failed.");
	}

	if (!SetEntityPropertyAddress(EntityValue, UserDataAddressProperty, NativeFieldValues.UserDataAddress)) {
		throw new Error("The native address write failed.");
	}
}

module.exports = { InspectReviewedNativeFields, UpdateReviewedNativeFields };
```

Use this pattern with fields verified by an extension or gamedata profile
for the active SDK. `NativeFieldValues.UserDataAddress` must be a non-negative
`bigint` within the native address range. Use a reflected name or path when
it supplies the buffer length. A direct offset requires space for the
256-byte fallback capacity.

Each write takes effect immediately. If a later write fails, earlier changes
remain in place. Keep the entity and its storage live and restore values as
required by each field's ownership contract.

## Variants

`CreateEntityPropertyVariant()`, `CreateEntityPropertyVariant(strType)`, and
`CreateEntityPropertyVariant(strType, Value)` return a JavaScript descriptor
with own `Type` and `Value` properties. Creation bypasses inherited setters.

Omitting the type selects `"int"`. A supplied type must be one of the
canonical names accepted by `GetEntityProperty()` and `SetEntityProperty()`.
Explicit `undefined` and `null` in the first argument throw. Omitting the
second argument stores `null`. A supplied value, including `undefined`, is
stored as passed. Callers validate it against the type when applying it.

```js
const { CreateEntityPropertyVariant } = require("entities/props");
const { LogInfo } = require("loggers");

function VerifyEntityPropertyVariants() {
	const nHealthValue = 100;
	const DestinationValue = { X: 256, Y: -32, Z: 64 };
	const HealthVariant = CreateEntityPropertyVariant("int", nHealthValue);
	const DestinationVariant = CreateEntityPropertyVariant("vector", DestinationValue);
	const EmptyVariant = CreateEntityPropertyVariant();

	if ((HealthVariant.Type !== "int") || (HealthVariant.Value !== nHealthValue)) {
		throw new Error("CreateEntityPropertyVariant() returned unexpected health fields.");
	}

	if ((DestinationVariant.Type !== "vector") || (DestinationVariant.Value !== DestinationValue)) {
		throw new Error("CreateEntityPropertyVariant() returned unexpected vector fields.");
	}

	if ((EmptyVariant.Type !== "int") || (EmptyVariant.Value !== null)) {
		throw new Error("CreateEntityPropertyVariant() returned unexpected default fields.");
	}

	LogInfo("VerifyEntityPropertyVariants Result=%j", { DestinationVariant, EmptyVariant, HealthVariant });
}

VerifyEntityPropertyVariants();
```

For native Source input `variant_t` values, use the datamap API.
[entities/datamaps](entities-datamaps.md)

## Send property constants

### `SendPropType`

| Member | SDK value |
| --- | --- |
| `INT` | `DPT_Int` |
| `FLOAT` | `DPT_Float` |
| `VECTOR` | `DPT_Vector` |
| `VECTOR_XY` | `DPT_VectorXY` on builds that expose it |
| `STRING` | `DPT_String` |
| `ARRAY` | `DPT_Array` |
| `DATA_TABLE` | `DPT_DataTable` |

### `SendPropFlags` and `SPROP_*`

| Member | Standalone constant | HL2SDK meaning |
| --- | --- | --- |
| `UNSIGNED` | `SPROP_UNSIGNED` | Integer data is encoded as unsigned. |
| `COORD` | `SPROP_COORD` | Float or vector data uses world-coordinate encoding independently of the bit count. |
| `NO_SCALE` | `SPROP_NOSCALE` | Floating-point data is encoded without scaling into a range. |
| `ROUND_DOWN` | `SPROP_ROUNDDOWN` | Floating-point high bound is reduced by one quantization unit. |
| `ROUND_UP` | `SPROP_ROUNDUP` | Floating-point low bound increases by one quantization unit. |
| `NORMAL` | `SPROP_NORMAL` | Normal encoding for vectors. TF2 also uses this bit for variable-length integers. |
| `EXCLUDE` | `SPROP_EXCLUDE` | Exclusion descriptor that identifies another property to exclude. |
| `XYZE` | `SPROP_XYZE` | Vector data uses XYZ/exponent encoding. |
| `INSIDE_ARRAY` | `SPROP_INSIDEARRAY` | Array element descriptor omitted from the engine's flattened network property list and referenced by its array. |
| `PROXY_ALWAYS_YES` | `SPROP_PROXY_ALWAYS_YES` | Default data-table proxy always sends data to all clients. |
| `IS_VECTOR_ELEMENT` | `SPROP_IS_A_VECTOR_ELEM` | Automatically set for a vector-element send property. |
| `COLLAPSIBLE` | `SPROP_COLLAPSIBLE` | Zero-offset data table with a stable pointer that can be collapsed during traversal. |
| `COORD_MP` | `SPROP_COORD_MP` | Coordinate encoding with multiplayer-specific handling. |
| `COORD_MP_LOW_PRECISION` | `SPROP_COORD_MP_LOWPRECISION` | Multiplayer coordinate encoding with three fractional bits instead of five. |
| `COORD_MP_INTEGRAL` | `SPROP_COORD_MP_INTEGRAL` | Multiplayer coordinate encoding rounded to integral boundaries. |
| `CHANGES_OFTEN` | `SPROP_CHANGES_OFTEN` | Marks a frequently changed field so it is moved earlier in the send table and gets a smaller index. |

`GetServerClassProperties()` walks stored `SendTable` entries, including
entries with `INSIDE_ARRAY` or `EXCLUDE`. Use both the selected SDK and the
property's `TypeID` to interpret a flag. Bit positions vary across SDKs.
The TF2 SDK aliases `SPROP_VARINT` to the exported `SPROP_NORMAL` value.

```js
const {
	SPROP_UNSIGNED,
	SPROP_COORD,
	SPROP_NOSCALE,
	SPROP_ROUNDDOWN,
	SPROP_ROUNDUP,
	SPROP_NORMAL,
	SPROP_EXCLUDE,
	SPROP_XYZE,
	SPROP_INSIDEARRAY,
	SPROP_PROXY_ALWAYS_YES,
	SPROP_IS_A_VECTOR_ELEM,
	SPROP_COLLAPSIBLE,
	SPROP_COORD_MP,
	SPROP_COORD_MP_LOWPRECISION,
	SPROP_COORD_MP_INTEGRAL,
	SPROP_CHANGES_OFTEN,
	SendPropType,
	SendPropFlags,
} = require("entities/props");
const { LogInfo } = require("loggers");

const g_vecRequiredSendPropertyTypeMembers = Object.freeze(["INT", "FLOAT", "VECTOR", "STRING", "ARRAY", "DATA_TABLE"]);

const g_vecSendPropertyFlagExports = Object.freeze([
	["UNSIGNED", SPROP_UNSIGNED],
	["COORD", SPROP_COORD],
	["NO_SCALE", SPROP_NOSCALE],
	["ROUND_DOWN", SPROP_ROUNDDOWN],
	["ROUND_UP", SPROP_ROUNDUP],
	["NORMAL", SPROP_NORMAL],
	["EXCLUDE", SPROP_EXCLUDE],
	["XYZE", SPROP_XYZE],
	["INSIDE_ARRAY", SPROP_INSIDEARRAY],
	["PROXY_ALWAYS_YES", SPROP_PROXY_ALWAYS_YES],
	["IS_VECTOR_ELEMENT", SPROP_IS_A_VECTOR_ELEM],
	["COLLAPSIBLE", SPROP_COLLAPSIBLE],
	["COORD_MP", SPROP_COORD_MP],
	["COORD_MP_LOW_PRECISION", SPROP_COORD_MP_LOWPRECISION],
	["COORD_MP_INTEGRAL", SPROP_COORD_MP_INTEGRAL],
	["CHANGES_OFTEN", SPROP_CHANGES_OFTEN],
]);

function VerifySendPropertyConstants() {
	for (const strTypeMember of g_vecRequiredSendPropertyTypeMembers) {
		if (!Object.hasOwn(SendPropType, strTypeMember)) {
			throw new Error(`Missing send-property type member: ${strTypeMember}.`);
		}
	}

	for (const [strFlagMember, unStandaloneFlagValue] of g_vecSendPropertyFlagExports) {
		if ((typeof unStandaloneFlagValue !== "number") ||
			!Object.hasOwn(SendPropFlags, strFlagMember) ||
			(SendPropFlags[strFlagMember] !== unStandaloneFlagValue)) {
			throw new Error(`Mismatched send-property flag: ${strFlagMember}.`);
		}
	}

	LogInfo("VerifySendPropertyConstants Result=%j", { SendPropertyTypeMembers: Object.keys(SendPropType) });
}

VerifySendPropertyConstants();
```

Use a bitwise test to check a flag on a reflected property.

```js
const { GetEntitySendProperty, SendPropFlags } = require("entities/props");
const { Entity } = require("entities/entity");
const { LogInfo } = require("loggers");

function InspectHealthSendProperty() {
	const unEntityIndex = 1;
	const strHealthPropertyName = "m_iHealth";

	const EntityValue = Entity(unEntityIndex);
	if (EntityValue === null) {
		throw new Error(`Entity index ${unEntityIndex} is not live.`);
	}

	const HealthProperty = GetEntitySendProperty(EntityValue, strHealthPropertyName);
	if (HealthProperty === null) {
		throw new Error("The live entity has no m_iHealth SendProp.");
	}

	const bHealthIsUnsigned = (HealthProperty.Flags & SendPropFlags.UNSIGNED) !== 0;
	const bHealthChangesOften = (HealthProperty.Flags & SendPropFlags.CHANGES_OFTEN) !== 0;

	LogInfo("InspectHealthSendProperty Result=%j", {
		HealthChangesOften: bHealthChangesOften,
		HealthIsUnsigned: bHealthIsUnsigned,
		PropertyPath: HealthProperty.Path,
		PropertyType: HealthProperty.Type,
	});
}

InspectHealthSendProperty();
```

## Practical workflows

### Find every vector property on one entity

```js
const { Entity } = require("entities/entity");
const {
	GetEntitySendTable,
	SendPropType,
	GetServerClassProperties,
} = require("entities/props");
const { LogInfo } = require("loggers");

function FindEveryVectorPropertyOnOneEntity() {
	const unEntityIndex = 1;
	const EntityValue = Entity(unEntityIndex);
	if (EntityValue === null) {
		throw new Error(`Entity index ${unEntityIndex} is not live.`);
	}

	const SendTable = GetEntitySendTable(EntityValue);
	if (SendTable === null) {
		throw new Error("The live entity has no reflected send table.");
	}

	const setVectorTypeIDs = new Set([SendPropType.VECTOR]);
	if (Object.hasOwn(SendPropType, "VECTOR_XY")) {
		setVectorTypeIDs.add(SendPropType.VECTOR_XY);
	}

	for (const Property of GetServerClassProperties(SendTable)) {
		if (!setVectorTypeIDs.has(Property.TypeID)) {
			continue;
		}

		const strPropertyAddress = Property.Address.toString(16).toUpperCase();
		LogInfo("FindVectorProperty Address=0x%s Result=%j", strPropertyAddress, { PropertyPath: Property.Path, PropertyOffset: Property.Offset });
	}
}

FindEveryVectorPropertyOnOneEntity();
```

### Apply and restore a movement multiplier

Run the example with a live player at index `1` and a verified native float
field for `m_flLaggedMovementValue`. Keep the player live through restoration.

```js
const { Entity } = require("entities/entity");
const {
	GetEntitySendProperty,
	GetEntityPropertyFloat,
	SetEntityPropertyFloat,
} = require("entities/props");

function ApplyAndRestoreMovementMultiplier() {
	const unPlayerEntityIndex = 1;
	const strMovementPropertyName = "m_flLaggedMovementValue";
	const flNormalMovementMultiplier = 1;
	const flReducedMovementMultiplier = 0.75;

	const PlayerEntity = Entity(unPlayerEntityIndex);
	if (PlayerEntity === null) {
		throw new Error(`Entity index ${unPlayerEntityIndex} is not live.`);
	}

	const MovementProperty = GetEntitySendProperty(PlayerEntity, strMovementPropertyName);
	if ((MovementProperty === null) || (MovementProperty.Type !== "float")) {
		throw new Error("The live entity has no float m_flLaggedMovementValue SendProp.");
	}

	const flPreviousMultiplier = GetEntityPropertyFloat(PlayerEntity, MovementProperty);
	if (!Number.isFinite(flPreviousMultiplier)) {
		throw new RangeError("The original movement multiplier must be finite before a temporary write.");
	}

	const flTemporaryMultiplier = (flPreviousMultiplier === flReducedMovementMultiplier) ? flNormalMovementMultiplier : flReducedMovementMultiplier;

	try {
		if (!SetEntityPropertyFloat(PlayerEntity, MovementProperty, flTemporaryMultiplier)) {
			throw new Error("The temporary movement multiplier write failed.");
		}

		if (GetEntityPropertyFloat(PlayerEntity, MovementProperty) !== flTemporaryMultiplier) {
			throw new Error("The temporary movement multiplier was not written to live memory.");
		}
	} finally {
		if (!SetEntityPropertyFloat(PlayerEntity, MovementProperty, flPreviousMultiplier)) {
			throw new Error("The original movement multiplier could not be restored.");
		}
	}
}

ApplyAndRestoreMovementMultiplier();
```

### Diagnose property differences between classes

```js
const {
	GetServerClassProperties,
	FindServerClassByName,
	GetServerClasses,
} = require("entities/props");
const { LogInfo } = require("loggers");

function HasServerClassProperties(ServerClass) {
	return GetServerClassProperties(ServerClass).length > 0;
}

function CollectServerClassPropertyPaths(strServerClassName) {
	const ServerClass = FindServerClassByName(strServerClassName);
	if (ServerClass === null) {
		throw new Error(`Server class disappeared during comparison: ${strServerClassName}.`);
	}

	return new Set(GetServerClassProperties(ServerClass).map(Property => Property.Path));
}

function DiagnosePropertyDifferencesBetweenClasses() {
	const unMinimumComparableServerClassCount = 2;
	const unMaximumReportedPropertyPathCount = 20;

	const vecComparableServerClasses = GetServerClasses().filter(HasServerClassProperties);
	if (vecComparableServerClasses.length < unMinimumComparableServerClassCount) {
		throw new Error(`The server exposes fewer than ${unMinimumComparableServerClassCount} classes with send properties.`);
	}

	const FirstServerClass = vecComparableServerClasses[0];
	const SecondServerClass = vecComparableServerClasses[1];
	const setFirstServerClassPropertyPaths = CollectServerClassPropertyPaths(FirstServerClass.Name);
	const setSecondServerClassPropertyPaths = CollectServerClassPropertyPaths(SecondServerClass.Name);
	const vecFirstServerClassOnlyPropertyPaths = [];

	for (const strPropertyPath of setFirstServerClassPropertyPaths) {
		if (!setSecondServerClassPropertyPaths.has(strPropertyPath)) {
			vecFirstServerClassOnlyPropertyPaths.push(strPropertyPath);
		}
	}

	LogInfo("DiagnosePropertyDifferencesBetweenClasses Result=%j", {
		FirstServerClassOnlyPropertyPaths: vecFirstServerClassOnlyPropertyPaths.slice(0, unMaximumReportedPropertyPathCount),
		FirstServerClassName: FirstServerClass.Name,
		SecondServerClassName: SecondServerClass.Name,
	});
}

DiagnosePropertyDifferencesBetweenClasses();
```

## Errors and ownership

- Import throws when the SDK lacks native send-property support. Reflection
  operations that require `IServerGameDLL` throw when it is unavailable.
- Argument validation failures throw JavaScript exceptions. A valid lookup
  with no match returns `null`, `[]`, or `-1` according to the operation.
- The engine owns reflection addresses. Use borrowed vector views only
  while the entity and its storage are live.
- Use string-address writes for verified `char const*` fields. The assigned
  string's address stays valid until module shutdown.
- `SetEntityProperty*` writes engine memory immediately. Replication and
  callbacks follow the engine's normal processing. Restore temporary values
  explicitly in the plugin before the target storage becomes invalid.
- Revalidate raw offsets and native storage widths after a game update.

## Related modules

- Class collections and generators built on the same reflection records. [entities/classes](entities-classes.md)
- The Entity factory and decorated property methods. [entities/entity](entities-entity.md)
- Non-networked fields, native `variant_t`, inputs, and outputs. [entities/datamaps](entities-datamaps.md)
- Conversions between entities, edicts, base handles, and addresses. [entities/helpers](entities-helpers.md)
- Reusable native vector and matrix types. [mathlib](mathlib.md)
- Declarative layouts for extension-owned native structures. [memory/manager](memory-manager.md)
