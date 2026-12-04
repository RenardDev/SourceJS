# `require("entities/classes")`

> Use the table of contents to find current entity queries and the server-class, send-table, and sendprop contracts.

The [`entities/classes` package](../../packages/sourcejs/entities/classes.js)
extends the native module registered in
[`ModuleBindings.cpp`](../../src/sourcejs/modules/ModuleBindings.cpp). It
provides queries for classes currently present in the edict array and
reflection over SDK `ServerClass`, `SendTable`, and `SendProp` data.

The entity runtime installs `GetEntityClassNames()`, `GetEntitiesByClassName()`,
and `GetEntityClassName()`. Native reflection is installed when the build
defines `SOURCEJS_HAS_SENDPROPS`. The package adds its reflection collection
and helpers when `GetServerClasses()` is available.

## Table of contents

- [Module contract](#module-contract)
- [Current entity classes](#current-entity-classes)
- [Server-class reflection](#server-class-reflection)
- [Reflection object fields](#reflection-object-fields)
- [Send tables and properties](#send-tables-and-properties)
- [Inheritance](#inheritance)
- [Generators](#generators)
- [SERVER_CLASSES collection](#server_classes-collection)
- [Using reflection with entities](#using-reflection-with-entities)
- [Lifecycle and common mistakes](#lifecycle-and-common-mistakes)
- [Export reference](#export-reference)

## Module contract

```js
const { GetEntitiesByClassName, GetEntityClassName, GetEntityClassNames, GetServerClasses } = require("entities/classes");
const { LogInfo } = require("loggers");

for (const [strOperationName, Operation] of [
	["GetEntitiesByClassName", GetEntitiesByClassName],
	["GetEntityClassName", GetEntityClassName],
	["GetEntityClassNames", GetEntityClassNames],
]) {
	if (typeof Operation !== "function") {
		throw new Error(`Missing mandatory entities/classes.${strOperationName}().`);
	}
}

const bReflectionAvailable = typeof GetServerClasses === "function";
LogInfo("%j", { Operation: "InspectEntityClassCapabilities", ReflectionAvailable: bReflectionAvailable });
```

The module exposes these additional names when reflection is available.

- `SERVER_CLASSES`
- `ServerClassCollection`
- `ServerClassGenerator`
- `GetServerClassBaseClassNames`
- `GetEntitySendProperty`
- `FindServerClassPropertyOffset`
- `FindServerClassByName`
- `FindServerClass`
- `GetServerClassProperty`
- `GetSendTable`
- `GetServerClassProperties`
- `GetServerClasses`
- `GetServerClassSendTable`
- `GetEntityServerClass`

Check for reflection at plugin load if you support multiple SDKs. Native
reflection callbacks are own exports with runtime callback data, installed
without invoking inherited setters.

## Current entity classes

### `GetEntityClassNames()`

Scans the current edict range and returns each nonempty class name once,
ordered by the first entity index where it appears.

The returned array has own indexed data properties, so inherited numeric setters cannot intercept its entries.

### `GetEntitiesByClassName(strClassName)`

Returns native wrappers for current nonfree edicts whose class name matches
`strClassName` exactly, in entity-index order. Matching is case-sensitive.
The name must be a nonempty primitive string. Use
[`entities/entity`](entities-entity.md) for the convenience methods.

Array entries are own data properties. Both queries publish an array only
after construction succeeds. A checked construction failure can return
`undefined`, and caught C++ exceptions become JavaScript errors. Entity
wrappers still depend on the current edict lifetime.

Checked native array, string, or reflection-record construction can return `undefined` without a pending exception. Validate results before reading fields, destructuring, or iterating; this is distinct from a valid empty array, an empty class name, or a documented `null` lookup result. Existing exceptions propagate, and no partially constructed array is published.

### `GetEntityClassName(EntityValue)`

Accepts a primitive integer within the native `int` range, or an object whose
`Index` meets that contract. Returns the current edict class name. A missing
or free edict, or a null native name, produces an empty string. Omitting the
argument throws. All three current-class queries require entity globals.

If the input object's `Index` getter throws, the original exception is propagated before the native edict lookup is attempted.

```js
const { GetEntitiesByClassName, GetEntityClassName, GetEntityClassNames } = require("entities/classes");
const { LogInfo } = require("loggers");

const vecCurrentClassNames = GetEntityClassNames();
if (!Array.isArray(vecCurrentClassNames)) {
	throw new Error("GetEntityClassNames() did not return an array.");
}

const strExpectedClassName = "prop_dynamic";
const vecDynamicEntities = GetEntitiesByClassName(strExpectedClassName);
if (!Array.isArray(vecDynamicEntities)) {
	throw new Error("GetEntitiesByClassName() did not return an array.");
}

for (const CurrentEntity of vecDynamicEntities) {
	const strClassName = GetEntityClassName(CurrentEntity);
	if (typeof strClassName !== "string") {
		throw new Error("GetEntityClassName() did not return a class name.");
	}

	if (strClassName !== strExpectedClassName) {
		throw new Error(`Entity ${CurrentEntity.Index} changed class during the scan.`);
	}
}

const vecEntityIndexes = vecDynamicEntities.map((CurrentEntity) => CurrentEntity.Index);
LogInfo("%j", { Operation: "ScanEntityClasses", Names: vecCurrentClassNames, EntityIndexes: vecEntityIndexes });
```

Resolve current entities and verify their identity before reusing indexes
from an earlier scan.

## Server-class reflection

### `GetServerClasses()`

Walks `IServerGameDLL::GetAllServerClasses()` in linked-list order and returns
an array of native-origin `ServerClass` records. An empty list produces
`[]`. An unavailable server-game interface, invalid links, cycles, or
array-index overflow throw before a result is published.

### `FindServerClass(strServerClassName)`

Requires a nonempty primitive string. Returns the first exact, case-sensitive
match or `null`. Invalid arguments or an unavailable server-game interface
throw. `FindServerClassByName(strServerClassName)` calls the same native binding.

### `GetEntityServerClass(EntityValue)`

Accepts a signed 32-bit entity index, an object with an integer `Index`, or
a verified live edict or `CBaseEntity` address as a `bigint`. A missing
argument throws. Returns the entity's `ServerClass` or `null` when the lookup
safely fails or the entity has no networkable server class. The address
path can follow an unsuccessful index lookup. Verify native type and lifetime
before supplying an address.

```js
const { FindServerClass, GetServerClasses } = require("entities/classes");
const { LogInfo } = require("loggers");

if ((typeof GetServerClasses !== "function") || (typeof FindServerClass !== "function")) {
	throw new Error("This SDK does not expose server-class reflection.");
}

const vecServerClasses = GetServerClasses();
if (!Array.isArray(vecServerClasses)) {
	throw new Error("GetServerClasses() did not return an array.");
}

const DynamicPropClass = FindServerClass("CDynamicProp");
if (!DynamicPropClass || (DynamicPropClass.Kind !== "serverclass")) {
	throw new Error("CDynamicProp reflection is unavailable.");
}

const SendTable = DynamicPropClass.Table;
if (!SendTable || (SendTable.Address === 0n)) {
	throw new Error("The CDynamicProp send table is unavailable.");
}

LogInfo("%j", { Operation: "InspectServerClass", Count: vecServerClasses.length, ClassIndex: DynamicPropClass.ClassIndex, TableName: SendTable.Name });
```

Each native call builds new records from SDK metadata. Re-query them after
map or server-DLL lifecycle changes.

## Reflection object fields

Addresses are opaque, process-local `bigint` values. `0n` represents a
native null address. Reacquire addresses after server-DLL lifecycle changes.
The SDK owns the native structures. The record's JavaScript fields are copies.

### `ServerClass`

| Field | Type | Meaning |
| --- | --- | --- |
| `Kind` | `string` | Always `"serverclass"` |
| `Address` | `bigint` | Native `ServerClass*` address |
| `Name` | `string` | Network server-class name |
| `ClassIndex` | `number` | Selected SDK class ID |
| `InstanceBaselineIndex` | `number` | Current instance-baseline index |
| `Table` | `SendTable` | Root send table with direct properties. A missing native table produces a record with `Address: 0n` and an empty `Properties` array. |
| `NextAddress` | `bigint` | Native next-class address or `0n` |

### `SendTable`

| Field | Type | Meaning |
| --- | --- | --- |
| `Kind` | `string` | Always `"sendtable"` |
| `Address` | `bigint` | Native `SendTable*` address |
| `Name` | `string` | Data-table name such as `DT_BaseEntity` |
| `ServerClassName` | `string` | Owning server-class name, or `""` when unavailable. |
| `PropertyCount` | `number` | Number of direct properties |
| `Initialized` | `boolean` | SDK initialization state |
| `WriteFlag` | `boolean` | SDK write flag |
| `PropertiesEncodedAgainstTickCount` | `boolean` | Omitted when `SOURCEJS_OLD_CONSOLE_API` is defined |
| `Properties` | `SendProp[]` | Direct properties for a top-level table object |

A nested `SendProp.DataTable` reports its `PropertyCount` with an empty
`Properties` array. Call `GetSendTable(ValueServerClassOrSendTableOrEntity)`
for a fresh record with direct properties. Call
`GetServerClassProperties(ValueServerClassOrSendTableOrEntity)` for a new
flattened recursive array. Both calls require an argument.

### `SendProp`

| Field | Type | Meaning |
| --- | --- | --- |
| `Kind` | `string` | Always `"sendprop"` |
| `Address` | `bigint` | Native `SendProp*` address |
| `ServerClassName` | `string` | Owning server-class name, or `""` when unavailable. |
| `TableName` | `string` | Directly owning table name, or `""` when unavailable. |
| `Index` | `number` | Direct property index inside `TableName` |
| `Name` | `string` | Direct SDK property name |
| `Path` | `string` | Path from the search root. Single-property baseclass fallback can reset the root. |
| `Offset` | `number` | Byte offset from the search root; direct table properties use their SDK offset, recursive results accumulate parent offsets, and single-property baseclass fallback can reset the root |
| `TypeID` | `number` | Raw selected SDK `SendPropType` value |
| `Type` | `string` | Canonical type name such as `int`, `float`, `vector`, `string`, `array`, or `datatable` |
| `Flags` | `number` | Raw `SPROP_*` mask |
| `BitCount` | `number` | Network encoding bit count |
| `LowValue` | `number` | Network encoding lower bound |
| `HighValue` | `number` | Network encoding upper bound |
| `ArrayLength` | `number` | Array element count |
| `ElementStride` | `number` | Array element byte stride |
| `ExcludeDataTableName` | `string` | Excluded data-table name, or `""` when absent. |
| `ParentArrayPropertyName` | `string` | Parent array property name, or `""` when absent. |
| `HighLowMultiplier` | `number` | SDK encoding multiplier |
| `Signed` | `boolean` | The SDK's `SendProp::IsSigned()` result. In L4D2 this reflects whether `SPROP_UNSIGNED` is clear. |
| `ExcludedProperty` | `boolean` | Whether the property is an exclude marker |
| `InsideArray` | `boolean` | Whether the property is an array element descriptor |
| `ArrayPropertyAddress` | `bigint` | Native array-property address or `0n` |
| `ProxyFunctionAddress` | `bigint` | Proxy address for a non-excluded property outside the `datatable` type, or `0n`. |
| `DataTableProxyFunctionAddress` | `bigint` | Proxy address for a non-excluded `datatable` property, or `0n`. |
| `ArrayLengthProxyFunctionAddress` | `bigint` | Length proxy address for a non-excluded `array` property, or `0n`. |
| `DataTable` | `SendTable \| null` | Nested record for a `datatable` property, otherwise `null`. A missing native table uses `Address: 0n`. |

```js
const { FindServerClass } = require("entities/classes");
const { LogInfo } = require("loggers");

const ServerClass = FindServerClass("CDynamicProp");
if (!ServerClass) {
	throw new Error("CDynamicProp reflection is unavailable.");
}

const SendTable = ServerClass.Table;
if (!SendTable || (SendTable.Address === 0n)) {
	throw new Error("The CDynamicProp send table is unavailable.");
}

const PropertyDescriptor = SendTable.Properties.find((Candidate) => Candidate.Name === "m_bDisabled");
if (!PropertyDescriptor || (typeof PropertyDescriptor.Address !== "bigint") || (typeof PropertyDescriptor.TypeID !== "number")) {
	throw new Error("Expected sendprop metadata is unavailable.");
}

LogInfo("%j", {
	Operation: "InspectSendProperty",
	Path: PropertyDescriptor.Path,
	TableName: PropertyDescriptor.TableName,
	Type: PropertyDescriptor.Type,
	Offset: PropertyDescriptor.Offset,
});
```

## Send tables and properties

### `GetSendTable(ValueServerClassOrSendTableOrEntity)`

Returns a populated table from a server-class or send-table name,
a reflection record, or an `EntityValue`. Resolution tries an entity
first, then a server class, then a send table. A signed 32-bit integer
selects an entity index. A verified `bigint` address can identify an edict,
`CBaseEntity`, `ServerClass`, or `SendTable`.

A missing argument or server-game interface throws. A failed lookup that
can be reported safely returns `null`. Supply live engine addresses of the
documented types.

### `GetServerClassSendTable(EntityValue)`

Accepts the same integer, `Index` object, and live `bigint` entity address
as `GetEntityServerClass()`. A missing argument throws. Returns a fresh
populated table, or `null` if lookup safely fails or the entity lacks a
server class or send table.

```js
const { GetEntitiesByClassName, GetEntityServerClass, GetSendTable, GetServerClassSendTable } = require("entities/classes");
const { LogInfo } = require("loggers");

const vecDynamicEntities = GetEntitiesByClassName("prop_dynamic");
if (!Array.isArray(vecDynamicEntities)) {
	throw new Error("GetEntitiesByClassName() did not return an array.");
}

const [CurrentEntity] = vecDynamicEntities;
if (!CurrentEntity) {
	throw new Error("The current map has no prop_dynamic entity.");
}

const ServerClass = GetEntityServerClass(CurrentEntity);
if (!ServerClass) {
	throw new Error("The prop_dynamic has no networked server class.");
}

const TableByClass = GetSendTable(ServerClass);
const TableByEntity = GetServerClassSendTable(CurrentEntity);
if (!TableByClass || !TableByEntity || (TableByClass.Name !== TableByEntity.Name)) {
	throw new Error("Entity network reflection is inconsistent.");
}

LogInfo("%j", { Operation: "CompareEntitySendTables", EntityIndex: CurrentEntity.Index, ClassName: ServerClass.Name, TableName: TableByEntity.Name });
```

### `GetServerClassProperty(ValueServerClassOrSendTableOrEntity, ValuePropertyNameOrIndex)`

Resolves its first argument as `GetSendTable()` does. A nonempty string
selects a name or path. A signed 32-bit integer selects a direct property
index. A failed lookup that can be reported safely, an unknown name, or an
index outside the direct property count returns `null`.

Both arguments and the server-game interface are required. The binding
validates the selector after table resolution. Invalid types, empty names,
and integers outside the signed 32-bit range throw at that stage.

### `GetEntitySendProperty(EntityValue, strPropertyName)`

Accepts the same entity forms and address restrictions as
`GetEntityServerClass()`. Searches the live entity's current server class
for one named property. Both arguments are required. A failed entity
lookup, missing server class or table, or unknown property returns `null`
when the failure can be reported safely. The binding validates the nonempty
primitive string name after resolving the table.

### `GetServerClassProperties(ValueServerClassOrSendTableOrEntity)`

Resolves its argument as `GetSendTable()` does. Returns a flattened recursive
array with `Path` and `Offset` relative to the requested root. Recursion skips
the children of excluded datatable properties. A safe lookup failure or
class without a send table returns `[]`. A missing argument or interface throws.

The collector accepts depths `0` through `32`. A greater depth, invalid table
or property storage, accumulated offset outside the signed `int` range,
array-index overflow, or failed result construction aborts the collection.
It preserves a pending JavaScript exception or throws an error. It returns
the array only after the full traversal succeeds.

### `FindServerClassPropertyOffset(ValueServerClassOrSendTableOrEntity, strPropertyName)`

Resolves its first argument as `GetSendTable()` does. Returns the byte
offset found by the name or path search, or `-1` for a safe lookup failure
or unknown property. Both arguments and the server-game interface are
required. The binding validates the nonempty primitive string name after
resolving the table.

The three single-property name lookups use a case-sensitive depth-first
search and stop at the first matching direct name or dotted path. The
search accumulates parent paths and offsets up to depth `32`. It skips
excluded datatable children and branches with offsets outside the signed
`int` range.

On a miss, the fallback follows the first direct `baseclass` datatable by
name and type, including an excluded match. It retries up to `32` base
tables, resetting the starting offset and path each time. Interpret a
fallback result relative to the base table used for that retry.

```js
const {
	FindServerClassPropertyOffset,
	GetEntitiesByClassName,
	GetEntitySendProperty,
	GetSendTable,
	GetServerClassProperties,
	GetServerClassProperty,
} = require("entities/classes");
const { LogInfo } = require("loggers");

const vecDynamicEntities = GetEntitiesByClassName("prop_dynamic");
if (!Array.isArray(vecDynamicEntities)) {
	throw new Error("GetEntitiesByClassName() did not return an array.");
}

const [CurrentEntity] = vecDynamicEntities;
if (!CurrentEntity) {
	throw new Error("The current map has no prop_dynamic entity.");
}

const SendTable = GetSendTable("CDynamicProp");
if (!SendTable) {
	throw new Error("CDynamicProp send-table reflection is unavailable.");
}

const strHealthPropertyName = "m_iHealth";
const HealthProperty = GetServerClassProperty(SendTable, strHealthPropertyName);
const FirstDirectProperty = GetServerClassProperty(SendTable, 0);
const EntityHealthProperty = GetEntitySendProperty(CurrentEntity, strHealthPropertyName);
const vecProperties = GetServerClassProperties(SendTable);
if (!Array.isArray(vecProperties)) {
	throw new Error("GetServerClassProperties() did not return an array.");
}

const nHealthOffset = FindServerClassPropertyOffset(SendTable, strHealthPropertyName);
if (!HealthProperty || !EntityHealthProperty || !FirstDirectProperty || (HealthProperty.Offset !== nHealthOffset)) {
	throw new Error("Recursive m_iHealth resolution failed.");
}

LogInfo("%j", { Operation: "FindSendProperties", FirstDirectProperty: FirstDirectProperty.Name, Path: HealthProperty.Path, PropertyCount: vecProperties.length });
```

Use the metadata to select a typed entity getter or setter from
[`entities/props`](entities-props.md). Follow that operation's type, lifetime,
and range contract. Interpret each reflected offset relative to its search root.

## Inheritance

### `GetServerClassBaseClassNames(ServerClassReference)`

Resolves its argument with `GetSendTable()`. It walks `baseclass` properties
and maps nested table names to server-class names. The result contains each
mapped name once in depth-first property order. The traversal also visits
unmapped tables. A duplicate table-name mapping uses the last class record,
and visited table names prevent repeated traversal.

A nullish starting table yields `[]`. An unresolved nested table throws,
and native exceptions propagate. Mapping records require string class and
table names, with a `TypeError` on a type mismatch.

```js
const { FindServerClass, GetServerClassBaseClassNames } = require("entities/classes");
const { LogInfo } = require("loggers");

const DynamicPropClass = FindServerClass("CDynamicProp");
if (!DynamicPropClass) {
	throw new Error("CDynamicProp reflection is unavailable.");
}

const vecBaseClassNames = GetServerClassBaseClassNames(DynamicPropClass);
if (!vecBaseClassNames.includes("CBaseEntity")) {
	throw new Error("CDynamicProp did not expose CBaseEntity inheritance.");
}

LogInfo("%j", { Operation: "InspectClassInheritance", Names: [DynamicPropClass.Name].concat(vecBaseClassNames) });
```

The result describes inheritance expressed by network tables.

## Generators

### `new ServerClassGenerator(strClassPattern = "", GeneratorOptions = {})`

Each iterator calls `GetServerClasses()` when iteration starts and walks the
returned array. Matching lowercases the class name and pattern and preserves
whitespace.

- Default mode matches a substring.
- `{ Exact: true }` matches the complete normalized name.
- An empty or `undefined` pattern yields every class. Other patterns must be strings.
- Omitted or `undefined` options use `{}`. Other options must be a non-null,
  non-array object. A supplied `Exact` value must be a boolean or `undefined`.

The mutable `Pattern` and `Exact` fields store the supplied pattern and
resolved mode. Matching reads and validates them for each candidate.
Assigning `undefined` uses the empty pattern or substring mode. Changes
between yields affect subsequent matches. The constructor validates its
arguments even when the class array is empty.

```js
const { ServerClassGenerator } = require("entities/classes");
const { LogInfo } = require("loggers");

if (typeof ServerClassGenerator !== "function") {
	throw new Error("The selected SDK does not expose sendprop reflection.");
}

const vecBasePatternClasses = Array.from(new ServerClassGenerator("base"));
const vecExactDynamicClasses = Array.from(new ServerClassGenerator("cdynamicprop", { Exact: true }));
if ((vecExactDynamicClasses.length !== 1) || (vecExactDynamicClasses[0].Name !== "CDynamicProp")) {
	throw new Error("Exact server-class filtering failed.");
}

const vecBasePatternNames = vecBasePatternClasses.map((ServerClass) => ServerClass.Name);
LogInfo("%j", { Operation: "GenerateServerClasses", Names: vecBasePatternNames });
```

## `SERVER_CLASSES` collection

`SERVER_CLASSES` is a `ServerClassCollection` instance. Its methods query
current native reflection data. Creating a collection iterator calls
`GetServerClasses()` immediately and iterates that array.

### Collection methods

| Method | Result |
| --- | --- |
| [`GetServerClasses()`](#getserverclasses) | Current `ServerClass[]` |
| [`FindServerClass(strServerClassName)`](#findserverclassstrserverclassname) | Named `ServerClass` or `null` |
| `HasServerClass(strServerClassName)` | `false` when one `FindServerClass(strServerClassName)` call returns `null` or `undefined`; otherwise `true` |
| `FindServerClassBySendTableName(strSendTableName)` | Requires a nonempty primitive string. Returns the first class with that exact, case-sensitive root table name, or `null`. |
| [`GetServerClassProperty(strServerClassName, PropertyNameOrIndex)`](#getserverclasspropertyvalueserverclassorsendtableorentity-valuepropertynameorindex) | Named/indexed property for a class name, or `null` |
| [`GetServerClassProperties(strServerClassName)`](#getserverclasspropertiesvalueserverclassorsendtableorentity) | Recursive properties for a class name, or `[]` |
| [`FindServerClassPropertyOffset(strServerClassName, strPropertyName)`](#findserverclasspropertyoffsetvalueserverclassorsendtableorentity-strpropertyname) | Property offset or `-1`. Interpret baseclass fallback offsets relative to the fallback table. |
| [`GetServerClassBaseClassNames(strServerClassName)`](#getserverclassbaseclassnamesserverclassreference) | Network base-class names for a class name, or `[]` |
| [`GetServerClassSendTable(strServerClassName)`](#getserverclasssendtableentityvalue) | Resolves a server class by name and returns its root `SendTable` or `null`. |
| [`GetSendTable(strServerClassName)`](#getsendtablevalueserverclassorsendtableorentity) | Root `SendTable` for a class name, or `null` |
| `[Symbol.iterator]()` | Iterator over `GetServerClasses()` |

Methods that forward native results can return `undefined` after checked
construction failure. Check the returned shape. `HasServerClass()` checks
one lookup for `null` or `undefined` and propagates lookup errors. Use
`FindServerClass()` to retrieve the record.

```js
const { SERVER_CLASSES, ServerClassCollection } = require("entities/classes");
const { LogInfo } = require("loggers");

function GetServerClassName(ServerClass) {
	return ServerClass.Name;
}

if (!SERVER_CLASSES || (typeof ServerClassCollection !== "function")) {
	throw new Error("The selected SDK does not expose sendprop reflection.");
}

const IndependentCollection = new ServerClassCollection();
const strServerClassName = "CDynamicProp";
const strPropertyName = "m_iHealth";
const DynamicPropClass = SERVER_CLASSES.FindServerClass(strServerClassName);
const ServerClassByTableName = SERVER_CLASSES.FindServerClassBySendTableName("DT_DynamicProp");
const SendTable = SERVER_CLASSES.GetSendTable(strServerClassName);
const HealthProperty = SERVER_CLASSES.GetServerClassProperty(strServerClassName, strPropertyName);
const vecProperties = SERVER_CLASSES.GetServerClassProperties(strServerClassName);
if (!Array.isArray(vecProperties)) {
	throw new Error("SERVER_CLASSES.GetServerClassProperties() did not return an array.");
}

const nHealthOffset = SERVER_CLASSES.FindServerClassPropertyOffset(strServerClassName, strPropertyName);
const vecBaseClassNames = SERVER_CLASSES.GetServerClassBaseClassNames(strServerClassName);
const vecIteratedClassNames = Array.from(IndependentCollection, GetServerClassName);

if (!DynamicPropClass || !ServerClassByTableName || !SERVER_CLASSES.HasServerClass(strServerClassName) || (ServerClassByTableName.Address !== DynamicPropClass.Address)) {
	throw new Error("Server-class collection lookup failed.");
}

if (!SendTable || !HealthProperty || (HealthProperty.Offset !== nHealthOffset) || (vecProperties.length === 0)) {
	throw new Error("Server-class property lookup failed.");
}

if (!vecBaseClassNames.includes("CBaseEntity") || !vecIteratedClassNames.includes(strServerClassName)) {
	throw new Error("Server-class iteration failed.");
}

const vecServerClasses = SERVER_CLASSES.GetServerClasses();
if (!Array.isArray(vecServerClasses)) {
	throw new Error("SERVER_CLASSES.GetServerClasses() did not return an array.");
}

LogInfo("%j", { Operation: "InspectServerClassCollection", Names: vecServerClasses.map(GetServerClassName) });
```

Each collection instance reads the same current engine metadata.

## Using reflection with entities

Resolve metadata for a current entity, then use its typed property API.
Pass the same property name to both calls. Interpret metadata paths and
offsets relative to the search root, including any baseclass fallback.

```js
const { GetEntitiesByClassName, GetEntitySendProperty } = require("entities/classes");
const { LogInfo } = require("loggers");

if (typeof GetEntitySendProperty !== "function") {
	throw new Error("The selected SDK does not expose sendprop reflection.");
}

const vecDynamicEntities = GetEntitiesByClassName("prop_dynamic");
if (!Array.isArray(vecDynamicEntities)) {
	throw new Error("GetEntitiesByClassName() did not return an array.");
}

const [CurrentEntity] = vecDynamicEntities;
if (!CurrentEntity || (typeof CurrentEntity.GetEntityPropertyInteger !== "function")) {
	throw new Error("The current map has no prop_dynamic with native sendprop access.");
}

const strPropertyName = "m_iHealth";
const HealthProperty = GetEntitySendProperty(CurrentEntity, strPropertyName);
if (!HealthProperty || (HealthProperty.Type !== "int")) {
	throw new Error("m_iHealth is not an integer sendprop on this class.");
}

const nHealth = CurrentEntity.GetEntityPropertyInteger(strPropertyName);
if (!Number.isInteger(nHealth)) {
	throw new Error("Unable to read m_iHealth through the typed Entity API.");
}

LogInfo("%j", { Operation: "ReadEntityHealth", EntityIndex: CurrentEntity.Index, Health: nHealth });
```

See [`entities/props`](entities-props.md) for every typed property operation and sendprop constant.

## Lifecycle and common mistakes

- Run live-entity scans and engine reflection queries on the server thread.
- `GetEntityClassNames()` describes classes present now. `GetServerClasses()` describes network classes registered by the server DLL.
- `GetEntitiesByClassName()` returns native Entity objects. Call `entities.DecorateEntity()` explicitly if the caller needs the additional entity helpers.
- Reflection exports may be absent on a selected SDK. Check that the required functions are available before querying metadata.
- Class names such as `CDynamicProp` and table names such as `DT_DynamicProp` are different namespaces.
- `GetServerClassProperty(ValueServerClassOrSendTableOrEntity, nPropertyIndex)` is direct-table indexing; string lookup is recursive.
- Preserve `Path` and `Offset` when diagnosing nested tables. Recursive listing uses the requested root. Single-property lookup can retry from a base table and report a path and offset relative to that table.
- Reflection records are rebuilt JavaScript metadata objects. Mutating their fields does not change the engine's `ServerClass`, `SendTable`, or `SendProp`.
- Do not retain reflection records, Entity objects, or addresses across map teardown or server-DLL changes.
- Preserve the API's `bigint` address representation and do not fabricate address-bearing records; use current reflection objects returned by the API.

## Export reference

| Export | Availability | Signature | Result |
| --- | --- | --- | --- |
| [`GetEntityClassNames`](#getentityclassnames) | Always | `GetEntityClassNames()` | Unique current edict class names |
| [`GetEntitiesByClassName`](#getentitiesbyclassnamestrclassname) | Always | `GetEntitiesByClassName(strClassName)` | Current native `Entity[]`. Requires a non-empty string. |
| [`GetEntityClassName`](#getentityclassnameentityvalue) | Always | `GetEntityClassName(EntityValue)` | Current edict class name or `""` |
| [`GetServerClasses`](#getserverclasses) | Sendprops | `GetServerClasses()` | Current `ServerClass[]` |
| [`FindServerClassByName`](#findserverclassstrserverclassname) | Sendprops | `FindServerClassByName(strServerClassName)` | `ServerClass` or `null` |
| [`FindServerClass`](#findserverclassstrserverclassname) | Sendprops | `FindServerClass(strServerClassName)` | `ServerClass` or `null` |
| [`GetEntityServerClass`](#getentityserverclassentityvalue) | Sendprops | `GetEntityServerClass(EntityValue)` | Entity `ServerClass` or `null` |
| [`GetServerClassSendTable`](#getserverclasssendtableentityvalue) | Sendprops | `GetServerClassSendTable(EntityValue)` | Entity `SendTable` or `null` |
| [`GetSendTable`](#getsendtablevalueserverclassorsendtableorentity) | Sendprops | `GetSendTable(ValueServerClassOrSendTableOrEntity)` | Populated `SendTable` or `null` |
| [`GetServerClassProperty`](#getserverclasspropertyvalueserverclassorsendtableorentity-valuepropertynameorindex) | Sendprops | `GetServerClassProperty(ValueServerClassOrSendTableOrEntity, ValuePropertyNameOrIndex)` | `SendProp` or `null` |
| [`GetEntitySendProperty`](#getentitysendpropertyentityvalue-strpropertyname) | Sendprops | `GetEntitySendProperty(EntityValue, strPropertyName)` | `SendProp` or `null` |
| [`GetServerClassProperties`](#getserverclasspropertiesvalueserverclassorsendtableorentity) | Sendprops | `GetServerClassProperties(ValueServerClassOrSendTableOrEntity)` | Recursive `SendProp[]` |
| [`FindServerClassPropertyOffset`](#findserverclasspropertyoffsetvalueserverclassorsendtableorentity-strpropertyname) | Sendprops | `FindServerClassPropertyOffset(ValueServerClassOrSendTableOrEntity, strPropertyName)` | Byte offset relative to the resolved root table, or `-1` |
| [`GetServerClassBaseClassNames`](#getserverclassbaseclassnamesserverclassreference) | Sendprops | `GetServerClassBaseClassNames(ServerClassReference)` | Network inheritance names as `string[]` |
| [`SERVER_CLASSES`](#server_classes-collection) | Sendprops | `ServerClassCollection` instance | Current reflection view |
| [`ServerClassCollection`](#server_classes-collection) | Sendprops | `new ServerClassCollection()` | Current reflection view |
| [`ServerClassGenerator`](#new-serverclassgeneratorstrclasspattern---generatoroptions--) | Sendprops | `new ServerClassGenerator(strClassPattern = "", GeneratorOptions = {})` | Lazy class iterator |
