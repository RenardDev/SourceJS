# `require("filters")`

> AI navigation: the contents link to the native scans, result lifetimes, and error contracts.

[SourceJS API Reference](README.md)

The root `filters` module exposes four one-shot scans of the current server state. Each call builds a fresh result array. For reusable predicates or mutable recipient filters, import the relevant higher-level module. [Players](filters-players.md) | [Entities](filters-entities.md) | [Recipients](filters-recipients.md) | [Weapons](filters-weapons.md)

Scans and live wrapper operations run synchronously on the game thread.

Import requires an active SourceJS runtime with the native `filters` module. Individual scans also depend on the corresponding engine interfaces.

## Contents

- [Import](#import)
- [Result lifetime](#result-lifetime)
- [`GetAllPlayers`](#getallplayers)
- [`GetAllEntities`](#getallentities)
- [`GetAllRecipients`](#getallrecipients)
- [`GetAllWeapons`](#getallweapons)
- [Errors and ownership](#errors-and-ownership)

## Import

```js
const {
	GetAllEntities,
	GetAllPlayers,
	GetAllRecipients,
	GetAllWeapons,
} = require("filters");
```

## Result lifetime

Each call observes the server at the time of that scan. Calls made separately can reflect different counts or identities.

- The returned arrays and the recipient record's `RecipientIndexes` capture membership for one scan.
- Entity, player, and weapon entries are native wrappers. Their accessors read current state by index, including the Player wrappers in a recipient record's `RecipientPlayers` array.
- Use a fresh scan after deletion, disconnect, index reuse, or a map transition. A retained wrapper can resolve to a different object after its index is reused.
- To capture player field values during a scan, use the player iterator. [Player filters](filters-players.md)

## `GetAllPlayers`

### `GetAllPlayers()`

Returns a new array of connected Player wrappers from `IPlayerInfoManager`, including bots, in entity-index order.

Player wrappers expose the live fields below alongside the Entity fields and methods. [Entity wrapper fields](#getallentities)

| Field | Type | Meaning |
| --- | --- | --- |
| `Index` | number | Current client entity index. |
| `Name` | string | Player name. |
| `UserID` | number | Engine user ID. |
| `NetworkID` | string | Engine network identifier, such as a Steam2 ID or `BOT`. |
| `RemoteAddress` | string | Remote network endpoint for a connected human, otherwise an empty string. |
| `Team` | number | Current team index. |
| `Frags`, `Deaths` | number | Current scoreboard counters. |
| `Health`, `MaximumHealth` | number | Current health values. |
| `Connected`, `FakeClient`, `Dead`, `Free` | boolean | Connection, bot, life, and edict state. |
| `Language` | string | Human client's `cl_language`; empty for bots or unavailable clients. |
| `Origin` | object | Current absolute origin with `X`, `Y`, and `Z` components. |
| `Weapon`, `Model` | string | Current weapon and model names. |

The wrapper also provides `Slay()`, `ExecuteClientCommand(strCommand, bServerSide?)`, `SetName(strName)`, `Say(strMessage)`, `SayTeam(strMessage)`, `Kick(strMessage?)`, `Ban(nBanDuration?, bKickPlayer?, bWriteBanList?)`, and `ChangeTeam(TeamReference)`. SDKs with `CBasePlayer::GiveNamedItem` additionally provide `GiveNamedItem(strItem, nSubtype?, bRemoveIfNotCarried?)`; the final option exists only on SDKs whose method declares it.

`ChangeTeam(TeamReference)` accepts a non-negative signed 32-bit index or a name from the selected team profile. Name lookup ignores ASCII case, underscores, hyphens, and spaces. Unknown names, nullish selectors, and negative indexes fail the non-negative team check. Use the keys returned by `GetTeamNames()` for configured teams. [Team profiles](players-teams.md)

`Ban()` defaults to a duration of `0` minutes and enables both kicking and writing the ban list. Pass a finite integer from `0` through `2147483647` as a primitive number. Numeric `-0` is treated as `0`. Invalid durations, including explicit `undefined` and `null`, and flags other than primitive booleans throw before receiver lookup or command dispatch. The returned boolean reports whether SourceJS dispatched the requested server commands. [Compact-player duration contract](filters-players.md#compact-player-records)

Read each live Player wrapper directly inside the loop.

```js
const { GetAllPlayers } = require("filters");
const { LogInfo } = require("loggers");

const InspectCurrentPlayers = () => {
	for (const Player of GetAllPlayers()) {
		if (!Player.Connected) {
			continue;
		}

		LogInfo("RootFilterPlayer Index=%d Name=%s Team=%d", Player.Index, Player.Name, Player.Team);
	}
};

InspectCurrentPlayers();
```

## `GetAllEntities`

### `GetAllEntities()`

Scans indexes from zero through `CGlobalVars.maxEntities - 1` and returns a new array of Entity wrappers for non-free edicts.

Every result has live `Index`, `Valid`, `Free`, `ClassName`, `StateFlags`, `NetworkSerialNumber`, `Edict`, `BaseEntity`, `Address`, `BaseHandle`, and `HandleValue` properties. Core methods are `RemoveEntity()` and, when the selected SDK exposes `CBaseEntity::AcceptInput`, `SlayEntity()` and `CallEntityInput(strInputName, InputValue?, flInputDelay?)`.

The selected SDK can expose additional methods.

- Send properties expose `GetEntityProperty` and `SetEntityProperty` with `Integer`, `Float`, `String`, `Vector`, and `Entity` suffixes for typed variants.
- Datamaps expose `GetEntityDataMap` and the `GetEntityDataMapProperty` and `SetEntityDataMapProperty` families with those same typed variants.

Count the current entities by class name and log the ten largest groups.

```js
const { GetAllEntities } = require("filters");
const { LogInfo } = require("loggers");

const ReportBusiestEntityClasses = () => {
	const unMaximumReportedEntityClassCount = 10;
	const mapEntityCountsByClassName = new Map();

	for (const Entity of GetAllEntities()) {
		const unEntityClassCount = mapEntityCountsByClassName.get(Entity.ClassName) ?? 0;
		mapEntityCountsByClassName.set(Entity.ClassName, unEntityClassCount + 1);
	}

	const CompareEntityClassCounts = (vecLeftClassCountEntry, vecRightClassCountEntry) => vecRightClassCountEntry[1] - vecLeftClassCountEntry[1];
	const vecBusiestEntityClasses = [...mapEntityCountsByClassName.entries()].sort(CompareEntityClassCounts).slice(0, unMaximumReportedEntityClassCount);
	LogInfo("RootFilterEntityClasses %s", JSON.stringify(vecBusiestEntityClasses));
};

ReportBusiestEntityClasses();
```

The Entity reference lists methods and SDK availability. [Entity operations](entities-entity.md)

## `GetAllRecipients`

### `GetAllRecipients()`

Builds a point-in-time recipient record for connected human clients. To include bots, use `GetAllRecipients()` from the recipient filter module. [Recipient filters](filters-recipients.md)

| Field | Type | Meaning |
| --- | --- | --- |
| `RecipientIndexes` | number[] | Unique recipient entity indexes. |
| `RecipientPlayers` | object[] | Fresh native Player wrappers for indexes still connected while the result is built. |
| `RecipientCount` | number | Number of collected recipient indexes. |

Pass the record to message APIs that consume `RecipientIndexes`. This example requires `SayText2` support in the running server.

```js
const { GetAllRecipients } = require("filters");
const { SayText2 } = require("messages");

const SendConfigurationReloadMessage = () => {
	const Recipients = GetAllRecipients();
	if (Recipients.RecipientCount === 0) {
		return;
	}

	const Message = new SayText2("SourceJS configuration reloaded.", { Chat: true });
	if (!Message.SendUserMessage(Recipients)) {
		throw new Error("The configuration message could not be sent.");
	}
};

SendConfigurationReloadMessage();
```

The result is a plain JavaScript record. If you edit `RecipientIndexes`, `RecipientCount` and `RecipientPlayers` still describe the original scan. Use a `RecipientFilter` for coordinated changes through `AddRecipient()`, `RemoveRecipient()`, or `UpdateRecipients()`. [Recipient filters](filters-recipients.md)

## `GetAllWeapons`

### `GetAllWeapons()`

Scans non-free edicts and returns a new array of wrappers for entities with the `weapon_` class-name prefix. Each wrapper exposes the Entity fields and methods plus the two fields below. [Entity wrapper fields](#getallentities)

| Field | Type | Meaning |
| --- | --- | --- |
| `IsWeapon` | boolean | Whether the current class name starts with `weapon_`. |
| `Weapon` | string | Class name with the `weapon_` prefix removed. |

Group the current weapon entity indexes by weapon name and log each group.

```js
const { GetAllWeapons } = require("filters");
const { LogInfo } = require("loggers");

const ReportWeaponIndexesByName = () => {
	const mapWeaponIndexesByName = new Map();
	for (const Weapon of GetAllWeapons()) {
		let vecWeaponIndexes = mapWeaponIndexesByName.get(Weapon.Weapon);
		if (vecWeaponIndexes === undefined) {
			vecWeaponIndexes = [];
			mapWeaponIndexesByName.set(Weapon.Weapon, vecWeaponIndexes);
		}

		vecWeaponIndexes.push(Weapon.Index);
	}

	for (const vecWeaponNameEntry of mapWeaponIndexesByName) {
		const strWeaponName = vecWeaponNameEntry[0];
		const vecWeaponIndexes = vecWeaponNameEntry[1];
		LogInfo("RootFilterWeapon Name=%s Indexes=%s", strWeaponName, vecWeaponIndexes.join(", "));
	}
};

ReportWeaponIndexesByName();
```

The weapon iterator adds reusable class and tag predicates. The decorated weapon API adds game-specific operations. [Weapon filters](filters-weapons.md) | [Weapon entity API](weapons-entity.md)

## Errors and ownership

- `GetAllPlayers()` and `GetAllRecipients()` require `IPlayerInfoManager`, `IVEngineServer`, and current globals/edicts.
- `GetAllEntities()` requires `CGlobalVars` and `IVEngineServer` edicts.
- `GetAllWeapons()` requires `CGlobalVars` and `IVEngineServer` edicts.
- Missing engine interfaces cause the scan to throw. A successful scan with no matches returns an empty array or a recipient record with zero recipients.
- JavaScript owns the returned arrays, including `RecipientIndexes` and `RecipientPlayers`. Editing array membership affects only that result.
- `Address`, `Edict.Address`, and `BaseEntity.Address` are borrowed engine addresses represented as `bigint`. Never deallocate them or reuse them after the entity becomes invalid.
- For deferred work within the same map, capture a valid `HandleValue` during the scan and compare it with a fresh result before acting on an entity index. A value of `-1` means the handle is unavailable. Re-resolve player identities after disconnects and discard old results on map transitions.
