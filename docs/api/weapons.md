# `require("weapons")`

Use the contents to find the workflow for inventory, active weapons or native
properties. Read [Weapon Values](#weapon-values) for the returned wrapper and
[Errors and Lifetime](#errors-and-lifetime) before modifying a live weapon.

`weapons` enumerates live edicts whose class starts with `weapon_`. The
package combines current weapon lookup and native operations with factory,
decoration, clip, ammo, owner and drop helpers. Its entry point is
`packages/sourcejs/weapons/index.js`.

Native construction publishes the wrapper after installing its live
properties. An installation exception propagates unchanged. A failure
without an exception reports `Failed to install Entity live properties.` or
`Failed to install Weapon live properties.` according to the failing stage.

The shared property and ammo installers define their methods as own writable,
enumerable and configurable data properties on fresh module objects. The
constants installer uses the same property attributes for metadata, SDK
tables and entries. These native definitions bypass inherited properties.
[`weapons/constants`](weapons-constants.md)

## Contents

- [Import](#import)
- [Exports](#exports)
- [Weapon Values](#weapon-values)
- [Current Inventory](#current-inventory)
- [Resolving Weapons](#resolving-weapons)
- [Active Weapon](#active-weapon)
- [Reserve Ammo](#reserve-ammo)
- [Generic Sendprops](#generic-sendprops)
- [Typed Scalar Sendprops](#typed-scalar-sendprops)
- [Entity Sendprops](#entity-sendprops)
- [Character-Array Sendprops](#character-array-sendprops)
- [Removing A Weapon](#removing-a-weapon)
- [Errors and Lifetime](#errors-and-lifetime)
- [Common Mistakes](#common-mistakes)
- [Related Modules](#related-modules)

## Import

```js
const {
	AMMO_PROPERTY_PREFIX,
	CLIP_PROPERTY,
	OWNER_PROPERTY,
	PRIMARY_AMMO_TYPE_PROPERTY,
	SECONDARY_AMMO_TYPE_PROPERTY,
	SECONDARY_CLIP_PROPERTY,
	Weapon,
	GetAllWeapons,
	GetWeaponsByClassName,
	GetWeaponsByName,
	GetClassName,
	GetClasses,
	GetCount,
	GetCurrentWeapon,
	DecorateWeapon,
	Drop,
	GetAmmo,
	GetClip,
	GetOwner,
	GetProperty,
	GetPropertyEntity,
	GetPropertyFloat,
	GetPropertyInteger,
	GetPropertyString,
	GetPropertyStringArray,
	GetPrimaryAmmoType,
	GetSecondaryAmmo,
	GetSecondaryAmmoType,
	GetSecondaryClip,
	GetWeaponName,
	GetName,
	GetNames,
	Remove,
	SetAmmo,
	SetClip,
	SetProperty,
	SetPropertyEntity,
	SetPropertyFloat,
	SetPropertyInteger,
	SetPropertyString,
	SetPropertyStringArray,
	SetSecondaryAmmo,
	SetSecondaryClip,
} = require("weapons");
```

Importing the module does not enumerate edicts or touch weapon memory.

## Exports

| Export | Result |
| --- | --- |
| `AMMO_PROPERTY_PREFIX` | Player ammo-array prefix used by branch profiles. |
| `CLIP_PROPERTY` | Primary clip sendprop path. |
| `OWNER_PROPERTY` | Weapon owner-handle sendprop path. |
| `PRIMARY_AMMO_TYPE_PROPERTY` | Primary ammo-type sendprop path. |
| `SECONDARY_AMMO_TYPE_PROPERTY` | Secondary ammo-type sendprop path. |
| `SECONDARY_CLIP_PROPERTY` | Secondary clip sendprop path. |
| `Weapon(WeaponValue)` | Decorated live weapon object or `null`. |
| `GetAllWeapons()` | New array of decorated wrappers for current weapon edicts. |
| `GetWeaponsByClassName(strWeaponClassName)` | Fresh decorated array matching one exact full class name. |
| `GetWeaponsByName(strWeaponName)` | Fresh decorated array matching a short or `weapon_`-prefixed name. |
| `GetClassName(WeaponReference)` | Current full class name, or `""` when invalid. |
| `GetClasses()` | Fresh unique full class names in first-edict order. |
| `GetCount()` | Current number of weapon edicts. |
| `GetCurrentWeapon(PlayerReference)` | Borrowed active-weapon entity view passed through conditional decoration, or `null`. |
| `DecorateWeapon(Weapon)` | Returns the same input; eligible objects are decorated in place, preserving existing method names. |
| `Drop(WeaponValue, DropTarget?, DropVelocity?)` | Returns the owner's drop result, or `false` when no positive-index owner resolves. |
| `GetAmmo(WeaponValue)` | Current primary reserve ammo integer. |
| `SetAmmo(WeaponValue, nAmmo)` | Writes primary reserve ammo and returns `true`. |
| `GetClip(WeaponValue)` | Current primary clip integer. Negative clip storage throws. |
| `SetClip(WeaponValue, nPrimaryClip)` | Requires a readable non-negative current clip, then writes and returns `true`. |
| `GetOwner(WeaponValue)` | Decorated current owner entity or `null`. |
| `GetPrimaryAmmoType(WeaponValue)` | Current non-negative primary ammo-type index; negative storage throws. |
| `GetSecondaryAmmoType(WeaponValue)` | Current non-negative secondary ammo-type index; negative storage throws. |
| `GetSecondaryClip(WeaponValue)` | Current secondary clip integer. Negative clip storage throws. |
| `SetSecondaryClip(WeaponValue, nSecondaryClip)` | Requires a readable non-negative current clip, then writes and returns `true`. |
| `GetSecondaryAmmo(WeaponValue)` | Current secondary reserve ammo; requires a resolvable owner and ammo type. |
| `SetSecondaryAmmo(WeaponValue, nSecondaryAmmo)` | Writes secondary reserve ammo through the owner and returns `true`. |
| `GetWeaponName(WeaponValue)` | Normalizes the selector first, then returns the native short name or `""`; malformed selectors throw. |
| `GetProperty(WeaponReference, strPropertyName, strPropertyType?)` | Reads an explicitly typed or inferred sendprop. |
| `SetProperty(WeaponReference, strPropertyName, PropertyValue, strPropertyType?)` | Writes an explicitly typed or inferred sendprop and returns `true`. |
| `GetPropertyEntity(WeaponReference, strPropertyName)` | Current entity-handle target or `null`. |
| `SetPropertyEntity(WeaponReference, strPropertyName, EntityReference)` | Writes a valid entity handle and returns `true`. |
| `GetPropertyFloat(WeaponReference, strPropertyName)` | Current `float` value. |
| `SetPropertyFloat(WeaponReference, strPropertyName, flPropertyValue)` | Writes a finite float and returns `true`. |
| `GetPropertyInteger(WeaponReference, strPropertyName)` | Current signed 32-bit integer. |
| `SetPropertyInteger(WeaponReference, strPropertyName, nPropertyValue)` | Writes an in-range integer and returns `true`. |
| `GetPropertyString(WeaponReference, strPropertyName)` | Current fixed character-array text. |
| `SetPropertyString(WeaponReference, strPropertyName, strPropertyValue)` | Writes fixed character-array text and returns `true`. |
| `GetPropertyStringArray(WeaponReference, strPropertyName)` | Current fixed character-array text. |
| `SetPropertyStringArray(WeaponReference, strPropertyName, strPropertyValue)` | Writes fixed character-array text and returns `true`. |
| `GetName(WeaponReference)` | Current class name without a leading `weapon_`, or `""`. |
| `GetNames()` | Fresh unique short names in first-edict order. |
| `Remove(WeaponValue)` | Attempts `Drop()`, then returns the native removal result. A drop exception stops removal. |

The `String` and `StringArray` pairs share native fixed character-array
callbacks. Native property and name exports preserve the original callback
identities. The factory, collection, ammo, clip, owner and removal helpers
use JavaScript wrappers.

Calls are synchronous in the plugin's game-thread context. Each live read
resolves independently, and holding a wrapper does not retain its entity.

## Weapon Values

The snippets use the named imports above and a live `CurrentWeapon` resolved
for the current command. Clip and reserve operations require the matching
ammo channel. Secondary reserve also requires a live owner. In write
snippets, `nPrimaryClip`, `nSecondaryClip` and `nSecondaryReserve` are
validated values supplied by the caller.

| Use | Example |
| --- | --- |
| Attach the convenience methods to a verified weapon wrapper and read its short name. | `const WeaponView = DecorateWeapon(CurrentWeapon);` `const strWeaponName = GetWeaponName(WeaponView);` |
| Find the current owner before reading reserve ammunition. | `const WeaponOwner = GetOwner(CurrentWeapon);` |
| Inspect both supported clip sizes and their ammo-type indexes. | `const unPrimaryClip = GetClip(CurrentWeapon);` `const unSecondaryClip = GetSecondaryClip(CurrentWeapon);` `const unPrimaryAmmoType = GetPrimaryAmmoType(CurrentWeapon);` `const unSecondaryAmmoType = GetSecondaryAmmoType(CurrentWeapon);` |
| Read the owner's reserve for the weapon's secondary channel. | `const nSecondaryReserve = GetSecondaryAmmo(CurrentWeapon);` |
| List the weapon property paths and the separate player ammo-array prefix for reflection. | `const vecWeaponPropertyPaths = [CLIP_PROPERTY, SECONDARY_CLIP_PROPERTY, OWNER_PROPERTY, PRIMARY_AMMO_TYPE_PROPERTY, SECONDARY_AMMO_TYPE_PROPERTY];` `const strAmmoPropertyPrefix = AMMO_PROPERTY_PREFIX;` |
| Apply a validated clip count as part of an explicit reset. | `const bPrimaryClipSet = SetClip(CurrentWeapon, nPrimaryClip);` `const bSecondaryClipSet = SetSecondaryClip(CurrentWeapon, nSecondaryClip);` |
| Apply a validated secondary reserve count to the current owner. | `const bSecondaryReserveSet = SetSecondaryAmmo(CurrentWeapon, nSecondaryReserve);` |
| Ask the owning player's selected SDK to drop the weapon at its default position. Only call on a supported branch. | `const bDropSubmitted = Drop(CurrentWeapon);` |

The JavaScript helpers accept a nonnegative safe-integer entity index or
an object with such an `Index`. The native call also checks its own range.
`Weapon()` rejects a malformed index. It returns `null` for a missing edict or
a class outside `weapon_`. A matching edict gets a new decorated wrapper.

Each index conversion reads and validates `Index` once. Compound helpers can
perform several conversions. A decorated object borrows live engine fields
and exposes the methods documented in `weapons/entity`. Collection calls
return new arrays of these borrowed views. Discard wrappers when the matching
edict is removed or the level ends.

`DecorateWeapon()` returns its input unchanged when the JavaScript gate fails: it requires truthy `IsWeapon` and `Valid`
and falsy `Free`. An eligible object is mutated in place. The decorator preserves any existing or inherited method name,
even if its value is not callable. This gate does not prove native lifetime, and field access or installation can throw.

`GetClassName()` and `GetName()` are deliberately tolerant: an omitted, malformed, removed or non-weapon selector normally
produces `""`, but a thrown selector getter or native failure still propagates. `GetWeaponName()` first performs strict
JavaScript index normalization. Property and ammo functions also validate strictly; null-returning lookups are not a
general error-suppression rule.

## Current Inventory

`GetAllWeapons()`, `GetCount()`, `GetClasses()` and `GetNames()` scan current
edicts independently. An initialized world with no matches yields empty
arrays and a zero count. Operations with unavailable globals instead throw.
Entity changes between scans can produce different results.

```js
const {
	GetAllWeapons,
	GetClassName,
	GetClasses,
	GetCount,
	GetName,
	GetNames,
} = require("weapons");

function InspectWeaponInventory() {
	const vecWeaponEntries = [];
	for (const Weapon of GetAllWeapons()) {
		vecWeaponEntries.push({ ClassName: GetClassName(Weapon), Index: Weapon.Index, Name: GetName(Weapon), Weapon });
	}

	return { ClassNames: GetClasses(), Count: GetCount(), Names: GetNames(), Weapons: vecWeaponEntries };
}
```

Use `Weapons.length` to count the entries in this report. `GetCount()`
provides a separate live count.

## Resolving Weapons

`GetWeaponsByClassName()` matches the full class name case-sensitively.
`GetWeaponsByName()` adds a missing `weapon_` prefix, then uses the same
comparison. Both require a non-empty string.

```js
const {
	Weapon,
	GetWeaponsByClassName,
	GetWeaponsByName,
	GetClassName,
	GetName,
} = require("weapons");

function ResolveWeaponMatches(unWeaponIndex, strExpectedWeaponClassName, strExpectedWeaponName) {
	const CurrentWeapon = Weapon(unWeaponIndex);
	if (CurrentWeapon === null) {
		return null;
	}

	return {
		ClassMatches: GetWeaponsByClassName(strExpectedWeaponClassName),
		ClassName: GetClassName(CurrentWeapon),
		Name: GetName(CurrentWeapon),
		NameMatches: GetWeaponsByName(strExpectedWeaponName),
		Weapon: CurrentWeapon,
	};
}
```

Several live weapons can share a class. Compare `Index` only while the
matched entities are current.

## Active Weapon

`GetCurrentWeapon(PlayerReference)` accepts the player forms supported by
`players/entity`. An invalid active handle or a missing current entity
returns `null`. The function passes the resolved view through the decoration
gate. Check its live `IsWeapon` before weapon-specific operations. Runtime,
property lookup and selector errors propagate.

```js
const { GetCurrentWeapon, GetClassName, GetName } = require("weapons");

function InspectActiveWeapon(PlayerReference) {
	const CurrentWeapon = GetCurrentWeapon(PlayerReference);
	if (CurrentWeapon === null) {
		return null;
	}

	return { ClassName: GetClassName(CurrentWeapon), Index: CurrentWeapon.Index, Name: GetName(CurrentWeapon), Weapon: CurrentWeapon };
}
```

Pass the current player object or index supplied by the caller. The result
contains copied names and an index alongside the borrowed weapon.

## Reserve Ammo

Reserve ammo uses `m_iPrimaryReserveAmmoCount` when the branch exposes that
field. With owner-backed storage, SourceJS uses `m_iPrimaryAmmoType` and
`m_hOwnerEntity` to select the owner's `m_iAmmo.NNN` slot. That path requires a
valid owner and ammo type.

The native binding uses checked byte copies for unaligned integer fields and
32-bit owner handles. It rejects invalid SDK record alignment and out-of-range
numeric values before access. Selector exceptions propagate, and native C++
failures become JavaScript errors. The caller must keep the storage live.

The helper invokes the callback with temporary ammo and attempts restoration
before returning.

```js
const { GetAmmo, SetAmmo } = require("weapons");

function WithTemporaryReserveAmmo(WeaponReference, nTemporaryAmmo, AmmoCallback) {
	if (typeof AmmoCallback !== "function") {
		throw new TypeError("WithTemporaryReserveAmmo(WeaponReference, nTemporaryAmmo, AmmoCallback) expects a function callback.");
	}

	const nOriginalAmmo = GetAmmo(WeaponReference);

	SetAmmo(WeaponReference, nTemporaryAmmo);

	try {
		return AmmoCallback(GetAmmo(WeaponReference));
	} finally {
		SetAmmo(WeaponReference, nOriginalAmmo);
	}
}
```

Choose an integer within the backing field's range and the game rules. The
helper enters the `try` block after the initial write succeeds. Keep the
weapon, owner and ammo storage valid through restoration. A restoration
exception replaces the callback's result or exception. Returning a promise does not defer cleanup.

## Generic Sendprops

`GetProperty()` and `SetProperty()` resolve nested sendprop paths against the
current server class. Use these canonical strings for explicit types.

| Type | Read result | Write value |
| --- | --- | --- |
| `bool` | boolean | boolean. |
| `char` | Text decoded from one native byte; empty for NUL | In-range integer `number` or string; writes the first UTF-8 byte, with an empty string writing NUL. |
| `uchar` | number | In-range integer or `bigint`. |
| `short`, `ushort` | number | In-range integer or `bigint`. |
| `int`, `uint` | number | In-range integer or `bigint`. |
| `long`, `ulong` | number for a 32-bit native `long`; `bigint` for a 64-bit native `long` | In-range integer `number` or `bigint` for 32-bit storage; in-range `bigint` only for 64-bit storage. |
| `longlong`, `ulonglong` | `bigint` | In-range `bigint` only. |
| `float`, `double` | number | Finite number. |
| `stringaddress` | string | String stored in SourceJS-owned stable native text storage. |
| `stringarray` | string | String truncated to the reflected fixed-array capacity. |
| `address` | `bigint` | Non-negative `bigint` within the platform pointer width. |
| `vector` | Live write-through `{ X, Y, Z }` view | Vector-compatible value. |
| `vectorxy` | Live write-through `{ X, Y }` view | Vector-compatible value; only `X`/`Y` are written. |
| `entity` | Live entity object or `null` | Valid entity handle/index/object. |

Omit the type or pass `undefined` or `null` to infer floats, vectors, fixed
strings, datatables or integers from sendprop metadata. Standard native
integer proxies determine signedness and storage width. Unknown or
unavailable integer proxies raise an error. Reads up to 32 bits return
`number`. Reads at 64 bits and inferred datatable addresses return `bigint`.
Writing with an inferred datatable type raises an error.

```js
const { GetProperty, SetProperty } = require("weapons");

function CopyWeaponPropertyValue(PropertyValue) {
	if ((PropertyValue === null) || (typeof PropertyValue !== "object")) {
		return PropertyValue;
	}

	if ((typeof PropertyValue.X !== "number") || (typeof PropertyValue.Y !== "number")) {
		return PropertyValue;
	}

	const OwnedPropertyValue = { X: PropertyValue.X, Y: PropertyValue.Y };
	if ("Z" in PropertyValue) {
		OwnedPropertyValue.Z = PropertyValue.Z;
	}

	return OwnedPropertyValue;
}

function WithTemporaryWeaponProperty(WeaponReference, strPropertyName, strPropertyType, TemporaryPropertyValue, PropertyCallback) {
	if (typeof PropertyCallback !== "function") {
		throw new TypeError("WithTemporaryWeaponProperty(WeaponReference, strPropertyName, strPropertyType, TemporaryPropertyValue, PropertyCallback) expects a function callback.");
	}

	const OriginalPropertyValue = CopyWeaponPropertyValue(GetProperty(WeaponReference, strPropertyName, strPropertyType));

	SetProperty(WeaponReference, strPropertyName, TemporaryPropertyValue, strPropertyType);

	try {
		return PropertyCallback(GetProperty(WeaponReference, strPropertyName, strPropertyType));
	} finally {
		SetProperty(WeaponReference, strPropertyName, OriginalPropertyValue, strPropertyType);
	}
}
```

Match explicit scalar types to the native field layout. Vector component
assignments write directly to live storage. The helper copies `X`, `Y` and
an available `Z` for restoration. For entity handles, use the dedicated
workflow below.

Keep the entity and property valid through restoration. The helper attempts
cleanup before returning and forwards any returned promise without awaiting
it. A cleanup error replaces the callback's result or exception.

## Typed Scalar Sendprops

The dedicated pairs select signed 32-bit integer or native `float` storage without a type string and retain native
range/property validation. Choose the pair for the actual storage representation, not as a conversion between engine
field types:

```js
const { GetPropertyFloat, GetPropertyInteger, SetPropertyFloat, SetPropertyInteger } = require("weapons");

function WithTemporaryWeaponInteger(WeaponReference, strPropertyName, nTemporaryPropertyValue, PropertyCallback) {
	if (typeof PropertyCallback !== "function") {
		throw new TypeError("WithTemporaryWeaponInteger(WeaponReference, strPropertyName, nTemporaryPropertyValue, PropertyCallback) expects a function callback.");
	}

	const nOriginalPropertyValue = GetPropertyInteger(WeaponReference, strPropertyName);

	SetPropertyInteger(WeaponReference, strPropertyName, nTemporaryPropertyValue);

	try {
		return PropertyCallback(GetPropertyInteger(WeaponReference, strPropertyName));
	} finally {
		SetPropertyInteger(WeaponReference, strPropertyName, nOriginalPropertyValue);
	}
}

function WithTemporaryWeaponFloat(WeaponReference, strPropertyName, flTemporaryPropertyValue, PropertyCallback) {
	if (typeof PropertyCallback !== "function") {
		throw new TypeError("WithTemporaryWeaponFloat(WeaponReference, strPropertyName, flTemporaryPropertyValue, PropertyCallback) expects a function callback.");
	}

	const flOriginalPropertyValue = GetPropertyFloat(WeaponReference, strPropertyName);

	SetPropertyFloat(WeaponReference, strPropertyName, flTemporaryPropertyValue);

	try {
		return PropertyCallback(GetPropertyFloat(WeaponReference, strPropertyName));
	} finally {
		SetPropertyFloat(WeaponReference, strPropertyName, flOriginalPropertyValue);
	}
}
```

Both helpers reject a non-function callback before touching the property. The native functions validate the entity,
property and value without separately classifying the entity as a weapon. The callback receives the stored value,
which can differ from the input after float rounding. Use a synchronous callback and keep the entity valid until
restoration finishes. If restoration throws, its error takes precedence over any callback result or exception.

## Entity Sendprops

`GetPropertyEntity()` decodes a `CBaseHandle` and returns a live entity object. Invalid, stale or unresolved handles
produce `null`; a failure to read the property can throw. `SetPropertyEntity()` returns `true` after writing the
handle for `EntityReference`. It requires a resolvable entity, so passing `null` raises an error.

```js
const { GetPropertyEntity, SetPropertyEntity } = require("weapons");

function WithTemporaryWeaponEntity(WeaponReference, strPropertyName, TemporaryEntityReference, EntityCallback) {
	if (typeof EntityCallback !== "function") {
		throw new TypeError("WithTemporaryWeaponEntity(WeaponReference, strPropertyName, TemporaryEntityReference, EntityCallback) expects a function callback.");
	}

	const OriginalEntityReference = GetPropertyEntity(WeaponReference, strPropertyName);
	if (OriginalEntityReference === null) {
		throw new Error(`WithTemporaryWeaponEntity(WeaponReference, strPropertyName, TemporaryEntityReference, EntityCallback) cannot restore unresolved property "${strPropertyName}".`);
	}

	SetPropertyEntity(WeaponReference, strPropertyName, TemporaryEntityReference);

	try {
		return EntityCallback(GetPropertyEntity(WeaponReference, strPropertyName));
	} finally {
		SetPropertyEntity(WeaponReference, strPropertyName, OriginalEntityReference);
	}
}
```

This example requires a resolvable original entity before it writes anything. Keep the weapon and original entity
valid until restoration finishes. The callback receives the live temporary entity if its handle still resolves, or
`null` if it no longer resolves. Use a synchronous callback so restoration runs before the helper returns.

## Character-Array Sendprops

Both string name pairs access fixed character arrays. The getters return a string by reading through the first NUL,
so the field must already contain valid NUL-terminated storage. The setters return `true` after writing UTF-8 bytes and
zero-filling the rest of the destination. They reserve a terminating NUL byte. Embedded NUL stops the copy, and
truncation can split a multibyte sequence. The write uses a positive reflected element count when available and a
256-byte fallback otherwise. Verify the actual field capacity on the selected SDK before writing.

```js
const { GetPropertyString, GetPropertyStringArray, SetPropertyString, SetPropertyStringArray } = require("weapons");

function WithTemporaryWeaponString(WeaponReference, strPropertyName, strTemporaryPropertyValue, PropertyCallback) {
	if (typeof PropertyCallback !== "function") {
		throw new TypeError("WithTemporaryWeaponString(WeaponReference, strPropertyName, strTemporaryPropertyValue, PropertyCallback) expects a function callback.");
	}

	const strOriginalPropertyValue = GetPropertyString(WeaponReference, strPropertyName);

	SetPropertyString(WeaponReference, strPropertyName, strTemporaryPropertyValue);

	try {
		return PropertyCallback(GetPropertyStringArray(WeaponReference, strPropertyName));
	} finally {
		SetPropertyStringArray(WeaponReference, strPropertyName, strOriginalPropertyValue);
	}
}
```

Resolve the property and capacity through [`entities/props`](entities-props.md) for the active game. Use this example
when restoring the decoded string is sufficient. The write zero-fills trailing bytes, so it cannot restore an exact
snapshot of the original storage.

## Removing A Weapon

`Remove(WeaponValue)` first attempts to drop through the current owner. A `false` drop result does not prevent native
removal, but a thrown owner/property/drop error does. The native removal result can be `false`; invalid or expired
references can instead throw during the earlier strict owner lookup. The call attempts removal synchronously. A
successful drop remains in effect if removal fails. Remove only an entity the plugin deliberately created or owns.

```js
const { GetClassName, GetName, Remove } = require("weapons");

function RemoveOwnedWeapon(WeaponReference) {
	const RemovalReport = { ClassName: GetClassName(WeaponReference), Index: null, Name: "", Removed: false };
	if (RemovalReport.ClassName === "") {
		return RemovalReport;
	}

	RemovalReport.Index = WeaponReference.Index;
	RemovalReport.Name = GetName(WeaponReference);
	RemovalReport.Removed = Remove(WeaponReference);

	return RemovalReport;
}
```

Capture only copied scalar metadata before removal. Do not read the wrapper after success, and remember that the engine
may later reuse the same entity index for an unrelated edict.

This example takes an indexed weapon object. An empty class-name result returns `Index: null`, `Name: ""` and
`Removed: false` without reading remaining metadata or attempting removal. Classification itself can still throw,
and an entity with a nonempty class name can still become invalid before the subsequent reads or removal.

## Errors and Lifetime

- Requiring the module needs the SourceJS native runtime and throws if that runtime is unavailable.
- Enumeration requires initialized globals and a usable edict list, normally after map startup.
- `GetCount()` throws when the current count exceeds the supported signed integer range.
- `GetWeaponsByClassName()` and `GetWeaponsByName()` reject empty or non-string input.
- Native weapon argument readers preserve existing JavaScript conversion errors and do not commit failed reads to their outputs. Enumeration, name/class-name lookup, counting, removal, and dictionary callbacks translate C++ failures at their boundaries. A failed index conversion stops before engine lookup or removal.
- Native weapon/name arrays, dictionary entries, and dictionary result properties are created as own data properties, bypassing inherited setters. Failed construction returns no partial result and preserves the underlying JavaScript error.
- `Weapon()` rejects malformed/negative input but returns `null` for a valid non-weapon index.
- `GetCurrentWeapon()` throws for malformed player input and returns `null` for an unresolved active handle.
- The alternate owner-ammo layout path throws when reserve storage, owner, ammo type or owner ammo storage cannot be resolved.
- Property access throws for an invalid entity reference, unknown sendprop path, unknown explicit type or incompatible value.
- Property setters write synchronously and return `true` after a completed write.
- Temporary helpers attempt restoration only after the initial setter completes. They do not await promises; callback,
  follow-up read and cleanup errors propagate, and a cleanup error can replace an earlier result or error.
- `GetClip()`/`GetSecondaryClip()` and ammo-type getters reject negative current storage. Clip setters first perform the
  corresponding getter; writing a negative clip can make a later guarded read or restoration fail.
- `Drop()` returns `false` if the owner is missing or lacks a positive safe-integer index. `Remove()` continues after
  a `false` drop result and stops if dropping throws.
- Weapon wrappers hold no ownership. Removal, map changes and index reuse invalidate prior assumptions immediately.

## Common Mistakes

- Resolve the intended weapon before changing it. The first result of `GetAllWeapons()` depends on the current edict list.
- Treat separate inventory calls as independent scans of live state.
- Check `entities/props` on the active game before using a branch-specific sendprop.
- Use `GetPropertyString()` for inline character storage. Select the explicit `stringaddress` type for a verified native `char*` field.
- Pass a live entity reference to `SetPropertyEntity()`. Passing `null` raises an error.
- Discard a weapon wrapper after successful removal.
- Import each submodule by its explicit path and use its documented named exports.

## Related Modules

- [`weapons/entity`](weapons-entity.md) documents decorated weapon fields and methods.
- [`weapons/manager`](weapons-manager.md) combines live weapon scans with cached profile metadata.
- [`weapons/engines`](weapons-engines.md) documents the native helpers and exports specific to Source 1 CS:GO.
- [`weapons/scripts`](weapons-scripts.md) documents weapon script loading and cache lifetime.
- [`entities/props`](entities-props.md) documents send-table reflection and property storage types.
