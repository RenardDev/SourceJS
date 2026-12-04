# `require("entities/dictionary")`

> Navigation: read Ownership and lifecycle before keeping Entity records. Native registry API describes one-time collections. The dictionary sections explain listener-backed caches and their cleanup.

[`entities/dictionary`](../../packages/sourcejs/entities/dictionary.js) exposes
the current entity registry installed by
[`ModuleBindings.cpp`](../../src/sourcejs/modules/ModuleBindings.cpp). Registry
calls return newly collected containers with live Entity values. Use the two
`Map` subclasses to maintain an entity cache inside a plugin context.

## Table of contents

- [Import](#import)
- [Ownership and lifecycle](#ownership-and-lifecycle)
- [Returned entity objects](#returned-entity-objects)
- [Native registry API](#native-registry-api)
- [EntityDictionary](#entitydictionary)
- [ENTITY_DICTIONARY](#entity_dictionary)
- [SyncedEntityDictionary](#syncedentitydictionary)
- [Practical workflows](#practical-workflows)
- [Errors and common mistakes](#errors-and-common-mistakes)
- [Related modules](#related-modules)

## Import

The package exposes eleven names. Import a named export for each operation
your script uses.

```js
const {
	ENTITY_DICTIONARY,
	Entity,
	EntityDictionary,
	SyncedEntityDictionary,
	GetAllEntities,
	GetEntity,
	GetEntityDictionaryEntries,
	GetEntityDictionaryKeys,
	GetEntityDictionaryValues,
	GetEntityFromDictionary,
	HasEntityInDictionary,
} = require("entities/dictionary");
```

`Entity(EntityReference)` is the JavaScript wrapper for an index or an object
with `Index`. `GetEntityFromDictionary()` also accepts both forms. The native
`GetEntity()` takes an entity index directly.

## Ownership and lifecycle

Choose a registry collection for one-time queries or a dictionary for a cache.

1. `GetAllEntities()`, `GetEntityDictionaryKeys()`, `GetEntityDictionaryValues()`,
   and `GetEntityDictionaryEntries()` scan the native edict registry on each call.
   The result container captures membership at that moment. Any Entity values
   inside it remain live native views.
2. `EntityDictionary` populates missing entries on demand. It subscribes to
   `NetworkedEntityDeleted` and evicts entries when the engine reports deletion.
3. `SyncedEntityDictionary` also scans an iterable at construction and subscribes
   to `NetworkedEntityCreated`, so the cache follows the selected entity set.

Each plugin context owns its `ENTITY_DICTIONARY`, custom dictionaries,
factories, and callbacks. The contexts query the same engine registry.
Perform registry and cache operations on the server thread.

Call `Unload()` on each custom dictionary during plugin unload to remove its
listeners. If the cached values should be released then, call `clear()` as well.

SourceJS owns `ENTITY_DICTIONARY` for the whole plugin context and releases its
listeners when that context unloads.

## Returned entity objects

`Entity()`, `GetEntity()`, `GetEntityFromDictionary()`, `GetEntityDictionaryValues()`, `GetEntityDictionaryEntries()`, and `GetAllEntities()` return the same native Entity shape used by [`entities`](entities.md) and [`entities/entity`](entities-entity.md).

### Live fields

| Field | Access | Meaning |
| --- | --- | --- |
| `Index` | read-only integer | Edict index represented by the object. |
| `Valid` | read-only boolean | Whether that edict currently exists and is not free. |
| `Free` | writable boolean | Current free flag managed by the engine. |
| `ClassName` | read-only string | Current engine class name, or `""` after invalidation. |
| `StateFlags` | live integer | Writable `edict_t::m_fStateFlags`. |
| `NetworkSerialNumber` | live integer | Writable edict serial number, normally engine-owned. |
| `Edict` | read-only object or `null` | Point-in-time address record for the current edict. |
| `BaseEntity` | read-only object or `null` | Point-in-time address record for the current `CBaseEntity`. |
| `Address` | read-only `bigint` | Native `CBaseEntity*` address, or `0n` when unavailable. |
| `BaseHandle` | read-only object or `null` | Point-in-time SDK handle record. |
| `HandleValue` | read-only integer | Packed integer handle, or `-1` when unavailable. |

The `Edict`, `BaseEntity`, and `BaseHandle` getters create a JavaScript snapshot
on each read. Editing the snapshot changes only that object. Its native
references are borrowed and expire with the entity. Re-read the property on
the current Entity to get fresh values.

Entity objects resolve live fields and methods by index. Discard a saved
Entity after its deletion callback because the engine can reuse the index.

Every Entity exposes `RemoveEntity()`. SDKs with `CBaseEntity::AcceptInput`
also expose `SlayEntity()` and `CallEntityInput(strInputName, InputValue?, flInputDelay?)`.
The selected SDK also determines the available sendprop and datamap methods.
See [`entities`](entities.md), [`entities/props`](entities-props.md), and
[`entities/datamaps`](entities-datamaps.md) for their contracts.

## Native registry API

The seven native registry functions inspect current non-free edicts. When the
registry contains no occupied edicts, the collection results are empty.
The JavaScript `Entity()` wrapper validates its selector before delegating to
`GetEntityFromDictionary()`.

| API | Return | Behavior |
| --- | --- | --- |
| `GetAllEntities()` | object | Own numeric keys for current Entity objects and an integer `Count`. |
| [`Entity(EntityReference)`](#entityentityreference) | Entity or `null` | Takes a nonnegative safe-integer `number` or an object with such an `Index`. An otherwise valid index outside the native signed 32-bit range returns `null`. |
| `GetEntity(nEntityIndex)` | Entity or `null` | Takes a signed 32-bit integer `number`. Other inputs and an omitted argument throw. A negative, absent, or free index returns `null`. |
| `GetEntityFromDictionary(EntityValue)` | Entity or `null` | Takes a signed 32-bit integer `number` or an object with such an `Index`. A negative index, invalid selector, or absent or free edict returns `null`. An omitted argument throws. |
| `HasEntityInDictionary(EntityValue)` | boolean | Uses the same selectors as `GetEntityFromDictionary()`. It returns `false` for a negative index, invalid selector, or absent or free edict. An omitted argument throws. |
| `GetEntityDictionaryKeys()` | `number[]` | Current integer entity indexes. |
| `GetEntityDictionaryValues()` | `Entity[]` | Current live Entity objects. |
| `GetEntityDictionaryEntries()` | `[nEntityIndex, Entity][]` | Returns current signed-index/value pairs. |

Re-run a collection operation to get fresh membership. The returned container
captures membership at the time of the call.

The native collections define own data properties, including `Count`, array
indexes, and both slots of each entry pair. They bypass inherited numeric
setters and publish complete containers after successful construction.

`GetEntityFromDictionary()` and `HasEntityInDictionary()` propagate an exception
from an input object's `Index` getter before attempting the edict lookup.

Native-only failures become JavaScript errors. An existing selector exception
is preserved. The collector commits its index list after the complete scan.
Entity values remain borrowed views, so their lifetime follows the engine.

### Inspect the current registry

Run the diagnostic while a map is active. Each collection is a separate scan,
so the example checks that its selected index still resolves before logging.

```js
const {
	Entity,
	GetAllEntities,
	GetEntity,
	GetEntityDictionaryEntries,
	GetEntityDictionaryKeys,
	GetEntityDictionaryValues,
	GetEntityFromDictionary,
	HasEntityInDictionary,
} = require("entities/dictionary");
const { LogInfo } = require("loggers");

function IsNonWorldEntityIndex(unEntityIndex) {
	return unEntityIndex > 0;
}

function InspectCurrentRegistry() {
	const EntityRegistry = GetAllEntities();
	const vecEntityIndexes = GetEntityDictionaryKeys();
	const vecEntityValues = GetEntityDictionaryValues();
	const vecEntityEntries = GetEntityDictionaryEntries();
	const unFirstEntityIndex = vecEntityIndexes.find(IsNonWorldEntityIndex);
	if (unFirstEntityIndex === undefined) {
		throw new Error("The current registry has no non-world entities.");
	}

	const WrappedEntity = Entity(unFirstEntityIndex);
	const NativeEntity = GetEntity(unFirstEntityIndex);
	const LookedUpEntity = GetEntityFromDictionary(unFirstEntityIndex);
	if (!WrappedEntity || !NativeEntity || !LookedUpEntity || !HasEntityInDictionary(unFirstEntityIndex)) {
		throw new Error(`Entity ${unFirstEntityIndex} disappeared during registry inspection.`);
	}

	LogInfo("InspectEntityRegistry Result=%j", {
		WrappedClassName: WrappedEntity.ClassName,
		NativeIndex: NativeEntity.Index,
		LookupClassName: LookedUpEntity.ClassName,
		EntityCount: EntityRegistry.Count,
		EntryCount: vecEntityEntries.length,
		ValueCount: vecEntityValues.length,
	});
}

InspectCurrentRegistry();
```

### `Entity(EntityReference)`

`Entity(EntityReference)` accepts a nonnegative safe-integer edict index as
a `number`, or an object whose `Index` has that type. Invalid selector types
throw `TypeError`. A signed 32-bit range miss or an absent or free edict returns
`null` from the native registry lookup.

Use this wrapper for a direct, uncached lookup.

```js
const { Entity, GetEntityDictionaryKeys } = require("entities/dictionary");
const { LogInfo } = require("loggers");

function IsNonWorldEntityIndex(unEntityIndex) {
	return unEntityIndex > 0;
}

const unEntityIndex = GetEntityDictionaryKeys().find(IsNonWorldEntityIndex);
if (unEntityIndex === undefined) {
	throw new Error("The current registry has no non-world entities.");
}

const EntityValue = Entity(unEntityIndex);
if (!EntityValue) {
	throw new Error(`Entity ${unEntityIndex} disappeared before resolution.`);
}

LogInfo("InspectEntity Result=%j", {
	Valid: EntityValue.Valid,
	Address: `0x${EntityValue.Address.toString(16).toUpperCase()}`,
	ClassName: EntityValue.ClassName,
	Index: EntityValue.Index,
});
```

## `EntityDictionary`

### Constructor

```text
new EntityDictionary(EntityFactory = Entity, ...vecFactoryArguments)
```

`EntityFactory` is a function or `null`. It receives
`(unEntityIndex, ...vecFactoryArguments)`. It can return any concrete cache
value, including a falsy primitive. A `null` or `undefined` result throws.
With a `null` factory, callers populate the cache with inherited `set()` and
can clear it with `clear()`. A lookup for a missing key throws.

The constructor registers its deletion listener before returning. If plugin
initialization later fails, call `Unload()` in the surrounding cleanup path.

### Public fields

| Field | Type | Meaning |
| --- | --- | --- |
| `EntityFactory` | function or `null` | Factory used for uncached indexes. |
| `EntityFactoryArguments` | array | Extra constructor arguments passed after every index. |
| `NetworkedEntityDeletedCallback` | function | Stable bound deletion callback registered with listeners. |
| `NetworkedEntityDeletedListenerRegistered` | boolean | Whether the deletion listener is currently owned. |
| `size` | integer | Inherited live `Map` entry count. |

### Methods

| Method | Return | Behavior |
| --- | --- | --- |
| `CreateMissingEntity(unEntityIndex)` | factory result | Calls the factory even for a cached index. Stores the result if it is unmarked for deletion. Pass a nonnegative safe-integer `number` directly. Factory errors retain their original thrown value as `cause`, even if formatting the diagnostic fails. |
| `get(EntityReference)` | cached/factory value | Requires a non-negative safe index or object with `Index`, returns a cached value, or calls `CreateMissingEntity()`. |
| `has(EntityReference)` | boolean | Tests whether the normalized index is in this cache. |
| `keys()` | Map iterator | Returns a live iterator over cached indexes. |
| `values()` | Map iterator | Returns a live iterator over cached values. |
| `entries()` | Map iterator | Returns a live iterator over cached `[unEntityIndex, ValueEntityCache]` pairs. |
| `delete(EntityReference)` | boolean | Removes one cache entry. Returns `true` if an entry was present. |
| `FromIntegerHandle(unEntityHandle)` | cached/factory value | Resolves an unsigned 32-bit packed handle through `entities/helpers.GetEntityIndexFromIntegerHandle()` and delegates to `get()`. |
| `OnNetworkedEntityDeleted(EntityReference)` | boolean | Returns `false` for an uncached index. Otherwise calls `OnAutomaticallyRemoved(unEntityIndex)` and deletes the cached entry in `finally`, even if the hook throws. Returns `true` only when that hook completes. |
| `OnAutomaticallyRemoved(unEntityIndex)` | `undefined` | Empty subclass hook invoked before automatic deletion. |
| `Unload()` | boolean | Unregisters the deletion listener. Returns `true` on success and `false` if already unloaded. An exception leaves registration available for retry. Cached values remain intact. |
| `[Symbol.iterator]()` | Map iterator | Iterates cached `[unEntityIndex, ValueEntityCache]` pairs. |

`get`, `has`, and `delete` normalize entity references before operating on the
cache. The iterator methods delegate to `Map`. Inherited
`set(unEntityIndex, ValueEntityCache)` and `clear()` operate directly on the
JavaScript cache. The caller supplies and validates any entities stored by hand.

### Cache decorated records

Use the factory arguments to associate plugin metadata with a live Entity
in a separate record.

```js
const { Entity, EntityDictionary, GetEntityDictionaryKeys } = require("entities/dictionary");
const { LogInfo } = require("loggers");

function CreateEntityCacheRecord(unEntityIndex, strOwner) {
	const EntityValue = Entity(unEntityIndex);
	if (!EntityValue) {
		throw new Error(`Entity ${unEntityIndex} disappeared before cache creation.`);
	}

	return { Entity: EntityValue, Owner: strOwner };
}

function IsNonWorldEntityIndex(unEntityIndex) {
	return unEntityIndex > 0;
}

function CacheDecoratedRecords() {
	const unEntityIndex = GetEntityDictionaryKeys().find(IsNonWorldEntityIndex);
	if (unEntityIndex === undefined) {
		throw new Error("The current registry has no non-world entities.");
	}

	const mapEntityCache = new EntityDictionary(CreateEntityCacheRecord, "round-controller");

	try {
		const CreatedRecord = mapEntityCache.CreateMissingEntity(unEntityIndex);
		const CachedRecord = mapEntityCache.get(unEntityIndex);
		const nEntityHandle = CreatedRecord.Entity.HandleValue;
		if (nEntityHandle === -1) {
			throw new Error(`Entity ${unEntityIndex} has no valid packed handle.`);
		}

		const RecordFromHandle = mapEntityCache.FromIntegerHandle(nEntityHandle >>> 0);
		const vecIteratedRecords = [...mapEntityCache];
		LogInfo("CacheDecoratedEntities Result=%j", {
			EntityIndexes: Array.from(mapEntityCache.keys()),
			CachedIdentity: CachedRecord === CreatedRecord,
			FromHandleIdentity: RecordFromHandle === CreatedRecord,
			HasEntity: mapEntityCache.has(unEntityIndex),
			Owner: CreatedRecord.Owner,
			EntryCount: Array.from(mapEntityCache.entries()).length,
			IteratedRecordCount: vecIteratedRecords.length,
			ValueCount: Array.from(mapEntityCache.values()).length,
		});

		if (!mapEntityCache.delete(unEntityIndex)) {
			throw new Error(`Unable to delete cached entity ${unEntityIndex}.`);
		}
	} finally {
		if (!mapEntityCache.Unload()) {
			throw new Error("Unable to unregister the entity-cache listener.");
		}
	}
}

CacheDecoratedRecords();
```

`HandleValue` exposes signed 32-bit bits, with `-1` as the unavailable sentinel.
The example preserves those bits as an unsigned value for `FromIntegerHandle()`.

### Disable automatic cache creation

Use a `null` factory for a cache populated explicitly with `set()`. A lookup
for a missing index throws.

```js
const { Entity, EntityDictionary, GetEntityDictionaryKeys } = require("entities/dictionary");
const { LogInfo } = require("loggers");

function IsNonWorldEntityIndex(unEntityIndex) {
	return unEntityIndex > 0;
}

function UseManualEntityCache() {
	const unEntityIndex = GetEntityDictionaryKeys().find(IsNonWorldEntityIndex);
	if (unEntityIndex === undefined) {
		throw new Error("The current registry has no non-world entities.");
	}

	const EntityValue = Entity(unEntityIndex);
	if (!EntityValue) {
		throw new Error(`Entity ${unEntityIndex} disappeared before cache insertion.`);
	}

	const mapEntityCache = new EntityDictionary(null);

	try {
		mapEntityCache.set(unEntityIndex, EntityValue);
		LogInfo("ReadEntityCache Result=%j", { ClassName: mapEntityCache.get(unEntityIndex).ClassName });

		if (!mapEntityCache.delete(unEntityIndex)) {
			throw new Error(`Unable to delete cached entity ${unEntityIndex}.`);
		}

		let MissingError = null;

		try {
			mapEntityCache.get(unEntityIndex);
		} catch (ErrorValue) {
			MissingError = ErrorValue;
		}

		if (!MissingError) {
			throw new Error("A cache lookup with a null factory must reject a missing entry.");
		}

		LogInfo("ReadMissingEntityCache Result=%j", { Error: MissingError.message });
	} finally {
		if (!mapEntityCache.Unload()) {
			throw new Error("Unable to unregister the manual cache listener.");
		}
	}
}

UseManualEntityCache();
```

### Deletion hook

Override `OnAutomaticallyRemoved(unEntityIndex)` to release metadata before
the entry is evicted. The registered listener forwards the engine's deletion
event to `OnNetworkedEntityDeleted(EntityReference)`. The example calls that
method directly to exercise cache eviction.

```js
const { Entity, EntityDictionary, GetEntityDictionaryKeys } = require("entities/dictionary");
const { LogInfo } = require("loggers");

function CreateTrackedEntityRecord(unEntityIndex) {
	const EntityValue = Entity(unEntityIndex);
	if (!EntityValue) {
		throw new Error(`Entity ${unEntityIndex} disappeared before cache creation.`);
	}

	return { Samples: [], Entity: EntityValue };
}

function IsNonWorldEntityIndex(unEntityIndex) {
	return unEntityIndex > 0;
}

class TrackingEntityDictionary extends EntityDictionary {
	constructor() {
		super(CreateTrackedEntityRecord);
		this.RemovedEntityIndexes = [];
	}

	OnAutomaticallyRemoved(unEntityIndex) {
		this.RemovedEntityIndexes.push(unEntityIndex);
	}
}

function VerifyDeletionHook() {
	const unEntityIndex = GetEntityDictionaryKeys().find(IsNonWorldEntityIndex);
	if (unEntityIndex === undefined) {
		throw new Error("The current registry has no non-world entities.");
	}

	const EntityValue = Entity(unEntityIndex);
	if (!EntityValue) {
		throw new Error(`Entity ${unEntityIndex} disappeared before deletion handling.`);
	}

	const mapEntityCache = new TrackingEntityDictionary();

	try {
		mapEntityCache.get(unEntityIndex).Samples.push(unEntityIndex);

		const bRemoved = mapEntityCache.OnNetworkedEntityDeleted(EntityValue);
		if (!bRemoved || mapEntityCache.has(unEntityIndex)
			|| (mapEntityCache.RemovedEntityIndexes.length !== 1) || (mapEntityCache.RemovedEntityIndexes[0] !== unEntityIndex)) {
			throw new Error("The automatic deletion callback did not remove the cached entity.");
		}

		LogInfo("HandleEntityDeletion Result=%j", { RemovedEntityIndexes: mapEntityCache.RemovedEntityIndexes, Removed: bRemoved });
	} finally {
		if (!mapEntityCache.Unload()) {
			throw new Error("Unable to unregister the tracking-cache listener.");
		}
	}
}

VerifyDeletionHook();
```

### Deletion-marked factory result

When a factory returns an object with a callable `IsEntityMarkedForDeletion`,
the method must return a primitive `boolean`. Other values throw `TypeError`.
Returning `false` stores the result. Returning `true` keeps the previous cache
state and returns the provisional result. Other non-nullish factory results
are stored directly.

```js
const { EntityDictionary, GetEntityDictionaryKeys } = require("entities/dictionary");
const { LogInfo } = require("loggers");

let bEntityMarkedForDeletion = true;

function IsEntityMarkedForDeletion() {
	return bEntityMarkedForDeletion;
}

function CreateDeletionMarkedEntityRecord(unEntityIndex) {
	return { IsEntityMarkedForDeletion, Index: unEntityIndex };
}

function IsNonWorldEntityIndex(unEntityIndex) {
	return unEntityIndex > 0;
}

function VerifyDeletionMarkedFactoryResult() {
	const unEntityIndex = GetEntityDictionaryKeys().find(IsNonWorldEntityIndex);
	if (unEntityIndex === undefined) {
		throw new Error("The current registry has no non-world entities.");
	}

	const mapEntityCache = new EntityDictionary(CreateDeletionMarkedEntityRecord);

	try {
		const ProvisionalRecord = mapEntityCache.CreateMissingEntity(unEntityIndex);
		const bCachedWhileMarked = mapEntityCache.has(unEntityIndex);

		bEntityMarkedForDeletion = false;

		const RetainedRecord = mapEntityCache.get(unEntityIndex);
		if (bCachedWhileMarked || !mapEntityCache.has(unEntityIndex)
			|| (ProvisionalRecord.Index !== unEntityIndex) || (RetainedRecord.Index !== unEntityIndex)) {
			throw new Error("Deletion-marked cache retention did not follow the factory contract.");
		}

		LogInfo("CreateDeletionMarkedEntity Result=%j", { ProvisionalEntityIndex: ProvisionalRecord.Index, RetainedEntityIndex: RetainedRecord.Index });
	} finally {
		if (!mapEntityCache.Unload()) {
			throw new Error("Unable to unregister the marked-result cache listener.");
		}
	}
}

VerifyDeletionMarkedFactoryResult();
```

## `ENTITY_DICTIONARY`

`ENTITY_DICTIONARY` is the plugin context's `EntityDictionary` instance. It
starts empty, creates native Entity objects on demand through `Entity`, and
evicts them on networked deletion. Use `GetAllEntities()` to scan all current
edicts. The example removes only an entry it caused the cache to create.

```js
const { ENTITY_DICTIONARY, GetEntityDictionaryKeys } = require("entities/dictionary");
const { LogInfo } = require("loggers");

function IsNonWorldEntityIndex(unEntityIndex) {
	return unEntityIndex > 0;
}

const unEntityIndex = GetEntityDictionaryKeys().find(IsNonWorldEntityIndex);
if (unEntityIndex === undefined) {
	throw new Error("The current registry has no non-world entities.");
}

const bWasCached = ENTITY_DICTIONARY.has(unEntityIndex);
try {
	const FirstEntityRead = ENTITY_DICTIONARY.get(unEntityIndex);
	const SecondEntityRead = ENTITY_DICTIONARY.get(unEntityIndex);
	if (FirstEntityRead !== SecondEntityRead) {
		throw new Error("ENTITY_DICTIONARY did not preserve cached identity.");
	}

	LogInfo("ReadSharedEntityCache Result=%j", { ClassName: FirstEntityRead.ClassName, EntityIndex: FirstEntityRead.Index });
} finally {
	if (!bWasCached && ENTITY_DICTIONARY.has(unEntityIndex)) {
		ENTITY_DICTIONARY.delete(unEntityIndex);
	}
}
```

## `SyncedEntityDictionary`

### Constructor

```text
new SyncedEntityDictionary(EntityFactory = Entity, EntityIterable = null, ...vecFactoryArguments)
```

Supply a factory function. A `null` factory throws for this constructor.
With the default iterable, each synchronization scans
`GetEntityDictionaryValues()` and accepts every current entity. A custom
`EntityIterable` supplies `Symbol.iterator` and may expose
`IsEntityValid(EntityReference)`. The predicate receives the original
reference with the iterable as `this`, and a truthy result accepts it. This
applies during synchronization and later creation callbacks.

Construction runs in this order.

1. Register the inherited deletion listener.
2. Call `Resynchronize()`.
3. Register the creation listener.

If synchronization or creation-listener registration throws, construction
attempts to release the inherited deletion listener. Successful cleanup
preserves the original thrown value. If cleanup throws too, an
`AggregateError` retains both values in construction-then-cleanup order,
including falsy values.

`get()` reads synchronized entries. A cache miss throws
`Entity index is not synced`.

`Resynchronize()` clears the cache before iterating. An iterator, predicate,
factory, or hook error propagates and can leave a partially rebuilt cache.
Supply an iterable that can be traversed again if you plan to resynchronize.

### Additional fields

| Field | Type | Meaning |
| --- | --- | --- |
| `EntityIterator` | iterable | Source used by `Resynchronize()` and optional creation filtering. |
| `NetworkedEntityCreatedCallback` | function | Stable bound creation callback. |
| `NetworkedEntityCreatedListenerRegistered` | boolean | Whether the creation listener is currently owned. |

### Additional and overridden methods

| Method | Return | Behavior |
| --- | --- | --- |
| `CreateMissingEntity(unEntityIndex)` | throws | Signals an unsynchronized index. Creation callbacks use the base factory implementation. |
| `Resynchronize()` | this dictionary | Clears the cache and processes each iterable value through `OnNetworkedEntityCreated()`. |
| `OnNetworkedEntityCreated(EntityReference)` | boolean | Tests the optional predicate before normalizing the index. Every accepted reference runs the base factory again and then calls `OnAutomaticallyCreated(unEntityIndex)`. A hook failure propagates after any cache insertion. Otherwise returns whether the reference was accepted. |
| `OnAutomaticallyCreated(unEntityIndex)` | `undefined` | Empty subclass hook invoked after accepted factory processing, including for a provisional deletion-marked result. |
| `Unload()` | boolean | Attempts creation- and deletion-listener removal independently, in that order. Successful steps clear their own registration flags; failed steps remain recorded for retry. One thrown value propagates unchanged; two produce `AggregateError([CreationError, DeletionError], ...)`. With no errors, returns whether either listener was removed; cached values remain intact. |

### Mirror all current entities

Run the default constructor on an active map to mirror the occupied edicts.
This example checks the result of an explicit rebuild and verifies that a
missing index throws.

```js
const { SyncedEntityDictionary } = require("entities/dictionary");
const { LogInfo } = require("loggers");

function MirrorAllCurrentEntities() {
	const mapEntityCache = new SyncedEntityDictionary();

	try {
		const vecEntityIndexesBeforeSynchronization = Array.from(mapEntityCache.keys());

		if (mapEntityCache.Resynchronize() !== mapEntityCache) {
			throw new Error("SyncedEntityDictionary.Resynchronize() did not return its dictionary.");
		}

		const vecSynchronizedEntities = Array.from(mapEntityCache.values());
		if (vecSynchronizedEntities.length === 0) {
			throw new Error("The synchronized dictionary has no current entities.");
		}

		LogInfo("ResynchronizeEntities Result=%j", {
			FirstClassName: vecSynchronizedEntities[0].ClassName,
			AfterCount: mapEntityCache.size,
			BeforeCount: vecEntityIndexesBeforeSynchronization.length,
		});

		const unMissingEntityIndex = Number.MAX_SAFE_INTEGER;
		let MissingError = null;

		try {
			mapEntityCache.get(unMissingEntityIndex);
		} catch (ErrorValue) {
			MissingError = ErrorValue;
		}

		if (!MissingError) {
			throw new Error("A missing synchronized index must throw.");
		}

		LogInfo("ReadUnsynchronizedEntityCache Result=%j", { Error: MissingError.message });
	} finally {
		if (!mapEntityCache.Unload()) {
			throw new Error("Unable to unregister the synchronized dictionary listeners.");
		}
	}
}

MirrorAllCurrentEntities();
```

### Filter and decorate synchronized entities

The iterable filters props and the subclass records automatic additions and
removals. The base constructor can call `OnAutomaticallyCreated()` before the
derived constructor body runs. Initialize the arrays only when absent to keep
any indexes recorded during that first scan.

```js
const { Entity, GetEntityDictionaryValues, SyncedEntityDictionary } = require("entities/dictionary");
const { LogInfo } = require("loggers");

function CreatePropEntityRecord(unEntityIndex, strOwner) {
	const EntityValue = Entity(unEntityIndex);
	if (!EntityValue) {
		throw new Error(`Entity ${unEntityIndex} disappeared before cache creation.`);
	}

	return { Entity: EntityValue, Owner: strOwner };
}

function IsPropEntity(EntityValue) {
	return EntityValue.ClassName.startsWith("prop_");
}

const PropEntityIterable = {
	*[Symbol.iterator]() {
		yield* GetEntityDictionaryValues();
	},
	IsEntityValid: IsPropEntity,
};

class PropEntityDictionary extends SyncedEntityDictionary {
	constructor() {
		super(CreatePropEntityRecord, PropEntityIterable, "physics-monitor");

		// Keep any indexes recorded while the base constructor synchronized.
		this.CreatedEntityIndexes ??= [];
		this.RemovedEntityIndexes ??= [];
	}

	OnAutomaticallyCreated(unEntityIndex) {
		const vecCreatedEntityIndexes = (this.CreatedEntityIndexes ??= []);
		vecCreatedEntityIndexes.push(unEntityIndex);
	}

	OnAutomaticallyRemoved(unEntityIndex) {
		const vecRemovedEntityIndexes = (this.RemovedEntityIndexes ??= []);
		vecRemovedEntityIndexes.push(unEntityIndex);
	}
}

function IsNonPropEntity(EntityValue) {
	return !IsPropEntity(EntityValue);
}

function VerifySynchronizedPredicateLifecycle() {
	const mapEntityCache = new PropEntityDictionary();

	try {
		const vecCurrentEntities = GetEntityDictionaryValues();
		const PropEntity = vecCurrentEntities.find(IsPropEntity);
		const NonPropEntity = vecCurrentEntities.find(IsNonPropEntity);
		if (!PropEntity || !NonPropEntity) {
			throw new Error("The current registry needs both prop and non-prop entities for this example.");
		}

		const bAcceptedNonPropEntity = mapEntityCache.OnNetworkedEntityCreated(NonPropEntity);
		const bAcceptedPropEntity = mapEntityCache.OnNetworkedEntityCreated(PropEntity);
		const bRemovedPropEntity = mapEntityCache.OnNetworkedEntityDeleted(PropEntity);

		if (bAcceptedNonPropEntity || !bAcceptedPropEntity || !bRemovedPropEntity
			|| !mapEntityCache.CreatedEntityIndexes.includes(PropEntity.Index) || !mapEntityCache.RemovedEntityIndexes.includes(PropEntity.Index)) {
			throw new Error("The synchronized predicate lifecycle did not match the selected entities.");
		}

		LogInfo("SynchronizePropEntities Result=%j", {
			AcceptedNonPropEntity: bAcceptedNonPropEntity,
			AcceptedPropEntity: bAcceptedPropEntity,
			RemovedPropEntity: bRemovedPropEntity,
		});
	} finally {
		if (!mapEntityCache.Unload()) {
			throw new Error("Unable to unregister the prop dictionary listeners.");
		}
	}
}

VerifySynchronizedPredicateLifecycle();
```

## Practical workflows

Choose a lookup, a one-time scan, or a cache according to the required lifetime.

| Need | API |
| --- | --- |
| One current entity with no cache | `Entity(EntityReference)` |
| Current engine membership point-in-time scan | `GetEntityDictionaryKeys()`, `GetEntityDictionaryValues()`, `GetEntityDictionaryEntries()`, or `GetAllEntities()` |
| Nullable current lookup by index or Entity-like object | `GetEntityFromDictionary(EntityValue)` |
| Strictly typed numeric-index lookup | `GetEntity(nEntityIndex)` |
| Lazy per-plugin Entity cache | `ENTITY_DICTIONARY` |
| Lazy cache of custom records | `EntityDictionary` |
| Cache populated explicitly | `new EntityDictionary(null)` and inherited `set()` |
| Live membership synchronized from all entities | `new SyncedEntityDictionary()` |
| Live membership synchronized from a filtered iterable | `new SyncedEntityDictionary(EntityFactory, EntityIterable, ...vecFactoryArguments)` |

For a one-time scan, use `GetEntityDictionaryValues()` or the iterators in
[`filters/entities`](filters-entities.md).

## Errors and common mistakes

- Use a nonnegative safe-integer `number` or an object with `Index` for the
  JavaScript lookups. The [native registry API](#native-registry-api) documents
  the signed 32-bit range and the result for each invalid selector.
- `EntityDictionary.has(EntityReference)` checks cached membership.
  `HasEntityInDictionary(EntityValue)` checks the engine registry.
- `delete()` and `clear()` remove JavaScript entries. Use Entity `RemoveEntity()`
  to request engine removal.
- A factory must return a concrete value. A thrown factory value is stored as
  `cause` on the wrapper error, including falsy values. Failed diagnostic
  formatting uses a fixed fallback message. Side effects already performed by
  a factory or hook remain in effect.
- Refresh a synchronized cache with `Resynchronize()` or through a creation
  event. A lookup for an unsynchronized index throws.
- Materialize a `Map` iterator with `Array.from(...)` when an operation needs
  a point-in-time array.
- Call `Unload()` to release listeners owned by a custom dictionary. Drop
  entity-owned resources on deletion because the engine can reuse the index.

## Related modules

- Native and decorated Entity fields and methods. [`entities`](entities.md)
- Direct Entity creation. [`entities/entity`](entities-entity.md)
- Handle, edict, base-entity, and address conversions. [`entities/helpers`](entities-helpers.md)
- Creation and deletion managers used by the dictionaries. [`listeners`](listeners.md)
- Filtered iteration for one-time queries. [`filters/entities`](filters-entities.md)
