# `require("steam")`

> AI processing note: this page covers SDK-specific identity capabilities,
> `SteamID` construction, and the lifetime of attached native storage.

`steam` exposes player identity operations from the selected Source SDK.
SDKs that provide `CSteamID` also expose `SteamID`, which can hold a detached
value or refer to live native storage. Numeric 64-bit values use `bigint`.

The selected SDK determines which module exports and `SteamID.prototype`
methods are available. Check availability before using an optional method.

## Contents

- [Import](#import)
- [Availability](#availability)
- [Constants](#constants)
- [Player Identity](#player-identity)
- [`SteamID`](#steamid)
- [Construct And Parse IDs](#construct-and-parse-ids)
- [Read And Modify Fields](#read-and-modify-fields)
- [Attach To Native Memory](#attach-to-native-memory)
- [Compare And Copy](#compare-and-copy)
- [Classify The Current ID](#classify-the-current-id)
- [Create Anonymous IDs And Clear](#create-anonymous-ids-and-clear)
- [Errors And Lifecycle](#errors-and-lifecycle)
- [Related Modules](#related-modules)

## Import

The named import works across SDK branches. An omitted property becomes
`undefined` when destructured.

```js
const {
	AccountType,
	GetNetworkID,
	GetXUID,
	STEAM_BRANCH,
	STEAM_ID_SIZE,
	SteamID,
	Universe,
} = require("steam");
```

`STEAM_BRANCH` and `GetNetworkID` are available on every branch. The other
exports depend on the selected SDK capabilities.

## Availability

| Export | Availability | Purpose |
| --- | --- | --- |
| `STEAM_BRANCH` | Every supported SDK | Selected `hl2sdk` branch name. |
| [`GetNetworkID(nPlayerIndex)`](#getnetworkidnplayerindex) | Every supported SDK | Current engine network-ID string for a valid player. |
| [`GetXUID(nPlayerIndex)`](#getxuidnplayerindex) | SDK exposes a client XUID/SteamID engine method | Current exact XUID as `bigint`. |
| `STEAM_ID_SIZE` | SDK exposes `CSteamID` | Native structure size in bytes. |
| [`Universe`](#universe) | SDK exposes `CSteamID` | Selected SDK's Steam-universe constants. |
| [`AccountType`](#accounttype) | SDK exposes `CSteamID` | Selected SDK's account-type constants. |
| [`SteamID`](#steamid) | SDK exposes `CSteamID` | Detached or live-memory identity wrapper. |

The native initializer installs its helpers, `STEAM_ID_SIZE`, `Universe`,
and `AccountType` as own writable, enumerable, configurable data properties.
Both tables use the ordinary object prototype and install their entries
directly as own data properties, independently of inherited setters and
property attributes.

Inspect capabilities during initialization and enable the workflows that
the selected SDK supports.

```js
const {
	AccountType,
	GetNetworkID,
	GetXUID,
	STEAM_BRANCH,
	STEAM_ID_SIZE,
	SteamID,
	Universe,
} = require("steam");

function InspectSteamCapabilities() {
	return {
		HasAccountTypes: AccountType !== undefined,
		HasSteamID: typeof SteamID === "function",
		HasSteamIDSize: Number.isSafeInteger(STEAM_ID_SIZE) && (STEAM_ID_SIZE > 0),
		HasUniverses: Universe !== undefined,
		HasXUID: typeof GetXUID === "function",
		BranchName: STEAM_BRANCH,
	};
}

function ReadPlayerIdentity(nPlayerIndex) {
	if (!Number.isSafeInteger(nPlayerIndex) || (nPlayerIndex < 1)) {
		throw new TypeError("A positive player index is required.");
	}

	const PlayerIdentity = {
		BranchName: STEAM_BRANCH,
		NetworkID: GetNetworkID(nPlayerIndex),
	};

	if (typeof GetXUID === "function") {
		PlayerIdentity.XUID = GetXUID(nPlayerIndex);
	}

	return PlayerIdentity;
}

module.exports = {
	InspectSteamCapabilities,
	ReadPlayerIdentity,
};
```

The player identity result is a snapshot. Query again while the slot belongs
to the player whose current identity you need.

## Constants

Universe values and standard account types come from the selected SDK.
For account types missing from older headers, SourceJS uses the protocol
values below. Construction and validation still follow each SDK's rules.

### `Universe`

| Name | Value |
| --- | ---: |
| `Invalid` | `0` |
| `Public` | `1` |
| `Beta` | `2` |
| `Internal` | `3` |
| `Development` | `4` |
| `Maximum` | Selected SDK's `k_EUniverseMax` (exclusive bound). |

Use the exported `Maximum` as the exclusive bound. Its value depends on the
selected headers. For example, the L4D2 SDK defines it as `6`.

### `AccountType`

| Name | Value | Availability |
| --- | ---: | --- |
| `Invalid` | `0` | All `CSteamID` SDKs. |
| `Individual` | `1` | All `CSteamID` SDKs. |
| `Multiseat` | `2` | All `CSteamID` SDKs. |
| `GameServer` | `3` | All `CSteamID` SDKs. |
| `AnonymousGameServer` | `4` | All `CSteamID` SDKs. |
| `Pending` | `5` | All `CSteamID` SDKs. |
| `ContentServer` | `6` | All `CSteamID` SDKs. |
| `Clan` | `7` | All `CSteamID` SDKs. |
| `Chat` | `8` | All `CSteamID` SDKs. |
| `P2PSuperSeeder` | `9` | L4D2-family Steam headers. |
| `ConsoleUser` | `9` | BMS-family Steam headers. |
| `AnonymousUser` | `10` | All `CSteamID` SDKs. |

The named export for value `9` is branch-specific. L4D2 exposes
`P2PSuperSeeder`, and BMS exposes `ConsoleUser`.

## Player Identity

### `GetNetworkID(nPlayerIndex)`

Pass the integer index of a current player. The function returns the
engine's network-ID string, such as `"STEAM_1:1:12345"`. An invalid slot or
an unavailable network ID causes an exception.

### `GetXUID(nPlayerIndex)`

When exported, it accepts the same index and returns the player's XUID as
`bigint`. An invalid slot or an unavailable XUID causes an exception.

The capability example reads a slot supplied at call time.

## `SteamID`

SourceJS exposes the class when the native module supplies a positive,
safe-integer `STEAM_ID_SIZE`. It registers `"SteamID"` in the memory
object-type registry.

### Constructor Forms

```js
const {
	AccountType,
	SteamID,
	Universe,
} = require("steam");

function CreateSteamIDConstructorForms(SteamValue, unAccountID = 5, unAccountInstance = 1) {
	if ((typeof SteamID !== "function") || (Universe === undefined) || (AccountType === undefined)) {
		throw new Error("The selected SDK does not expose CSteamID.");
	}

	return {
		BlankSteamID: new SteamID(),
		FromValueSteamID: new SteamID(SteamValue),
		IndividualSteamID: new SteamID(unAccountID, Universe.Public, AccountType.Individual),
		InstancedSteamID: new SteamID(unAccountID, unAccountInstance, Universe.Public, AccountType.Individual),
	};
}

module.exports = { CreateSteamIDConstructorForms };
```

The zero-argument form creates a cleared, detached ID. The one-argument
form accepts these inputs.

- Another `SteamID`.
- An object whose `ConvertSteamIDToUInt64()` returns a `bigint`.
- An unsigned 64-bit Steam ID as `bigint`.
- An unsigned decimal string.
- A formatted Steam2 or Steam3 string accepted by the native binding.

The one-argument constructor reads the object's conversion method once
and calls it with the object as receiver. Getter and conversion failures
propagate. A successful conversion must return an unsigned 64-bit `bigint`.

Native unsigned parsing requires a complete numeric component and rejects
negatives, overflow, and embedded NUL characters.

Steam2 and Steam3 require a universe below the selected SDK's
`k_EUniverseMax` and an account ID that fits in 32 bits. Steam2 combines
its account component with an authentication server of `0` or `1`. Its
universe `0` maps to the public universe. Steam3 keeps universe `0` and
allows a 20-bit instance. The parser rejects out-of-range components.

The three-argument form calls `Set()`. The four-argument form calls `SetInstanced()`. Any other arity throws.

### Static Members

| Member | Result |
| --- | --- |
| `SteamID.TypeSize` | Same native byte count as `STEAM_ID_SIZE`. |
| `SteamID.Parse(strSteamIDText)` | Parses a decimal, Steam2, or Steam3 string into a new detached wrapper. |
| `SteamID.CreateFromValue(SteamValue)` | Returns an existing `SteamID` unchanged or constructs a new detached wrapper. |
| `SteamID.CreateFromAddress(unAddress, nAddressOffset = 0n)` | Creates a live non-owning view over a positive `bigint` address and an optional signed `bigint` byte offset. Also provides the registered-constructor factory used by `memory.MakeObject()`. |

### Live Fields And Properties

| Member | Access | Purpose |
| --- | --- | --- |
| `Address` | Read/write property | `0n` when detached, or a positive `bigint` address. |
| `Value` | Read/write field | The unsigned 64-bit `bigint` used for detached reads. |
| `AccountID` | Read/write property | Current 32-bit account ID. |
| `AccountInstance` | Read/write property | Current account instance. |
| [`AccountType`](#accounttype) | Read/write property | Current selected-SDK `AccountType` value. |
| [`Universe`](#universe) | Read/write property | Current selected-SDK `Universe` value. |
| `StaticAccountKey` | Read-only property | Current exact static account key as `bigint`. |

Field getters derive their values from `ConvertSteamIDToUInt64()`. A field
setter rebuilds the value and writes through immediately if the wrapper is
attached. The `Address` setter validates an address before replacing the
attachment. Assign `0n` to detach.

Use `SteamID.CreateFromAddress()` to resolve an offset and explicitly create
an attached wrapper.

Attachment borrows native storage. Reads and writes go to that storage
while attached. Detaching switches reads back to the existing `Value` field,
which starts cleared on a new address view. Use `CopySteamID()` to retain the
current live value as an independent wrapper.

Direct assignment to `Value` defers validation until a detached read. Use
`SetNativeValue()` to validate a new unsigned 64-bit value at assignment.
The caller must keep the storage alive and accessible for each operation.

### Value And Memory Methods

| Method | Result |
| --- | --- |
| `HasAddress()` | Whether the wrapper currently references a nonzero address. |
| `ReadAddressValue()` | Reads and normalizes the attached unsigned 64-bit value as `bigint`. |
| `WriteAddressValue(unSteamIDValue)` | Normalizes a `bigint` Steam ID value, writes it to the attached address, and returns this wrapper. |
| `SetNativeValue(unSteamIDValue)` | Normalizes a `bigint` Steam ID value, updates the attached storage or detached `Value`, and returns this wrapper. |
| `GetSteamIDFields()` | A new live view with enumerable read/write accessors for `AccountID`, `AccountInstance`, `AccountType`, and `Universe`. |
| `ConvertSteamIDToUInt64()` | Current exact value as `bigint`. |
| `ConvertSteamIDToSteamID2()` | Current Steam2 string when the selected SDK supplies the operation. |
| `ConvertSteamIDToSteamID3()` | Current Steam3 string. |
| `toString()` | Same current Steam3 string as `ConvertSteamIDToSteamID3()`. |

`ReadAddressValue()` and `WriteAddressValue()` require attachment. The
offset in `CreateFromAddress()` is a signed `bigint` byte count and must
resolve to a positive address. Steam3 formatting throws when the account
type has no Steam3 representation.

### Mutation Methods

| Method | Result |
| --- | --- |
| `Set(unAccountID, nUniverse, nAccountType)` | Replaces the value and returns this. |
| `SetInstanced(unAccountID, unAccountInstance, nUniverse, nAccountType)` | Replaces all fields and returns this. |
| `SetFull(unSteamIDIdentifier, nUniverse, nAccountType)` | Applies the selected SDK's full identifier setter and returns this. |
| `SetSteamIDFromUInt64(unSteamIDValue)` | Normalizes and replaces the value, then returns this wrapper. |
| `CreateBlankAnonymousLogon(nUniverse)` | Replaces the value with a blank anonymous logon and returns this. |
| `CreateBlankAnonymousUserAccount(nUniverse)` | Replaces the value with a blank anonymous user and returns this. |
| `Clear()` | Replaces the value with the native cleared ID and returns this. |
| `ClearIndividualInstance()` | Clears the individual instance and returns this when supported. |

Pass non-negative integers below the SDK's respective maximum for
`nUniverse` and `nAccountType`. `Invalid` (`0`) is accepted when constructing
an invalid ID. `Set()` and `SetInstanced()` take an unsigned 32-bit account
ID, and `SetInstanced()` limits the instance to `0..0xFFFFF`. `SetFull()`
takes a `bigint` identifier and applies the SDK's full setter. Invalid
fields throw before the write. Use `SetSteamIDFromUInt64()` for an exact
raw unsigned 64-bit `bigint`.

### Comparison And Copy Methods

| Method | Result |
| --- | --- |
| `AreEqual(SteamValue)` | Boolean exact 64-bit equality. |
| `Compare(SteamValue)` | `-1`, `0`, or `1` by unsigned 64-bit value. |
| `CopySteamID()` | New detached wrapper with the current value. |
| `CopySteamIDFrom(SteamValue)` | Copies into this wrapper and returns this. |
| `CopySteamIDTo(TargetSteamID)` | Copies into another real `SteamID` and returns that target. |

`AreEqual()`, `Compare()`, and `CopySteamIDFrom()` accept a `SteamID` instance
or an unsigned 64-bit `bigint`. `CopySteamID()` snapshots the current value
into a detached wrapper. `CopySteamIDFrom()` and `CopySteamIDTo()` write
through if the destination is attached.

### Classification Methods

Each available method returns a boolean for the current value. The module
exposes a method when the selected SDK provides the corresponding operation.

| Method | Question |
| --- | --- |
| `IsValid()` | Does the full ID pass the selected SDK's validity check? |
| `IsBlankAnonymousAccount()` | Is it a blank anonymous account? |
| `IsGameServerAccount()` | Is it any game-server account? |
| `IsPersistentGameServerAccount()` | Is it a persistent game server? |
| `IsAnonymousGameServerAccount()` | Is it an anonymous game server? |
| `IsContentServerAccount()` | Is it a content server? |
| `IsClanAccount()` | Is it a clan? |
| `IsChatAccount()` | Is it a chat account? |
| `IsLobby()` | Is it a lobby chat account? |
| `IsIndividualAccount()` | Is it an individual or selected-SDK console user? |
| `IsAnonymousUserAccount()` | Is it an anonymous user? |
| `IsAnonymousAccount()` | Is it any anonymous account? |
| `IsConsoleUserAccount()` | Is it the selected SDK's console-user type? |
| `HasNoIndividualInstance()` | Is an individual/console account missing its instance? |

## Construct And Parse IDs

The workflow uses `Parse()`, `CreateFromValue()`, and the one-, three-,
and four-argument constructor forms. It checks the required SDK exports
before use.

```js
const {
	AccountType,
	SteamID,
	Universe,
} = require("steam");

function ConstructSteamIDs(strSteamIDText, unAccountID = 5) {
	if ((typeof SteamID !== "function") || (Universe === undefined) || (AccountType === undefined)) {
		throw new Error("The selected SDK does not expose CSteamID.");
	}

	const ParsedSteamID = SteamID.Parse(strSteamIDText);
	const IndividualSteamID = new SteamID(unAccountID, Universe.Public, AccountType.Individual);
	const InstancedSteamID = new SteamID(unAccountID, 1, Universe.Public, AccountType.Individual);

	const unParsedSteamIDValue = ParsedSteamID.ConvertSteamIDToUInt64();
	const FromBigIntSteamID = new SteamID(unParsedSteamIDValue);
	const FromDecimalSteamID = new SteamID(unParsedSteamIDValue.toString());
	const CopiedByConstructorSteamID = new SteamID(ParsedSteamID);

	return {
		PreservedIdentity: SteamID.CreateFromValue(ParsedSteamID) === ParsedSteamID,
		CopiedByConstructorSteamID,
		FromDecimalSteamID,
		FromBigIntSteamID,
		IndividualSteamID,
		InstancedSteamID,
		ParsedSteamID,
	};
}

module.exports = { ConstructSteamIDs };
```

The constructor and `Parse()` create detached wrappers. With an existing
wrapper, `CreateFromValue()` returns that same object, including its
attachment if present. Format an ID with `ConvertSteamIDToSteamID3()`,
`toString()`, or the optional `ConvertSteamIDToSteamID2()`.

## Read And Modify Fields

`GetSteamIDFields()` returns an enumerable live view. Reads observe the
current value, and assignments update the wrapper or its attached storage.
The update example validates all four fields on a detached copy before
copying the result back to the original wrapper.

```js
const { SteamID } = require("steam");

function RequireSteamID(SteamIDInstance) {
	if ((typeof SteamID !== "function") || !(SteamIDInstance instanceof SteamID)) {
		throw new TypeError("A SteamID instance is required.");
	}

	return SteamIDInstance;
}

function GetSteamIDFields(SteamIDInstance) {
	const RequiredSteamID = RequireSteamID(SteamIDInstance);

	return RequiredSteamID.GetSteamIDFields();
}

function UpdateSteamIDFields(SteamIDInstance, FieldValues) {
	const RequiredSteamID = RequireSteamID(SteamIDInstance);
	const unAccountID = FieldValues.AccountID;
	const unAccountInstance = FieldValues.AccountInstance;
	const nAccountType = FieldValues.AccountType;
	const nUniverse = FieldValues.Universe;

	const UpdatedSteamID = RequiredSteamID.CopySteamID();
	const UpdatedFields = UpdatedSteamID.GetSteamIDFields();
	UpdatedFields.AccountID = unAccountID;
	UpdatedFields.AccountInstance = unAccountInstance;
	UpdatedFields.AccountType = nAccountType;
	UpdatedFields.Universe = nUniverse;

	RequiredSteamID.CopySteamIDFrom(UpdatedSteamID);

	return RequiredSteamID.GetSteamIDFields();
}

function BuildSteamIDVariants(unAccountID, unAccountInstance, unSteamIDIdentifier, nUniverse, nAccountType) {
	if (typeof SteamID !== "function") {
		throw new Error("The selected SDK does not expose CSteamID.");
	}

	const BasicSteamID = new SteamID();
	const InstancedSteamID = new SteamID();
	const FullSteamID = new SteamID();
	const RestoredSteamID = new SteamID();

	BasicSteamID.Set(unAccountID, nUniverse, nAccountType);
	InstancedSteamID.SetInstanced(unAccountID, unAccountInstance, nUniverse, nAccountType);
	FullSteamID.SetFull(unSteamIDIdentifier, nUniverse, nAccountType);
	RestoredSteamID.SetSteamIDFromUInt64(InstancedSteamID.ConvertSteamIDToUInt64());

	return {
		BasicSteamID,
		FullSteamID,
		InstancedSteamID,
		RestoredSteamID,
	};
}

module.exports = {
	BuildSteamIDVariants,
	GetSteamIDFields,
	UpdateSteamIDFields,
};
```

Each access observes the current value, including writes through the wrapper
or its attached storage. When several fields must describe one value, first
take a detached copy with `CopySteamID()` and read fields from that copy.

## Attach To Native Memory

`SteamID.CreateFromAddress()` borrows native storage. This example owns a
block of two object widths, attaches to the second slot, and initializes
it before reading. It returns a detached copy and checks release of the
owned block on every exit.

```js
const {
	Allocate,
	Deallocate,
} = require("memory");
const {
	STEAM_ID_SIZE,
	SteamID,
} = require("steam");

function CopySteamIDThroughMemory(SteamValue) {
	if ((typeof SteamID !== "function") || !Number.isSafeInteger(STEAM_ID_SIZE) || (STEAM_ID_SIZE < 1)) {
		throw new Error("The selected SDK does not expose CSteamID memory support.");
	}

	const unAllocationByteCount = STEAM_ID_SIZE * 2;
	if (!Number.isSafeInteger(unAllocationByteCount)) {
		throw new RangeError("The SteamID allocation size is not a safe integer.");
	}

	const unMemoryAddress = Allocate(unAllocationByteCount);
	if ((typeof unMemoryAddress !== "bigint") || (unMemoryAddress <= 0n)) {
		throw new Error("SteamID allocation did not return a positive bigint address.");
	}

	let bOperationFailed = false;
	let OperationError = undefined;

	try {
		const AttachedSteamID = SteamID.CreateFromAddress(unMemoryAddress, BigInt(STEAM_ID_SIZE));
		const SourceSteamID = SteamID.CreateFromValue(SteamValue);
		const ReplacementSteamID = SourceSteamID.CopySteamID();

		AttachedSteamID.WriteAddressValue(SourceSteamID.ConvertSteamIDToUInt64());

		ReplacementSteamID.AccountID += 2;
		AttachedSteamID.SetNativeValue(ReplacementSteamID.ConvertSteamIDToUInt64());

		const unReadSteamIDValue = AttachedSteamID.ReadAddressValue();
		const DetachedSteamID = AttachedSteamID.CopySteamID();

		return {
			HasAddressBeforeRelease: AttachedSteamID.HasAddress(),
			DetachedSteamID,
			ReadSteamIDValue: unReadSteamIDValue,
		};
	} catch (CaughtError) {
		bOperationFailed = true;
		OperationError = CaughtError;
		throw CaughtError;
	} finally {
		try {
			if (Deallocate(unMemoryAddress) !== true) {
				throw new Error("Deallocate() did not release the SteamID allocation.");
			}
		} catch (CleanupError) {
			const ReleaseError = bOperationFailed ? new AggregateError([OperationError, CleanupError], "SteamID operation and memory release failed.") : new Error("SteamID memory release failed.", { cause: CleanupError });
			ReleaseError.UnreleasedAddress = unMemoryAddress;
			throw ReleaseError;
		}
	}
}

module.exports = { CopySteamIDThroughMemory };
```

The returned copy and report values are independent of the released block.

If release fails, the thrown error carries `UnreleasedAddress` for owner
recovery. When work and cleanup both fail, `AggregateError` carries both
failures, including thrown primitive values. Verify the allocation's status
before any further cleanup.

## Compare And Copy

```js
const { SteamID } = require("steam");

function CompareAndCopySteamIDs(LeftSteamValue, RightSteamValue) {
	if (typeof SteamID !== "function") {
		throw new Error("The selected SDK does not expose CSteamID.");
	}

	const LeftSteamID = SteamID.CreateFromValue(LeftSteamValue);
	const RightSteamID = SteamID.CreateFromValue(RightSteamValue);
	const DetachedCopySteamID = LeftSteamID.CopySteamID();
	const CopyFromTargetSteamID = new SteamID();
	const CopyToTargetSteamID = new SteamID();

	const CopyFromResultSteamID = CopyFromTargetSteamID.CopySteamIDFrom(RightSteamID);
	const CopyToResultSteamID = LeftSteamID.CopySteamIDTo(CopyToTargetSteamID);

	return {
		CopyFromMatchesRight: CopyFromTargetSteamID.AreEqual(RightSteamID),
		CopyFromReturnsTarget: CopyFromResultSteamID === CopyFromTargetSteamID,
		CopyToMatchesLeft: CopyToTargetSteamID.AreEqual(LeftSteamID),
		CopyToReturnsTarget: CopyToResultSteamID === CopyToTargetSteamID,
		Equals: LeftSteamID.AreEqual(RightSteamID),
		CopyEquals: DetachedCopySteamID.AreEqual(LeftSteamID),
		Comparison: LeftSteamID.Compare(RightSteamID),
	};
}

module.exports = { CompareAndCopySteamIDs };
```

`CopySteamID()` captures the current value in a detached wrapper.
`CopySteamIDFrom()` and `CopySteamIDTo()` update their destination, writing
through if it is attached. For a stable comparison across several calls,
use detached inputs or keep the source values stable throughout.

## Classify The Current ID

The workflow reads each optional predicate once and calls available
functions with the current wrapper as receiver.

```js
const { SteamID } = require("steam");

const g_vecPredicateMethodNames = [
	"IsValid",
	"IsBlankAnonymousAccount",
	"IsGameServerAccount",
	"IsPersistentGameServerAccount",
	"IsAnonymousGameServerAccount",
	"IsContentServerAccount",
	"IsClanAccount",
	"IsChatAccount",
	"IsLobby",
	"IsIndividualAccount",
	"IsAnonymousUserAccount",
	"IsAnonymousAccount",
	"IsConsoleUserAccount",
	"HasNoIndividualInstance",
];

function ClassifySteamID(SteamValue) {
	if (typeof SteamID !== "function") {
		throw new Error("The selected SDK does not expose CSteamID.");
	}

	const SteamIDInstance = SteamID.CreateFromValue(SteamValue);
	const Classifications = {};

	for (const strMethodName of g_vecPredicateMethodNames) {
		const Classify = SteamIDInstance[strMethodName];
		if (typeof Classify === "function") {
			Classifications[strMethodName] = Reflect.apply(Classify, SteamIDInstance, []);
		}
	}

	return Classifications;
}

module.exports = { ClassifySteamID };
```

Each predicate reads the current wrapper. Pass a detached copy when the
classifications must describe one value from changing native storage.

## Create Anonymous IDs And Clear

```js
const {
	AccountType,
	SteamID,
	Universe,
} = require("steam");

function CreateAnonymousSteamIDs(nUniverseOverride) {
	if ((typeof SteamID !== "function") || (Universe === undefined) || (AccountType === undefined)) {
		throw new Error("The selected SDK does not expose CSteamID.");
	}

	const nSelectedUniverse = (nUniverseOverride === undefined) ? Universe.Public : nUniverseOverride;
	const AnonymousLogonSteamID = new SteamID();
	const AnonymousUserSteamID = new SteamID();
	const ClearedSteamID = new SteamID(1, nSelectedUniverse, AccountType.Individual);
	const IndividualSteamID = new SteamID(1, 1, nSelectedUniverse, AccountType.Individual);

	AnonymousLogonSteamID.CreateBlankAnonymousLogon(nSelectedUniverse);
	AnonymousUserSteamID.CreateBlankAnonymousUserAccount(nSelectedUniverse);
	ClearedSteamID.Clear();

	const SteamIDs = {
		AnonymousLogonSteamID,
		AnonymousUserSteamID,
		ClearedSteamID,
	};

	const ClearIndividualInstance = IndividualSteamID.ClearIndividualInstance;
	if (typeof ClearIndividualInstance === "function") {
		Reflect.apply(ClearIndividualInstance, IndividualSteamID, []);
		SteamIDs.IndividualWithoutInstanceSteamID = IndividualSteamID;
	}

	return SteamIDs;
}

module.exports = { CreateAnonymousSteamIDs };
```

Each returned wrapper is detached. `ClearedSteamID` holds the SDK's cleared
value. The result includes `IndividualWithoutInstanceSteamID` when the
selected SDK supplies `ClearIndividualInstance()`.

## Errors And Lifecycle

- Pass integer client indexes to `GetNetworkID()` and optional `GetXUID()`.
- Keep 64-bit values as `bigint` to preserve every bit.
- Check optional exports and prototype methods for the selected SDK.
- Attach only to live native storage for a `CSteamID` value, using a `bigint`
  address. Keep the owner alive until the wrapper is detached or discarded.
- Release memory through its owner. Detached wrappers hold a JavaScript
  value, and attached wrappers borrow native storage.

Parsing, normalization, player validation, and memory errors propagate as
JavaScript exceptions. A sequence of manual assignments can leave earlier
writes in place if a later setter throws. Use `SetInstanced()` to rebuild
all four fields in one native operation.

Native identity and `SteamID` callbacks translate C++ exceptions into
operation-specific JavaScript errors and preserve pending errors or
termination. If player-index conversion fails, the callback stops before
looking up the player in the engine.

## Related Modules

- [`memory`](memory.md) allocates owner blocks and registers custom object types.
- [`memory/helpers`](memory-helpers.md) performs `bigint` address arithmetic and typed memory access.
- [`players`](players.md) provides higher-level player identity and entity wrappers.
