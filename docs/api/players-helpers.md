# `require("players/helpers")`

> AI navigation: use the Representations table to identify the input type,
> then read its conversion section and the Lifecycle rules.

`players/helpers` converts between live player indexes, engine user IDs,
native player wrappers, edict and base-entity descriptors, handles, and
`bigint` entity addresses. It also queries current names, network identities,
connections, client ConVars, and languages.

Conversions resolve the current `IPlayerInfo` through the compiled SDK.
`GetPlayerIndex()` reads the index from the input shape alone.

The CommonJS entry returns the native module object. See
[`packages/sourcejs/players/helpers.js`](../../packages/sourcejs/players/helpers.js).

## Contents

- [Import](#import)
- [Representations](#representations)
- [Finding Players](#finding-players)
- [Native Player Wrappers](#native-player-wrappers)
- [Edicts](#edicts)
- [Base Entities](#base-entities)
- [Handles](#handles)
- [Addresses](#addresses)
- [Identity and Client Values](#identity-and-client-values)
- [Errors](#errors)
- [Lifecycle](#lifecycle)
- [Related Modules](#related-modules)

## Import

Import the required functions by name. `FindPlayerByName(strName)` returns
`{ PlayerIndex, Name }` for a match or `null` when the name cannot be resolved.

```js
const { GetIndexFromName, GetName } = require("players/helpers");

function FindPlayerByName(strName) {
	const nMaximumInt32Value = 2_147_483_647;

	if ((typeof strName !== "string") || (strName.length === 0) || strName.includes("\0")) {
		throw new TypeError("strName must be a non-empty NUL-free string.");
	}

	const nPlayerIndex = GetIndexFromName(strName);
	if (nPlayerIndex === -1) {
		return null;
	}

	if (!Number.isInteger(nPlayerIndex) || (nPlayerIndex <= 0) || (nPlayerIndex > nMaximumInt32Value)) {
		throw new Error("GetIndexFromName() returned an invalid player index.");
	}

	const strCurrentName = GetName(nPlayerIndex);
	if (typeof strCurrentName !== "string") {
		throw new Error(`GetName() returned an invalid name for player ${nPlayerIndex}.`);
	}

	return { PlayerIndex: nPlayerIndex, Name: strCurrentName };
}

module.exports = { FindPlayerByName };
```

The module exposes 37 named native functions.

## Representations

| Representation | JavaScript shape | Ownership |
| --- | --- | --- |
| player index | positive `Int32` `number` | One-based engine entity index. Search functions use `-1` when no current player matches. |
| user ID | signed `Int32` `number` | Connection-scoped engine user ID from `IPlayerInfo::GetUserID()`. |
| player info | native player object | A live `MakePlayerObject` wrapper with native properties/methods, not a numeric `IPlayerInfo*` and not the extended `players/entity` decoration. |
| edict | `{ Kind, Address, Index, ClassName }` | Borrowed descriptor with `Kind: "edict"` and a primitive `bigint` `Address` for the current `edict_t*`. |
| base entity | `{ Kind, Address, Index, ClassName }` or `null` | Borrowed descriptor with `Kind: "baseentity"` and a primitive `bigint` `Address` for the current `CBaseEntity*`; `null` when no base entity is available. |
| base handle | `{ Kind, Value, EntryIndex, SerialNumber, Valid }` or `null` | Decoded valid `CBaseHandle` with an unsigned 32-bit `number` in `Value`. `null` means no handle is available. |
| integer handle | `number` | Full unsigned 32-bit encoded handle, including its high bit, or `-1` when a live player has no valid handle. |
| address | `bigint` | Exact `CBaseEntity*` address, or `0n` when no base entity is available. It is never returned as a string or `number`. |

For base-entity input, pass the returned descriptor with its own
`Kind: "baseentity"` and `Address` properties, or a primitive `bigint`.
Address-only inputs require a primitive `bigint`.

Edict inputs resolve through an integer `Index` or a primitive `bigint`
address. An object's `Index` determines the edict lookup. Base-handle
inputs accept an encoded `Uint32` or the first defined `Handle`, `Value`,
or `IntHandle` property. The decoder and live handle lookup determine validity.

The representation conversions and `GetIndexFromUserID()` catch C++
exceptions and attempt to raise a JavaScript error. An exception thrown by
an input getter or descriptor trap propagates as the original value and
stops player lookup. Ordinary misses return the documented sentinels.

Use descriptors and addresses obtained from the engine. Descriptors and
wrappers borrow engine memory. Resolve them again before further use after
disconnect, deletion, or map transition.

## Finding Players

| Function | Result | Purpose |
| --- | --- | --- |
| `GetPlayerIndex(Value?)` | `number` | Read a signed 32-bit integer directly or from an object's `Index`. Missing or unrecognized values return `-1`. |
| `GetIndexFromUserID(nUserID)` | `number` | Find the connected player with an exact `Int32` user ID; non-`Int32` values also return `-1`. |
| `GetIndexFromName(strName)` | `number` | Find the first connected player with an exact non-empty name using ASCII case folding. |
| `GetIndexFromNetworkID(strNetworkID)` | `number` | Find the first connected player matching a non-empty network ID. When Steam support is present, Steam2, Steam3 and Steam64 forms are compared as equivalent identities. |
| `GetUserID(Player)` | `number` | Read the current user ID from a player or index. |
| `GetUserIDFromIndex(unPlayerIndex)` | `number` | Convert an explicit integer index to its current engine user ID. |
| `GetName(Player)` | `string` | Read the current name from a player or index. |
| `IsConnected(Player)` | `boolean` | Query current connection state for a resolvable player or index. |

Search functions return `-1` for no match. `GetIndexFromUserID()` returns
`-1` before provider lookup if the user ID fails its `Int32` check. Queries
that require a live player throw when they cannot resolve one.

Name and raw network-ID comparisons fold only ASCII `A`–`Z`.

`GetPlayerIndex()`, `GetUserID()`, `GetName()`, and `IsConnected()` propagate
an input `Index` getter's original exception before provider lookup.

The callbacks catch C++ exceptions and attempt to report JavaScript errors
while preserving existing exceptions or termination. Use `GetPlayerIndex()`
to read the input shape and `IsConnected()` to check current connection state.

`ResolvePlayerSearches(strName, strNetworkID, nExpectedUserID)` looks up the
name and verifies that the network ID and user ID identify the same connected
player. It returns the checked search results or `null` when the name is absent.

```js
const {
	GetIndexFromName,
	GetIndexFromNetworkID,
	GetIndexFromUserID,
	GetPlayerIndex,
	IsConnected,
	GetName,
	GetUserIDFromIndex,
	GetUserID,
} = require("players/helpers");

function ResolvePlayerSearches(strName, strNetworkID, nExpectedUserID) {
	const nMinimumInt32Value = -2_147_483_648;
	const nMaximumInt32Value = 2_147_483_647;

	if (
		(typeof strName !== "string") || (strName.length === 0) || strName.includes("\0")
		|| (typeof strNetworkID !== "string") || (strNetworkID.length === 0) || strNetworkID.includes("\0")
		|| !Number.isInteger(nExpectedUserID) || (nExpectedUserID < nMinimumInt32Value) || (nExpectedUserID > nMaximumInt32Value)
	) {
		throw new TypeError("strName and strNetworkID must be non-empty NUL-free strings; nExpectedUserID must be an Int32 number.");
	}

	const nPlayerIndex = GetIndexFromName(strName);
	if (nPlayerIndex === -1) {
		return null;
	}

	if (!Number.isInteger(nPlayerIndex) || (nPlayerIndex <= 0) || (nPlayerIndex > nMaximumInt32Value)) {
		throw new Error("GetIndexFromName() returned an invalid player index.");
	}

	const nUserID = GetUserID(nPlayerIndex);
	if (!Number.isInteger(nUserID) || (nUserID < nMinimumInt32Value) || (nUserID > nMaximumInt32Value) || (nUserID !== nExpectedUserID)) {
		throw new Error("The player user ID does not match the expected Int32 identity.");
	}

	const PlayerSearchResult = {
		NetworkIDIndex: GetIndexFromNetworkID(strNetworkID),
		UserIDIndex: GetIndexFromUserID(nExpectedUserID),
		Connected: IsConnected(nPlayerIndex),
		DirectUserID: GetUserIDFromIndex(nPlayerIndex),
		PlayerIndex: GetPlayerIndex(nPlayerIndex),
		Name: GetName(nPlayerIndex),
		UserID: nUserID,
	};
	if (
		(PlayerSearchResult.Connected !== true) || (typeof PlayerSearchResult.Name !== "string")
		|| (PlayerSearchResult.NetworkIDIndex !== nPlayerIndex) || (PlayerSearchResult.UserIDIndex !== nPlayerIndex)
		|| (PlayerSearchResult.PlayerIndex !== nPlayerIndex) || (PlayerSearchResult.DirectUserID !== nExpectedUserID)
	) {
		throw new Error(`Player search representations disagree for index ${nPlayerIndex}.`);
	}

	return PlayerSearchResult;
}

module.exports = { ResolvePlayerSearches };
```

## Native Player Wrappers

| Function | Result | Purpose |
| --- | --- | --- |
| `GetPlayerInformationFromIndex(unPlayerIndex)` | native player wrapper | Resolve a live player from an integer index. |
| `GetPlayerInformationFromUserID(nUserID)` | native player wrapper | Resolve a live player from an integer user ID. |
| `GetIndexFromPlayerInformation(PlayerInformation)` | `number` | Read the live wrapper's current index. |
| `GetUserIDFromPlayerInformation(PlayerInformation)` | `number` | Read the wrapper's current engine user ID. |

`MakePlayerObject()` creates the native `PlayerInformation` wrapper. The
`FromPlayerInformation` functions resolve the current player slot from a
positive `Int32` or from an object's `Index`. They read inherited `Index`
properties and propagate the original getter exception. Use the resolved
index with [`Player()`](players-entity.md) to add the JavaScript methods.

```js
const { Player } = require("players/entity");
const {
	GetIndexFromPlayerInformation,
	GetPlayerInformationFromIndex,
	GetPlayerInformationFromUserID,
	GetUserIDFromPlayerInformation,
} = require("players/helpers");

function RoundTripPlayerInformation(unPlayerIndex) {
	const nMinimumInt32Value = -2_147_483_648;
	const nMaximumInt32Value = 2_147_483_647;

	if (!Number.isInteger(unPlayerIndex) || (unPlayerIndex <= 0) || (unPlayerIndex > nMaximumInt32Value)) {
		throw new TypeError("unPlayerIndex must be a positive Int32 number.");
	}

	const PlayerInformation = GetPlayerInformationFromIndex(unPlayerIndex);
	const nUserID = GetUserIDFromPlayerInformation(PlayerInformation);
	if (!Number.isInteger(nUserID) || (nUserID < nMinimumInt32Value) || (nUserID > nMaximumInt32Value)) {
		throw new Error("The native player returned an invalid Int32 user ID.");
	}

	const PlayerByUserID = GetPlayerInformationFromUserID(nUserID);
	const nResolvedIndex = GetIndexFromPlayerInformation(PlayerByUserID);
	if (nResolvedIndex !== unPlayerIndex) {
		throw new Error(`Player-information round trip changed index ${unPlayerIndex}.`);
	}

	const DecoratedPlayer = Player(nResolvedIndex);
	const nDecoratedIndex = DecoratedPlayer.Index;
	if (nDecoratedIndex !== unPlayerIndex) {
		throw new Error(`Player() returned a different index for player ${unPlayerIndex}.`);
	}

	return { DecoratedPlayer, PlayerInformation, UserID: nUserID };
}

module.exports = { RoundTripPlayerInformation };
```

Each conversion can create a fresh wrapper for the same slot. Compare indexes
to check slot resolution and user IDs to check the engine connection identity.

## Edicts

| Function | Result | Purpose |
| --- | --- | --- |
| `GetEdictFromPlayerInformation(PlayerInformation)` | edict descriptor | Resolve the wrapper's current `edict_t`. |
| `GetEdictFromUserID(nUserID)` | edict descriptor | Resolve a connected user ID to its current `edict_t`. |
| `GetPlayerInformationFromEdict(Edict)` | native player wrapper | Resolve a returned edict descriptor, an `Int32` entity index, or a primitive `bigint` engine address to a live player. |
| `GetUserIDFromEdict(Edict)` | `number` | Resolve the current user ID through an edict. |

`RoundTripPlayerEdict(unPlayerIndex)` checks both edict lookups and verifies
the connection identity before returning `{ UserID, Address, ClassName, Index }`.

```js
const {
	GetEdictFromPlayerInformation,
	GetEdictFromUserID,
	GetPlayerInformationFromEdict,
	GetPlayerInformationFromIndex,
	GetUserIDFromEdict,
	GetUserIDFromPlayerInformation,
} = require("players/helpers");

function RoundTripPlayerEdict(unPlayerIndex) {
	const nMinimumInt32Value = -2_147_483_648;
	const nMaximumInt32Value = 2_147_483_647;
	const unMaximumAddress = 0xFFFF_FFFF_FFFF_FFFFn;

	if (!Number.isInteger(unPlayerIndex) || (unPlayerIndex <= 0) || (unPlayerIndex > nMaximumInt32Value)) {
		throw new TypeError("unPlayerIndex must be a positive Int32 number.");
	}

	function SnapshotEdict(EdictValue) {
		if ((EdictValue === null) || (typeof EdictValue !== "object") || Array.isArray(EdictValue)) {
			throw new Error("The live player did not return an edict descriptor.");
		}

		const strKind = EdictValue.Kind;
		const unAddress = EdictValue.Address;
		const nEdictIndex = EdictValue.Index;
		const strClassName = EdictValue.ClassName;
		if (
			(strKind !== "edict") || (typeof unAddress !== "bigint") || (unAddress <= 0n) || (unAddress > unMaximumAddress)
			|| (nEdictIndex !== unPlayerIndex) || (typeof strClassName !== "string")
		) {
			throw new Error(`Player ${unPlayerIndex} returned an invalid edict descriptor.`);
		}

		return { Kind: strKind, Address: unAddress, Index: nEdictIndex, ClassName: strClassName };
	}

	const PlayerInformation = GetPlayerInformationFromIndex(unPlayerIndex);
	const nUserID = GetUserIDFromPlayerInformation(PlayerInformation);
	if (!Number.isInteger(nUserID) || (nUserID < nMinimumInt32Value) || (nUserID > nMaximumInt32Value)) {
		throw new Error("The native player returned an invalid Int32 user ID.");
	}

	const Edict = SnapshotEdict(GetEdictFromPlayerInformation(PlayerInformation));
	const EdictByUserID = SnapshotEdict(GetEdictFromUserID(nUserID));
	if (EdictByUserID.Address !== Edict.Address) {
		throw new Error(`The edict address changed between conversions for player ${unPlayerIndex}.`);
	}

	const SamePlayer = GetPlayerInformationFromEdict(EdictByUserID);
	const nSamePlayerIndex = SamePlayer.Index;
	const nRoundTripUserID = GetUserIDFromEdict(Edict);
	if ((nSamePlayerIndex !== unPlayerIndex) || (nRoundTripUserID !== nUserID)) {
		throw new Error(`The edict round trip changed identity for player ${unPlayerIndex}.`);
	}

	return { UserID: nRoundTripUserID, Address: Edict.Address, ClassName: Edict.ClassName, Index: nSamePlayerIndex };
}

module.exports = { RoundTripPlayerEdict };
```

## Base Entities

| Function | Result | Purpose |
| --- | --- | --- |
| `GetBaseEntityFromPlayerInformation(PlayerInformation)` | base-entity descriptor or `null` | Resolve the wrapper's current `CBaseEntity`. |
| `GetBaseEntityFromUserID(nUserID)` | base-entity descriptor or `null` | Resolve a connected user ID to its current `CBaseEntity`. |
| `GetPlayerInformationFromBaseEntity(BaseEntity)` | native player wrapper | Resolve a descriptor or primitive `bigint` `CBaseEntity*` address to a live player. |
| `GetUserIDFromBaseEntity(BaseEntity)` | `number` | Resolve the current user ID through a base entity. |

`RoundTripPlayerBaseEntity(unPlayerIndex)` checks both base-entity lookups.
It returns `{ UserID, Address, Index }` after verifying identity, or `null`
when either lookup lacks a descriptor.

```js
const {
	GetBaseEntityFromPlayerInformation,
	GetBaseEntityFromUserID,
	GetPlayerInformationFromBaseEntity,
	GetPlayerInformationFromIndex,
	GetUserIDFromBaseEntity,
	GetUserIDFromPlayerInformation,
} = require("players/helpers");

function RoundTripPlayerBaseEntity(unPlayerIndex) {
	const nMinimumInt32Value = -2_147_483_648;
	const nMaximumInt32Value = 2_147_483_647;
	const unMaximumAddress = 0xFFFF_FFFF_FFFF_FFFFn;

	if (!Number.isInteger(unPlayerIndex) || (unPlayerIndex <= 0) || (unPlayerIndex > nMaximumInt32Value)) {
		throw new TypeError("unPlayerIndex must be a positive Int32 number.");
	}

	function SnapshotBaseEntity(BaseEntityValue) {
		if (BaseEntityValue === null) {
			return null;
		}

		if ((typeof BaseEntityValue !== "object") || Array.isArray(BaseEntityValue)) {
			throw new Error("The player did not return a base-entity descriptor or null.");
		}

		const strKind = BaseEntityValue.Kind;
		const unAddress = BaseEntityValue.Address;
		const nBaseEntityIndex = BaseEntityValue.Index;
		const strClassName = BaseEntityValue.ClassName;
		if (
			(strKind !== "baseentity") || (typeof unAddress !== "bigint") || (unAddress <= 0n) || (unAddress > unMaximumAddress)
			|| (nBaseEntityIndex !== unPlayerIndex) || (typeof strClassName !== "string")
		) {
			throw new Error(`Player ${unPlayerIndex} returned an invalid base-entity descriptor.`);
		}

		return { Kind: strKind, Address: unAddress, Index: nBaseEntityIndex, ClassName: strClassName };
	}

	const PlayerInformation = GetPlayerInformationFromIndex(unPlayerIndex);
	const nUserID = GetUserIDFromPlayerInformation(PlayerInformation);
	if (!Number.isInteger(nUserID) || (nUserID < nMinimumInt32Value) || (nUserID > nMaximumInt32Value)) {
		throw new Error("The native player returned an invalid Int32 user ID.");
	}

	const BaseEntity = SnapshotBaseEntity(GetBaseEntityFromPlayerInformation(PlayerInformation));
	if (BaseEntity === null) {
		return null;
	}

	const BaseEntityByUserID = SnapshotBaseEntity(GetBaseEntityFromUserID(nUserID));
	if (BaseEntityByUserID === null) {
		return null;
	}

	if (BaseEntityByUserID.Address !== BaseEntity.Address) {
		throw new Error(`The base-entity address changed between conversions for player ${unPlayerIndex}.`);
	}

	const SamePlayer = GetPlayerInformationFromBaseEntity(BaseEntityByUserID);
	const nSamePlayerIndex = SamePlayer.Index;
	const nRoundTripUserID = GetUserIDFromBaseEntity(BaseEntity);
	if ((nSamePlayerIndex !== unPlayerIndex) || (nRoundTripUserID !== nUserID)) {
		throw new Error(`The base-entity round trip changed identity for player ${unPlayerIndex}.`);
	}

	return { UserID: nRoundTripUserID, Address: BaseEntity.Address, Index: nSamePlayerIndex };
}

module.exports = { RoundTripPlayerBaseEntity };
```

## Handles

| Function | Result | Purpose |
| --- | --- | --- |
| `GetBaseHandleFromPlayerInformation(PlayerInformation)` | base-handle descriptor or `null` | Read the wrapper's current `CBaseHandle`. |
| `GetBaseHandleFromUserID(nUserID)` | base-handle descriptor or `null` | Resolve a connected user ID to a base handle. |
| `GetIntegerHandleFromPlayerInformation(PlayerInformation)` | `number` | Read the full unsigned `CBaseHandle::ToInt()` encoding from the wrapper, or `-1` when unavailable. |
| `GetIntegerHandleFromUserID(nUserID)` | `number` | Resolve a user ID to an unsigned encoded handle, or `-1` when unavailable. |
| `GetPlayerInformationFromBaseHandle(BaseHandle)` | native player wrapper | Resolve a valid base-handle descriptor/value to a live player. |
| `GetPlayerInformationFromIntegerHandle(unIntegerHandle)` | native player wrapper | Resolve an encoded handle to a live player. |
| `GetUserIDFromBaseHandle(BaseHandle)` | `number` | Resolve the current user ID through a base handle. |
| `GetUserIDFromIntegerHandle(unIntegerHandle)` | `number` | Resolve the current user ID through an encoded handle. |

`RoundTripPlayerHandles(unPlayerIndex)` checks both handle encodings and
returns the resolved indexes, user IDs, and serial number. A missing
descriptor or a `-1` integer handle produces `null`.

```js
const {
	GetBaseHandleFromPlayerInformation,
	GetBaseHandleFromUserID,
	GetIntegerHandleFromPlayerInformation,
	GetIntegerHandleFromUserID,
	GetPlayerInformationFromBaseHandle,
	GetPlayerInformationFromIndex,
	GetPlayerInformationFromIntegerHandle,
	GetUserIDFromBaseHandle,
	GetUserIDFromIntegerHandle,
	GetUserIDFromPlayerInformation,
} = require("players/helpers");

function RoundTripPlayerHandles(unPlayerIndex) {
	const nMinimumInt32Value = -2_147_483_648;
	const nMaximumInt32Value = 2_147_483_647;
	const unInvalidHandle = 0xFFFF_FFFF;

	if (!Number.isInteger(unPlayerIndex) || (unPlayerIndex <= 0) || (unPlayerIndex > nMaximumInt32Value)) {
		throw new TypeError("unPlayerIndex must be a positive Int32 number.");
	}

	function SnapshotBaseHandle(BaseHandleValue) {
		if (BaseHandleValue === null) {
			return null;
		}

		if ((typeof BaseHandleValue !== "object") || Array.isArray(BaseHandleValue)) {
			throw new Error("The player did not return a base-handle descriptor or null.");
		}

		const strKind = BaseHandleValue.Kind;
		const unEncodedHandle = BaseHandleValue.Value;
		const nEntryIndex = BaseHandleValue.EntryIndex;
		const nSerialNumber = BaseHandleValue.SerialNumber;
		const bValid = BaseHandleValue.Valid;
		if (
			(strKind !== "basehandle") || (bValid !== true)
			|| !Number.isInteger(unEncodedHandle) || (unEncodedHandle <= 0) || (unEncodedHandle >= unInvalidHandle)
			|| (nEntryIndex !== unPlayerIndex)
			|| !Number.isInteger(nSerialNumber) || (nSerialNumber < 0) || (nSerialNumber > nMaximumInt32Value)
		) {
			throw new Error(`Player ${unPlayerIndex} returned an invalid base-handle descriptor.`);
		}

		return { Kind: strKind, Value: unEncodedHandle, EntryIndex: nEntryIndex, SerialNumber: nSerialNumber, Valid: bValid };
	}

	const PlayerInformation = GetPlayerInformationFromIndex(unPlayerIndex);
	const nUserID = GetUserIDFromPlayerInformation(PlayerInformation);
	if (!Number.isInteger(nUserID) || (nUserID < nMinimumInt32Value) || (nUserID > nMaximumInt32Value)) {
		throw new Error("The native player returned an invalid Int32 user ID.");
	}

	const BaseHandle = SnapshotBaseHandle(GetBaseHandleFromPlayerInformation(PlayerInformation));
	if (BaseHandle === null) {
		return null;
	}

	const BaseHandleByUserID = SnapshotBaseHandle(GetBaseHandleFromUserID(nUserID));
	if (BaseHandleByUserID === null) {
		return null;
	}

	const nIntegerHandle = GetIntegerHandleFromPlayerInformation(PlayerInformation);
	if (nIntegerHandle === -1) {
		return null;
	}

	const nIntegerHandleByUserID = GetIntegerHandleFromUserID(nUserID);
	if (nIntegerHandleByUserID === -1) {
		return null;
	}

	if (
		!Number.isInteger(nIntegerHandle) || (nIntegerHandle <= 0) || (nIntegerHandle >= unInvalidHandle)
		|| (nIntegerHandleByUserID !== nIntegerHandle) || (BaseHandle.Value !== nIntegerHandle) || (BaseHandleByUserID.Value !== nIntegerHandle)
		|| (BaseHandleByUserID.SerialNumber !== BaseHandle.SerialNumber)
	) {
		throw new Error(`The handle changed between conversions for player ${unPlayerIndex}.`);
	}

	const HandleRoundTrip = {
		BaseHandleUserID: GetUserIDFromBaseHandle(BaseHandle),
		BaseHandleIndex: GetPlayerInformationFromBaseHandle(BaseHandleByUserID).Index,
		IntegerHandleIndex: GetPlayerInformationFromIntegerHandle(nIntegerHandleByUserID).Index,
		EntryIndex: BaseHandle.EntryIndex,
		IntegerHandle: nIntegerHandle,
		IntegerHandleUserID: GetUserIDFromIntegerHandle(nIntegerHandle),
		SerialNumber: BaseHandle.SerialNumber,
	};
	if (
		(HandleRoundTrip.BaseHandleUserID !== nUserID) || (HandleRoundTrip.BaseHandleIndex !== unPlayerIndex)
		|| (HandleRoundTrip.IntegerHandleIndex !== unPlayerIndex) || (HandleRoundTrip.IntegerHandleUserID !== nUserID)
	) {
		throw new Error(`The handle round trip changed identity for player ${unPlayerIndex}.`);
	}

	return HandleRoundTrip;
}

module.exports = { RoundTripPlayerHandles };
```

## Addresses

| Function | Result | Purpose |
| --- | --- | --- |
| `GetAddressFromPlayerInformation(PlayerInformation)` | `bigint` | Return the exact current `CBaseEntity*` address, or `0n` when unavailable. |
| `GetAddressFromUserID(nUserID)` | `bigint` | Resolve a user ID to its exact current `CBaseEntity*` address, or `0n` when unavailable. |
| `GetPlayerInformationFromAddress(unAddress)` | native player wrapper | Resolve a primitive `bigint` `CBaseEntity*` address to a live player. |
| `GetUserIDFromAddress(unAddress)` | `number` | Resolve the current user ID through a primitive `bigint` `CBaseEntity*` address. |

Pass a nonzero primitive `bigint` that fits the current target's
`std::uintptr_t`. An address lookup produces `0n` when the address is
unavailable. The example verifies the unsigned 64-bit output range and
returns `{ UserID, Address, Index }` after resolving the same live player in
both directions, or `null` on `0n`.

```js
const {
	GetPlayerInformationFromIndex,
	GetPlayerInformationFromAddress,
	GetAddressFromPlayerInformation,
	GetAddressFromUserID,
	GetUserIDFromPlayerInformation,
	GetUserIDFromAddress,
} = require("players/helpers");

function RoundTripPlayerAddress(unPlayerIndex) {
	const nMinimumInt32Value = -2_147_483_648;
	const nMaximumInt32Value = 2_147_483_647;
	const unMaximumAddress = 0xFFFF_FFFF_FFFF_FFFFn;

	if (!Number.isInteger(unPlayerIndex) || (unPlayerIndex <= 0) || (unPlayerIndex > nMaximumInt32Value)) {
		throw new TypeError("unPlayerIndex must be a positive Int32 number.");
	}

	const PlayerInformation = GetPlayerInformationFromIndex(unPlayerIndex);
	const nUserID = GetUserIDFromPlayerInformation(PlayerInformation);
	if (!Number.isInteger(nUserID) || (nUserID < nMinimumInt32Value) || (nUserID > nMaximumInt32Value)) {
		throw new Error("The native player returned an invalid Int32 user ID.");
	}

	const unAddress = GetAddressFromPlayerInformation(PlayerInformation);
	if (unAddress === 0n) {
		return null;
	}

	if ((typeof unAddress !== "bigint") || (unAddress <= 0n) || (unAddress > unMaximumAddress)) {
		throw new Error(`Player ${unPlayerIndex} did not return a nonzero unsigned bigint address.`);
	}

	const unAddressByUserID = GetAddressFromUserID(nUserID);
	if (unAddressByUserID === 0n) {
		return null;
	}

	if (unAddressByUserID !== unAddress) {
		throw new Error("The player base-entity address changed between conversions.");
	}

	const SamePlayer = GetPlayerInformationFromAddress(unAddress);
	const nSamePlayerIndex = SamePlayer.Index;
	const nRoundTripUserID = GetUserIDFromAddress(unAddress);
	if ((nSamePlayerIndex !== unPlayerIndex) || (nRoundTripUserID !== nUserID)) {
		throw new Error(`The address round trip changed identity for player ${unPlayerIndex}.`);
	}

	return { UserID: nRoundTripUserID, Address: unAddress, Index: nSamePlayerIndex };
}

module.exports = { RoundTripPlayerAddress };
```

## Identity and Client Values

| Function | Result | Purpose |
| --- | --- | --- |
| `GetNetworkID(Player)` | `string` | Read the current `IPlayerInfo` network identity from a player or index. |
| `GetNetworkIDFromIndex(unPlayerIndex)` | `string` | Read the current network identity for an index. |
| `GetNetworkAddress(Player)` | `string` | Read `INetChannelInfo::GetAddress()` for a connected human player or index. |
| `GetClientCVarValue(Player, strCVarName)` | `string` | Read a client ConVar with a non-empty string name through `IVEngineServer` for a connected human player or index. |
| `GetClientLanguage(Player)` | `string` | Read `cl_language` for a connected human player or index. |

Network-address and client ConVar queries require a connected human. They
throw if a required provider or network channel is unavailable. The binding
converts null SDK strings to empty strings.

These queries propagate the original `Index` getter exception before live
lookup. `GetClientCVarValue()` validates `strCVarName` first. The callbacks
attempt to report native C++ failures as JavaScript errors and preserve
existing exceptions or termination.

`InspectHumanClient(unPlayerIndex, strClientConVarName = "rate")` reads the
network identity, address, language, and requested client ConVar. It returns
`null` when the resolved player is disconnected or a fake client.

```js
const {
	GetClientCVarValue,
	GetClientLanguage,
	GetNetworkAddress,
	GetNetworkIDFromIndex,
	GetNetworkID,
	GetPlayerInformationFromIndex,
} = require("players/helpers");

function InspectHumanClient(unPlayerIndex, strClientConVarName = "rate") {
	const nMaximumInt32Value = 2_147_483_647;

	if (
		!Number.isInteger(unPlayerIndex) || (unPlayerIndex <= 0) || (unPlayerIndex > nMaximumInt32Value)
		|| (typeof strClientConVarName !== "string") || (strClientConVarName.length === 0) || strClientConVarName.includes("\0")
	) {
		throw new TypeError("unPlayerIndex must be a positive Int32 number; strClientConVarName must be a non-empty NUL-free string.");
	}

	const PlayerInformation = GetPlayerInformationFromIndex(unPlayerIndex);
	const bConnected = PlayerInformation.Connected;
	if (typeof bConnected !== "boolean") {
		throw new Error("Connected must be a boolean property.");
	}

	if (!bConnected) {
		return null;
	}

	const bFakeClient = PlayerInformation.FakeClient;
	if (typeof bFakeClient !== "boolean") {
		throw new Error("FakeClient must be a boolean property.");
	}

	if (bFakeClient) {
		return null;
	}

	const strNetworkID = GetNetworkID(PlayerInformation);
	if (typeof strNetworkID !== "string") {
		throw new Error("GetNetworkID() did not return a string.");
	}

	const ClientValues = {
		Address: GetNetworkAddress(PlayerInformation),
		ClientConVarName: strClientConVarName,
		ClientConVarValue: GetClientCVarValue(PlayerInformation, strClientConVarName),
		ClientLanguage: GetClientLanguage(PlayerInformation),
		NetworkID: strNetworkID,
		SameNetworkID: GetNetworkIDFromIndex(unPlayerIndex),
	};
	if (!Object.values(ClientValues).every((strValue) => typeof strValue === "string") || (ClientValues.SameNetworkID !== strNetworkID)) {
		throw new Error(`Player ${unPlayerIndex} returned invalid identity or client values.`);
	}

	return ClientValues;
}

module.exports = { InspectHumanClient };
```

## Errors

- The name, network-ID, and user-ID searches return `-1` when no connected
  player matches. Missing arguments throw. The string searches require
  nonempty strings and compare full values. A supplied non-`Int32` user ID
  returns `-1`.
- `GetPlayerIndex()` reads the input shape and returns `-1` when called
  without a value. Use a conversion to resolve a current player slot.
- Representation conversions require a resolvable player index. An invalid
  input preserves any original exception from input resolution or attempts
  to raise a JavaScript error. The native callback catches C++ exceptions.
- Check unavailable results before calling the reverse conversion. They are
  `null` for a base entity or base handle, `-1` for an integer handle, and
  `0n` for a base-entity address.
- Network-address, client ConVar, and language queries require a connected
  human and `IVEngineServer`. The address query also requires live
  `INetChannelInfo`.
- Pass a current `CBaseEntity*` address obtained from the engine to
  `GetPlayerInformationFromAddress()`.

## Lifecycle

Descriptors, handles, and addresses borrow the current entity. Resolve them
again after disconnect, entity deletion, or map transition.

Use the native wrapper while its slot still belongs to the same connection.
Create a decorated [`Player`](players-entity.md) from the current index when
you need the JavaScript methods.

Call the exported helpers on the game thread after SDK initialization. Each
call reads live state. Even matching identifiers can become stale if a
callback disconnects the player or the engine reuses the slot.

The examples capture descriptor fields and reverse-lookup indexes once.
They validate caller strings for embedded NUL, throw on disagreement, and
preserve thrown values from queries and property reads. `InspectHumanClient()`
uses the native wrapper's `Connected` and `FakeClient` properties.

## Related Modules

- [`players/entity`](players-entity.md) creates the extended decorated `Player` wrapper.
- [`players`](players.md) exposes current rosters and standalone player operations.
- [`entities/helpers`](entities-helpers.md) converts general entity representations.
- [`memory/manager`](memory-manager.md) resolves native symbols and signatures.
- [`netchannel`](netchannel.md) documents live `INetChannelInfo` and channel wrappers.
