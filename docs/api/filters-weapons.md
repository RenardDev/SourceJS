# `require("filters/weapons")`

> AI navigation: start with Native scans for entity selection, Class metadata for profile lookups, and Realtime and ownership for live-handle lifetime.

`filters/weapons` selects weapon entities from the current edict list.
Use its JavaScript iterators to apply reusable predicates and join live
weapons to profile-backed class metadata.

Native scans, live access, and mutations run synchronously on the game
thread. [SourceJS API Reference](README.md) ·
[`filters/weapons` package](../../packages/sourcejs/filters/weapons.js)

## Contents

- [Import and capabilities](#import-and-capabilities)
- [Exports](#exports)
- [Native scans](#native-scans)
- [Weapon objects](#weapon-objects)
- [WeaponIterator](#weaponiterator)
- [WeaponClassIterator](#weaponclassiterator)
- [Inherited iterator API](#inherited-iterator-api)
- [Named filters](#named-filters)
- [Class metadata](#class-metadata)
- [Realtime and ownership](#realtime-and-ownership)
- [Errors and common mistakes](#errors-and-common-mistakes)
- [Related modules](#related-modules)

## Import and capabilities

The package adds two JavaScript iterator classes to the native module.
Import requires the native weapon and weapon-filter bindings. The
example checks the module's eight exports, then inspects a live weapon.

```js
const { LogInfo } = require("loggers");
const g_WeaponFilterModule = require("filters/weapons");

function InspectWeaponCapabilities() {
	const vecExpectedExportNames = [
		"GetAllWeapons",
		"GetCurrentWeapon",
		"GetWeapon",
		"GetWeaponCount",
		"GetWeaponsByClassName",
		"GetWeaponsByName",
		"WeaponClassIterator",
		"WeaponIterator",
	];
	const vecExportedNames = Object.keys(g_WeaponFilterModule).sort();
	if (JSON.stringify(vecExportedNames) !== JSON.stringify(vecExpectedExportNames)) {
		throw new Error(`Unexpected filters/weapons exports: ${vecExportedNames.join(", ")}.`);
	}

	const vecWeaponEntities = g_WeaponFilterModule.GetAllWeapons();
	if (vecWeaponEntities.length === 0) {
		throw new Error("Weapon capability example requires a current weapon entity.");
	}

	const FirstWeapon = vecWeaponEntities[0];
	LogInfo("WeaponCapabilities %s", JSON.stringify({
		ExportedNames: vecExportedNames,
		HasDataMaps: typeof FirstWeapon.GetEntityDataMap === "function",
		HasEntityInputs: typeof FirstWeapon.CallEntityInput === "function",
		HasSendProperties: typeof FirstWeapon.GetEntityProperty === "function",
	}));
}

InspectWeaponCapabilities();
```

When supporting multiple games, check the selected weapon object's
methods before using entity inputs, send properties, or DataMaps.
SourceJS installs these method families when the corresponding native
capability is available.

## Exports

| Export and signature | Result |
| --- | --- |
| `GetAllWeapons()` | Fresh array of native `Weapon` objects for occupied `weapon_*` edicts. |
| `GetWeaponsByClassName(strWeaponClassName)` | Fresh array of weapons with the exact class name, such as `"weapon_rifle"`. |
| `GetWeaponsByName(strWeaponName)` | Fresh array of weapons for a short or prefixed name, such as `"rifle"` or `"weapon_rifle"`. |
| `GetWeapon(WeaponReference)` | Native `Weapon` at the resolved index, or `null` when that index has no live weapon. |
| `GetCurrentWeapon(PlayerReference)` | Player's current native `Weapon`, or `null` when the active weapon cannot be resolved. |
| `GetWeaponCount()` | Number of occupied `weapon_*` edicts in the current scan. |
| [`new WeaponIterator(RequiredFilters = null, ExcludedFilters = null)`](#weaponiterator) | Lazy iterator over current native Weapon objects. |
| [`new WeaponClassIterator(RequiredFilters = null, ExcludedFilters = null)`](#weaponclassiterator) | Lazy iterator over composed weapon-class metadata. |

## Native scans

`GetAllWeapons()`, `GetWeaponsByClassName()`, `GetWeaponsByName()`, and
`GetWeaponCount()` each scan the current edict list. Scan again after
entity creation, removal, or a map change.

Each returned array captures membership at the time of its scan. Its
wrappers hold indices for live lookups. A later `GetWeaponCount()` makes
its own scan.

```js
const {
	GetAllWeapons,
	GetWeaponsByClassName,
	GetWeaponsByName,
	GetWeapon,
	GetWeaponCount,
} = require("filters/weapons");
const { LogInfo } = require("loggers");

function GetWeaponIndex(Weapon) {
	return Weapon.Index;
}

function InspectNativeWeapons() {
	const vecWeaponEntities = GetAllWeapons();
	if (vecWeaponEntities.length === 0) {
		throw new Error("Native weapon-scan example requires a current weapon entity.");
	}

	const FirstWeapon = vecWeaponEntities[0];
	const vecExactWeaponMatches = GetWeaponsByClassName(FirstWeapon.ClassName);
	const vecShortWeaponNameMatches = GetWeaponsByName(FirstWeapon.Weapon);
	const vecPrefixedWeaponNameMatches = GetWeaponsByName(FirstWeapon.ClassName);
	const ResolvedWeapon = GetWeapon(FirstWeapon);
	if ((ResolvedWeapon === null) || (ResolvedWeapon.Index !== FirstWeapon.Index)) {
		throw new Error("GetWeapon() did not resolve the scanned weapon.");
	}

	LogInfo("WeaponNativeScan %s", JSON.stringify({
		WeaponCount: GetWeaponCount(),
		ExactWeaponIndexes: vecExactWeaponMatches.map(GetWeaponIndex),
		PrefixedWeaponIndexes: vecPrefixedWeaponNameMatches.map(GetWeaponIndex),
		ResolvedWeaponIndex: ResolvedWeapon.Index,
		ShortWeaponNameIndexes: vecShortWeaponNameMatches.map(GetWeaponIndex),
	}));
}

InspectNativeWeapons();
```

`GetCurrentWeapon(PlayerReference)` takes a live player index or object
with an integer `Index`. It returns a native `Weapon` or `null` when the
active handle resolves to no weapon. An invalid player or a missing
active-weapon property raises an error.

```js
const { GetCurrentWeapon } = require("filters/weapons");
const { GetAllPlayers } = require("filters/players");
const { LogInfo } = require("loggers");

function InspectCurrentWeapon() {
	for (const Player of GetAllPlayers()) {
		const CurrentWeapon = GetCurrentWeapon(Player);
		if (CurrentWeapon === null) {
			continue;
		}

		if ((typeof CurrentWeapon !== "object") || !Number.isInteger(CurrentWeapon.Index)) {
			throw new Error("GetCurrentWeapon() returned an invalid Weapon object.");
		}

		LogInfo("WeaponCurrent WeaponIndex=%d PlayerIndex=%d", CurrentWeapon.Index, Player.Index);

		return;
	}

	throw new Error("Current-weapon example requires a connected player with an active weapon.");
}

InspectCurrentWeapon();
```

`GetWeaponsByName()` returns all matching entities, including dropped
weapons that share a name.

## Weapon objects

SourceJS builds each native `Weapon` from an `Entity` wrapper and adds the
live `IsWeapon` and `Weapon` fields.

### Fields

| Field | Access | Meaning |
| --- | --- | --- |
| `Index` | read-only integer | Edict index represented by this wrapper. |
| `Valid` | read-only boolean | Whether that index currently contains an occupied edict. |
| `Free` | writable boolean | Engine-managed edict free flag. |
| `ClassName` | read-only string | Current engine class name, or `""` after invalidation. |
| `StateFlags` | writable integer | Current `edict_t::m_fStateFlags`. |
| `NetworkSerialNumber` | writable integer | Engine-managed edict serial number. |
| `Edict` | read-only object or `null` | Opaque current edict value. |
| `BaseEntity` | read-only object or `null` | Opaque current `CBaseEntity` value. |
| `Address` | read-only `bigint` | Current `CBaseEntity` address, or `0n` when unavailable. |
| `BaseHandle` | read-only object or `null` | Current serial-aware SDK base handle. |
| `HandleValue` | read-only integer | Packed current handle, or `-1`. |
| `IsWeapon` | read-only boolean | Realtime test that the current class begins with `weapon_`. |
| `Weapon` | read-only string | Realtime class name without `weapon_`, or `""` after invalidation. |

Read these fields at the point of use. The example inspects the engine
state and converts the `bigint` address to a string for JSON logging.

```js
const { GetAllWeapons } = require("filters/weapons");
const { LogInfo } = require("loggers");

function InspectLiveWeaponFields() {
	const vecWeaponEntities = GetAllWeapons();
	if (vecWeaponEntities.length === 0) {
		throw new Error("Live weapon-field example requires a current weapon entity.");
	}

	const CurrentWeapon = vecWeaponEntities[0];
	LogInfo("WeaponLiveFields %s", JSON.stringify({
		Free: CurrentWeapon.Free,
		IsWeapon: CurrentWeapon.IsWeapon,
		Valid: CurrentWeapon.Valid,
		HandleValue: CurrentWeapon.HandleValue,
		HasBaseEntity: CurrentWeapon.BaseEntity !== null,
		HasBaseHandle: CurrentWeapon.BaseHandle !== null,
		HasEdict: CurrentWeapon.Edict !== null,
		Address: CurrentWeapon.Address.toString(),
		ClassName: CurrentWeapon.ClassName,
		Weapon: CurrentWeapon.Weapon,
		Index: CurrentWeapon.Index,
		NetworkSerialNumber: CurrentWeapon.NetworkSerialNumber,
		StateFlags: CurrentWeapon.StateFlags,
	}));
}

InspectLiveWeaponFields();
```

### Lifecycle methods

| Method | Capability and behavior |
| --- | --- |
| `RemoveEntity()` | Returns the native boolean result of removing the currently indexed entity. |
| `SlayEntity()` | Requires `CBaseEntity::AcceptInput`. Attempts `SetHealth` with `"0"`, then attempts `Kill` if the first input returns `false`. |
| `CallEntityInput(strInputName, InputValue = undefined, flInputDelay = 0)` | Requires `CBaseEntity::AcceptInput`. Sends the input immediately or queues it with a positive delay. |

The example creates a disposable entity using a class from the current SDK
profile. Run the lifecycle operations and cleanup in one game-thread call.

Use the factory's entity record for cleanup even if weapon lookup throws or
returns `null`. If both the operation and cleanup fail, `AggregateError`
lists the operation failure first.

```js
const { CreateAndSpawnEntityByClassName } = require("entities/factories");
const { GetWeapon, WeaponClassIterator } = require("filters/weapons");

const InspectWeaponLifecycle = () => {
	const vecFailures = [];

	if (typeof CreateAndSpawnEntityByClassName !== "function") {
		throw new Error("The selected SDK does not expose entity creation.");
	}

	const WeaponClassInformation = new WeaponClassIterator().First();
	if (WeaponClassInformation === null) {
		throw new Error("The selected SDK profile has no weapon classes.");
	}

	const TemporaryEntity = CreateAndSpawnEntityByClassName(WeaponClassInformation.ClassName);
	if (TemporaryEntity === null) {
		throw new Error(`Failed to create ${WeaponClassInformation.ClassName}.`);
	}

	try {
		const TemporaryWeapon = GetWeapon(TemporaryEntity);
		if (TemporaryWeapon === null) {
			throw new Error("The temporary entity was not recognized as a weapon.");
		}

		if ((typeof TemporaryWeapon.CallEntityInput !== "function") || (typeof TemporaryWeapon.SlayEntity !== "function")) {
			throw new Error("The selected SDK does not expose CBaseEntity::AcceptInput.");
		}

		if (!TemporaryWeapon.CallEntityInput("AddOutput", "targetname sourcejs_filter_example")) {
			throw new Error("Temporary weapon input failed.");
		}

		if (!TemporaryWeapon.SlayEntity()) {
			throw new Error("Temporary weapon slay failed.");
		}
	} catch (Failure) {
		vecFailures.push(Failure);
	} finally {
		try {
			if (TemporaryEntity.Valid && !TemporaryEntity.RemoveEntity()) {
				throw new Error("Temporary entity cleanup failed.");
			}
		} catch (CleanupFailure) {
			vecFailures.push(CleanupFailure);
		}
	}

	if (vecFailures.length === 1) {
		throw vecFailures[0];
	}

	if (vecFailures.length > 1) {
		throw new AggregateError(vecFailures, "Temporary weapon operation and entity cleanup failed.");
	}
};

InspectWeaponLifecycle();
```

### Send-property methods

With send-property support, `Weapon` exposes the direct `Entity` methods.

| Read | Write |
| --- | --- |
| `GetEntityProperty(PropertyReference, strPropertyType?)` | `SetEntityProperty(PropertyReference, PropertyValue, strPropertyType?)` |
| `GetEntityPropertyInteger(PropertyReference)` | `SetEntityPropertyInteger(PropertyReference, nPropertyValue)` |
| `GetEntityPropertyFloat(PropertyReference)` | `SetEntityPropertyFloat(PropertyReference, flPropertyValue)` |
| `GetEntityPropertyString(PropertyReference)` | `SetEntityPropertyString(PropertyReference, strPropertyValue)` |
| `GetEntityPropertyVector(PropertyReference)` | `SetEntityPropertyVector(PropertyReference, VectorValue)` |
| `GetEntityPropertyEntity(PropertyReference)` | `SetEntityPropertyEntity(PropertyReference, EntityReference)` |

The example resolves the `m_iClip1` property path against the current
server class. Check the descriptor before using a path across SDKs.

```js
const { GetEntitySendProperty } = require("entities/props");
const { GetAllWeapons } = require("filters/weapons");
const { LogInfo } = require("loggers");

const InspectWeaponClipProperty = () => {
	const strClipPropertyName = "m_iClip1";
	const HasWeaponClipProperty = (Weapon) => GetEntitySendProperty(Weapon, strClipPropertyName) !== null;
	const CurrentWeapon = GetAllWeapons().find(HasWeaponClipProperty);
	if (CurrentWeapon === undefined) {
		throw new Error("No current weapon exposes m_iClip1.");
	}

	const vecRequiredPropertyMethodNames = [
		"GetEntityProperty",
		"GetEntityPropertyInteger",
		"SetEntityProperty",
		"SetEntityPropertyInteger",
	];
	const IsPropertyMethodUnavailable = (strMethodName) => typeof CurrentWeapon[strMethodName] !== "function";
	if (vecRequiredPropertyMethodNames.some(IsPropertyMethodUnavailable)) {
		throw new Error("The selected SDK does not expose send-property access.");
	}

	const ClipProperty = GetEntitySendProperty(CurrentWeapon, strClipPropertyName);
	if (ClipProperty === null) {
		throw new Error("m_iClip1 disappeared before access.");
	}

	const strClipPropertyPath = ClipProperty.Path;
	const nPreviousClipValue = CurrentWeapon.GetEntityPropertyInteger(strClipPropertyPath);
	const vecFailures = [];

	try {
		if (!CurrentWeapon.SetEntityPropertyInteger(strClipPropertyPath, nPreviousClipValue)
			|| !CurrentWeapon.SetEntityProperty(strClipPropertyPath, nPreviousClipValue, "int")) {
			throw new Error("m_iClip1 write failed.");
		}

		const nGenericClipValue = CurrentWeapon.GetEntityProperty(strClipPropertyPath, "int");
		const nTypedClipValue = CurrentWeapon.GetEntityPropertyInteger(strClipPropertyPath);
		if ((nGenericClipValue !== nPreviousClipValue) || (nTypedClipValue !== nPreviousClipValue)) {
			throw new Error("m_iClip1 readback failed.");
		}

		LogInfo("WeaponClip GenericClipValue=%d TypedClipValue=%d", nGenericClipValue, nTypedClipValue);
	} catch (Failure) {
		vecFailures.push(Failure);
	} finally {
		try {
			if (!CurrentWeapon.SetEntityPropertyInteger(strClipPropertyPath, nPreviousClipValue)) {
				throw new Error("m_iClip1 restoration failed.");
			}
		} catch (CleanupFailure) {
			vecFailures.push(CleanupFailure);
		}
	}

	if (vecFailures.length === 1) {
		throw vecFailures[0];
	}

	if (vecFailures.length > 1) {
		throw new AggregateError(vecFailures, "Weapon clip access and restoration failed.");
	}
};

InspectWeaponClipProperty();
```

See the entity references for send-table inspection, the accepted
`PropertyReference` forms, and reversible typed writes.
[`entities/props`](entities-props.md) · [`entities/entity`](entities-entity.md#send-property-methods)

### DataMap methods

With DataMap support, `GetEntityDataMap()` returns the current descriptor
or `null`. The following methods access its fields.

| Read | Write |
| --- | --- |
| `GetEntityDataMapProperty(PropertyReference, strPropertyType?)` | `SetEntityDataMapProperty(PropertyReference, PropertyValue, strPropertyType?)` |
| `GetEntityDataMapPropertyInteger(PropertyReference)` | `SetEntityDataMapPropertyInteger(PropertyReference, nPropertyValue)` |
| `GetEntityDataMapPropertyFloat(PropertyReference)` | `SetEntityDataMapPropertyFloat(PropertyReference, flPropertyValue)` |
| `GetEntityDataMapPropertyString(PropertyReference)` | `SetEntityDataMapPropertyString(PropertyReference, strPropertyValue)` |
| `GetEntityDataMapPropertyVector(PropertyReference)` | `SetEntityDataMapPropertyVector(PropertyReference, VectorValue)` |
| `GetEntityDataMapPropertyEntity(PropertyReference)` | `SetEntityDataMapPropertyEntity(PropertyReference, EntityReference)` |

The example resolves the integer `m_spawnflags` field before accessing it
and restores its value during cleanup.

```js
const { FindEntityDataMapField } = require("entities/datamaps");
const { GetAllWeapons } = require("filters/weapons");
const { LogInfo } = require("loggers");

const InspectWeaponDataMap = () => {
	const vecRequiredDataMapMethodNames = [
		"GetEntityDataMap",
		"GetEntityDataMapProperty",
		"GetEntityDataMapPropertyInteger",
		"SetEntityDataMapProperty",
		"SetEntityDataMapPropertyInteger",
	];

	const HasRequiredWeaponDataMapMethods = (Weapon) => {
		const IsDataMapMethodAvailable = (strMethodName) => typeof Weapon[strMethodName] === "function";

		return vecRequiredDataMapMethodNames.every(IsDataMapMethodAvailable);
	};

	const CurrentWeapon = GetAllWeapons().find(HasRequiredWeaponDataMapMethods);
	if (CurrentWeapon === undefined) {
		throw new Error("The selected SDK does not expose weapon datamaps.");
	}

	const EntityDataMap = CurrentWeapon.GetEntityDataMap();
	if (EntityDataMap === null) {
		throw new Error("The current weapon has no datamap.");
	}

	const SpawnFlagsField = FindEntityDataMapField(EntityDataMap, "m_spawnflags");
	if ((SpawnFlagsField === null) || (SpawnFlagsField.Type !== "int")) {
		throw new Error(`${EntityDataMap.ClassName} does not expose integer m_spawnflags.`);
	}

	const strSpawnFlagsPath = SpawnFlagsField.Path;
	const nPreviousSpawnFlags = CurrentWeapon.GetEntityDataMapPropertyInteger(strSpawnFlagsPath);
	const vecFailures = [];

	try {
		if (!CurrentWeapon.SetEntityDataMapPropertyInteger(strSpawnFlagsPath, nPreviousSpawnFlags)
			|| !CurrentWeapon.SetEntityDataMapProperty(strSpawnFlagsPath, nPreviousSpawnFlags, "int")) {
			throw new Error("m_spawnflags write failed.");
		}

		const nGenericSpawnFlagsValue = CurrentWeapon.GetEntityDataMapProperty(strSpawnFlagsPath, "int");
		const nTypedSpawnFlagsValue = CurrentWeapon.GetEntityDataMapPropertyInteger(strSpawnFlagsPath);
		if ((nGenericSpawnFlagsValue !== nPreviousSpawnFlags) || (nTypedSpawnFlagsValue !== nPreviousSpawnFlags)) {
			throw new Error("m_spawnflags readback failed.");
		}

		LogInfo("WeaponDataMap GenericSpawnFlagsValue=%d TypedSpawnFlagsValue=%d ClassName=%s", nGenericSpawnFlagsValue, nTypedSpawnFlagsValue, EntityDataMap.ClassName);
	} catch (Failure) {
		vecFailures.push(Failure);
	} finally {
		try {
			if (!CurrentWeapon.SetEntityDataMapPropertyInteger(strSpawnFlagsPath, nPreviousSpawnFlags)) {
				throw new Error("m_spawnflags restoration failed.");
			}
		} catch (CleanupFailure) {
			vecFailures.push(CleanupFailure);
		}
	}

	if (vecFailures.length === 1) {
		throw vecFailures[0];
	}

	if (vecFailures.length > 1) {
		throw new AggregateError(vecFailures, "Weapon datamap access and restoration failed.");
	}
};

InspectWeaponDataMap();
```

See the entity references for field discovery, accepted property
references, and ownership of live views.
[`entities/datamaps`](entities-datamaps.md) · [`entities/entity`](entities-entity.md#datamap-methods)

## `WeaponIterator`

`WeaponIterator` rescans native weapons each time it resolves.

| Filter | Predicate |
| --- | --- |
| `All` | Accepts every current weapon. |
| `Valid` | Requires `IsWeapon === true`, `Valid === true`, and `Free === false`. |
| Profile tag names | Matches tags from the current class metadata. |

Every required filter must pass. Any matching excluded filter rejects the
item. With empty filter lists, the iterator accepts its current source
without applying a named predicate.

Filter names are case-sensitive, so a profile tag named `all` and the
built-in `All` are distinct. Constructing either iterator or resolving its
source refreshes metadata. Refresh removes obsolete callbacks that the
module installed and keeps callbacks the plugin replaced. Use
`HasFilter()` to inspect the current registry between refreshes.

```js
const { WeaponIterator } = require("filters/weapons");
const { LogInfo } = require("loggers");

function InspectWeaponIterator() {
	const GetWeaponIndex = (Weapon) => Weapon.Index;
	const GetWeaponName = (Weapon) => Weapon.Weapon;
	const HasWeaponAddress = (Weapon) => Weapon.Address !== 0n;
	const vecVisitedWeaponIndexes = [];
	const AppendVisitedWeaponIndex = (Weapon) => {
		vecVisitedWeaponIndexes.push(Weapon.Index);
	};

	const WeaponIteratorValue = new WeaponIterator(["All", "Valid"], []);
	const FilteredWeaponIterator = WeaponIteratorValue.Filter(HasWeaponAddress);

	if (WeaponIteratorValue.ForEach(AppendVisitedWeaponIndex) !== WeaponIteratorValue) {
		throw new Error("WeaponIterator.ForEach() did not return the source iterator.");
	}

	const FirstWeapon = WeaponIteratorValue.First();
	const nFirstWeaponIndex = (FirstWeapon === null) ? null : FirstWeapon.Index;
	const ValidWeaponFilterCallback = WeaponIteratorValue.GetIteratorFilterCallback("Valid");
	const bFirstWeaponValid = (FirstWeapon !== null) && WeaponIteratorValue.IsValid(FirstWeapon) && ValidWeaponFilterCallback(FirstWeapon);
	LogInfo("WeaponIterator %s", JSON.stringify({
		WeaponIndexes: WeaponIteratorValue.ToArray().map(GetWeaponIndex),
		ExcludedFilterNames: WeaponIteratorValue.ExcludedFilterNames,
		FilteredWeaponIndexes: FilteredWeaponIterator.Map(GetWeaponIndex),
		IteratedWeaponIndexes: [...WeaponIteratorValue].map(GetWeaponIndex),
		MappedWeaponNames: WeaponIteratorValue.Map(GetWeaponName),
		RequiredFilterNames: WeaponIteratorValue.RequiredFilterNames,
		ResolvedWeaponIndexes: WeaponIteratorValue.Resolve().map(GetWeaponIndex),
		IteratorValueWeaponIndexes: WeaponIteratorValue.Values().map(GetWeaponIndex),
		VisitedWeaponIndexes: vecVisitedWeaponIndexes,
		ValidWeaponFilterResult: (FirstWeapon === null) ? null : ValidWeaponFilterCallback(FirstWeapon),
		FirstWeaponValid: bFirstWeaponValid,
		IteratorPredicate: WeaponIteratorValue.IteratorPredicate,
		IteratorItemSourceType: typeof WeaponIteratorValue.IteratorItems,
		WeaponCount: WeaponIteratorValue.Count(),
		FirstWeaponIndex: nFirstWeaponIndex,
		IterationWeaponCount: Array.from(WeaponIteratorValue).length,
	}));
}

InspectWeaponIterator();
```

`Filter()` returns a lazy `IteratorFilter`. `Map()` resolves immediately and
returns an array. `ForEach()` resolves immediately and returns the original
iterator.

## `WeaponClassIterator`

`WeaponClassIterator` composes one record per exact class name.

1. Profile records supply metadata. A later record for the same class
   replaces the earlier one. [`weapons/data`](weapons-data.md)
2. The current native class scan adds classes absent from the profile.
3. Script records attach as `WeaponScript` and add a minimal record when
   neither prior source supplied the class. [`weapons/scripts`](weapons-scripts.md)

A minimal record has `BaseWeaponName`, `ClassName`, `WeaponName`, and an
empty `WeaponTags` array. The class iterator offers `All` plus a generated
filter for each profile tag whose name is free in the registry.

```js
const { WeaponClassIterator } = require("filters/weapons");
const { LogInfo } = require("loggers");

function InspectWeaponClassIterator() {
	const GetWeaponClassName = (WeaponClassRecord) => WeaponClassRecord.ClassName;
	const GetWeaponClassTags = (WeaponClassRecord) => WeaponClassRecord.WeaponTags;
	const IsDistinctTag = (strTagName) => strTagName !== "All";
	const vecWeaponClassRecords = new WeaponClassIterator("All").ToArray();
	if (vecWeaponClassRecords.length === 0) {
		throw new Error("The selected SDK profile has no weapon classes.");
	}

	const vecCurrentWeaponTags = vecWeaponClassRecords.flatMap(GetWeaponClassTags);
	const strDynamicWeaponTag = vecCurrentWeaponTags.find(IsDistinctTag);
	if (strDynamicWeaponTag === undefined) {
		throw new Error("The selected SDK profile has no weapon tag distinct from All.");
	}

	const vecTaggedWeaponClasses = new WeaponClassIterator(strDynamicWeaponTag).ToArray();

	LogInfo("WeaponClassIterator %s", JSON.stringify({
		RegisteredIteratorFilterNames: WeaponClassIterator.GetFilterNames(),
		TaggedWeaponClassNames: vecTaggedWeaponClasses.map(GetWeaponClassName),
		WeaponClassNames: vecWeaponClassRecords.map(GetWeaponClassName),
		DynamicWeaponTag: strDynamicWeaponTag,
		StaticWeaponClassCount: WeaponClassIterator.Iterator().length,
	}));
}

InspectWeaponClassIterator();
```

## Inherited iterator API

Both weapon iterators inherit the same source, predicate, and registry
operations. [`IteratorObject`](filters-iterator.md)

The installed `IteratorItems` resolver performs the class scan and applies
the instance's named filters. Assigning a replacement makes it the source
for future resolutions. The optional `IteratorPredicate` applies to the
result of whichever source is installed.

### Static methods

| Member | Result |
| --- | --- |
| `Iterator()` | Current raw source iterable for that class. |
| `RegisterFilter(strFilterName, Callback)` | Registers one class-local predicate and returns the callback. |
| `UnregisterFilter(strFilterName)` | Removes an existing predicate and returns `true`. |
| `HasFilter(strFilterName)` | Reports whether a named predicate is registered. |
| `GetFilterNames()` | Fresh array of registered names. |
| `DefaultFilters()` | Null-prototype object with a separately resolved `Set` for each registered name. |

### Instance fields and methods

| Member | Behavior |
| --- | --- |
| `IteratorItems` | Writable source, initially a resolver installed by `IteratorObject`. |
| `IteratorPredicate` | Optional `IteratorFilter` predicate. Defaults to `null` on weapon iterators. |
| `RequiredFilterNames` | Ordered array copied from the constructor input. |
| `ExcludedFilterNames` | Ordered array copied from the constructor input. |
| `Resolve()`, `Values()`, and `ToArray()` | Fresh materialized array from the current source. |
| `Count()` | Current resolved length. |
| `First()` | First current result or `null`. |
| `Filter(Predicate)` | New lazy `IteratorFilter`. |
| `Map(Callback)` | Immediate mapped array. |
| `ForEach(Callback)` | Visits the resolved items immediately and returns `this`. |
| `[Symbol.iterator]()` | Iterator over a fresh resolution. |
| `Iterate()` | Returns the raw class source from static `Iterator()` before instance predicates run. |
| `GetIteratorFilterCallback(strFilterName)` | Returns the registered predicate. An unknown name raises `ReferenceError`. |
| `IsValid(Item)` | Applies required predicates, then excluded predicates. |

## Named filters

Each iterator class has its own registry in the plugin context. Use a
plugin-specific name. Unregister scoped filters in `finally` and long-lived
filters during plugin unload. Registering a duplicate or unregistering a
missing name raises `ReferenceError`.

```js
const { WeaponIterator } = require("filters/weapons");
const { LogInfo } = require("loggers");

const InspectNamedWeaponFilter = () => {
	const strIteratorFilterName = "ExampleEvenWeaponIndex";
	const vecFailures = [];
	let bIteratorFilterRegistered = false;

	const IsEvenWeaponIndex = (Weapon) => (Weapon.Index % 2) === 0;
	const GetWeaponIndex = (Weapon) => Weapon.Index;

	try {
		const RegisteredEvenWeaponIndexFilter = WeaponIterator.RegisterFilter(strIteratorFilterName, IsEvenWeaponIndex);
		bIteratorFilterRegistered = true;

		if ((RegisteredEvenWeaponIndexFilter !== IsEvenWeaponIndex) || !WeaponIterator.HasFilter(strIteratorFilterName)) {
			throw new Error(`${strIteratorFilterName} registration failed.`);
		}

		const vecEvenIndexWeapons = new WeaponIterator(strIteratorFilterName).ToArray();
		const DefaultIteratorFilters = WeaponIterator.DefaultFilters();
		const setDefaultFilteredWeapons = DefaultIteratorFilters[strIteratorFilterName];
		if (!(setDefaultFilteredWeapons instanceof Set)) {
			throw new Error(`${strIteratorFilterName} did not resolve to a default set.`);
		}

		LogInfo("WeaponNamedFilter %s", JSON.stringify({
			HasIteratorFilter: WeaponIterator.HasFilter(strIteratorFilterName),
			IteratorFilterCallbackRegistered: RegisteredEvenWeaponIndexFilter === IsEvenWeaponIndex,
			DefaultFilteredWeaponCount: setDefaultFilteredWeapons.size,
			EvenWeaponIndexes: vecEvenIndexWeapons.map(GetWeaponIndex),
			IteratorFilterNames: WeaponIterator.GetFilterNames(),
		}));
	} catch (Failure) {
		vecFailures.push(Failure);
	} finally {
		try {
			if (bIteratorFilterRegistered && (!WeaponIterator.UnregisterFilter(strIteratorFilterName) || WeaponIterator.HasFilter(strIteratorFilterName))) {
				throw new Error(`${strIteratorFilterName} cleanup failed.`);
			}
		} catch (CleanupFailure) {
			vecFailures.push(CleanupFailure);
		}
	}

	if (vecFailures.length === 1) {
		throw vecFailures[0];
	}

	if (vecFailures.length > 1) {
		throw new AggregateError(vecFailures, "Named weapon filtering and filter cleanup failed.");
	}
};

InspectNamedWeaponFilter();
```

The cleanup runs only after successful registration. If the operation and
cleanup both fail, the operation error appears first in `AggregateError`.

## Class metadata

Every class record includes the following fields.

| Field | Meaning |
| --- | --- |
| `BaseWeaponName` | Profile key, or the class name without `weapon_` when composed without a profile record. |
| `ClassName` | Full entity class name. |
| `WeaponName` | Short weapon name. |
| `WeaponTags` | The profile's tag array by reference. An unprofiled class starts with `[]`. |

Profile records can supply these additional fields.

| Field | Meaning |
| --- | --- |
| `PrimaryAmmoProperty` | Primary ammo send-property prefix or `null`. |
| `WeaponClassNames` | Profile class-name array. |
| `WeaponClip` | Profile clip value or `null`. |
| `WeaponCost` | Profile cost or `null`. |
| `WeaponData` | Original parsed profile record held by reference. |
| `WeaponID` | Raw profile identifier or `null`. |
| `ItemDefinitionIndex` | Finite numeric item definition index or `null`. |
| `PrimaryMaximumAmmo` | Profile value for the primary ammo limit, or `null`. |
| `WeaponLookupNames` | Profile lookup-name array. |
| `ParentWeaponClassName` | Profile parent class or `null`. |
| `WeaponScript` | Attached script record or `null`. |
| `SecondaryAmmoProperty` | Secondary ammo property or `null`. |
| `SecondaryMaximumAmmo` | Secondary maximum-ammo value or `null`. |
| `WeaponSlot` | Profile slot or `null`. |
| `WeaponType` | Profile type or `null`. |

An attached `WeaponScript` contains `ClassName`, live `KeyValues`, short
`Name`, and `Path`. A loose script uses an absolute path. A mounted script,
including VPK content, uses an engine-relative path.

Composition shallow-copies enumerable own profile fields. It maps known
keys to the names above and copies additional keys as supplied. Each
class record is a new mutable object. Resolve again to refresh copied
scalars. Treat shared arrays and objects as borrowed metadata.

Copying reads profile getters, including `Script`. A cache miss can load
a script synchronously and create cache-owned `KeyValues`. Getter and
loader failures propagate during construction and source resolution.

The examples log scalar and array metadata. They report the presence of
borrowed `WeaponData` and `KeyValues` as booleans.

```js
const { WeaponClassIterator } = require("filters/weapons");
const { LogInfo } = require("loggers");

function ReportWeaponClassMetadata() {
	const vecOptionalWeaponClassFieldNames = [
		"PrimaryAmmoProperty",
		"WeaponClassNames",
		"WeaponClip",
		"WeaponCost",
		"WeaponID",
		"ItemDefinitionIndex",
		"PrimaryMaximumAmmo",
		"WeaponLookupNames",
		"ParentWeaponClassName",
		"SecondaryAmmoProperty",
		"SecondaryMaximumAmmo",
		"WeaponSlot",
		"WeaponType",
	];

	for (const WeaponClassRecord of new WeaponClassIterator()) {
		const WeaponClassReport = {
			WeaponTags: WeaponClassRecord.WeaponTags,
			BaseWeaponName: WeaponClassRecord.BaseWeaponName,
			ClassName: WeaponClassRecord.ClassName,
			WeaponName: WeaponClassRecord.WeaponName,
		};

		for (const strWeaponClassFieldName of vecOptionalWeaponClassFieldNames) {
			if (Object.hasOwn(WeaponClassRecord, strWeaponClassFieldName)) {
				WeaponClassReport[strWeaponClassFieldName] = WeaponClassRecord[strWeaponClassFieldName];
			}
		}

		if (Object.hasOwn(WeaponClassRecord, "WeaponData")) {
			WeaponClassReport.HasWeaponData = WeaponClassRecord.WeaponData !== null;
		}

		if (Object.hasOwn(WeaponClassRecord, "WeaponScript")) {
			const WeaponScript = WeaponClassRecord.WeaponScript;
			if ((WeaponScript !== null) && (typeof WeaponScript !== "object")) {
				throw new TypeError(`${WeaponClassRecord.ClassName} has malformed script metadata.`);
			}

			if (WeaponScript !== null) {
				WeaponClassReport.WeaponScript = {
					HasKeyValues: WeaponScript.KeyValues !== null,
					ClassName: WeaponScript.ClassName,
					Name: WeaponScript.Name,
					Path: WeaponScript.Path,
				};
			}
		}

		LogInfo("WeaponClassMetadata %s", JSON.stringify(WeaponClassReport));
	}
}

ReportWeaponClassMetadata();
```

Join metadata to current entities by the exact `ClassName`.

```js
const { GetWeaponsByClassName, WeaponClassIterator } = require("filters/weapons");
const { LogInfo } = require("loggers");

function GetWeaponIndex(Weapon) {
	return Weapon.Index;
}

function CreateWeaponInventoryEntry(WeaponClassRecord) {
	const WeaponInventoryEntry = {
		WeaponTags: WeaponClassRecord.WeaponTags,
		ClassName: WeaponClassRecord.ClassName,
		WeaponEntityIndexes: GetWeaponsByClassName(WeaponClassRecord.ClassName).map(GetWeaponIndex),
	};

	if (Object.hasOwn(WeaponClassRecord, "WeaponScript")) {
		const WeaponScript = WeaponClassRecord.WeaponScript;
		if ((WeaponScript !== null) && (typeof WeaponScript !== "object")) {
			throw new TypeError(`${WeaponClassRecord.ClassName} has malformed script metadata.`);
		}

		if (WeaponScript !== null) {
			WeaponInventoryEntry.WeaponScriptPath = WeaponScript.Path;
		}
	}

	return WeaponInventoryEntry;
}

function ReportWeaponInventory() {
	const vecWeaponInventory = new WeaponClassIterator().Map(CreateWeaponInventoryEntry);
	LogInfo("WeaponInventory %s", JSON.stringify(vecWeaponInventory));
}

ReportWeaponInventory();
```

## Realtime and ownership

Each live wrapper resolves an edict by index. For deferred work within
the current map, capture the original serial-aware `HandleValue` while
the entity is valid. Resolve it again and compare the current value
before using its live fields. If the original handle was unavailable
(`-1`), use a fresh selection. Refresh all selections after a map change.

Class records keep borrowed profile and script references under their
supplying modules' lifetimes. Script `KeyValues` belong to the script
cache and are released by `ClearCache()`. [`weapons/scripts`](weapons-scripts.md)

The example resolves the same iterator twice and checks for fresh
wrapper objects at a shared index.

```js
const { WeaponIterator } = require("filters/weapons");
const { LogInfo } = require("loggers");

function InspectRealtimeWeaponResolution() {
	const CreateWeaponIndexEntry = (Weapon) => [Weapon.Index, Weapon];
	const GetWeaponIndex = (Weapon) => Weapon.Index;
	const WeaponIteratorValue = new WeaponIterator("Valid");
	const vecFirstWeaponScan = WeaponIteratorValue.ToArray();
	const vecSecondWeaponScan = WeaponIteratorValue.ToArray();
	const mapFirstWeaponScanByIndex = new Map(vecFirstWeaponScan.map(CreateWeaponIndexEntry));

	const IsRepeatedWeaponIndex = (Weapon) => mapFirstWeaponScanByIndex.has(Weapon.Index);
	const RepeatedWeapon = vecSecondWeaponScan.find(IsRepeatedWeaponIndex);
	if (RepeatedWeapon === undefined) {
		throw new Error("Repeated weapon scan requires one stable current weapon index.");
	}

	const bUsesNewWeaponWrapperObjects = mapFirstWeaponScanByIndex.get(RepeatedWeapon.Index) !== RepeatedWeapon;
	if (!bUsesNewWeaponWrapperObjects) {
		throw new Error("Repeated weapon scan reused a stale wrapper.");
	}

	LogInfo("WeaponRealtimeResolution %s", JSON.stringify({
		UsesNewWeaponWrapperObjects: bUsesNewWeaponWrapperObjects,
		FirstWeaponIndexes: vecFirstWeaponScan.map(GetWeaponIndex),
		SecondWeaponIndexes: vecSecondWeaponScan.map(GetWeaponIndex),
	}));
}

InspectRealtimeWeaponResolution();
```

## Errors and common mistakes

`GetWeaponsByClassName()` and `GetWeaponsByName()` require non-empty
strings. For index-based lookups, pass a nonnegative integer in the
native range or an object whose `Index` has that type. Invalid native
arguments raise an `Error`. An exception from an `Index` accessor can
propagate unchanged.

Each iterator filter argument accepts a non-empty name, an iterable of
non-empty names, `null`, or `undefined`. Invalid inputs raise
`TypeError`. Unknown filter names raise `ReferenceError`.

```js
const {
	GetWeaponsByClassName,
	GetWeaponsByName,
	GetWeapon,
	GetCurrentWeapon,
	WeaponIterator,
} = require("filters/weapons");
const { LogInfo } = require("loggers");

function VerifyWeaponErrors() {
	const GetWeaponsWithEmptyClassName = () => GetWeaponsByClassName("");
	const GetWeaponsWithNumericName = () => GetWeaponsByName(42);
	const GetCurrentWeaponWithNullPlayer = () => GetCurrentWeapon(null);
	const GetWeaponWithNegativeIndex = () => GetWeapon(-1);
	const CreateIteratorWithUnknownFilter = () => new WeaponIterator("MissingFilter");
	const vecInvalidWeaponOperations = [
		{ ExpectedErrorType: Error, Operation: GetWeaponsWithEmptyClassName, OperationName: "Empty class name" },
		{ ExpectedErrorType: Error, Operation: GetWeaponsWithNumericName, OperationName: "Numeric weapon name" },
		{ ExpectedErrorType: Error, Operation: GetCurrentWeaponWithNullPlayer, OperationName: "Null player" },
		{ ExpectedErrorType: Error, Operation: GetWeaponWithNegativeIndex, OperationName: "Negative weapon index" },
		{ ExpectedErrorType: ReferenceError, Operation: CreateIteratorWithUnknownFilter, OperationName: "Unknown iterator filter" },
	];

	for (const InvalidWeaponOperation of vecInvalidWeaponOperations) {
		const ExpectedErrorType = InvalidWeaponOperation.ExpectedErrorType;
		const Operation = InvalidWeaponOperation.Operation;
		const strOperationName = InvalidWeaponOperation.OperationName;
		let CaughtError = null;

		try {
			Operation();
		} catch (ErrorValue) {
			CaughtError = ErrorValue;
		}

		if (!(CaughtError instanceof ExpectedErrorType)) {
			throw new Error(`${strOperationName} did not throw ${ExpectedErrorType.name}.`);
		}

		LogInfo("WeaponExpectedError Operation=%s ErrorType=%s Message=%s", strOperationName, CaughtError.name, CaughtError.message);
	}
}

VerifyWeaponErrors();
```

Use the `Weapon` field of the returned object when you need the short
name. For lifecycle changes, use the entity methods for the current SDK.

## Related modules

- Lazy iterator methods and custom sources. [`filters/iterator`](filters-iterator.md)
- SDK profile records and tags. [`weapons/data`](weapons-data.md)
- KeyValues-backed weapon-script records. [`weapons/scripts`](weapons-scripts.md)
- Native entity fields and methods. [`entities/entity`](entities-entity.md)
- Send-table discovery and typed access. [`entities/props`](entities-props.md)
- DataMap discovery and typed access. [`entities/datamaps`](entities-datamaps.md)
- Entity creation and spawning. [`entities/factories`](entities-factories.md)
- Player references for `GetCurrentWeapon()`. [`players/entity`](players-entity.md)
