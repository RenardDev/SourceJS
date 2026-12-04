# `require("weapons/engines")`

Use the contents to find inventory, sendprop or SDK-specific operations.
`weapons/engines` exports the compiled branch's native
`sourcejs["weapons/engines"]` object directly. It exposes current weapon and
active-weapon lookup, reserve ammo, sendprops and removal.

Records and views refer to live engine state. Use them on the server thread
while the matching weapon remains valid. Scans read entries independently.
Setters and removal act synchronously.

## Contents

- [Import](#import)
- [Export Reference](#export-reference)
- [Inspecting Current Inventory](#inspecting-current-inventory)
- [Reading an Active Weapon](#reading-an-active-weapon)
- [Editing Reserve Ammo](#editing-reserve-ammo)
- [Generic Sendprops](#generic-sendprops)
- [Editing a Generic Sendprop](#editing-a-generic-sendprop)
- [Typed Integer and Float Sendprops](#typed-integer-and-float-sendprops)
- [Entity-Handle Sendprops](#entity-handle-sendprops)
- [Character-Array Sendprops](#character-array-sendprops)
- [Removing a Caller-Owned Weapon](#removing-a-caller-owned-weapon)
- [Selected-SDK Surface](#selected-sdk-surface)
- [Errors and Lifetime](#errors-and-lifetime)
- [Common Mistakes](#common-mistakes)
- [Related Modules](#related-modules)
- [SDK-specific operations](#sdk-specific-operations)

## Import

```js
const {
	BRANCH,
	GetAllWeapons,
	GetWeapon,
	GetWeaponsByClassName,
	GetWeaponsByName,
	GetClassName,
	GetName,
	GetCurrentWeapon,
	Remove,
	GetProperty,
	SetProperty,
	GetPropertyInteger,
	SetPropertyInteger,
	GetPropertyFloat,
	SetPropertyFloat,
	GetPropertyString,
	SetPropertyString,
	GetPropertyStringArray,
	SetPropertyStringArray,
	GetPropertyEntity,
	SetPropertyEntity,
	GetAmmo,
	SetAmmo,
} = require("weapons/engines");
```

These exports are shared across branches. Builds with `ENGINE_CSGO` add
three constants and four functions. [CS:GO](#csgo)

## Export Reference

| Export | Return or effect |
| --- | --- |
| `BRANCH` | Compile-time `SOURCEJS_SDK_BRANCH` string. |
| `GetAllWeapons()` | New array of current native weapon objects. |
| `GetWeapon(WeaponReference)` | New native object for a valid current weapon, otherwise `null`. |
| `GetWeaponsByClassName(strWeaponClassName)` | Fresh exact-class match array. |
| `GetWeaponsByName(strWeaponName)` | Fresh normalized short-name match array. |
| `GetClassName(WeaponReference)` | Current entity class name, or `""` when unresolved. |
| `GetName(WeaponReference)` | Current short weapon name, or `""` when unresolved. |
| `GetCurrentWeapon(PlayerReference)` | Player's current active native weapon, or `null`. |
| `Remove(WeaponReference)` | Removes a valid weapon entity synchronously and returns the native boolean result. |
| `GetAmmo(WeaponReference)` | Read primary reserve ammo through the selected branch's supported path. |
| `SetAmmo(WeaponReference, nAmmo)` | Write primary reserve ammo and return `true`. |
| `GetProperty(WeaponReference, strPropertyName, strPropertyType?)` | Read an inferred or explicit canonical sendprop type. |
| `SetProperty(WeaponReference, strPropertyName, PropertyValue, strPropertyType?)` | Write an inferred or explicit canonical sendprop type and return `true`. |
| `GetPropertyInteger(WeaponReference, strPropertyName)` | Read signed 32-bit integer storage. |
| `SetPropertyInteger(WeaponReference, strPropertyName, nPropertyValue)` | Write signed 32-bit integer storage and return `true`. |
| `GetPropertyFloat(WeaponReference, strPropertyName)` | Read a floating-point sendprop. |
| `SetPropertyFloat(WeaponReference, strPropertyName, flPropertyValue)` | Write a floating-point sendprop and return `true`. |
| `GetPropertyEntity(WeaponReference, strPropertyName)` | Read an entity-handle sendprop as a live entity or `null`. |
| `SetPropertyEntity(WeaponReference, strPropertyName, EntityReference)` | Write a valid entity handle, index or indexed object and return `true`. |
| `GetPropertyString(WeaponReference, strPropertyName)` | Read a reflected fixed character array as a string. |
| `SetPropertyString(WeaponReference, strPropertyName, strPropertyValue)` | Write a reflected fixed character array and return `true`. |
| `GetPropertyStringArray(WeaponReference, strPropertyName)` | Reads a reflected fixed character array through the same callback as `GetPropertyString()`. |
| `SetPropertyStringArray(WeaponReference, strPropertyName, strPropertyValue)` | Uses the same callback as `SetPropertyString()` and returns `true` on success. |

Weapon and player arguments accept nonnegative signed 32-bit entity indexes
or indexed objects. Discovery and lookup return live native wrappers.

## Inspecting Current Inventory

Use the caller's weapon index, class name and short name to inspect current
inventory.

```js
const {
	BRANCH,
	GetAllWeapons,
	GetWeapon,
	GetWeaponsByClassName,
	GetWeaponsByName,
	GetClassName,
	GetName,
} = require("weapons/engines");

function InspectWeaponInventory(unWeaponIndex, strWeaponClassNameQuery, strWeaponNameQuery) {
	const vecClassMatchIndexes = [];
	const vecWeaponInventory = [];
	const vecNameMatchIndexes = [];
	const SelectedWeapon = GetWeapon(unWeaponIndex);
	let SelectedWeaponDetails = null;

	for (const MatchingWeapon of GetWeaponsByClassName(strWeaponClassNameQuery)) {
		vecClassMatchIndexes.push(MatchingWeapon.Index);
	}

	for (const Weapon of GetAllWeapons()) {
		vecWeaponInventory.push({ ClassName: GetClassName(Weapon), Index: Weapon.Index, Name: GetName(Weapon) });
	}

	for (const MatchingWeapon of GetWeaponsByName(strWeaponNameQuery)) {
		vecNameMatchIndexes.push(MatchingWeapon.Index);
	}

	if (SelectedWeapon !== null) {
		SelectedWeaponDetails = { ClassName: GetClassName(SelectedWeapon), Index: SelectedWeapon.Index, Name: GetName(SelectedWeapon) };
	}

	return {
		Branch: BRANCH,
		ClassMatchIndexes: vecClassMatchIndexes,
		WeaponInventory: vecWeaponInventory,
		NameMatchIndexes: vecNameMatchIndexes,
		SelectedWeaponDetails,
	};
}
```

Each lookup reads current edicts independently. Entity creation or removal
between calls can change membership. The result contains copied indexes and
names. Use native weapon wrappers only while their matching edicts are valid.

## Reading an Active Weapon

`GetCurrentWeapon(PlayerReference)` resolves the player's active-weapon
handle. An invalid handle or a missing live edict returns `null`. The function
wraps the resolved edict. Check its live `IsWeapon` property if you need to
confirm the class.

```js
const {
	GetCurrentWeapon,
	GetName,
} = require("weapons/engines");

function InspectActiveWeapon(PlayerReference) {
	const ActiveWeapon = GetCurrentWeapon(PlayerReference);
	if (ActiveWeapon === null) {
		return null;
	}

	return { Index: ActiveWeapon.Index, Name: GetName(ActiveWeapon), Weapon: ActiveWeapon };
}
```

Supply a current player reference. Keep the returned `Weapon` only while
its edict is valid. The `Index` and `Name` in the report are copied values.

## Editing Reserve Ammo

The selected SDK reads and writes reserve ammo through a direct field or
through the weapon owner and primary ammo-type sendprops. Unavailable
required owner, type or property state raises an error.

```js
const {
	GetAmmo,
	SetAmmo,
} = require("weapons/engines");

function WithTemporaryWeaponAmmo(WeaponReference, nTemporaryAmmo, AmmoCallback) {
	if (typeof AmmoCallback !== "function") {
		throw new TypeError("WithTemporaryWeaponAmmo(WeaponReference, nTemporaryAmmo, AmmoCallback) expects a callback function.");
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

Choose a signed 32-bit `nTemporaryAmmo` consistent with the game rules. The
helper attempts restoration only after the initial write succeeds. Keep the
weapon, owner and ammo-type selection stable throughout `AmmoCallback`. A
restoration error replaces the callback's result or exception. Returning a promise does not delay restoration.

## Generic Sendprops

`GetProperty(WeaponReference, strPropertyName, strPropertyType?)` and
`SetProperty(WeaponReference, strPropertyName, PropertyValue, strPropertyType?)`
resolve a nested sendprop path against the current entity's server class.
Use these canonical strings when specifying `strPropertyType`.

| Type | Read result | Accepted write value |
| --- | --- | --- |
| `bool` | boolean | boolean. |
| `char` | string containing zero or one character | In-range integer `number`, or string whose first UTF-8 byte is used; empty string writes NUL. |
| `uchar` | number | In-range integer or `bigint`. |
| `short`, `ushort` | number | In-range integer or `bigint`. |
| `int`, `uint` | number | In-range integer or `bigint`. |
| `long`, `ulong` | number for at most 32-bit native `long`, otherwise `bigint` | In-range integer `number` or `bigint` for 32-bit storage; `bigint` only for 64-bit storage. |
| `longlong`, `ulonglong` | `bigint` | In-range `bigint` only. |
| `float`, `double` | number | Finite number. |
| `stringaddress` | `string` | `string` retained in SourceJS-owned stable native storage. |
| `stringarray` | `string` | `string` truncated to reflected fixed-array capacity. |
| `address` | `bigint` | Non-negative `bigint` within the platform pointer width. |
| `vector` | Live write-through `{ X, Y, Z }` view | Vector-compatible value. |
| `vectorxy` | Live write-through `{ X, Y }` view | Vector-compatible value; only `X`/`Y` are written. |
| `entity` | Live entity object or `null` | Valid entity handle, index or indexed object. |

Omit `strPropertyType` or pass `undefined` or `null` to infer floats, vectors,
fixed strings, datatables or integers from reflection. Standard integer proxies determine signedness and
8-, 16-, 32- or 64-bit storage width. Unknown or unavailable integer proxies
raise an error. Reads up to 32 bits return `number`. Reads at 64 bits and
inferred datatable addresses return `bigint`. An inferred datatable write
raises an error.

Integer writes check the selected type's numeric range. Use explicit types
that match the actual native layout. Vector component assignments update
engine memory immediately.

## Editing a Generic Sendprop

Copy vector components before setting a temporary value. Use the dedicated
entity-handle example below when the property stores an entity handle.

```js
const { GetProperty, SetProperty } = require("weapons/engines");

function CopyWeaponPropertyValue(PropertyValue) {
	if ((PropertyValue === null) || (typeof PropertyValue !== "object") || (typeof PropertyValue.X !== "number") || (typeof PropertyValue.Y !== "number")) {
		return PropertyValue;
	}

	const CopiedPropertyValue = { X: PropertyValue.X, Y: PropertyValue.Y };
	if ("Z" in PropertyValue) {
		CopiedPropertyValue.Z = PropertyValue.Z;
	}

	return CopiedPropertyValue;
}

function WithTemporaryWeaponProperty(WeaponReference, strPropertyName, strPropertyType, TemporaryPropertyValue, WeaponPropertyCallback) {
	if (strPropertyType === "entity") {
		throw new TypeError("WithTemporaryWeaponProperty() cannot manage entity sendprops; use WithTemporaryWeaponEntity().");
	}

	if (typeof WeaponPropertyCallback !== "function") {
		throw new TypeError("WithTemporaryWeaponProperty(WeaponReference, strPropertyName, strPropertyType, TemporaryPropertyValue, WeaponPropertyCallback) expects a callback function.");
	}

	const OriginalPropertyValue = CopyWeaponPropertyValue(GetProperty(WeaponReference, strPropertyName, strPropertyType));

	SetProperty(WeaponReference, strPropertyName, TemporaryPropertyValue, strPropertyType);

	try {
		return WeaponPropertyCallback(GetProperty(WeaponReference, strPropertyName, strPropertyType));
	} finally {
		SetProperty(WeaponReference, strPropertyName, OriginalPropertyValue, strPropertyType);
	}
}
```

Keep the weapon and property selection stable during the synchronous
callback and restoration. To retain the temporary values, return copied
components from the callback. A returned live vector can observe the
restored field.

The copy helper detaches `X`/`Y` and optional `Z` only; it does not deep-clone arbitrary objects.
If the initial setter throws, the helper exits before the callback or
restoration. A restoration error replaces the callback's result or exception.

## Typed Integer and Float Sendprops

The typed functions validate the property and use a fixed native type.
`GetPropertyInteger()` and `SetPropertyInteger()` use signed C++ `int`
storage, which is 32 bits on the supported SDK targets. Match the typed
function to the field layout. For proxy-based inference, omit the type in
`GetProperty()` or `SetProperty()`.

```js
const {
	GetPropertyInteger,
	SetPropertyInteger,
	GetPropertyFloat,
	SetPropertyFloat,
} = require("weapons/engines");

function WithTemporaryWeaponScalars(WeaponReference, strIntegerPropertyName, nTemporaryIntegerPropertyValue, strFloatPropertyName, flTemporaryFloatPropertyValue, WeaponScalarsCallback) {
	if (typeof WeaponScalarsCallback !== "function") {
		throw new TypeError("WithTemporaryWeaponScalars(WeaponReference, strIntegerPropertyName, nTemporaryIntegerPropertyValue, strFloatPropertyName, flTemporaryFloatPropertyValue, WeaponScalarsCallback) expects a callback function.");
	}

	const nOriginalIntegerPropertyValue = GetPropertyInteger(WeaponReference, strIntegerPropertyName);
	const flOriginalFloatPropertyValue = GetPropertyFloat(WeaponReference, strFloatPropertyName);

	try {
		SetPropertyInteger(WeaponReference, strIntegerPropertyName, nTemporaryIntegerPropertyValue);
		SetPropertyFloat(WeaponReference, strFloatPropertyName, flTemporaryFloatPropertyValue);

		return WeaponScalarsCallback({
			FloatPropertyValue: GetPropertyFloat(WeaponReference, strFloatPropertyName),
			IntegerPropertyValue: GetPropertyInteger(WeaponReference, strIntegerPropertyName),
		});
	} finally {
		try {
			SetPropertyFloat(WeaponReference, strFloatPropertyName, flOriginalFloatPropertyValue);
		} finally {
			SetPropertyInteger(WeaponReference, strIntegerPropertyName, nOriginalIntegerPropertyValue);
		}
	}
}
```

Resolve the property names for the current branch and entity class before
using this workflow. [`entities/props`](entities-props.md)

The helper reads both originals before writing. Its `finally` blocks attempt
float restoration first and integer restoration even if the first attempt throws,
including after an initial setter failure. The last restoration error takes
precedence over any earlier error or callback result.

## Entity-Handle Sendprops

`GetPropertyEntity(WeaponReference, strPropertyName)` returns a live entity
wrapper or `null`. `SetPropertyEntity(WeaponReference, strPropertyName, EntityReference)`
requires a valid entity handle, index or indexed object.

```js
const { GetPropertyEntity, SetPropertyEntity } = require("weapons/engines");

function WithTemporaryWeaponEntity(WeaponReference, strPropertyName, TemporaryEntityReference, WeaponEntityCallback) {
	if (typeof WeaponEntityCallback !== "function") {
		throw new TypeError("WithTemporaryWeaponEntity(WeaponReference, strPropertyName, TemporaryEntityReference, WeaponEntityCallback) expects a callback function.");
	}

	const OriginalEntity = GetPropertyEntity(WeaponReference, strPropertyName);
	if (OriginalEntity === null) {
		throw new Error(`WithTemporaryWeaponEntity() cannot restore an empty entity property. Property="${strPropertyName}".`);
	}

	SetPropertyEntity(WeaponReference, strPropertyName, TemporaryEntityReference);

	try {
		return WeaponEntityCallback(GetPropertyEntity(WeaponReference, strPropertyName));
	} finally {
		SetPropertyEntity(WeaponReference, strPropertyName, OriginalEntity);
	}
}
```

The helper requires a live original entity so it can restore a valid handle.
It borrows the entities. Keep the weapon and original entity valid until
restoration finishes. If the initial setter throws, the helper exits before
the callback or restoration. A restoration error replaces the callback's
result or exception.

## Character-Array Sendprops

`GetPropertyString(WeaponReference, strPropertyName)` and
`GetPropertyStringArray(WeaponReference, strPropertyName)` share one fixed
character-array reader. Their setters share the corresponding writer.

```js
const {
	GetPropertyString,
	SetPropertyString,
	GetPropertyStringArray,
	SetPropertyStringArray,
} = require("weapons/engines");

function WithTemporaryWeaponString(WeaponReference, strPropertyName, strTemporaryStringPropertyValue, WeaponStringCallback) {
	if (typeof WeaponStringCallback !== "function") {
		throw new TypeError("WithTemporaryWeaponString(WeaponReference, strPropertyName, strTemporaryStringPropertyValue, WeaponStringCallback) expects a callback function.");
	}

	const strOriginalStringPropertyValue = GetPropertyString(WeaponReference, strPropertyName);
	const strOriginalStringArrayPropertyValue = GetPropertyStringArray(WeaponReference, strPropertyName);
	if (strOriginalStringPropertyValue !== strOriginalStringArrayPropertyValue) {
		throw new Error(`WithTemporaryWeaponString() readers disagree. Property="${strPropertyName}".`);
	}

	SetPropertyString(WeaponReference, strPropertyName, strTemporaryStringPropertyValue);

	try {
		const strCurrentStringArrayPropertyValue = GetPropertyStringArray(WeaponReference, strPropertyName);
		SetPropertyStringArray(WeaponReference, strPropertyName, strCurrentStringArrayPropertyValue);

		return WeaponStringCallback({
			StringArrayPropertyValue: strCurrentStringArrayPropertyValue,
			StringPropertyValue: GetPropertyString(WeaponReference, strPropertyName),
		});
	} finally {
		SetPropertyStringArray(WeaponReference, strPropertyName, strOriginalStringPropertyValue);
	}
}
```

The setter copies UTF-8 bytes, not JavaScript characters, up to capacity minus one and writes a final NUL. It uses a
positive reflected element count as capacity; otherwise it falls back to 256 bytes. That fallback is not proof of the
actual field size: select verified character-array storage through [`entities/props`](entities-props.md).

The readers require valid NUL-terminated native storage; they do not bound the read by reflected capacity. Embedded
NUL ends the visible string, and byte truncation can split a UTF-8 sequence. Read the value back when truncation matters.
Keep the weapon and property selection stable during the synchronous
callback. The helper enters cleanup only after a successful initial write.
If restoration throws, its error replaces the callback's result or exception.
A returned promise does not defer cleanup.

## Removing a Caller-Owned Weapon

`Remove(WeaponReference)` runs synchronously. A successful removal ends the
weapon's lifetime. Discard its live wrappers.

```js
const { Remove } = require("weapons/engines");

function RemoveCallerOwnedWeapon(WeaponReference) {
	if ((WeaponReference === null) || (WeaponReference === undefined)) {
		throw new TypeError("RemoveCallerOwnedWeapon(WeaponReference) expects a weapon reference.");
	}

	return Remove(WeaponReference);
}
```

Pass the weapon created and owned by the calling operation. The helper
returns the native removal result.

## Selected-SDK Surface

`BRANCH` reports the compiled SDK. Leave the property unchanged so it remains
an accurate capability check. The module has 23 shared exports and seven
additional exports on Source 1 CS:GO builds. [CS:GO](#csgo)

## Errors and Lifetime

- The module requires the SourceJS native runtime. `GetWeapon()` requires a
  nonnegative signed 32-bit index or indexed object. Class and name scans
  require non-empty strings.
- `GetClassName()` and `GetName()` return `""` for missing or unresolved
  references. Exceptions from an `Index` getter propagate.
- Ammo and property operations throw for unresolved entities, missing
  properties, incompatible types, out-of-range values or unavailable branch
  state. Property paths resolve against the current server class.
- The shared entity-property callbacks do not enforce a weapon class. Check
  the entity's weapon identity before using these property helpers.
- Run the operations on the game thread. Native wrappers and vector views
  borrow live state. Discard them when the entity is removed because the
  engine can reuse its index.
- Keep temporary workflows synchronous and limit them to entities whose
  lifetime you control. A restoration error can replace a callback result
  or exception.

## Common Mistakes

- Use [`weapons`](weapons.md) for decorated weapon methods such as drop and
  clip operations.
- Resolve properties against the current SDK and entity class. Copy vector
  components before retaining values beyond the entity's lifetime.
- Keep native addresses and 64-bit integer values in `bigint` form. Check the
  range before converting an integer to `number`.
- Pass a valid entity reference to `SetPropertyEntity()`. A `null` input
  raises an error.

## Related Modules

- [`weapons`](weapons.md) documents the decorated common facade and collection helpers.
- [`weapons/entity`](weapons-entity.md) documents the decorated `Weapon` factory.
- The additional Source 1 CS:GO exports are listed under [CS:GO](#csgo).
- [`entities/props`](entities-props.md) documents reflection, canonical types and live memory views.
- [`players/entity`](players-entity.md) documents player objects accepted by `GetCurrentWeapon()`.

## SDK-specific operations

### CS:GO

Source 1 CS:GO builds with `ENGINE_CSGO` extend `weapons/engines` with three
sendprop constants and four integer-property helpers for item definitions and
primary reserve ammo. Setters update live weapon state synchronously.

Check the branch before calling the conditional exports and review the
lifetime requirements before a temporary edit.
[Capability and Constants](#csgo-capability-and-constants) · [Errors and Lifetime](#csgo-errors-and-lifetime)

#### CS:GO: Contents

- [Import](#csgo-import)
- [Export Reference](#csgo-export-reference)
- [Capability and Constants](#csgo-capability-and-constants)
- [Inspecting CS:GO Property Metadata](#csgo-inspecting-csgo-property-metadata)
- [Editing the Item Definition](#csgo-editing-the-item-definition)
- [Editing Primary Reserve Ammo](#csgo-editing-primary-reserve-ammo)
- [Errors and Lifetime](#csgo-errors-and-lifetime)
- [Common Mistakes](#csgo-common-mistakes)
- [Related Modules](#csgo-related-modules)

#### CS:GO: Import

```js
const {
	CLIP_PROPERTY,
	ITEM_DEFINITION_PROPERTY,
	PRIMARY_AMMO_PROPERTY,
	GetWeaponAmmo,
	GetWeaponItemDefinitionIndex,
	SetWeaponAmmo,
	SetWeaponItemDefinitionIndex,
} = require("weapons/engines");
```

Check that the required function exists before calling it from code that runs
on several SDKs.

#### CS:GO: Export Reference

| Export | Exact value or behavior |
| --- | --- |
| `CLIP_PROPERTY` | `"m_iClip1"`. |
| `ITEM_DEFINITION_PROPERTY` | `"m_AttributeManager.m_Item.m_iItemDefinitionIndex"`. |
| `PRIMARY_AMMO_PROPERTY` | `"m_iPrimaryReserveAmmoCount"`. |
| `GetWeaponItemDefinitionIndex(Entity)` | Read `ITEM_DEFINITION_PROPERTY` using its inferred native integer storage. |
| `SetWeaponItemDefinitionIndex(Entity, nValue)` | Writes `ITEM_DEFINITION_PROPERTY` using inferred integer storage and returns `true` on success. |
| `GetWeaponAmmo(Weapon)` | Read `PRIMARY_AMMO_PROPERTY` using its inferred native integer storage. |
| `SetWeaponAmmo(Weapon, nValue)` | Writes `PRIMARY_AMMO_PROPERTY` using inferred integer storage and returns `true` on success. |

Arguments accept a nonnegative signed 32-bit entity index or indexed object.
As in `GetEntityProperty()` and `SetEntityProperty()`, the native proxy
supplies the integer width and signedness. Through 32 bits, reads return
`number` and writes accept an in-range integer `number` or `bigint`. At 64
bits, reads and writes use `bigint`. An unknown or unavailable proxy raises
an error. [Integer inference](entities-props.md)

For clip access, pass `CLIP_PROPERTY` to the generic property functions.
[`entities/props`](entities-props.md) · [Shared property functions](#generic-sendprops)

#### CS:GO: Capability and Constants

Keep the path constants unchanged. The native helpers use property paths
compiled into C++.

- `CLIP_PROPERTY` names the primary clip count.
- `ITEM_DEFINITION_PROPERTY` names the item definition index.
- `PRIMARY_AMMO_PROPERTY` names the direct reserve-ammo count.

Each helper accesses one sendprop. Changing the item definition field leaves
weapon creation, other economy attributes and the item schema outside that
operation.

#### CS:GO: Inspecting CS:GO Property Metadata

Resolve metadata against the current weapon before using a property path.

```js
const {
	CLIP_PROPERTY,
	ITEM_DEFINITION_PROPERTY,
	PRIMARY_AMMO_PROPERTY,
} = require("weapons/engines");
const { GetEntitySendProperty } = require("entities/props");

function InspectCSGOWeaponProperties(WeaponReference) {
	const vecPropertyNames = [
		CLIP_PROPERTY,
		ITEM_DEFINITION_PROPERTY,
		PRIMARY_AMMO_PROPERTY,
	];
	if (vecPropertyNames.some((strPropertyName) => typeof strPropertyName !== "string")) {
		throw new Error("The selected SDK build does not expose the CS:GO weapon property paths.");
	}

	const vecPropertyDetails = [];
	for (const strPropertyName of vecPropertyNames) {
		const SendProperty = GetEntitySendProperty(WeaponReference, strPropertyName);
		if (SendProperty === null) {
			throw new Error(`InspectCSGOWeaponProperties() cannot resolve a required sendprop. Property="${strPropertyName}".`);
		}

		vecPropertyDetails.push({ SendProperty, PropertyName: strPropertyName });
	}

	return vecPropertyDetails;
}
```

The metadata describes the selected weapon's current server class. Resolve it
again when selecting a different weapon or class.

#### CS:GO: Editing the Item Definition

The callback sees the temporary item definition. After a successful initial
write, `finally` attempts restoration even if the callback throws.

```js
const { GetWeaponItemDefinitionIndex, SetWeaponItemDefinitionIndex } = require("weapons/engines");

function WithTemporaryItemDefinition(WeaponReference, nTemporaryItemDefinitionIndex, ItemDefinitionCallback) {
	if (typeof ItemDefinitionCallback !== "function") {
		throw new TypeError("WithTemporaryItemDefinition(WeaponReference, nTemporaryItemDefinitionIndex, ItemDefinitionCallback) expects a callback function.");
	}

	if ((typeof GetWeaponItemDefinitionIndex !== "function") || (typeof SetWeaponItemDefinitionIndex !== "function")) {
		throw new Error("The selected SDK build does not expose CS:GO item-definition accessors.");
	}

	const nOriginalItemDefinitionIndex = GetWeaponItemDefinitionIndex(WeaponReference);
	SetWeaponItemDefinitionIndex(WeaponReference, nTemporaryItemDefinitionIndex);

	try {
		return ItemDefinitionCallback(GetWeaponItemDefinitionIndex(WeaponReference));
	} finally {
		SetWeaponItemDefinitionIndex(WeaponReference, nOriginalItemDefinitionIndex);
	}
}
```

Use this helper for a current weapon whose state the caller controls. The
write updates the item definition field directly.

#### CS:GO: Editing Primary Reserve Ammo

These helpers access `m_iPrimaryReserveAmmoCount` on the weapon.

```js
const { GetWeaponAmmo, SetWeaponAmmo } = require("weapons/engines");

function WithTemporaryCSGOAmmo(WeaponReference, nTemporaryAmmo, AmmoCallback) {
	if (typeof AmmoCallback !== "function") {
		throw new TypeError("WithTemporaryCSGOAmmo(WeaponReference, nTemporaryAmmo, AmmoCallback) expects a callback function.");
	}

	if ((typeof GetWeaponAmmo !== "function") || (typeof SetWeaponAmmo !== "function")) {
		throw new Error("The selected SDK build does not expose direct CS:GO reserve-ammo accessors.");
	}

	const nOriginalAmmo = GetWeaponAmmo(WeaponReference);
	SetWeaponAmmo(WeaponReference, nTemporaryAmmo);

	try {
		return AmmoCallback(GetWeaponAmmo(WeaponReference));
	} finally {
		SetWeaponAmmo(WeaponReference, nOriginalAmmo);
	}
}
```

Choose a value valid for both the inferred integer type and the game rules.
Keep the callback synchronous and the same weapon and index valid until
restoration finishes.

Both temporary workflows enter `try` only after the initial setter succeeds. If that setter throws, the callback and
restoration are not attempted. After a successful initial write, restoration is attempted once.
A cleanup error replaces any callback error or result. A callback returning a promise does not delay restoration.

#### CS:GO: Errors and Lifetime

- Getters require a current entity with the named sendprop. Setters also
  require an in-range integer for the inferred signed or unsigned storage.
- Missing arguments, invalid entities, missing properties and incompatible
  values raise an error.
- Call reflection and accessors on the game thread. A restoration can fail
  if the weapon is removed during the callback.

#### CS:GO: Common Mistakes

- Check the function on the shared module before calling it from a plugin
  that supports several SDKs.
- Use the generic property functions for `CLIP_PROPERTY` and the CS:GO ammo
  functions for the direct reserve field.
- Select a current weapon whose state the caller controls. An item definition
  change updates one field.

#### CS:GO: Related Modules

- The [shared export reference](#export-reference) describes the common selected-SDK native facade.
- [`weapons/entity`](weapons-entity.md) documents decorated weapon objects.
- [`entities/props`](entities-props.md) documents metadata and generic access for the exported paths.
- [`globals`](globals.md) documents the selected SDK branch used for conditional loading decisions.
