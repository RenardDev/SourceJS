# `require("entities/outputs")`

> AI navigation: start with the selected SDK profile and function resolution, then check the callback argument and lifetime contracts before installing a hook.

The module loads the selected Source 1 ABI profile from
`SOURCE_DATA_ROOT/entityoutputs`, packaged under
`addons/sourcejs/data/sourcejs/entityoutputs`. It resolves
`CBaseEntityOutput::FireOutput` through `memory/manager`, creates the shared
hook on demand, and decodes each invocation into Entity and Variant values.
[Package](../../packages/sourcejs/entities/outputs.js) · [Native hook manager](../../src/sourcejs/MemoryHookManager.cpp)

Use `listeners.RegisterEntityOutputListener` to observe map outputs. Use
`entities/outputs` for ABI details and direct access to the output hook.

Install and remove hooks on the game thread. Decode Entity and Variant values
against the live engine world, and keep borrowed invocation addresses within
their callback. Export hook cleanup under the case-sensitive `Unload` key.

## Table of contents

- [Import and capabilities](#import-and-capabilities)
- [Profiles and cache](#profiles-and-cache)
- [Profile records](#profile-records)
- [Function resolution](#function-resolution)
- [ABI arguments](#abi-arguments)
- [Decoded output context](#decoded-output-context)
- [Hook lifecycle](#hook-lifecycle)
- [Practical workflows](#practical-workflows)
- [Errors and lifetime](#errors-and-lifetime)
- [Related modules](#related-modules)

## Import and capabilities

Import the whole module to list its 15 exported functions and check whether
the active SDK's profile file is available. Use named imports for individual
operations.

```js
const EntityOutputs = require("entities/outputs");
const { LogInfo } = require("loggers");

function ReportEntityOutputCapabilities() {
	LogInfo("ReportEntityOutputCapabilities Result=%j", {
		HasCurrentProfile: EntityOutputs.HasEntityOutputData(),
		ExportNames: Object.keys(EntityOutputs).sort(),
		SupportedSDKBranches: EntityOutputs.GetSupportedEntityOutputSDKBranches(),
	});
}

ReportEntityOutputCapabilities();
```

| Export | Result |
| --- | --- |
| [`GetSupportedEntityOutputSDKBranches()`](#getsupportedentityoutputsdkbranches) | New array of SDK branch names from the profile index. |
| [`HasEntityOutputData(strSDKBranch = GetActiveSDKBranch())`](#hasentityoutputdatastrsdkbranch--getactivesdkbranch) | Trims and lowercases a non-empty branch name, then returns whether the branch is indexed and its profile file exists. Throws `TypeError` for a non-string or blank branch name. |
| [`GetEntityOutputDataFilePath(strSDKBranch = GetActiveSDKBranch())`](#getentityoutputdatafilepathstrsdkbranch--getactivesdkbranch) | Absolute Source filesystem path for the indexed profile. Use `HasEntityOutputData()` to check file availability. |
| [`LoadEntityOutputData(strSDKBranch = GetActiveSDKBranch())`](#loadentityoutputdatastrsdkbranch--getactivesdkbranch) | Loads and parses the profile on a cache miss, then returns that profile's shared cached record object. |
| [`ClearEntityOutputDataCache()`](#clearentityoutputdatacache) | Clears the index and profile caches and returns `true`. |
| [`ParseEntityOutputINI(strEntityOutputINIText)`](#parseentityoutputinistrentityoutputinitext) | Strictly parses one profile without caching it. |
| [`GetEntityFireOutputData(strSDKBranch = GetActiveSDKBranch())`](#getentityfireoutputdatastrsdkbranch--getactivesdkbranch) | Returns the selected profile's cached `Functions.FireOutput` descriptor object; throws if that descriptor is absent. |
| [`GetEntityFireOutputIdentifier(strSDKBranch = GetActiveSDKBranch())`](#getentityfireoutputidentifierstrsdkbranch--getactivesdkbranch) | Returns the selected profile's active-platform binary identifier string (symbol or byte signature); throws if the profile has no non-empty identifier for that platform. |
| [`GetEntityFireOutputArguments(strSDKBranch = GetActiveSDKBranch())`](#abi-arguments) | New array of raw hook argument types. It starts with `"address"` for C++ `this`, followed by the selected profile's types for the active ABI. Windows x64 requires `ArgumentsWindowsX64`. |
| [`GetEntityFireOutputAddress(strSDKBranch = GetActiveSDKBranch())`](#getentityfireoutputaddressstrsdkbranch--getactivesdkbranch) | Returns the resolved nonzero function address as `bigint`; throws `ReferenceError` if the profile identifier cannot be resolved. |
| [`GetEntityFireOutputHookOptions(strSDKBranch = GetActiveSDKBranch(), HookOverrides = {})`](#getentityfireoutputhookoptionsstrsdkbranch--getactivesdkbranch-hookoverrides--) | New options record for `memory/hooks.CreateFunctionHook()`. The function resolves `Address`, `Arguments`, and `Convention`, sets `ReturnType` to `"void"`, then applies `HookOverrides`. |
| [`NormalizeEntityFireOutputArguments(vecFireOutputArgumentValues, unStackAddress = undefined)`](#normalizeentityfireoutputargumentsvecfireoutputargumentvalues-unstackaddress--undefined) | New five-value array. Windows x86 also accepts nine raw values with the pre-hook's nonzero `bigint` `StackAddress` in the valid x86 range. Invalid input type throws `TypeError` and invalid length throws `RangeError`. |
| [`GetEntityFireOutputContext(HookPayload)`](#getentityfireoutputcontexthookpayload) | Requires `HookPayload.Arguments`, normalizes it, and returns that array plus four non-negative `bigint` addresses, finite `Delay`, nullable `OutputName`, nullable Variant `Value`, and nullable `Activator`/`Caller` entity wrappers. |
| [`CreateEntityFireOutputHook(HookCallback = undefined, strSDKBranch = undefined, bRollbackNewHookOnFailure = false)`](#createentityfireoutputhookhookcallback--undefined-strsdkbranch--undefined-brollbacknewhookonfailure--false) | Shared hook. The branch is used when initializing it. A supplied function is registered with `.Pre()`. The rollback option attempts removal after failed registration only for a native record created by the call. |
| [`RemoveEntityFireOutputHook()`](#removeentityfireoutputhook) | `false` when there is no active hook. Otherwise returns the boolean from `Remove()` and clears the shared reference on success. Exceptions from `Remove()` propagate. |

The profile APIs default to `GetGlobalVariables().SDKBranch` when the branch
argument is omitted. An explicit branch selects profile data. The shared
hook reads the branch only when initializing.

The shipped index covers `blade`, `bms`, `csgo`, `css`, `dods`, `gmod`,
`hl2dm`, `l4d2`, `orangebox`, `sdk2013`, and `tf2`. Check
`HasEntityOutputData(strSDKBranch)` for runtime availability. Operations that
require a profile throw when the branch is unsupported.

## Profiles and cache

### `GetSupportedEntityOutputSDKBranches()`

Loads the profile index on the first read and returns a fresh array of its
`Profiles` keys. These keys are SDK branch names.

### `HasEntityOutputData(strSDKBranch = GetActiveSDKBranch())`

Trims and lowercases the branch string. Returns `true` when the branch is
indexed and its mapped INI exists, or `false` for an unknown branch or missing
file. A malformed branch name or index can throw.

### `GetEntityOutputDataFilePath(strSDKBranch = GetActiveSDKBranch())`

Joins `SOURCE_DATA_ROOT/entityoutputs` and the mapped INI filename. Slash
normalization preserves a leading UNC pair such as `//server/share`. Use a
trusted packaged index and check file existence separately. An invalid or blank
branch throws `TypeError`, an unsupported branch throws `RangeError`, and an
invalid or empty filename throws `Error`.

### `LoadEntityOutputData(strSDKBranch = GetActiveSDKBranch())`

On a cache miss, checks that the mapped INI exists, reads it, and caches the
parsed record by profile name. The `css`, `dods`, `hl2dm`, `orangebox`,
`sdk2013`, and `tf2` branches share the `orangebox` profile and receive the
same cached object.

The returned record and nested values belong to the plugin context's mutable
cache. Later lookups in that context see local edits to the record. Clear the
caches to load a new copy from disk.

### `ClearEntityOutputDataCache()`

Clears the index and profile caches and returns `true`. Existing references
retain their data, and later loads read new records from disk. Use
`RemoveEntityFireOutputHook()` to remove an owned live hook.

Run the cache example in a fresh plugin context with the packaged L4D2
profile. It temporarily edits the cached record and verifies the reload.

```js
const {
	ClearEntityOutputDataCache,
	GetEntityOutputDataFilePath,
	HasEntityOutputData,
	LoadEntityOutputData,
} = require("entities/outputs");
const { LogInfo } = require("loggers");

function VerifyEntityOutputCache() {
	const strSDKBranch = "l4d2";
	if (!HasEntityOutputData(strSDKBranch)) {
		throw new Error("The L4D2 entity-output profile is not installed.");
	}

	const FirstProfile = LoadEntityOutputData(strSDKBranch);
	const bCacheIdentity = FirstProfile === LoadEntityOutputData(strSDKBranch);
	if (!bCacheIdentity) {
		throw new Error("Repeated reads returned different cached profiles.");
	}

	const strProfilePath = GetEntityOutputDataFilePath(strSDKBranch);
	const strOriginalBinary = FirstProfile.Binary;
	const strTemporaryBinary = `${strOriginalBinary}_documentation`;

	try {
		FirstProfile.Binary = strTemporaryBinary;
		if (LoadEntityOutputData(strSDKBranch).Binary !== strTemporaryBinary) {
			throw new Error("LoadEntityOutputData() did not return the edited cached profile.");
		}
	} finally {
		FirstProfile.Binary = strOriginalBinary;
		ClearEntityOutputDataCache();
	}

	const ReloadedProfile = LoadEntityOutputData(strSDKBranch);
	if ((ReloadedProfile === FirstProfile) || (ReloadedProfile.Binary !== strOriginalBinary)) {
		throw new Error("Clearing the cache did not reload the profile from disk.");
	}

	LogInfo("VerifyEntityOutputCache CachedIdentity=%s Path=%s", bCacheIdentity, strProfilePath);
	LogInfo("VerifyEntityOutputCache ReloadedBinary=%s", ReloadedProfile.Binary);
}

VerifyEntityOutputCache();
```

## Profile records

### Profile object

`LoadEntityOutputData()` and `ParseEntityOutputINI()` return the same record
shape.

| Field | Type | Meaning |
| --- | --- | --- |
| `Binary` | `string` | Binary name passed to `memory/manager.ResolveBinaryIdentifier()`, normally `"server"`. |
| `ServerCheckEnabled` | `boolean` | Normalized value of the INI's `server_check` field. |
| `Functions` | `object` | Function descriptors keyed by PascalCase names. |

### FireOutput descriptor

Read `Profile.Functions.FireOutput` directly or obtain the descriptor with
`GetEntityFireOutputData()`.

| Field | Type | Meaning |
| --- | --- | --- |
| `IdentifierLinux` | `string` | Linux ELF symbol or signature. |
| `IdentifierWindows` | `string` | Windows signature or exported symbol. |
| `ArgumentsLinux` | `string[]` | Profile argument types before SourceJS adds `this`. |
| `ArgumentsWindows` | `string[]` | Windows x86 uses five `uint` words for the inline by-value Variant, then activator and caller addresses and delay. |
| `ArgumentsWindowsX64` | `string[]` | Windows x64 uses the address of the by-value Variant copy, then activator and caller addresses and delay. |

Descriptor names and keys are normalized to PascalCase, including any
additional descriptor fields. A cached profile shares its descriptor and
argument arrays across lookups in the same context. The hook captures its
options at creation. To apply profile changes, remove the owned hook before
creating a fresh one.

### `ParseEntityOutputINI(strEntityOutputINIText)`

Parses the supplied INI text into a new profile record. A `#` starts a comment
outside quoted values, and an escaped quote leaves the quoted value open.
Exact `True` and `False` values become booleans. Argument type names are
trimmed, lowercased, and validated by `memory/helpers.Type.NormalizeDataType()`.

Supply a non-empty `binary`, a `[function]` section, and an object for every
nested function descriptor. The optional `server_check` field is boolean and
defaults to `true`. Duplicate sections or keys, nested sections without a
parent, malformed lines, and unknown memory types throw.

The example parses an in-memory profile. Use the packaged profile for the
active SDK when resolving or installing a hook.

```js
const { ParseEntityOutputINI } = require("entities/outputs");
const { LogInfo } = require("loggers");

function VerifyParsedEntityOutputProfile() {
	const unWindowsX86ProfileArgumentCount = 8;
	const unLinuxAndWindowsX64ProfileArgumentCount = 4;
	const Profile = ParseEntityOutputINI(`
binary = server
server_check = True

[function]
	[[FireOutput]]
		identifier_linux = _ZN17CBaseEntityOutput10FireOutputE9variant_tP11CBaseEntityS2_f
		identifier_windows = 55 8B EC 81 EC 2A 2A 2A 2A
		arguments_linux = address, address, address, float
		arguments_windows = uint, uint, uint, uint, uint, address, address, float
		arguments_windows_x64 = address, address, address, float
`);
	if ((Profile.Binary !== "server") || !Profile.ServerCheckEnabled) {
		throw new Error("ParseEntityOutputINI() returned unexpected Binary or ServerCheckEnabled values.");
	}

	const FireOutput = Profile.Functions.FireOutput;
	if ((FireOutput.ArgumentsWindows.length !== unWindowsX86ProfileArgumentCount)
		|| (FireOutput.ArgumentsLinux.length !== unLinuxAndWindowsX64ProfileArgumentCount)
		|| (FireOutput.ArgumentsWindowsX64.length !== unLinuxAndWindowsX64ProfileArgumentCount)) {
		throw new Error("ParseEntityOutputINI() returned unexpected FireOutput argument counts.");
	}

	LogInfo("VerifyParsedEntityOutputProfile Result=%j", {
		WindowsArgumentTypes: FireOutput.ArgumentsWindows,
		WindowsX64ArgumentTypes: FireOutput.ArgumentsWindowsX64,
		ServerCheckEnabled: Profile.ServerCheckEnabled,
		Binary: Profile.Binary,
		IdentifierLinux: FireOutput.IdentifierLinux,
	});
}

VerifyParsedEntityOutputProfile();
```

## Function resolution

### `GetEntityFireOutputData(strSDKBranch = GetActiveSDKBranch())`

Returns the selected profile's shared `Functions.FireOutput` record. Throws
when the profile lacks that descriptor.

### `GetEntityFireOutputIdentifier(strSDKBranch = GetActiveSDKBranch())`

Uses `memory/manager.PLATFORM` to select `IdentifierWindows` or
`IdentifierLinux`. The platform must be supported and its identifier must
be a non-empty string.

Packaged Linux profiles commonly use a mangled ELF symbol. Packaged Windows
profiles commonly use a byte signature. The native resolver accepts the
identifier string and returns an address as a JavaScript `bigint`.

### `GetEntityFireOutputAddress(strSDKBranch = GetActiveSDKBranch())`

Calls `memory/manager.ResolveBinaryIdentifier()` with the profile's `Binary`
and the selected identifier. Returns the positive `bigint` function address.
An unresolved address or invalid resolver result throws `ReferenceError`.

### `GetEntityFireOutputHookOptions(strSDKBranch = GetActiveSDKBranch(), HookOverrides = {})`

Builds a new `memory/hooks.CreateFunctionHook()` options record with these
defaults.

| Field | Value |
| --- | --- |
| `Address` | Resolved `FireOutput` address as `bigint`. |
| `Arguments` | Complete argument type array from `GetEntityFireOutputArguments()`, including the leading `"address"` for `this`. |
| `Convention` | `"thiscall"` on Windows or `"cdecl"` on Linux. The native x64 implementation uses the calling ABI for that platform. |
| `ReturnType` | `"void"`. |

`HookOverrides` defaults to `{}`. Arrays, `null`, and non-object values throw
`TypeError`. The function resolves the defaults first, then copies the
overrides' own enumerable properties. Use ABI overrides only with values
verified for the running game and architecture.

```js
const {
	HasEntityOutputData,
	GetEntityFireOutputData,
	LoadEntityOutputData,
	GetEntityFireOutputIdentifier,
	GetEntityFireOutputAddress,
	GetEntityFireOutputArguments,
	GetEntityFireOutputHookOptions,
} = require("entities/outputs");
const { LogInfo } = require("loggers");

function ReportEntityFireOutputResolution() {
	if (!HasEntityOutputData()) {
		throw new Error("ReportEntityFireOutputResolution() requires an entity-output profile for the active SDK branch.");
	}

	const FireOutputDescriptor = GetEntityFireOutputData();
	const EntityOutputProfile = LoadEntityOutputData();
	if (FireOutputDescriptor !== EntityOutputProfile.Functions.FireOutput) {
		throw new Error("GetEntityFireOutputData() did not return the shared cached FireOutput descriptor.");
	}

	const strFireOutputIdentifier = GetEntityFireOutputIdentifier();
	const unFireOutputAddress = GetEntityFireOutputAddress();
	const vecFireOutputArgumentTypes = GetEntityFireOutputArguments();
	const FireOutputHookOptions = GetEntityFireOutputHookOptions();
	if ((FireOutputHookOptions.Address !== unFireOutputAddress) ||
		(FireOutputHookOptions.ReturnType !== "void") ||
		(JSON.stringify(FireOutputHookOptions.Arguments) !== JSON.stringify(vecFireOutputArgumentTypes))) {
		throw new Error("GetEntityFireOutputHookOptions() returned unexpected Address, ReturnType, or Arguments values.");
	}

	LogInfo("ReportEntityFireOutputResolution Result=%j", {
		FireOutputDescriptor,
		FireOutputAddress: `0x${unFireOutputAddress.toString(16).toUpperCase()}`,
		Binary: EntityOutputProfile.Binary,
		CallingConvention: FireOutputHookOptions.Convention,
		FireOutputIdentifier: strFireOutputIdentifier,
		ReturnType: FireOutputHookOptions.ReturnType,
		FireOutputArgumentTypes: vecFireOutputArgumentTypes,
	});
}

ReportEntityFireOutputResolution();
```

## ABI arguments

`GetEntityFireOutputArguments(strSDKBranch = GetActiveSDKBranch())` returns a
new array of argument type names. It prepends `"address"` for the
hidden `CBaseEntityOutput* this` address expected by SourceJS memory hooks.

| Platform | Architecture | `Convention` option | Raw type layout |
| --- | --- | --- | --- |
| Windows | x86 | `thiscall` | `address, uint, uint, uint, uint, uint, address, address, float` |
| Windows | x64 | `thiscall` (native Windows x64 ABI) | `address, address, address, address, float` |
| Linux | x86 | `cdecl` | `address, address, address, address, float` |
| Linux | x64 | `cdecl` (native System V AMD64 ABI) | `address, address, address, address, float` |

SourceJS selects `ArgumentsWindows` for Windows x86, `ArgumentsWindowsX64`
for Windows x64, and `ArgumentsLinux` for both Linux architectures. It
throws if the selected profile has no argument list for that ABI. The runtime
architecture labels are `x86` and `x64`.

Compiler probes against the L4D2 x86 and TF2 x64 SDKs on Windows and Linux
covered the parameter layouts. Verify that the identifier resolves in the
running game binary before installing a hook, especially when using Windows
byte signatures across architectures. If `HookOverrides` changes the ABI
layout, use callback-specific decoding unless the resulting layout still
matches a supported shape below.

Windows x86 passes a 20-byte `variant_t` inline as five words, with the type
in the fifth word. The Variant storage starts at `HookPayload.StackAddress + 4n`,
immediately after the return address. Windows x64 and Linux pass `variant_t`
indirectly, with its address in the second raw value. The pre-hook callback
borrows `StackAddress` and the Variant storage for the duration of the
callback.

### `NormalizeEntityFireOutputArguments(vecFireOutputArgumentValues, unStackAddress = undefined)`

Returns a new five-element array. The canonical layout used by
`GetEntityFireOutputContext()` is as follows.

| Index | Value |
| --- | --- |
| `0` | `unOutputAddress`, the raw `CBaseEntityOutput* this` value as a non-negative `bigint`. |
| `1` | `unValueAddress`, a raw temporary `variant_t*` value as `bigint`, or `0n`. |
| `2` | `unActivatorAddress`, a raw `CBaseEntity*` value as `bigint`, or `0n`. |
| `3` | `unCallerAddress`, a raw `CBaseEntity*` value as `bigint`, or `0n`. |
| `4` | `flOutputDelay`, the raw delay value in seconds. |

On Windows x86, a nine-element input supplies indexes 0 and 6–8. The function
derives the Variant address from `unStackAddress + 4n`. A missing, negative,
or non-`bigint` stack address throws `TypeError`. A zero stack address or an
offset that would exceed the 32-bit address range throws `RangeError`.

All supported platforms also accept a five-element input and return a shallow
copy without reading `unStackAddress`. A non-array input throws `TypeError`.
An unsupported argument count throws `RangeError`.

Normalization checks the array layout and, for nine Windows x86 arguments,
the entry-stack address. `GetEntityFireOutputContext()` separately checks
that ordinary address values are non-negative `bigint` values and the delay
is a finite number. The native Variant reader validates the selected SDK
storage range. The caller must supply live storage from the correct binary
profile.

This example checks argument normalization using synthetic address values. It
does not dereference them or install a hook.

```js
const { GetEntityFireOutputArguments, NormalizeEntityFireOutputArguments } = require("entities/outputs");
const { LogInfo } = require("loggers");

function VerifyNormalizedEntityFireOutputArguments() {
	const unWindowsX86RawArgumentCount = 9;
	const unWindowsX86ReturnAddressByteCount = 4n;
	const unOutputAddress = 0x710000n;
	const unValueAddress = 0x720000n;
	const unActivatorAddress = 0x730000n;
	const unCallerAddress = 0x740000n;
	const flOutputDelay = 0.25;
	const vecExpectedFireOutputValues = [unOutputAddress, unValueAddress, unActivatorAddress, unCallerAddress, flOutputDelay];

	const vecRawFireOutputArgumentTypes = GetEntityFireOutputArguments();
	const bInlineVariant = vecRawFireOutputArgumentTypes.length === unWindowsX86RawArgumentCount;
	const vecSampleFireOutputArgumentValues = bInlineVariant
		? [unOutputAddress, 73, 0, 0, 0xFFFFFFFF, 5, unActivatorAddress, unCallerAddress, flOutputDelay]
		: vecExpectedFireOutputValues;
	const unSampleStackAddress = bInlineVariant ? (unValueAddress - unWindowsX86ReturnAddressByteCount) : undefined;
	const vecNormalizedFireOutputValues = NormalizeEntityFireOutputArguments(vecSampleFireOutputArgumentValues, unSampleStackAddress);
	if ((vecNormalizedFireOutputValues.length !== vecExpectedFireOutputValues.length) ||
		!vecExpectedFireOutputValues.every((Value, unIndex) => Value === vecNormalizedFireOutputValues[unIndex])) {
		throw new Error("NormalizeEntityFireOutputArguments() returned unexpected address or delay values.");
	}

	const FormatValue = Value => (typeof Value === "bigint") ? `0x${Value.toString(16).toUpperCase()}` : Value;
	LogInfo("VerifyNormalizedEntityFireOutputArguments Values=%j", vecNormalizedFireOutputValues.map(FormatValue));
}

VerifyNormalizedEntityFireOutputArguments();
```

## Decoded output context

### `GetEntityFireOutputContext(HookPayload)`

Pass the memory pre-hook payload with its case-sensitive `Arguments` array.
For nine Windows x86 arguments, the function also reads `StackAddress` as a
`bigint`. It normalizes the arguments, checks that each address is a
non-negative `bigint` and that the delay is a finite number, then resolves
the entities, looks up the output name, and decodes the temporary Variant.

A nonzero activator or caller address that resolves to index `0` yields the
world Entity wrapper. A `0n` address or a lookup with no live edict yields
`null`. The context keeps the original address for the duration of the
callback.

When the caller resolves, `entities/helpers.FindEntityOutputNameByAddress()`
uses its Entity wrapper to look up the name in the datamap. The output address
must then be nonzero and fit native `uintptr_t`. `OutputName` is `null` if the
caller is unresolved or the datamap has no matching external name. The
`EntityOutput` listener dispatches only named outputs and accepts a `null`
activator.

The returned object has these fields:

| Field | Type | Meaning |
| --- | --- | --- |
| `Arguments` | `array` | New five-value array. |
| `OutputAddress` | `bigint` | Native `CBaseEntityOutput*` callback value; `0n` is accepted only when no caller resolves. |
| `ValueAddress` | `bigint` | Temporary `variant_t*`, or `0n`. |
| `ActivatorAddress` | `bigint` | Native activator address, or `0n`. |
| `CallerAddress` | `bigint` | Native caller address, or `0n`. |
| `Delay` | `number` | Delay in seconds. |
| `OutputName` | `string \| null` | Datamap external name such as `"OnUser1"`. |
| `Value` | `Variant` record or `null` | Decoded `{ Address, TypeID, Type, Value }` record, or `null` for `0n` `ValueAddress`. |
| `Activator` | `Entity \| null` | Entity wrapper resolved from the activator address, or `null`. |
| `Caller` | `Entity \| null` | Entity wrapper resolved from the caller address, or `null`. |

Variant decoding reads the value at the time of the callback. Its `Address`
equals `ValueAddress`. Use that address and the four top-level addresses
only during the callback. Entity wrappers resolve their indexes on each
access. Deletion can invalidate a wrapper, and a reused index can resolve
to a different entity on a later tick.

The examples convert addresses and register words to hexadecimal strings
for logging. A `bigint` Variant payload becomes an exact decimal string.
Numeric Vector and Color records keep their structured values.

Run the lifecycle example only when the plugin has exclusive ownership of
the module-scoped hook. If callback registration fails after creation, the
example attempts removal before propagating the failure. A `false` cleanup
result means either an absent active hook or a failed removal.

```js
const {
	GetEntityFireOutputContext,
	CreateEntityFireOutputHook,
	RemoveEntityFireOutputHook,
} = require("entities/outputs");
const { LogInfo } = require("loggers");

function ObserveEntityFireOutput(HookPayload) {
	const EntityFireOutputContext = GetEntityFireOutputContext(HookPayload);
	const ActivatorEntity = EntityFireOutputContext.Activator;
	const CallerEntity = EntityFireOutputContext.Caller;
	const FireOutputValueRecord = EntityFireOutputContext.Value;
	const nActivatorEntityIndex = (ActivatorEntity === null) ? null : ActivatorEntity.Index;
	const nCallerEntityIndex = (CallerEntity === null) ? null : CallerEntity.Index;
	const FireOutputValue = (FireOutputValueRecord === null) ? null : FireOutputValueRecord.Value;
	const strFireOutputType = (FireOutputValueRecord === null) ? null : FireOutputValueRecord.Type;
	const FireOutputLogValue = (typeof FireOutputValue === "bigint") ? FireOutputValue.toString() : FireOutputValue;

	LogInfo("ObserveEntityFireOutput Result=%j", {
		Delay: EntityFireOutputContext.Delay,
		ActivatorEntityIndex: nActivatorEntityIndex,
		CallerEntityIndex: nCallerEntityIndex,
		FireOutputValue: FireOutputLogValue,
		OutputAddress: `0x${EntityFireOutputContext.OutputAddress.toString(16).toUpperCase()}`,
		FireOutputType: strFireOutputType,
		OutputName: EntityFireOutputContext.OutputName,
	});
}

function InstallEntityFireOutputHook() {
	let EntityFireOutputHook = null;

	try {
		EntityFireOutputHook = CreateEntityFireOutputHook(ObserveEntityFireOutput);
	} catch (InstallationFailure) {
		let bHookRemoved = false;

		try {
			bHookRemoved = RemoveEntityFireOutputHook();
		} catch (CleanupFailure) {
			throw new AggregateError([InstallationFailure, CleanupFailure], "InstallEntityFireOutputHook installation and cleanup failed.");
		}

		throw new Error(`InstallEntityFireOutputHook failed. CleanupReportedRemoval=${bHookRemoved}`, { cause: InstallationFailure });
	}

	const bHasValidID = Number.isSafeInteger(EntityFireOutputHook.ID) && (EntityFireOutputHook.ID > 0);
	const bHasValidAddress = (typeof EntityFireOutputHook.Address === "bigint") && (EntityFireOutputHook.Address > 0n);
	const bHasValidTrampolineAddress = (typeof EntityFireOutputHook.TrampolineAddress === "bigint") && (EntityFireOutputHook.TrampolineAddress > 0n);
	if (!bHasValidID || !bHasValidAddress || !bHasValidTrampolineAddress) {
		const bHookRemoved = RemoveEntityFireOutputHook();
		if (!bHookRemoved) {
			throw new Error("InstallEntityFireOutputHook() received an invalid ID, Address, or TrampolineAddress, and RemoveEntityFireOutputHook() failed.");
		}

		throw new Error("CreateEntityFireOutputHook() returned an invalid ID, Address, or TrampolineAddress.");
	}
}

function UnloadPlugin() {
	if (!RemoveEntityFireOutputHook()) {
		throw new Error("FireOutput hook removal failed.");
	}
}

InstallEntityFireOutputHook();

module.exports.Unload = UnloadPlugin;
```

The callback returns `undefined` so the original `FireOutput` still runs.
Returning a value other than `undefined` or `null` from this `void` pre-hook
skips the original function. The override leaves the native return storage
untouched.

## Hook lifecycle

### `CreateEntityFireOutputHook(HookCallback = undefined, strSDKBranch = undefined, bRollbackNewHookOnFailure = false)`

The first call acquires the native function hook and caches its object in
the module context. When `strSDKBranch` is `undefined`, that call uses the
trimmed, lowercase `GetGlobalVariables().SDKBranch`. Later calls use the
cached object and ignore the branch argument. On every call, an optional
`HookCallback` must be a function. SourceJS adds it to the pre-hook callback
list and throws if native registration fails.

The default `bRollbackNewHookOnFailure = false` leaves the hook cached if
registration fails. The low-level examples assume exclusive ownership and
attempt removal when creation or registration throws. Coordinate ownership
before applying that cleanup to a shared hook.

The rollback flag must be a boolean. With `true`, a fresh acquisition
requires boolean `Created` metadata. Missing or invalid metadata throws
`TypeError` before callback registration and leaves the acquired hook cached.
If registration fails, SourceJS attempts to remove only a native record
created by that call. Cached or reused records retain their callbacks.

Successful rollback clears the cached object and rethrows the registration
error. If removal throws or returns `false`, the object stays cached and the
function throws `AggregateError` with the registration error first and the
cleanup error second. `EntityOutputListenerManager` uses rollback for first
listener registration. Its normal last-listener teardown follows the
listener manager's ownership rules.

The returned native hook object has:

| Member | Type | Meaning |
| --- | --- | --- |
| `ID` | `number` | Positive hook ID. |
| `Created` | `boolean` | `true` when the underlying `CreateFunctionHook()` call created the native record. This describes the original acquisition and stays the same on cached calls. |
| `Address` | `bigint` | Patched function address. |
| `TrampolineAddress` | `bigint` | Callable Detours trampoline address. |
| `Pre(Callback)` | `function` | Registers a pre-hook callback and returns whether registration succeeded. |
| `Post(Callback)` | `function` | Registers a post-hook callback and returns whether registration succeeded. |
| `RemovePre(Callback)` | `function` | Removes the specified pre-hook callback and returns whether removal succeeded. |
| `RemovePost(Callback)` | `function` | Removes the specified post-hook callback and returns whether removal succeeded. |
| `Remove()` | `function` | Removes the native hook and every callback without clearing the package-local shared handle; returns whether removal succeeded. |

The callback supplied to `CreateEntityFireOutputHook()` receives the standard pre-hook payload from `memory/hooks`:

| Member | Meaning |
| --- | --- |
| `HookID` | Native hook ID. |
| `Type` | Always `"pre"`. |
| `Arguments` | Mutable array of raw ABI values; edits are applied to the hook context. |
| `StackAddress` | Borrowed native entry-stack address as `bigint`, at the return-address slot. Required for decoding Windows x86's inline Variant; valid only during this pre-hook callback. |
| `TrampolineAddress` | Detours trampoline address as `bigint`. |
| `SetHookArgument(nArgumentIndex, HookArgumentValue)` | Writes the zero-based raw call argument and reflects the value in `Arguments`. |
| `SetHookReturnValue(HookReturnValue)` | Writes a native return value for non-`void` signatures; this `FireOutput` hook has a `void` signature. |
| `CallHookTrampoline(CallOptions?)` | Calls the original through Detours and returns `ReturnValue` and `Registers`. |

`CallHookTrampoline({ Arguments, Registers, CallerCleanup })` accepts
replacement raw arguments and register inputs. It coerces the optional
caller-cleanup override to boolean. The result is `{ ReturnValue, Registers }`.
Once the native trampoline runs, SourceJS suppresses the automatic call to
the original even if result construction fails. Each explicit trampoline
invocation calls the original again. Invalid options can throw before the
native call.

Omit the options argument to use the current raw arguments and default
register inputs. Supply an object when passing the argument explicitly.
Explicit `undefined` or `null` throws.

### `RemoveEntityFireOutputHook()`

Returns `true` and clears the module cache if native removal succeeds.
Returns `false` if there is no cached hook or native removal fails. Native
exceptions propagate and the cached object remains available for retry.
Use this function when tearing down the package's shared hook. The native
hook's callback removal methods and `Remove()` leave the package cache in
place.

Run the following example in a plugin that owns the shared hook. It registers
two pre-hook callbacks, unregisters the second, and removes the hook on unload.

```js
const { CreateEntityFireOutputHook, RemoveEntityFireOutputHook } = require("entities/outputs");
const { LogInfo } = require("loggers");

function FirstCallback() {
	LogInfo("ObserveFirstEntityOutput Callback=First");
}

function SecondCallback() {
	LogInfo("ObserveSecondEntityOutput Callback=Second");
}

function VerifySharedEntityFireOutputHook() {
	let EntityFireOutputHook = null;
	let SameEntityFireOutputHook = null;

	try {
		EntityFireOutputHook = CreateEntityFireOutputHook(FirstCallback);
		SameEntityFireOutputHook = CreateEntityFireOutputHook(SecondCallback);
	} catch (InstallationFailure) {
		let bHookRemoved = false;

		try {
			bHookRemoved = RemoveEntityFireOutputHook();
		} catch (CleanupFailure) {
			throw new AggregateError([InstallationFailure, CleanupFailure], "VerifySharedEntityFireOutputHook installation and cleanup failed.");
		}

		throw new Error(`VerifySharedEntityFireOutputHook failed. CleanupReportedRemoval=${bHookRemoved}`, { cause: InstallationFailure });
	}

	if (EntityFireOutputHook !== SameEntityFireOutputHook) {
		throw new Error("Entity-output hook identity changed inside one module instance.");
	}

	if (!EntityFireOutputHook.RemovePre(SecondCallback)) {
		throw new Error("The second pre-hook callback could not be unregistered.");
	}

	const strAddress = `0x${EntityFireOutputHook.Address.toString(16).toUpperCase()}`;
	const strTrampolineAddress = `0x${EntityFireOutputHook.TrampolineAddress.toString(16).toUpperCase()}`;
	LogInfo("VerifySharedEntityFireOutputHook ID=%d Address=%s TrampolineAddress=%s", EntityFireOutputHook.ID, strAddress, strTrampolineAddress);
}

function UnloadPlugin() {
	if (!RemoveEntityFireOutputHook()) {
		throw new Error("Entity-output hook removal failed.");
	}
}

VerifySharedEntityFireOutputHook();

module.exports.Unload = UnloadPlugin;
```

## Practical workflows

### Observe one output

Compare `OutputName` with the external name from the datamap. This example
logs only `OnUser1` invocations.

```js
const {
	GetEntityFireOutputContext,
	CreateEntityFireOutputHook,
	RemoveEntityFireOutputHook,
} = require("entities/outputs");
const { LogInfo } = require("loggers");

function ObserveNamedEntityOutput(HookPayload) {
	const EntityFireOutputContext = GetEntityFireOutputContext(HookPayload);
	if (EntityFireOutputContext.OutputName !== "OnUser1") {
		return;
	}

	if (EntityFireOutputContext.Caller === null) {
		throw new Error("A named entity output did not resolve its caller.");
	}

	const EntityOutputValueRecord = EntityFireOutputContext.Value;
	const EntityOutputValue = (EntityOutputValueRecord === null) ? null : EntityOutputValueRecord.Value;
	const EntityOutputLogValue = (typeof EntityOutputValue === "bigint") ? EntityOutputValue.toString() : EntityOutputValue;
	const strEntityOutputEvent = `entity ${EntityFireOutputContext.Caller.Index} fired ${EntityFireOutputContext.OutputName}`;

	LogInfo("ObserveNamedEntityOutput Result=%j", { EntityOutputValue: EntityOutputLogValue, EntityOutputEvent: strEntityOutputEvent });
}

function InstallNamedEntityOutputObserver() {
	let EntityFireOutputHook = null;

	try {
		EntityFireOutputHook = CreateEntityFireOutputHook(ObserveNamedEntityOutput);
	} catch (InstallationFailure) {
		let bHookRemoved = false;

		try {
			bHookRemoved = RemoveEntityFireOutputHook();
		} catch (CleanupFailure) {
			throw new AggregateError([InstallationFailure, CleanupFailure], "InstallNamedEntityOutputObserver installation and cleanup failed.");
		}

		throw new Error(`InstallNamedEntityOutputObserver failed. CleanupReportedRemoval=${bHookRemoved}`, { cause: InstallationFailure });
	}

	if ((typeof EntityFireOutputHook.Address !== "bigint") || (EntityFireOutputHook.Address <= 0n)) {
		const bHookRemoved = RemoveEntityFireOutputHook();
		if (!bHookRemoved) {
			throw new Error("Entity-output hook has no valid address and could not be removed.");
		}

		throw new Error("Entity-output hook did not expose its native address.");
	}
}

function UnloadPlugin() {
	if (!RemoveEntityFireOutputHook()) {
		throw new Error("Entity-output hook removal failed.");
	}
}

InstallNamedEntityOutputObserver();

module.exports.Unload = UnloadPlugin;
```

### Cap an output delay above one second

The delay is the last raw argument on every supported ABI.
`SetHookArgument()` updates the live call frame immediately and mirrors
the value into `HookPayload.Arguments`. Hook dispatch also applies changes
from that raw array after the callback. Treat the separate normalized
`EntityFireOutputContext.Arguments` array as a snapshot for inspection.

```js
const {
	GetEntityFireOutputContext,
	CreateEntityFireOutputHook,
	RemoveEntityFireOutputHook,
} = require("entities/outputs");

function ClampEntityOutputDelay(HookPayload) {
	const flMaximumOutputDelay = 1.0;
	const EntityFireOutputContext = GetEntityFireOutputContext(HookPayload);
	if ((EntityFireOutputContext.OutputName === "OnTrigger") && (EntityFireOutputContext.Delay > flMaximumOutputDelay)) {
		const unDelayArgumentIndex = HookPayload.Arguments.length - 1;
		HookPayload.SetHookArgument(unDelayArgumentIndex, flMaximumOutputDelay);
	}
}

function InstallEntityOutputDelayClamp() {
	let EntityFireOutputHook = null;

	try {
		EntityFireOutputHook = CreateEntityFireOutputHook(ClampEntityOutputDelay);
	} catch (InstallationFailure) {
		let bHookRemoved = false;

		try {
			bHookRemoved = RemoveEntityFireOutputHook();
		} catch (CleanupFailure) {
			throw new AggregateError([InstallationFailure, CleanupFailure], "InstallEntityOutputDelayClamp installation and cleanup failed.");
		}

		throw new Error(`InstallEntityOutputDelayClamp failed. CleanupReportedRemoval=${bHookRemoved}`, { cause: InstallationFailure });
	}

	if ((typeof EntityFireOutputHook.Address !== "bigint") || (EntityFireOutputHook.Address <= 0n)) {
		const bHookRemoved = RemoveEntityFireOutputHook();
		if (!bHookRemoved) {
			throw new Error("Entity-output hook has no valid address and could not be removed.");
		}

		throw new Error("Entity-output hook did not expose its native address.");
	}
}

function UnloadPlugin() {
	if (!RemoveEntityFireOutputHook()) {
		throw new Error("Entity-output hook removal failed.");
	}
}

InstallEntityOutputDelayClamp();

module.exports.Unload = UnloadPlugin;
```

### Deliberately suppress an output

Returning a value other than `undefined` or `null` from the pre-hook skips
the automatic call to the original. For `void` `FireOutput`, this leaves
the native return storage untouched. Use an override only for outputs the
plugin is meant to suppress.

```js
const {
	GetEntityFireOutputContext,
	CreateEntityFireOutputHook,
	RemoveEntityFireOutputHook,
} = require("entities/outputs");

function SuppressEntityBreakOutput(HookPayload) {
	const EntityFireOutputContext = GetEntityFireOutputContext(HookPayload);
	if (EntityFireOutputContext.OutputName === "OnBreak") {
		return 0;
	}

	return undefined;
}

function InstallEntityBreakOutputSuppression() {
	let EntityFireOutputHook = null;

	try {
		EntityFireOutputHook = CreateEntityFireOutputHook(SuppressEntityBreakOutput);
	} catch (InstallationFailure) {
		let bHookRemoved = false;

		try {
			bHookRemoved = RemoveEntityFireOutputHook();
		} catch (CleanupFailure) {
			throw new AggregateError([InstallationFailure, CleanupFailure], "InstallEntityBreakOutputSuppression installation and cleanup failed.");
		}

		throw new Error(`InstallEntityBreakOutputSuppression failed. CleanupReportedRemoval=${bHookRemoved}`, { cause: InstallationFailure });
	}

	if ((typeof EntityFireOutputHook.Address !== "bigint") || (EntityFireOutputHook.Address <= 0n)) {
		const bHookRemoved = RemoveEntityFireOutputHook();
		if (!bHookRemoved) {
			throw new Error("Entity-output hook has no valid address and could not be removed.");
		}

		throw new Error("Entity-output hook did not expose its native address.");
	}
}

function UnloadPlugin() {
	if (!RemoveEntityFireOutputHook()) {
		throw new Error("Entity-output hook removal failed.");
	}
}

InstallEntityBreakOutputSuppression();

module.exports.Unload = UnloadPlugin;
```

### Call the Detours trampoline immediately

This example invokes the original once from inside the hook and reports
the post-call register fields exposed by the native binding. Those fields
cover general-purpose registers, flags, x87, and SSE.

```js
const {
	GetEntityFireOutputContext,
	CreateEntityFireOutputHook,
	RemoveEntityFireOutputHook,
} = require("entities/outputs");
const { LogInfo } = require("loggers");

function CallUserEntityOutputTrampoline(HookPayload) {
	const EntityFireOutputContext = GetEntityFireOutputContext(HookPayload);
	if (EntityFireOutputContext.OutputName !== "OnUser2") {
		return;
	}

	const flImmediateOutputDelay = 0.0;
	const vecTrampolineArguments = [...HookPayload.Arguments];
	const unDelayArgumentIndex = vecTrampolineArguments.length - 1;
	vecTrampolineArguments[unDelayArgumentIndex] = flImmediateOutputDelay;

	const HookCallContext = HookPayload.CallHookTrampoline({ Arguments: vecTrampolineArguments, Registers: {} });
	if ((HookCallContext === null) || (typeof HookCallContext !== "object") || Array.isArray(HookCallContext)) {
		throw new Error("The Detours trampoline did not return a captured register context.");
	}

	const CapturedRegisters = HookCallContext.Registers;
	if ((CapturedRegisters === null) || (typeof CapturedRegisters !== "object") || Array.isArray(CapturedRegisters)) {
		throw new Error("The Detours trampoline did not return a captured register context.");
	}

	const FormatRegister = ([strRegisterName, RegisterValue]) => [strRegisterName, (typeof RegisterValue === "bigint") ? `0x${RegisterValue.toString(16).toUpperCase()}` : RegisterValue];
	const ReportedRegisters = Object.fromEntries(Object.entries(CapturedRegisters).map(FormatRegister));
	LogInfo("CallUserEntityOutputTrampoline Registers=%j ReturnValue=%s", ReportedRegisters, HookCallContext.ReturnValue);
}

function InstallUserEntityOutputTrampoline() {
	let EntityFireOutputHook = null;

	try {
		EntityFireOutputHook = CreateEntityFireOutputHook(CallUserEntityOutputTrampoline);
	} catch (InstallationFailure) {
		let bHookRemoved = false;

		try {
			bHookRemoved = RemoveEntityFireOutputHook();
		} catch (CleanupFailure) {
			throw new AggregateError([InstallationFailure, CleanupFailure], "InstallUserEntityOutputTrampoline installation and cleanup failed.");
		}

		throw new Error(`InstallUserEntityOutputTrampoline failed. CleanupReportedRemoval=${bHookRemoved}`, { cause: InstallationFailure });
	}

	if ((typeof EntityFireOutputHook.TrampolineAddress !== "bigint") || (EntityFireOutputHook.TrampolineAddress <= 0n)) {
		const bHookRemoved = RemoveEntityFireOutputHook();
		if (!bHookRemoved) {
			throw new Error("Entity-output hook has no valid trampoline and could not be removed.");
		}

		throw new Error("Entity-output hook did not expose its Detours trampoline.");
	}
}

function UnloadPlugin() {
	if (!RemoveEntityFireOutputHook()) {
		throw new Error("Entity-output hook removal failed.");
	}
}

InstallUserEntityOutputTrampoline();

module.exports.Unload = UnloadPlugin;
```

### Prefer the high-level listener for observation

The listener manager acquires the shared hook when the first entity-output
listener registers and removes it when the last listener is disposed.
Listener return values do not suppress the engine output. If first
registration fails, a reused hook remains installed. A newly created hook
can also remain installed if rollback fails. Let the listener manager own
hook removal while it has active listeners.

```js
const { RegisterEntityOutputListener } = require("listeners");
const { LogInfo } = require("loggers");

function ObserveEntityOutput(strEntityOutputName, ActivatorEntity, CallerEntity, EntityOutputValueRecord, flDelay, EntityOutputContext) {
	if (CallerEntity === null) {
		throw new Error("A named entity output did not resolve its caller.");
	}

	const nActivatorEntityIndex = (ActivatorEntity === null) ? null : ActivatorEntity.Index;
	const EntityOutputValueData = (EntityOutputValueRecord === null) ? null : EntityOutputValueRecord.Value;
	const EntityOutputLogValue = (typeof EntityOutputValueData === "bigint") ? EntityOutputValueData.toString() : EntityOutputValueData;

	LogInfo("ObserveEntityOutput Result=%j", {
		Delay: flDelay,
		EntityOutputValue: EntityOutputLogValue,
		OutputAddress: `0x${EntityOutputContext.OutputAddress.toString(16).toUpperCase()}`,
		EntityOutputName: strEntityOutputName,
		ActivatorEntityIndex: nActivatorEntityIndex,
		CallerEntityIndex: CallerEntity.Index,
	});
}

const g_EntityOutputListener = RegisterEntityOutputListener(ObserveEntityOutput);

function UnloadPlugin() {
	if (!g_EntityOutputListener.DisposeListener()) {
		throw new Error("Entity-output listener disposal failed.");
	}
}

module.exports.Unload = UnloadPlugin;
```

## Errors and lifetime

- Pass string branch names and INI text. The parser converts exact unquoted
  `True` and `False` to booleans and preserves quoted values as strings.
  Profile normalization converts argument-type fields to arrays of canonical
  type names.
- Supply non-negative `bigint` values for hook addresses. An unsupported
  ABI argument count throws before any entity lookup or Variant read.
- For nine Windows x86 arguments, supply the pre-hook's nonzero `bigint`
  `StackAddress`. It identifies the return-address slot immediately before
  the inline Variant. The five-value layout needs only the `Arguments` array.
- The world index `0` is valid for `Entity()`. A zero address, negative index,
  or address lookup with no live edict produces a `null` entity wrapper.
- `OutputName` is `null` when the caller is unresolved or the datamap has no
  matching output name. A resolved caller requires a nonzero output address
  that fits native `uintptr_t`.
- Use borrowed Variant and call-frame addresses only during the callback.
  Decoded Variant data is a read-time value, and Entity wrappers continue to
  resolve their live indexes.
- Apply ABI changes before creating the shared hook. Updating the cached
  profile changes later lookups. The installed hook keeps its original ABI.
- `RemoveEntityFireOutputHook()` removes the shared hook and its callbacks.
  Coordinate ownership if other subsystems use that hook.
- Hook callbacks execute synchronously on the thread that enters `FireOutput`,
  normally the server thread. Keep blocking CPR/HTTP, Redis, SOCI, and socket
  operations outside the callback.

## Related modules

- [`entities/entity`](entities-entity.md) documents the live Entity wrappers returned as caller and activator.
- [`entities/datamaps`](entities-datamaps.md) documents Variant records and native output fields.
- [`entities/helpers`](entities-helpers.md) documents address conversion and `FindEntityOutputNameByAddress()`.
- [`listeners`](listeners.md) owns the ordinary high-level `RegisterEntityOutputListener` lifecycle.
- [`memory/hooks`](memory-hooks.md) documents raw payloads, return control, callback removal, and trampoline calls.
- [`memory/manager`](memory-manager.md) documents binary symbol/signature resolution.
