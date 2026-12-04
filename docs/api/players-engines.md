# `require("players/engines")`

> AI navigation: start with the [shared exports](#exports). Check the
> [SDK-specific operations](#sdk-specific-operations) before using an item
> class or a branch-specific export.

`players/engines` exposes `CBasePlayer::GiveNamedItem()` for the compiled
HL2SDK branch. Use an item class accepted by the current server.

The [CommonJS entry](../../packages/sourcejs/players/engines.js) loads the
compiled branch's native module. See the [BMS](#bms), [CS:GO](#csgo),
[L4D2](#l4d2), and [OrangeBox](#orangebox) examples. Supported CSS builds
also expose [`GetPlayer`, `HasC4`, and `Spawn`](#counter-strike-source).

## Contents

- [Import](#import)
- [Exports](#exports)
- [Inspect the selected branch](#inspect-the-selected-branch)
- [Create an item entity](#create-an-item-entity)
- [Return only the entity index](#return-only-the-entity-index)
- [CSGO ownership option](#csgo-ownership-option)
- [Server command](#server-command)
- [Errors](#errors)
- [Lifecycle](#lifecycle)
- [Related modules](#related-modules)
- [SDK-specific operations](#sdk-specific-operations)

## Import

```js
const {
	GiveNamedItem,
	GiveNamedItemIndex,
	Branch,
} = require("players/engines");

if ((typeof Branch !== "string") || (Branch.length === 0)) {
	throw new TypeError("players/engines.Branch must be a non-empty string.");
}

if ((typeof GiveNamedItem !== "function") || (typeof GiveNamedItemIndex !== "function")) {
	throw new TypeError("players/engines item functions are unavailable.");
}

module.exports = { Branch, GiveNamedItem, GiveNamedItemIndex };
```

The native module requires the server `cbase.h` capability
(`SOURCEJS_HAS_BASE_ENTITY`) for the direct SDK call. The include gate
excludes `darkm`. On builds lacking the capability, the packaged facade
throws `Error` with `SourceJS module is not installed: players/engines`.

## Exports

| Export | Result | Purpose |
| --- | --- | --- |
| `Branch` | string | Writable metadata initialized with the compiled HL2SDK branch name. |
| `GiveNamedItem(nPlayerIndex, strItem, nSubtype = 0)` | entity object or `null` | Request the item; wrap the SDK result when it resolves to a current non-free edict. |
| `GiveNamedItemIndex(nPlayerIndex, strItem, nSubtype = 0)` | `number` | Request the item; return the currently resolved entity index, or `-1` if resolution fails. |

The native module defines these exports as own data properties, bypassing
inherited setters during installation. Each function captures the owning
module's runtime data. See [Counter-Strike: Source](#counter-strike-source)
for its gated exports.

`nSubtype` is a signed 32-bit integer. Omission, `null`, and `undefined`
select `0`. CS:GO also accepts a fourth boolean argument,
`bRemoveIfNotCarried`, with the same defaulting rules for `true`. Passing a
fourth argument on another branch throws.

A wrapper or nonnegative index means that the SDK returned an entity SourceJS
could resolve. The game controls creation and pickup. A call can change game
state even when resolution returns `null` or `-1`.

## Inspect the selected branch

Read `Branch` before choosing item classes, subtypes, or optional arguments.

```js
const { Branch } = require("players/engines");

if ((typeof Branch !== "string") || (Branch.length === 0)) {
	throw new Error("The selected HL2SDK branch is unavailable.");
}

module.exports = { SelectedBranch: Branch };
```

The compiled SDK and ABI apply across map changes. Treat the `Branch`
property as read-only so it continues to identify that build.

## Create an item entity

Pass the configured item class as `strItem`. `CreateItemEntity()` returns
the borrowed generic entity wrapper, or `null` if resolution fails.

```js
const { GiveNamedItem } = require("players/engines");

function CreateItemEntity(nPlayerIndex, strItem, nSubtype = 0) {
	const nMaximumInt32Index = 2_147_483_647;

	if ((typeof strItem !== "string") || (strItem.length === 0) || strItem.includes("\0")) {
		throw new TypeError("strItem must be a non-empty NUL-free string.");
	}

	const Item = GiveNamedItem(nPlayerIndex, strItem, nSubtype);
	if (Item === null) {
		return null;
	}

	const nEntityIndex = Item.Index;
	const strClassName = Item.ClassName;
	if (!Number.isInteger(nEntityIndex) || (nEntityIndex < 0) || (nEntityIndex > nMaximumInt32Index) || (typeof strClassName !== "string")) {
		throw new Error("GiveNamedItem() returned an invalid entity wrapper.");
	}

	return Item;
}

module.exports = { CreateItemEntity };
```

Call `CreateItemEntity()` for an explicit administrative or game action.
Use the returned index with [`weapons/entity`](weapons-entity.md) when the
configured class creates a weapon.

## Return only the entity index

Use `GiveNamedItemIndex()` when the next operation takes an entity index.

```js
const { GiveNamedItemIndex } = require("players/engines");

function CreateItemIndex(nPlayerIndex, strItem, nSubtype = 0) {
	const nMaximumInt32Index = 2_147_483_647;

	if ((typeof strItem !== "string") || (strItem.length === 0) || strItem.includes("\0")) {
		throw new TypeError("strItem must be a non-empty NUL-free string.");
	}

	const nEntityIndex = GiveNamedItemIndex(nPlayerIndex, strItem, nSubtype);
	if (!Number.isInteger(nEntityIndex) || (nEntityIndex < -1) || (nEntityIndex > nMaximumInt32Index)) {
		throw new Error("GiveNamedItemIndex() returned an invalid entity index.");
	}

	return nEntityIndex;
}

module.exports = { CreateItemIndex };
```

`-1` means that SourceJS could not resolve the result to a current entity
index. The SDK may return no entity, globals may be unavailable, or the
result may lack a matching non-free edict. The game interprets `nSubtype`.

## CSGO ownership option

On CS:GO, pass `false` for `bRemoveIfNotCarried` to allow an uncarried item
to remain. The game DLL manages the entity's lifetime. `CreateCSGOItem()`
returns its resolved index or `-1`.

```js
const { GiveNamedItemIndex, Branch } = require("players/engines");

function CreateCSGOItem(nPlayerIndex, strItem, nSubtype = 0, bRemoveIfNotCarried = true) {
	const nMaximumInt32Index = 2_147_483_647;

	if (Branch !== "csgo") {
		throw new RangeError("bRemoveIfNotCarried is available only on the CSGO SDK branch.");
	}

	if ((typeof strItem !== "string") || (strItem.length === 0) || strItem.includes("\0")) {
		throw new TypeError("strItem must be a non-empty NUL-free string.");
	}

	const nEntityIndex = GiveNamedItemIndex(nPlayerIndex, strItem, nSubtype, bRemoveIfNotCarried);
	if (!Number.isInteger(nEntityIndex) || (nEntityIndex < -1) || (nEntityIndex > nMaximumInt32Index)) {
		throw new Error("GiveNamedItemIndex() returned an invalid entity index.");
	}

	return nEntityIndex;
}

module.exports = { CreateCSGOItem };
```

## Server command

`sjs_give_item` accepts a positive player index and a full item class name.
It returns `CommandReturn.Block` for invalid input or an unresolved SDK
result, and `CommandReturn.Handled` after logging a resolved entity index.

```js
const { CommandReturn } = require("commands");
const { RegisterCommand, UnregisterCommand } = require("commands/server");
const { LogInfo, LogWarning } = require("loggers");
const { GiveNamedItemIndex } = require("players/engines");

function GiveItem(Command) {
	const nMaximumInt32Index = 2_147_483_647;

	const vecArguments = Command.Arguments;
	const nPlayerIndex = Number(vecArguments[1]);
	const strItem = vecArguments[2];
	if (
		(vecArguments.length !== 3)
		|| !Number.isInteger(nPlayerIndex) || (nPlayerIndex <= 0) || (nPlayerIndex > nMaximumInt32Index)
		|| (typeof strItem !== "string") || (strItem.length === 0) || strItem.includes("\0")
	) {
		if (!LogWarning("Usage: sjs_give_item <player-index> <item-class>")) {
			throw new Error("Unable to write the command usage message.");
		}

		return CommandReturn.Block;
	}

	const nEntityIndex = GiveNamedItemIndex(nPlayerIndex, strItem);
	if (!Number.isInteger(nEntityIndex) || (nEntityIndex < -1) || (nEntityIndex > nMaximumInt32Index)) {
		throw new Error("GiveNamedItemIndex() returned an invalid entity index.");
	}

	if (nEntityIndex === -1) {
		if (!LogWarning(`GiveNamedItemIndex did not resolve ${strItem} for player ${nPlayerIndex}.`)) {
			throw new Error("Unable to write the unresolved-item result.");
		}

		return CommandReturn.Block;
	}

	if (!LogInfo(`GiveNamedItemIndex resolved ${strItem} for player ${nPlayerIndex}: entity ${nEntityIndex}.`)) {
		throw new Error("Unable to write the resolved-item result.");
	}

	return CommandReturn.Handled;
}

if (!RegisterCommand("sjs_give_item", GiveItem)) {
	throw new Error("Unable to register sjs_give_item.");
}

function Unload() {
	if (!UnregisterCommand("sjs_give_item", GiveItem)) {
		throw new Error("Unable to unregister sjs_give_item.");
	}
}

module.exports = { GiveItem, Unload };
```

`Unload` unregisters the original callback. The command payload and ownership
rules are documented in [`commands/server`](commands-server.md).

## Errors

- `nPlayerIndex` and any supplied non-nullish `nSubtype` must be primitive
  `number` values in the signed 32-bit integer range. The command example
  explicitly converts the textual index before validating it.
- Pass a nonempty primitive `strItem` accepted by the game DLL. The examples
  reject embedded NUL because the SDK reads the class name as a C string
  and could truncate it.
- A supplied non-nullish `bRemoveIfNotCarried` must be a primitive boolean
  on CS:GO. An argument count exceeding the selected SDK signature throws
  before the call into the game DLL.
- The player index must resolve to a connected player with a live
  `CBaseEntity`. Validation and player lookup failures throw.
- Both item callbacks catch C++ exceptions and attempt to report a JavaScript
  `Error` naming the operation. They preserve any pending JavaScript
  exception or execution termination. Error allocation can fail. The game
  retains any effects completed before the failure.

## Lifecycle

Run the synchronous SDK calls on the game thread. The game DLL decides item
creation, pickup, replacement, and lifetime.

`GiveNamedItem()` returns a fresh wrapper for the resolved engine slot.
`GiveNamedItemIndex()` scans current edicts to find that slot. Items remain
engine-owned. Removal or slot reuse can invalidate a wrapper or change which
entity it reads. Capture the primitive data you need and resolve current
entities again after inventory changes, disconnects, or map transitions.

Invoke these operations in an explicit command, callback, or gameplay path.
The SDK can mutate game state before result validation or logging runs.
Preserve the original error and inspect current state before retrying.

Export command cleanup as `Unload`. Native teardown continues if the export
throws. To retry manual command unregistration before native teardown,
retain the original callback and context.

## Related modules

- [`players`](players.md) provides decorated player methods and live player lookup.
- [`players/entity`](players-entity.md) documents the connected player wrappers required by related operations.
- [`entities/entity`](entities-entity.md) documents the generic live entity returned by `GiveNamedItem()`.
- [`weapons/entity`](weapons-entity.md) wraps an index after game-specific configuration guarantees that the created class is a weapon.
- [`commands/server`](commands-server.md) documents registration and cleanup
  for administrative commands.
- [BMS](#bms), [CS:GO](#csgo), [L4D2](#l4d2), and [OrangeBox](#orangebox)
  provide branch-specific examples with concrete item classes.

## SDK-specific operations

### BMS

On Black Mesa, `players/engines` calls `CBasePlayer::GiveNamedItem()` from
the `bms` SDK. The examples use the [shared exports](#exports) with Black
Mesa item classes.

#### BMS: Contents

- [Import](#bms-import)
- [Exports](#bms-exports)
- [Confirm the BMS build](#bms-confirm-the-bms-build)
- [Give a crowbar](#bms-give-a-crowbar)
- [Resolve the weapon by index](#bms-resolve-the-weapon-by-index)
- [Client command](#bms-client-command)
- [Errors](#bms-errors)
- [Lifecycle](#bms-lifecycle)
- [Related modules](#bms-related-modules)

#### BMS: Import

```js
const {
	GiveNamedItem,
	GiveNamedItemIndex,
	Branch,
} = require("players/engines");

if ((Branch !== "bms") || (typeof GiveNamedItem !== "function") || (typeof GiveNamedItemIndex !== "function")) {
	throw new TypeError("players/engines has an invalid native surface.");
}

module.exports = { Branch, GiveNamedItem, GiveNamedItemIndex };
```

The shared module is available on other supported SDKs. Use the BMS examples only when `Branch === "bms"`.

#### BMS: Exports

| Export | Result | Purpose |
| --- | --- | --- |
| `Branch` | `"bms"` | Identify the HL2SDK branch used to compile the binary. |
| `GiveNamedItem(nPlayerIndex, strItem, nSubtype = 0)` | entity object or `null` | Request an item for a connected player and return a borrowed native entity wrapper when the SDK result resolves to a live edict. |
| `GiveNamedItemIndex(nPlayerIndex, strItem, nSubtype = 0)` | `number` | Request the item and return its resolved edict index, or `-1` when the SDK result cannot be resolved. |

#### BMS: Confirm the BMS build

Check `Branch` before selecting a Black Mesa item class.

```js
const { Branch } = require("players/engines");

if (Branch !== "bms") {
	throw new Error(`Expected the bms SDK branch, received ${Branch}.`);
}

module.exports = { SelectedBranch: Branch };
```

#### BMS: Give a crowbar

Call `CreateBMSCrowbar(nPlayerIndex)` to request `weapon_crowbar` for a
connected player. It returns a borrowed entity wrapper or `null` if the SDK
result cannot be resolved.

```js
const { Branch, GiveNamedItem } = require("players/engines");

function CreateBMSCrowbar(nPlayerIndex) {
	if (Branch !== "bms") {
		throw new Error("The crowbar example requires the BMS SDK branch.");
	}

	const Item = GiveNamedItem(nPlayerIndex, "weapon_crowbar");
	if (Item === null) {
		return null;
	}

	const nEntityIndex = Item.Index;
	const strClassName = Item.ClassName;
	if (!Number.isSafeInteger(nEntityIndex) || (nEntityIndex < 0) || (typeof strClassName !== "string") || (strClassName.length === 0)) {
		throw new Error("BMS returned an invalid crowbar entity.");
	}

	return Item;
}

module.exports = { CreateBMSCrowbar };
```

The game DLL controls allocation, inventory changes, and later removal. A
resolved wrapper can refer to an existing entity.

#### BMS: Resolve the weapon by index

`CreateBMSGlock(nPlayerIndex, nSubtype = 0)` requests `weapon_glock` and
wraps its resolved index with `Weapon()`. It returns `null` for an unresolved
SDK result and throws if the resolved index cannot be wrapped.

```js
const { Branch, GiveNamedItemIndex } = require("players/engines");
const { Weapon } = require("weapons/entity");

function CreateBMSGlock(nPlayerIndex, nSubtype = 0) {
	if (Branch !== "bms") {
		throw new Error("The Glock example requires the BMS SDK branch.");
	}

	const nEntityIndex = GiveNamedItemIndex(nPlayerIndex, "weapon_glock", nSubtype);
	if (nEntityIndex === -1) {
		return null;
	}

	if (!Number.isSafeInteger(nEntityIndex) || (nEntityIndex < 0)) {
		throw new Error("BMS returned an invalid Glock entity index.");
	}

	const CurrentWeapon = Weapon(nEntityIndex);
	if ((CurrentWeapon === null) || (CurrentWeapon.Index !== nEntityIndex)) {
		throw new Error(`Unable to wrap BMS weapon ${nEntityIndex}.`);
	}

	return CurrentWeapon;
}

module.exports = { CreateBMSGlock };
```

#### BMS: Client command

On Black Mesa, `sjs_bms_crowbar` requests a crowbar for the calling player.
It logs the resolved index or a warning for `-1`, then returns
`CommandReturn.Handled`.

```js
const { CommandReturn } = require("commands");
const { RegisterCommand, UnregisterCommand } = require("commands/client");
const { LogInfo, LogWarning } = require("loggers");
const { Branch, GiveNamedItemIndex } = require("players/engines");

function GiveCrowbar(Command) {
	const nPlayerIndex = Command.Index;
	const nEntityIndex = GiveNamedItemIndex(nPlayerIndex, "weapon_crowbar");
	if (!Number.isSafeInteger(nEntityIndex) || (nEntityIndex < -1)) {
		throw new Error("BMS returned an invalid crowbar entity index.");
	}

	if (nEntityIndex === -1) {
		if (!LogWarning(`BMS did not return a live crowbar entity for player ${nPlayerIndex}.`)) {
			throw new Error("Unable to write the BMS item-creation failure.");
		}

		return CommandReturn.Handled;
	}

	if (!LogInfo(`BMS crowbar request for player ${nPlayerIndex}: entity ${nEntityIndex}.`)) {
		throw new Error("Unable to write the BMS item-creation result.");
	}

	return CommandReturn.Handled;
}

if (Branch !== "bms") {
	throw new Error("sjs_bms_crowbar requires the BMS SDK branch.");
}

if (!RegisterCommand("sjs_bms_crowbar", GiveCrowbar)) {
	throw new Error("Unable to register sjs_bms_crowbar.");
}

function Unload() {
	if (!UnregisterCommand("sjs_bms_crowbar", GiveCrowbar)) {
		throw new Error("Unable to unregister sjs_bms_crowbar.");
	}
}

module.exports = { GiveCrowbar, Unload };
```

`Unload` unregisters the original callback. The ownership and filtering
rules are documented in [`commands/client`](commands-client.md).

#### BMS: Errors

The [shared validation and error rules](#errors) apply. Use an exact Black
Mesa class name for `strItem`. Passing a fourth argument to an item function
throws on BMS.

#### BMS: Lifecycle

Follow the [shared lifecycle rules](#lifecycle) for engine-owned entities.
If weapon decoration or command logging fails after the SDK call, inspect
the current inventory before retrying the item request.

#### BMS: Related modules

- The [shared exports](#exports) describe the native ABI for configuration-driven item selection.
- [`players`](players.md) provides player inventory and live-wrapper operations.
- [`weapons/entity`](weapons-entity.md) decorates the Glock entity returned by index.
- [`commands/client`](commands-client.md) documents the command callback and cleanup contract.

### CS:GO

On Source 1 CS:GO, the [shared module](#import) calls the `csgo` SDK's
`CBasePlayer::GiveNamedItem()`. This branch adds the optional
`bRemoveIfNotCarried` argument to both item functions.

#### CS:GO: Contents

- [Import](#csgo-import)
- [Exports](#csgo-exports)
- [Confirm the CSGO build](#csgo-confirm-the-csgo-build)
- [Give an AK-47](#csgo-give-an-ak-47)
- [Keep an uncarried item](#csgo-keep-an-uncarried-item)
- [Use a weapon wrapper](#csgo-use-a-weapon-wrapper)
- [Server command](#csgo-server-command)
- [Errors](#csgo-errors)
- [Lifecycle](#csgo-lifecycle)
- [Related modules](#csgo-related-modules)

#### CS:GO: Import

```js
const {
	GiveNamedItem,
	GiveNamedItemIndex,
	Branch,
} = require("players/engines");

if ((Branch !== "csgo") || (typeof GiveNamedItem !== "function") || (typeof GiveNamedItemIndex !== "function")) {
	throw new TypeError("players/engines has an invalid native surface.");
}

module.exports = { Branch, GiveNamedItem, GiveNamedItemIndex };
```

#### CS:GO: Exports

| Export | Result | Purpose |
| --- | --- | --- |
| `Branch` | `"csgo"` initially | The compiled Source 1 CS:GO SDK branch. |
| `GiveNamedItem(nPlayerIndex, strItem, nSubtype = 0, bRemoveIfNotCarried = true)` | entity object or `null` | Request an item for a connected player and return a borrowed wrapper when the SDK result resolves to a live networked entity. |
| `GiveNamedItemIndex(nPlayerIndex, strItem, nSubtype = 0, bRemoveIfNotCarried = true)` | `number` | Request the item and return its live entity index, or `-1` when the SDK result cannot be resolved. |

SourceJS forwards the supplied `bRemoveIfNotCarried` boolean to the SDK.
The game DLL decides whether an uncarried item survives.

#### CS:GO: Confirm the CSGO build

Check `Branch` before using CS:GO item classes or the extra boolean option.

```js
const { Branch } = require("players/engines");

if (Branch !== "csgo") {
	throw new Error(`Expected the csgo SDK branch, received ${Branch}.`);
}

module.exports = { SelectedBranch: Branch };
```

#### CS:GO: Give an AK-47

Call `CreateCSGOAK47(nPlayerIndex)` to request `weapon_ak47` for a connected
player. The example returns a borrowed wrapper, or `null` when the SDK result
cannot be resolved.

```js
const { Branch, GiveNamedItem } = require("players/engines");

function CreateCSGOAK47(nPlayerIndex) {
	if (Branch !== "csgo") {
		throw new Error("The AK-47 example requires the CS:GO SDK branch.");
	}

	const Item = GiveNamedItem(nPlayerIndex, "weapon_ak47");
	if (Item === null) {
		return null;
	}

	const nEntityIndex = Item.Index;
	const strClassName = Item.ClassName;
	if (!Number.isSafeInteger(nEntityIndex) || (nEntityIndex < 0) || (typeof strClassName !== "string") || (strClassName.length === 0)) {
		throw new Error("CSGO returned an invalid AK-47 entity.");
	}

	return Item;
}

module.exports = { CreateCSGOAK47 };
```

The SDK decides how to handle duplicate items.

#### CS:GO: Keep an uncarried item

`CreateRetainedDeagle(nPlayerIndex)` requests `weapon_deagle` with subtype
`0` and `bRemoveIfNotCarried` set to `false`. It returns an entity index or
`-1` if resolution fails.

```js
const { Branch, GiveNamedItemIndex } = require("players/engines");

function CreateRetainedDeagle(nPlayerIndex) {
	if (Branch !== "csgo") {
		throw new Error("The Desert Eagle example requires the CS:GO SDK branch.");
	}

	const nEntityIndex = GiveNamedItemIndex(nPlayerIndex, "weapon_deagle", 0, false);
	if (!Number.isSafeInteger(nEntityIndex) || (nEntityIndex < -1)) {
		throw new Error("CSGO returned an invalid Desert Eagle entity index.");
	}

	return nEntityIndex;
}

module.exports = { CreateRetainedDeagle };
```

Pass the boolean in the fourth position. Putting `false` in the third
position fails subtype validation. Item lifetime remains under game DLL
control.

#### CS:GO: Use a weapon wrapper

`CreateCSGOM4A1(nPlayerIndex)` requests `weapon_m4a1` and passes the resolved
index to `Weapon()`. It returns a borrowed weapon wrapper or `null` when the
SDK result cannot be resolved.

```js
const { Branch, GiveNamedItemIndex } = require("players/engines");
const { Weapon } = require("weapons/entity");

function CreateCSGOM4A1(nPlayerIndex) {
	if (Branch !== "csgo") {
		throw new Error("The M4A1 example requires the CS:GO SDK branch.");
	}

	const nEntityIndex = GiveNamedItemIndex(nPlayerIndex, "weapon_m4a1", 0, true);
	if (nEntityIndex === -1) {
		return null;
	}

	if (!Number.isSafeInteger(nEntityIndex) || (nEntityIndex < 0)) {
		throw new Error("CSGO returned an invalid M4A1 entity index.");
	}

	const CurrentWeapon = Weapon(nEntityIndex);
	if ((CurrentWeapon === null) || (CurrentWeapon.Index !== nEntityIndex)) {
		throw new Error(`Unable to wrap CSGO weapon ${nEntityIndex}.`);
	}

	return CurrentWeapon;
}

module.exports = { CreateCSGOM4A1 };
```

#### CS:GO: Server command

`sjs_csgo_item` accepts a player index and a CS:GO item class. The optional
`keep` token forwards `false` as `bRemoveIfNotCarried`. Invalid input returns
`CommandReturn.Block`. A completed item request returns
`CommandReturn.Handled` after logging the outcome.

```js
const { CommandReturn } = require("commands");
const { RegisterCommand, UnregisterCommand } = require("commands/server");
const { LogInfo, LogWarning } = require("loggers");
const { Branch, GiveNamedItemIndex } = require("players/engines");

function GiveCSGOItem(Command) {
	const nMaximumPlayerIndex = 2_147_483_647;

	const vecArguments = Command.Arguments;
	const nPlayerIndex = Number(vecArguments[1]);
	const strItem = vecArguments[2];
	const strRetentionMode = vecArguments[3];
	if (
		(vecArguments.length < 3) || (vecArguments.length > 4)
		|| !Number.isInteger(nPlayerIndex) || (nPlayerIndex <= 0) || (nPlayerIndex > nMaximumPlayerIndex)
		|| (typeof strItem !== "string") || (strItem.length === 0) || strItem.includes("\0")
		|| ((strRetentionMode !== undefined) && (strRetentionMode !== "keep"))
	) {
		if (!LogWarning("Usage: sjs_csgo_item <player-index> <item-class> [keep]")) {
			throw new Error("Unable to write the CSGO command usage message.");
		}

		return CommandReturn.Block;
	}

	const bRemoveIfNotCarried = strRetentionMode !== "keep";
	const nEntityIndex = GiveNamedItemIndex(nPlayerIndex, strItem, 0, bRemoveIfNotCarried);
	if (!Number.isSafeInteger(nEntityIndex) || (nEntityIndex < -1)) {
		throw new Error("CSGO returned an invalid entity index.");
	}

	if (nEntityIndex === -1) {
		if (!LogWarning(`CSGO did not return a live item ${strItem} for player ${nPlayerIndex}, RemoveIfNotCarried=${bRemoveIfNotCarried}.`)) {
			throw new Error("Unable to write the CSGO item-request warning.");
		}

		return CommandReturn.Handled;
	}

	if (!LogInfo(`CSGO item request ${strItem} for player ${nPlayerIndex}: entity ${nEntityIndex}, RemoveIfNotCarried=${bRemoveIfNotCarried}.`)) {
		throw new Error("Unable to write the CSGO item-request result.");
	}

	return CommandReturn.Handled;
}

if (Branch !== "csgo") {
	throw new Error("sjs_csgo_item requires the CS:GO SDK branch.");
}

if (!RegisterCommand("sjs_csgo_item", GiveCSGOItem)) {
	throw new Error("Unable to register sjs_csgo_item.");
}

function Unload() {
	if (!UnregisterCommand("sjs_csgo_item", GiveCSGOItem)) {
		throw new Error("Unable to unregister sjs_csgo_item.");
	}
}

module.exports = { GiveCSGOItem, Unload };
```

The handler validates the full token count and rejects embedded NUL before
the SDK call. `Unload` unregisters the original callback. See the
[`commands/server`](commands-server.md) registration and payload contract.

#### CS:GO: Errors

The [shared validation and error rules](#errors) apply. Use the exact CS:GO
entity class for `strItem`. The game DLL receives signed 32-bit subtypes,
including negative values. Passing more than four arguments throws before
the SDK call.

#### CS:GO: Lifecycle

Follow the [shared lifecycle rules](#lifecycle) for engine-owned entities.
After a wrapper or logging failure, check the current inventory and any
uncarried item before retrying. The previous call may already have created it.

#### CS:GO: Related modules

- The [shared exports](#exports) describe the common ABI and the extra CS:GO argument.
- [`players`](players.md) provides player inventory and live-wrapper operations.
- [`weapons/entity`](weapons-entity.md) decorates the M4A1 entity returned by index.
- [`commands/server`](commands-server.md) documents the command callback and cleanup contract.

### L4D2

On Left 4 Dead 2, `players/engines` calls `CBasePlayer::GiveNamedItem()` from
the `l4d2` SDK. The examples use the [shared exports](#exports) with
Left 4 Dead 2 item classes.

#### L4D2: Contents

- [Import](#l4d2-import)
- [Exports](#l4d2-exports)
- [Confirm the L4D2 build](#l4d2-confirm-the-l4d2-build)
- [Give a pistol](#l4d2-give-a-pistol)
- [Give a survivor loadout](#l4d2-give-a-survivor-loadout)
- [Use a weapon wrapper](#l4d2-use-a-weapon-wrapper)
- [Client command](#l4d2-client-command)
- [Errors](#l4d2-errors)
- [Lifecycle](#l4d2-lifecycle)
- [Related modules](#l4d2-related-modules)

#### L4D2: Import

```js
const {
	GiveNamedItem,
	GiveNamedItemIndex,
	Branch,
} = require("players/engines");

if ((Branch !== "l4d2") || (typeof GiveNamedItem !== "function") || (typeof GiveNamedItemIndex !== "function")) {
	throw new TypeError("players/engines has an invalid native surface.");
}

module.exports = { Branch, GiveNamedItem, GiveNamedItemIndex };
```

The shared module is available on supported SDKs. Use these L4D2 examples only when `Branch === "l4d2"`.

#### L4D2: Exports

| Export | Result | Purpose |
| --- | --- | --- |
| `Branch` | `"l4d2"` initially | The compiled Left 4 Dead 2 SDK branch. |
| `GiveNamedItem(nPlayerIndex, strItem, nSubtype = 0)` | entity object or `null` | Request an L4D2 item for a connected player and return a borrowed wrapper when the SDK result resolves to a live networked entity. |
| `GiveNamedItemIndex(nPlayerIndex, strItem, nSubtype = 0)` | `number` | Request the item and return its live entity index, or `-1` when the SDK result cannot be resolved. |

The L4D2 SDK method takes an item name and an integer subtype. Supplying a
fourth JavaScript argument throws.

#### L4D2: Confirm the L4D2 build

Check `Branch` before selecting a Left 4 Dead 2 item class.

```js
const { Branch } = require("players/engines");

if (Branch !== "l4d2") {
	throw new Error(`Expected the l4d2 SDK branch, received ${Branch}.`);
}

module.exports = { SelectedBranch: Branch };
```

#### L4D2: Give a pistol

Call `CreateL4D2Pistol(nPlayerIndex)` to request `weapon_pistol` for a
connected player. It returns a borrowed wrapper, or `null` when the SDK
result cannot be resolved.

```js
const { Branch, GiveNamedItem } = require("players/engines");

function CreateL4D2Pistol(nPlayerIndex) {
	if (Branch !== "l4d2") {
		throw new Error("The pistol example requires the L4D2 SDK branch.");
	}

	const Item = GiveNamedItem(nPlayerIndex, "weapon_pistol");
	if (Item === null) {
		return null;
	}

	const nEntityIndex = Item.Index;
	const strClassName = Item.ClassName;
	if (!Number.isSafeInteger(nEntityIndex) || (nEntityIndex < 0) || (typeof strClassName !== "string") || (strClassName.length === 0)) {
		throw new Error("L4D2 returned an invalid pistol entity.");
	}

	return Item;
}

module.exports = { CreateL4D2Pistol };
```

The game DLL decides when to reject or merge an item request.

#### L4D2: Give a survivor loadout

`CreateL4D2Loadout(nPlayerIndex)` requests a pistol and pain pills. Its
result contains `RequestedCount` and `CreatedIndexes`. The latter contains
the indexes resolved by SourceJS, omitting `-1` results.

```js
const { Branch, GiveNamedItemIndex } = require("players/engines");

function CreateL4D2Loadout(nPlayerIndex) {
	if (Branch !== "l4d2") {
		throw new Error("The survivor loadout requires the L4D2 SDK branch.");
	}

	const vecItemClasses = ["weapon_pistol", "weapon_pain_pills"];
	const vecResolvedEntityIndexes = [];

	for (const strItemClass of vecItemClasses) {
		const nEntityIndex = GiveNamedItemIndex(nPlayerIndex, strItemClass);
		if (!Number.isSafeInteger(nEntityIndex) || (nEntityIndex < -1)) {
			throw new Error(`L4D2 returned an invalid index for ${strItemClass}.`);
		}

		if (nEntityIndex >= 0) {
			vecResolvedEntityIndexes.push(nEntityIndex);
		}
	}

	return {
		CreatedIndexes: vecResolvedEntityIndexes,
		RequestedCount: vecItemClasses.length,
	};
}

module.exports = { CreateL4D2Loadout };
```

The requests run independently. If the second call throws or returns an
invalid result, the helper throws after any effects of the first call.
Check the current loadout before retrying and select classes valid for the
player's team and game mode.

#### L4D2: Use a weapon wrapper

`CreateL4D2Rifle(nPlayerIndex)` requests `weapon_rifle` and passes the
resolved index to `Weapon()`. It returns a borrowed weapon wrapper or `null`
when the SDK result cannot be resolved.

```js
const { Branch, GiveNamedItemIndex } = require("players/engines");
const { Weapon } = require("weapons/entity");

function CreateL4D2Rifle(nPlayerIndex) {
	if (Branch !== "l4d2") {
		throw new Error("The rifle example requires the L4D2 SDK branch.");
	}

	const nEntityIndex = GiveNamedItemIndex(nPlayerIndex, "weapon_rifle", 0);
	if (nEntityIndex === -1) {
		return null;
	}

	if (!Number.isSafeInteger(nEntityIndex) || (nEntityIndex < 0)) {
		throw new Error("L4D2 returned an invalid rifle entity index.");
	}

	const CurrentWeapon = Weapon(nEntityIndex);
	if ((CurrentWeapon === null) || (CurrentWeapon.Index !== nEntityIndex)) {
		throw new Error(`Unable to wrap L4D2 weapon ${nEntityIndex}.`);
	}

	return CurrentWeapon;
}

module.exports = { CreateL4D2Rifle };
```

#### L4D2: Client command

On Left 4 Dead 2, `sjs_l4d2_medkit` requests a first aid kit for the calling
player. It logs the resolved index or a warning for `-1`, then returns
`CommandReturn.Handled`.

```js
const { CommandReturn } = require("commands");
const { RegisterCommand, UnregisterCommand } = require("commands/client");
const { LogInfo, LogWarning } = require("loggers");
const { Branch, GiveNamedItemIndex } = require("players/engines");

function GiveFirstAidKit(Command) {
	const nPlayerIndex = Command.Index;
	const nEntityIndex = GiveNamedItemIndex(nPlayerIndex, "weapon_first_aid_kit");
	if (!Number.isSafeInteger(nEntityIndex) || (nEntityIndex < -1)) {
		throw new Error("L4D2 returned an invalid first aid kit entity index.");
	}

	if (nEntityIndex === -1) {
		if (!LogWarning(`L4D2 did not return a live first aid kit for player ${nPlayerIndex}.`)) {
			throw new Error("Unable to write the L4D2 item-request warning.");
		}

		return CommandReturn.Handled;
	}

	if (!LogInfo(`L4D2 first aid kit request for player ${nPlayerIndex}: entity ${nEntityIndex}.`)) {
		throw new Error("Unable to write the L4D2 item-request result.");
	}

	return CommandReturn.Handled;
}

if (Branch !== "l4d2") {
	throw new Error("sjs_l4d2_medkit requires the L4D2 SDK branch.");
}

if (!RegisterCommand("sjs_l4d2_medkit", GiveFirstAidKit)) {
	throw new Error("Unable to register sjs_l4d2_medkit.");
}

function Unload() {
	if (!UnregisterCommand("sjs_l4d2_medkit", GiveFirstAidKit)) {
		throw new Error("Unable to unregister sjs_l4d2_medkit.");
	}
}

module.exports = { GiveFirstAidKit, Unload };
```

The handler reads the player index once, before the SDK call, and reuses it
in diagnostics. `Unload` unregisters the original callback. The ownership
and filtering rules are documented in [`commands/client`](commands-client.md).

#### L4D2: Errors

The [shared validation and error rules](#errors) apply. Use the exact entity
class from Left 4 Dead 2 for `strItem`. The game DLL receives signed 32-bit
subtypes, including negative values. Passing more than three arguments
throws before the SDK call.

#### L4D2: Lifecycle

Follow the [shared lifecycle rules](#lifecycle) for engine-owned entities.
The L4D2 game DLL decides how to handle inventory-slot conflicts and
duplicate items.

#### L4D2: Related modules

- The [shared exports](#exports) describe the item signatures and result
  sentinels.
- [`players`](players.md) provides player inventory and live-wrapper operations.
- [`weapons/entity`](weapons-entity.md) decorates the rifle entity returned by index.
- [`commands/client`](commands-client.md) documents the command callback and cleanup contract.

### OrangeBox

On OrangeBox-family builds with base-entity support, `players/engines` calls
the SDK's `CBasePlayer::GiveNamedItem()`.
The examples cover `css`, `dods`, `gmod`, `hl2dm`, `orangebox`, `sdk2013` and `tf2`.

Select item classes by the concrete `Branch` reported by the [shared module](#import).

#### OrangeBox: Contents

- [Import](#orangebox-import)
- [Exports](#orangebox-exports)
- [Identify the concrete game](#orangebox-identify-the-concrete-game)
- [Choose a branch item](#orangebox-choose-a-branch-item)
- [Resolve the generic entity](#orangebox-resolve-the-generic-entity)
- [Give items to human players](#orangebox-give-items-to-human-players)
- [Server command](#orangebox-server-command)
- [Errors](#orangebox-errors)
- [Lifecycle](#orangebox-lifecycle)
- [Related modules](#orangebox-related-modules)

#### OrangeBox: Import

```js
const {
	GiveNamedItem,
	GiveNamedItemIndex,
	Branch,
} = require("players/engines");

const g_setFamilyBranches = new Set(["css", "dods", "gmod", "hl2dm", "orangebox", "sdk2013", "tf2"]);
if (!g_setFamilyBranches.has(Branch) || (typeof GiveNamedItem !== "function") || (typeof GiveNamedItemIndex !== "function")) {
	throw new TypeError("players/engines has an invalid native surface.");
}

module.exports = { Branch, GiveNamedItem, GiveNamedItemIndex };
```

Other supported branches use the same module. The item classes and subtypes in these examples are specific to the listed family.

#### OrangeBox: Exports

| Export | Result | Purpose |
| --- | --- | --- |
| `Branch` | string | Initially the concrete compiled branch, such as `css` or `tf2`. |
| `GiveNamedItem(nPlayerIndex, strItem, nSubtype = 0)` | entity object or `null` | Request an item for a connected player; wrap the returned entity when it resolves to a current edict. |
| `GiveNamedItemIndex(nPlayerIndex, strItem, nSubtype = 0)` | `number` | Request the item; return the currently resolved entity index, or `-1` if resolution fails. |

The OrangeBox-family SDK methods take an item name and an integer subtype.
Supplying a fourth JavaScript argument throws. See the [shared result
contract](#exports) before interpreting the returned wrapper or index.

#### OrangeBox: Identify the concrete game

Check `Branch` before selecting an item class for the current game.

```js
const { Branch } = require("players/engines");

const g_setFamilyBranches = new Set(["css", "dods", "gmod", "hl2dm", "orangebox", "sdk2013", "tf2"]);
if (!g_setFamilyBranches.has(Branch)) {
	throw new Error(`Unexpected OrangeBox-family SDK branch: ${Branch}.`);
}

module.exports = { SelectedBranch: Branch };
```

#### OrangeBox: Choose a branch item

`CreateOrangeBoxBranchItem(nPlayerIndex)` selects a class for `Branch` and
requests it for the connected player. It returns a borrowed wrapper or `null`
when the SDK result cannot be resolved.

```js
const { GiveNamedItem, Branch } = require("players/engines");

const g_ItemsByBranch = Object.freeze({
	css: "weapon_ak47",
	dods: "weapon_garand",
	gmod: "weapon_crowbar",
	hl2dm: "weapon_crowbar",
	orangebox: "weapon_crowbar",
	sdk2013: "weapon_crowbar",
	tf2: "tf_weapon_rocketlauncher",
});

function CreateOrangeBoxBranchItem(nPlayerIndex) {
	const nMaximumInt32Index = 2_147_483_647;
	if (!Number.isInteger(nPlayerIndex) || (nPlayerIndex <= 0) || (nPlayerIndex > nMaximumInt32Index)) {
		throw new TypeError("nPlayerIndex must be a positive Int32 number.");
	}

	if (!Object.hasOwn(g_ItemsByBranch, Branch)) {
		throw new Error(`No item class is configured for ${Branch}.`);
	}

	const strItem = g_ItemsByBranch[Branch];
	const Item = GiveNamedItem(nPlayerIndex, strItem);
	if (Item === null) {
		return null;
	}

	const nEntityIndex = Item.Index;
	const strClassName = Item.ClassName;
	if (!Number.isInteger(nEntityIndex) || (nEntityIndex < 0) || (nEntityIndex > nMaximumInt32Index) || (typeof strClassName !== "string") || (strClassName.length === 0)) {
		throw new Error(`${Branch} returned an invalid item entity.`);
	}

	return Item;
}

module.exports = { ItemsByBranch: g_ItemsByBranch, CreateOrangeBoxBranchItem };
```

`ItemsByBranch` uses the exact HL2SDK branch identifiers as keys. The helper
throws before the SDK call if the current branch has no configured class.

#### OrangeBox: Resolve the generic entity

`CreateOrangeBoxEntity(nPlayerIndex, strItem)` passes the resolved index to
`Entity()`, which also works for classes without the `weapon_` prefix. The
helper returns `null` when the SDK result cannot be resolved.

```js
const { Entity } = require("entities/entity");
const { Branch, GiveNamedItemIndex } = require("players/engines");

const g_setOrangeBoxBranches = new Set(["css", "dods", "gmod", "hl2dm", "orangebox", "sdk2013", "tf2"]);

function CreateOrangeBoxEntity(nPlayerIndex, strItem) {
	const nMaximumInt32Index = 2_147_483_647;

	if (!g_setOrangeBoxBranches.has(Branch)) {
		throw new Error(`Unexpected OrangeBox-family SDK branch: ${Branch}.`);
	}

	if (
		!Number.isInteger(nPlayerIndex) || (nPlayerIndex <= 0) || (nPlayerIndex > nMaximumInt32Index)
		|| (typeof strItem !== "string") || (strItem.length === 0) || strItem.includes("\0")
	) {
		throw new TypeError("Expected a positive Int32 player index and non-empty NUL-free item string.");
	}

	const nEntityIndex = GiveNamedItemIndex(nPlayerIndex, strItem, 0);
	if (nEntityIndex === -1) {
		return null;
	}

	if (!Number.isInteger(nEntityIndex) || (nEntityIndex < 0) || (nEntityIndex > nMaximumInt32Index)) {
		throw new Error(`${Branch} returned an invalid item entity index.`);
	}

	const EntityInstance = Entity(nEntityIndex);
	if ((EntityInstance === null) || (EntityInstance.Index !== nEntityIndex)) {
		throw new Error(`Unable to wrap ${Branch} entity ${nEntityIndex}.`);
	}

	return EntityInstance;
}

module.exports = { CreateOrangeBoxEntity };
```

Use a game-specific weapon API only after confirming that it recognizes the selected branch's class family.

#### OrangeBox: Give items to human players

`GiveOrangeBoxItemToHumans(strItem)` queries the current human roster and
requests the class for each player. It returns `{ EntityIndex, PlayerIndex }`
records for resolved results. A `-1` result contributes no record.

```js
const { GetHumanPlayers } = require("players/bots");
const { Branch, GiveNamedItemIndex } = require("players/engines");

const g_setOrangeBoxBranches = new Set(["css", "dods", "gmod", "hl2dm", "orangebox", "sdk2013", "tf2"]);

function GiveOrangeBoxItemToHumans(strItem) {
	const nMaximumInt32Index = 2_147_483_647;

	if (!g_setOrangeBoxBranches.has(Branch)) {
		throw new Error(`Unexpected OrangeBox-family SDK branch: ${Branch}.`);
	}

	if ((typeof strItem !== "string") || (strItem.length === 0) || strItem.includes("\0")) {
		throw new TypeError("strItem must be a non-empty NUL-free string.");
	}

	const vecResolvedPlayerItems = [];
	const vecCurrentHumans = GetHumanPlayers();
	if (!Array.isArray(vecCurrentHumans)) {
		throw new TypeError("players/bots.GetHumanPlayers() did not return an array.");
	}

	for (const Player of vecCurrentHumans) {
		const nPlayerIndex = Player.Index;
		if (!Number.isInteger(nPlayerIndex) || (nPlayerIndex <= 0) || (nPlayerIndex > nMaximumInt32Index)) {
			throw new TypeError("The human roster contains an invalid Int32 player index.");
		}

		const nEntityIndex = GiveNamedItemIndex(nPlayerIndex, strItem);
		if (!Number.isInteger(nEntityIndex) || (nEntityIndex < -1) || (nEntityIndex > nMaximumInt32Index)) {
			throw new Error(`${Branch} returned an invalid item index for player ${nPlayerIndex}.`);
		}

		if (nEntityIndex >= 0) {
			vecResolvedPlayerItems.push({ EntityIndex: nEntityIndex, PlayerIndex: nPlayerIndex });
		}
	}

	return vecResolvedPlayerItems;
}

module.exports = { GiveOrangeBoxItemToHumans };
```

The helper reads each player index once before the SDK call and keeps
duplicate entity indexes as separate records. A later error aborts the
helper after any game effects of earlier requests. Inspect the current
roster and inventory before retrying.

#### OrangeBox: Server command

`sjs_ob_item` accepts a positive player index and an item class for the
current game. Invalid input returns `CommandReturn.Block`. A completed
request logs its result, including `-1` for an unresolved entity, and
returns `CommandReturn.Handled`.

```js
const { CommandReturn } = require("commands");
const { RegisterCommand, UnregisterCommand } = require("commands/server");
const { LogInfo, LogWarning } = require("loggers");
const { Branch, GiveNamedItemIndex } = require("players/engines");

const g_setOrangeBoxBranches = new Set(["css", "dods", "gmod", "hl2dm", "orangebox", "sdk2013", "tf2"]);

function GiveOrangeBoxItem(Command) {
	const nMaximumInt32Index = 2_147_483_647;

	const vecArguments = Command.Arguments;
	const nPlayerIndex = Number(vecArguments[1]);
	const strItem = vecArguments[2];
	if (
		(vecArguments.length !== 3)
		|| !Number.isInteger(nPlayerIndex) || (nPlayerIndex <= 0) || (nPlayerIndex > nMaximumInt32Index)
		|| (typeof strItem !== "string") || (strItem.length === 0) || strItem.includes("\0")
	) {
		if (!LogWarning("Usage: sjs_ob_item <player-index> <item-class>")) {
			throw new Error("Unable to write the OrangeBox command usage message.");
		}

		return CommandReturn.Block;
	}

	const nEntityIndex = GiveNamedItemIndex(nPlayerIndex, strItem);
	if (!Number.isInteger(nEntityIndex) || (nEntityIndex < -1) || (nEntityIndex > nMaximumInt32Index)) {
		throw new Error("The OrangeBox-family SDK returned an invalid entity index.");
	}

	if (!LogInfo(`OrangeBox-family item ${strItem} for player ${nPlayerIndex}: entity ${nEntityIndex}.`)) {
		throw new Error("Unable to write the OrangeBox item-request result.");
	}

	return CommandReturn.Handled;
}

if (!g_setOrangeBoxBranches.has(Branch)) {
	throw new Error(`Unexpected OrangeBox-family SDK branch: ${Branch}.`);
}

if (!RegisterCommand("sjs_ob_item", GiveOrangeBoxItem)) {
	throw new Error("Unable to register sjs_ob_item.");
}

function Unload() {
	if (!UnregisterCommand("sjs_ob_item", GiveOrangeBoxItem)) {
		throw new Error("Unable to unregister sjs_ob_item.");
	}
}

module.exports = { GiveOrangeBoxItem, Unload };
```

`Unload` unregisters the original callback. The command payload and ownership
rules are documented in [`commands/server`](commands-server.md).

#### OrangeBox: Errors

The [shared validation and error rules](#errors) apply. Select an item class
recognized by the concrete `Branch`. Passing more than three arguments
throws before the SDK call.

#### OrangeBox: Lifecycle

Follow the [shared lifecycle rules](#lifecycle) for engine-owned entities.
The batch example reads the roster and performs successive SDK calls. Resolve
the roster and item identities again after inventory changes, disconnects,
or map transitions.

#### OrangeBox: Related modules

- The [shared exports](#exports) describe the native ABI.
- [`players/bots`](players-bots.md) supplies the current human-player roster used by the bulk operation.
- [`entities/entity`](entities-entity.md) wraps an item index without assuming a weapon class-name family.
- [`commands/server`](commands-server.md) documents the command callback and cleanup contract.

### Counter-Strike: Source

`players/engines` adds CSS-specific player operations on `css` builds with
base-entity access, send properties, shared SDK definitions,
`VSERVERTOOLS001`, and the current console API.

Generic item creation on these builds uses the same [OrangeBox-family operations](#orangebox).

#### CSS: Contents

- [Import](#css-import)
- [Exports](#css-exports)
- [Input forms](#css-input-forms)
- [Confirm the CSS build](#css-confirm-the-css-build)
- [Find the C4 carrier](#css-find-the-c4-carrier)
- [Specialized player](#css-specialized-player)
- [Respawn dead players](#css-respawn-dead-players)
- [Administrative respawn command](#css-administrative-respawn-command)
- [Errors](#css-errors)
- [Lifecycle](#css-lifecycle)
- [Related modules](#css-related-modules)

#### CSS: Import

Import the CSS operations directly:

```js
const {
	HasC4,
	GetPlayer,
	Spawn,
	Branch,
} = require("players/engines");

if ((Branch !== "css") || (typeof HasC4 !== "function") || (typeof GetPlayer !== "function") || (typeof Spawn !== "function")) {
	throw new Error("The CSS player module has an unexpected export surface.");
}

module.exports = { Branch, HasC4, GetPlayer, Spawn };
```

`GetPlayer`, `HasC4` and `Spawn` are absent outside the feature-gated CSS build. The shared module retains its common item functions on other supported SDKs.

#### CSS: Exports

| Export | Result | Purpose |
| --- | --- | --- |
| `Branch` | `"css"` initially | The compiled Counter-Strike: Source SDK branch. |
| `HasC4(Player)` | `boolean` | Scan live `weapon_c4` entities and compare their current owner handle with the player index. |
| `GetPlayer(Player)` | specialized player object | Create a native player wrapper with CSS-specific `HasC4()` and `Spawn(bForce = false)` methods. |
| `Spawn(Player, bForce = false)` | `boolean` | Return `false` for a non-forced eligibility skip, or `true` after state writes and `VSERVERTOOLS001::DispatchSpawn()` complete without an exception. |

The specialized wrapper also contains the common native player fields and methods documented under [`players/entity`](players-entity.md).

#### CSS: Input forms

`GetPlayer`, `HasC4`, and `Spawn` accept a current positive player index as a
primitive signed 32-bit `number`. They also accept a player object such as a
`GetHumanPlayers()` entry, or another object whose `Index` resolves to that
number. The binding reads own and inherited `Index` properties and requires
the integer type and range directly.

`GetPlayer()` creates a fresh wrapper that reads the same live engine slot.

#### CSS: Confirm the CSS build

Use `Branch` to identify the compiled SDK and check the
[actual exports](#css-import) before calling a CSS-specific operation.

```js
const { Branch } = require("players/engines");

if (Branch !== "css") {
	throw new Error(`Expected the css SDK branch, received ${Branch}.`);
}

module.exports = { SelectedBranch: Branch };
```

#### CSS: Find the C4 carrier

`FindC4Carrier()` reads the current human roster and returns the first
player carrying C4, or `null` when the roster has no match.

```js
const { GetHumanPlayers } = require("players/bots");
const { HasC4 } = require("players/engines");

function FindC4Carrier() {
	const nMaximumPlayerIndex = 2_147_483_647;

	if (typeof HasC4 !== "function") {
		throw new Error("The selected SDK build does not expose HasC4().");
	}

	const vecCurrentHumans = GetHumanPlayers();
	if (!Array.isArray(vecCurrentHumans)) {
		throw new Error("players/bots.GetHumanPlayers() did not return an array.");
	}

	for (const CurrentPlayer of vecCurrentHumans) {
		const nPlayerIndex = CurrentPlayer.Index;
		if (!Number.isInteger(nPlayerIndex) || (nPlayerIndex <= 0) || (nPlayerIndex > nMaximumPlayerIndex)) {
			throw new Error("The human roster contains an invalid player index.");
		}

		const bCarriesC4 = HasC4(nPlayerIndex);
		if (typeof bCarriesC4 !== "boolean") {
			throw new Error(`HasC4() returned an invalid result for player ${nPlayerIndex}.`);
		}

		if (bCarriesC4) {
			return CurrentPlayer;
		}
	}

	return null;
}

module.exports = { FindC4Carrier };
```

`HasC4()` scans the current entity range for `weapon_c4` and reads each
matching entity's live `m_hOwnerEntity` handle.

#### CSS: Specialized player

`GetPlayer()` exposes the CSS-specific `HasC4` and `Spawn` methods as own
function properties. The binding installs them without invoking inherited
setters. `InspectCSSPlayer(nPlayerIndex)` returns `{ CarriesC4, Index }`.

```js
const { GetPlayer } = require("players/engines");

if (typeof GetPlayer !== "function") {
	throw new Error("The selected SDK build does not expose the CSS player factory.");
}

function RequirePlayerIndex(nPlayerIndex) {
	const nMaximumPlayerIndex = 2_147_483_647;
	if (!Number.isInteger(nPlayerIndex) || (nPlayerIndex <= 0) || (nPlayerIndex > nMaximumPlayerIndex)) {
		throw new TypeError("nPlayerIndex must be a positive Int32 number.");
	}
}

function InspectCSSPlayer(nPlayerIndex) {
	RequirePlayerIndex(nPlayerIndex);

	const CSSPlayer = GetPlayer(nPlayerIndex);
	if (!CSSPlayer || (typeof CSSPlayer.HasC4 !== "function") || (typeof CSSPlayer.Spawn !== "function")) {
		throw new Error(`GetPlayer(${nPlayerIndex}) did not return a CSS player wrapper.`);
	}

	const nResolvedPlayerIndex = CSSPlayer.Index;
	if (nResolvedPlayerIndex !== nPlayerIndex) {
		throw new Error("The CSS player wrapper resolved to another engine slot.");
	}

	const bCarriesC4 = CSSPlayer.HasC4();
	if (typeof bCarriesC4 !== "boolean") {
		throw new Error(`Player.HasC4() returned an invalid result for player ${nPlayerIndex}.`);
	}

	return { CarriesC4: bCarriesC4, Index: nResolvedPlayerIndex };
}

function RespawnWithCSSPlayer(nPlayerIndex, bForce = false) {
	RequirePlayerIndex(nPlayerIndex);

	if (typeof bForce !== "boolean") {
		throw new TypeError("bForce must be a boolean.");
	}

	const CSSPlayer = GetPlayer(nPlayerIndex);
	if (!CSSPlayer || (typeof CSSPlayer.Spawn !== "function")) {
		throw new Error(`GetPlayer(${nPlayerIndex}) did not return a CSS player wrapper.`);
	}

	const bSpawned = CSSPlayer.Spawn(bForce);
	if (typeof bSpawned !== "boolean") {
		throw new Error(`Player.Spawn() returned an invalid result for player ${nPlayerIndex}.`);
	}

	return bSpawned;
}

module.exports = { InspectCSSPlayer, RespawnWithCSSPlayer };
```

Invoke `RespawnWithCSSPlayer(nPlayerIndex, bForce = false)` from an explicit
command, event, or gameplay action. It returns the SDK wrapper's boolean
spawn result.

#### CSS: Respawn dead players

`RespawnDeadHumans()` reads the current human roster and passes each eligible
player's captured index to `Spawn()`. It returns `{ Index, Spawned }` records
for the attempted respawns.

```js
const { GetHumanPlayers } = require("players/bots");
const { Spawn } = require("players/engines");

function RespawnDeadHumans() {
	const nMaximumPlayerIndex = 2_147_483_647;
	const nMaximumNonPlayingTeamNumber = 1;

	if (typeof Spawn !== "function") {
		throw new Error("The selected SDK build does not expose the CSS Spawn() operation.");
	}

	const vecCurrentHumans = GetHumanPlayers();
	if (!Array.isArray(vecCurrentHumans)) {
		throw new Error("players/bots.GetHumanPlayers() did not return an array.");
	}

	const vecSpawnResults = [];

	for (const CurrentPlayer of vecCurrentHumans) {
		const nPlayerIndex = CurrentPlayer.Index;
		const bDead = CurrentPlayer.Dead;
		const nTeamNumber = CurrentPlayer.Team;
		if (
			!Number.isInteger(nPlayerIndex) || (nPlayerIndex <= 0) || (nPlayerIndex > nMaximumPlayerIndex)
			|| (typeof bDead !== "boolean") || !Number.isInteger(nTeamNumber)
		) {
			throw new Error("The human roster contains invalid live player state fields.");
		}

		if (!bDead || (nTeamNumber <= nMaximumNonPlayingTeamNumber)) {
			continue;
		}

		const bSpawned = Spawn(nPlayerIndex, false);
		if (typeof bSpawned !== "boolean") {
			throw new Error(`Spawn() returned an invalid result for player ${nPlayerIndex}.`);
		}

		vecSpawnResults.push({ Index: nPlayerIndex, Spawned: bSpawned });
	}

	return vecSpawnResults;
}

module.exports = { RespawnDeadHumans };
```

The non-forced call returns `false` if the player is alive or has a team index of
`1` or less. On the `true` path the native call writes `0` to
`m_iPlayerState`, writes `LIFE_ALIVE` to `m_lifeState`, and dispatches the
existing player entity. `Spawned: true` reports that dispatch completed.
A later error aborts the helper after any earlier writes and dispatches.
Check current player state before retrying.

#### CSS: Administrative respawn command

`sjs_css_respawn` accepts a positive player index and the optional `force`
token. Invalid input returns `CommandReturn.Block`. The handler logs whether
dispatch completed or was skipped, then returns `CommandReturn.Handled`.

```js
const { CommandReturn } = require("commands");
const { RegisterCommand, UnregisterCommand } = require("commands/server");
const { LogInfo, LogWarning } = require("loggers");
const { Spawn } = require("players/engines");

function RespawnCSSPlayer(Command) {
	const nMaximumPlayerIndex = 2_147_483_647;

	const vecArguments = Command.Arguments;
	const nPlayerIndex = Number(vecArguments[1]);
	const strMode = vecArguments[2];
	const bInvalidMode = (strMode !== undefined) && (strMode !== "force");
	if (
		!Number.isInteger(nPlayerIndex) || (nPlayerIndex <= 0) || (nPlayerIndex > nMaximumPlayerIndex)
		|| bInvalidMode || (vecArguments.length < 2) || (vecArguments.length > 3)
	) {
		if (!LogWarning("Usage: sjs_css_respawn <player-index> [force]")) {
			throw new Error("Unable to write the CSS respawn usage message.");
		}

		return CommandReturn.Block;
	}

	const bForce = strMode === "force";
	const bSpawned = Spawn(nPlayerIndex, bForce);
	if (typeof bSpawned !== "boolean") {
		throw new Error("The CSS SDK returned an invalid respawn result.");
	}

	const strOutcome = bSpawned ? "dispatch completed" : "not eligible";
	if (!LogInfo(`CSS player ${nPlayerIndex}: ${strOutcome}; Force=${bForce}.`)) {
		throw new Error("Unable to write the CSS respawn result.");
	}

	return CommandReturn.Handled;
}

if (typeof Spawn !== "function") {
	throw new Error("The selected SDK build does not expose the CSS Spawn() operation.");
}

if (!RegisterCommand("sjs_css_respawn", RespawnCSSPlayer)) {
	throw new Error("Unable to register sjs_css_respawn.");
}

function Unload() {
	if (!UnregisterCommand("sjs_css_respawn", RespawnCSSPlayer)) {
		throw new Error("Unable to unregister sjs_css_respawn.");
	}
}

module.exports = { RespawnCSSPlayer, Unload };
```

`Unload` unregisters the original callback. The command payload and checked
output functions are documented in [`commands/server`](commands-server.md)
and [`loggers`](loggers.md).

#### CSS: Errors

- The CSS operations require the [feature-gated exports](#css-import).
  Omitting the player argument throws. Its index must resolve to a current
  player through `IPlayerInfoManager`.
- `HasC4()` throws when globals are unavailable or a live `weapon_c4` lacks
  `m_hOwnerEntity`. It skips owner handles that cannot be resolved and returns
  `false` if no current C4 belongs to the player. The native reader relies on
  live SDK storage and checks its alignment and address arithmetic.
- `GetPlayer()`, `HasC4()`, `Spawn()`, and the specialized methods propagate
  the original `Index` getter exception. Their callback boundaries translate
  native C++ exceptions to operation-specific JavaScript errors.
- Supply `bForce` as a primitive boolean in either spawn form. Omission
  defaults to `false`. Explicit `null`, `undefined`, and other types throw.
- `Spawn()` rejects a disconnected player before checking eligibility. A
  non-forced call skips an alive player or a team index of `1` or less and
  returns `false`. Passing `true` bypasses those eligibility checks.
- The eligible or forced path requires a live entity, `m_iPlayerState`,
  `m_lifeState`, and `VSERVERTOOLS001`. Server tools are checked before
  writing state. `m_iPlayerState` uses `int` storage and `m_lifeState` uses
  the CSS SDK's one-byte `char` storage. Earlier writes can persist after a
  later property failure or dispatch exception.

#### CSS: Lifecycle

Follow the [shared lifecycle rules](#lifecycle) for game-thread access,
borrowed engine slots, and command cleanup. Reacquire specialized player
wrappers and rosters after disconnects, team changes, or map transitions.
Captured fields describe individual reads. The game can change the roster
or eligibility during a callback. Check live player state after a failed
dispatch or subsequent diagnostic before submitting another spawn request.

#### CSS: Related modules

- [`players/engines`](#orangebox) provides generic item creation for OrangeBox-family builds.
- [`players/entity`](players-entity.md) documents the common native player wrapper.
- [`players/bots`](players-bots.md) returns current human and bot rosters.
- [`commands/server`](commands-server.md) owns server-command registration and callback payloads.
- [`loggers`](loggers.md) provides checked SourceJS log output.
