# `require("globals")`

> AI navigation: the contents link to the live view, SDK-dependent members, and workflows for temporary changes.

`globals` exposes live access to the selected Source SDK's `CGlobalVars` storage. The JavaScript package exports the native module directly. [Package entry point](../../packages/sourcejs/globals.js)

Use it on the game thread for synchronous timing diagnostics, map-load state, tick calculations, and controlled writes to engine state. Limit writes to an isolated engine phase, restore temporary values immediately, and discard views and borrowed addresses on plugin unload or engine shutdown.

The temporary-write examples preserve the original error and collect restoration errors in attempt order. Restoration checks that the current address matches the original address. The isolated-phase requirement also covers reuse of storage at the same address.

## Contents

- [Import and exports](#import-and-exports)
- [MapLoadType](#maploadtype)
- [Live view semantics](#live-view-semantics)
- [Mandatory properties](#mandatory-properties)
- [Selected-SDK members](#selected-sdk-members)
- [Methods](#methods)
- [Strict values and address safety](#strict-values-and-address-safety)
- [Practical workflows](#practical-workflows)
- [Lifecycle and related modules](#lifecycle-and-related-modules)

## Import and exports

```js
const { GetGlobalVariables, MapLoadType } = require("globals");
const { LogInfo } = require("loggers");

const ReportGlobalVariables = () => {
	const GlobalVariables = GetGlobalVariables();

	function IsCurrentMapLoadType(vecMapLoadTypeEntry) {
		const nMapLoadType = vecMapLoadTypeEntry[1];

		return nMapLoadType === GlobalVariables.MapLoadType;
	}

	const vecCurrentMapLoadTypeEntry = Object.entries(MapLoadType).find(IsCurrentMapLoadType);
	if (vecCurrentMapLoadTypeEntry === undefined) {
		throw new Error(`Unknown MapLoadType value: ${GlobalVariables.MapLoadType}.`);
	}

	const TimingReport = {
		CurrentTime: GlobalVariables.CurrentTime,
		TickCount: GlobalVariables.TickCount,
		MapLoadType: vecCurrentMapLoadTypeEntry[0],
		MapName: GlobalVariables.MapName,
	};
	LogInfo("GlobalVariables %s", JSON.stringify(TimingReport));
};

ReportGlobalVariables();
```

| Export | Kind and contract |
| --- | --- |
| `GetGlobalVariables()` | Creates a fresh JavaScript accessor object over the current native `CGlobalVars` storage. |
| [`MapLoadType`](#maploadtype) | Object containing the exact integer values from the selected SDK's `MapLoadType_t`. |

Call `GetGlobalVariables()` without arguments. Creating the view installs accessors. Accessing a live property resolves the current native storage, which may be unavailable even after a view was created successfully.

## MapLoadType

| Member | SDK enumerator | Meaning |
| --- | --- | --- |
| `MapLoadType.NEW_GAME` | `MapLoad_NewGame` | A new map/game is being initialized. |
| `MapLoadType.LOAD_GAME` | `MapLoad_LoadGame` | State is being restored from a save. |
| `MapLoadType.TRANSITION` | `MapLoad_Transition` | A level transition carries state from another map. |
| `MapLoadType.BACKGROUND` | `MapLoad_Background` | A background or main-menu map is being loaded. |

Use the exported member when comparing or setting a map-load mode. Store the member name if the value needs to be persisted across SDK builds.

## Live view semantics

Each `GetGlobalVariables()` call creates a new JavaScript view. Every live access resolves the current `CGlobalVars` storage, so existing views follow the engine if it replaces the storage. In an isolated engine phase, a temporary write through one view is visible through the other.

```js
const { GetGlobalVariables } = require("globals");
const { LogInfo } = require("loggers");

const InspectLiveGlobalVariables = () => {
	const vecFailures = [];
	const FirstGlobalVariablesView = GetGlobalVariables();
	const unGlobalVariablesAddress = FirstGlobalVariablesView.Address;
	const SecondGlobalVariablesView = GetGlobalVariables();
	const flPreviousCurrentTime = FirstGlobalVariablesView.CurrentTime;

	try {
		if (FirstGlobalVariablesView.Address !== unGlobalVariablesAddress) {
			throw new Error("Current global storage changed before the temporary write.");
		}

		FirstGlobalVariablesView.CurrentTime = flPreviousCurrentTime + 0.125;
		if (SecondGlobalVariablesView.CurrentTime !== FirstGlobalVariablesView.CurrentTime) {
			throw new Error("Current-time write was not visible through the second view.");
		}

		LogInfo("GlobalLiveView CurrentTime=%s", String(SecondGlobalVariablesView.CurrentTime));
	} catch (Failure) {
		vecFailures.push(Failure);
	} finally {
		try {
			if (SecondGlobalVariablesView.Address !== unGlobalVariablesAddress) {
				throw new Error("Current global storage changed before current-time restoration.");
			}

			SecondGlobalVariablesView.CurrentTime = flPreviousCurrentTime;
			if (FirstGlobalVariablesView.CurrentTime !== flPreviousCurrentTime) {
				throw new Error("Current-time restoration failed.");
			}
		} catch (CleanupFailure) {
			vecFailures.push(CleanupFailure);
		}
	}

	if (vecFailures.length === 1) {
		throw vecFailures[0];
	}

	if (vecFailures.length > 1) {
		throw new AggregateError(vecFailures, "Current-time inspection and restoration failed.");
	}
};

InspectLiveGlobalVariables();
```

The view borrows the native storage. Already-read scalars and the saved `Address` retain the values from the time of the read. The `SDKBranch` string is build metadata on each view, stored as an own writable, enumerable, configurable data property. View creation defines that property directly, bypassing inherited setters and read-only properties.

Live property reads, writes, and available methods throw a JavaScript `Error` when the current native storage is unavailable.

Native getters and setters translate C++ failures during preparation, storage lookup, conversion, or result creation into operation-specific JavaScript errors. A native write completed before a later failure can persist. Use the availability and lifetime checks below for borrowed addresses. [Address safety](#strict-values-and-address-safety)

View creation and the available `IsClient`, `IsRemoteClient`, and `GetNetworkBase` methods also translate C++ failures into operation-specific JavaScript errors. The available methods are defined as own writable, enumerable, configurable data properties, bypassing inherited setters and read-only properties. Installation preserves the original JavaScript exception or execution termination, including when a C++ failure occurs during unwinding. SDK-dependent fields and methods are listed below. [Selected-SDK members](#selected-sdk-members)

## Mandatory properties

| Property | Type | Access | Native storage and use |
| --- | --- | --- | --- |
| `Address` | bigint | read-only | Native address of the current `CGlobalVars`. Use only with an API that explicitly accepts this layout. |
| `RealTime` | number | read/write | `CGlobalVarsBase::realtime`, real elapsed time in seconds. |
| `FrameCount` | integer | read/write | `CGlobalVarsBase::framecount`, engine frame counter. |
| `AbsoluteFrameTime` | number | read/write | `CGlobalVarsBase::absoluteframetime`, unscaled frame duration in seconds. |
| `CurrentTime` | number | read/write | `CGlobalVarsBase::curtime`, current simulation time in seconds. |
| `FrameTime` | number | read/write | `CGlobalVarsBase::frametime`, scaled simulation frame duration in seconds. |
| `MaximumClients` | integer | read/write | `CGlobalVarsBase::maxClients`, the current client-capacity field. A write changes the field alone. |
| `TickCount` | integer | read/write | `CGlobalVarsBase::tickcount`, current simulation tick. |
| `IntervalPerTick` | number | read/write | `CGlobalVarsBase::interval_per_tick`, seconds per simulation tick. |
| `InterpolationAmount` | number | read/write | `CGlobalVarsBase::interpolation_amount`, current interpolation fraction. |
| `SaveRestoreDataAddress` | bigint | read/write | Address of `CSaveRestoreData`, or `0n` for null. The setter checks the address representation and range. Supply a verified address to a live compatible object. |
| `MapName` | string | read-only | Current pooled `string_t` map name. |
| `MapVersion` | integer | read/write | Current map format/version value. |
| `StartSpot` | string | read-only | Current pooled `string_t` start landmark. |
| [`MapLoadType`](#maploadtype) | integer | read/write | One exact `MapLoadType` value. |
| `IsDeathmatch` | boolean | read/write | Current engine deathmatch mode flag. |
| `IsCooperative` | boolean | read/write | Current engine cooperative mode flag. |
| `IsTeamplay` | boolean | read/write | Current engine teamplay mode flag. |
| `MaximumEntities` | integer | read/write | Current entity-capacity field. A write changes the field alone. |

Source owns the pooled storage behind `MapName` and `StartSpot`. The accessor copies the string value into JavaScript.

### Tick and frame diagnostics

Use the inverse of `IntervalPerTick` for the tick rate. The inverse of `AbsoluteFrameTime` estimates frame rate from the last recorded frame duration.

```js
const { GetGlobalVariables } = require("globals");
const { LogInfo } = require("loggers");

const ReportTickAndFrameDiagnostics = () => {
	const GlobalVariables = GetGlobalVariables();
	if ((GlobalVariables.IntervalPerTick <= 0) || (GlobalVariables.AbsoluteFrameTime <= 0)) {
		throw new RangeError(`Invalid frame timing: IntervalPerTick=${GlobalVariables.IntervalPerTick}, AbsoluteFrameTime=${GlobalVariables.AbsoluteFrameTime}.`);
	}

	const flTickRate = 1 / GlobalVariables.IntervalPerTick;
	const flFrameRate = 1 / GlobalVariables.AbsoluteFrameTime;
	const TimingDiagnostics = {
		CurrentTime: GlobalVariables.CurrentTime,
		FrameRate: flFrameRate,
		InterpolationAmount: GlobalVariables.InterpolationAmount,
		TickRate: flTickRate,
	};
	LogInfo("GlobalTiming %s", JSON.stringify(TimingDiagnostics));

	const FrameDiagnostics = { FrameCount: GlobalVariables.FrameCount, TickCount: GlobalVariables.TickCount };
	if (Object.hasOwn(GlobalVariables, "SimulatedTicksThisFrame")) {
		FrameDiagnostics.SimulatedTicksThisFrame = GlobalVariables.SimulatedTicksThisFrame;
	}

	LogInfo("GlobalFrame %s", JSON.stringify(FrameDiagnostics));
};

ReportTickAndFrameDiagnostics();
```

### Map-load diagnostics

Resolve the current numeric map-load mode to its exported name for logging. Read `MapLoadFailed` when the selected SDK exposes that field.

```js
const { GetGlobalVariables, MapLoadType } = require("globals");
const { LogInfo } = require("loggers");

const ReportMapLoadDiagnostics = () => {
	const GlobalVariables = GetGlobalVariables();

	function IsCurrentMapLoadType(vecMapLoadTypeEntry) {
		const nMapLoadType = vecMapLoadTypeEntry[1];

		return nMapLoadType === GlobalVariables.MapLoadType;
	}

	const vecCurrentMapLoadTypeEntry = Object.entries(MapLoadType).find(IsCurrentMapLoadType);
	if (vecCurrentMapLoadTypeEntry === undefined) {
		throw new Error(`Unknown MapLoadType value: ${GlobalVariables.MapLoadType}.`);
	}

	const MapLoadDiagnostics = {
		MapVersion: GlobalVariables.MapVersion,
		MapLoadType: vecCurrentMapLoadTypeEntry[0],
		MapName: GlobalVariables.MapName,
		StartSpot: GlobalVariables.StartSpot,
	};
	if (Object.hasOwn(GlobalVariables, "MapLoadFailed")) {
		MapLoadDiagnostics.MapLoadFailed = GlobalVariables.MapLoadFailed;
	}

	LogInfo("GlobalMapLoad %s", JSON.stringify(MapLoadDiagnostics));
};

ReportMapLoadDiagnostics();
```

## Selected-SDK members

SourceJS installs these members when the selected HL2SDK branch declares the corresponding field or method.

| Property or method | Type | Access | Capability |
| --- | --- | --- | --- |
| `AbsoluteFrameStartTimeStandardDeviation` | number | read/write | Present when `CGlobalVarsBase::absoluteframestarttimestddev` exists. |
| `ServerCount` | integer | read/write | Present when `CGlobalVars::serverCount` exists. |
| `EdictArrayAddress` | bigint | read/write | Present when `CGlobalVars::pEdicts` exists. `0n` means null. Other values borrow the edict array. The setter validates the BigInt and process width. The caller must establish the array's type, extent, and lifetime. |
| `MapGroupName` | string | read-only | Present when `CGlobalVars::mapGroupName` exists. |
| `IsRemoteClient()` | function | call | Present when the selected `CGlobalVarsBase` declares `IsRemoteClient()`. |
| `SimulatedTicksThisFrame` | integer | read/write | Current simulation ticks for the frame, when exposed by the selected SDK. |
| `NetworkProtocol` | integer | read/write | Active network-protocol number, when exposed by the selected SDK. |
| `MapLoadFailed` | boolean | read/write | Whether the current map load failed, when exposed by the selected SDK. |
| `IsClient()` | function | call | Present when the selected `CGlobalVarsBase` declares `IsClient()`. |
| `GetNetworkBase(nTick, nEntityIndex)` | function | call | Present when the selected `CGlobalVarsBase` declares `GetNetworkBase()`. Both arguments are exact signed 32-bit integers. |

Check for an own property before using an optional member. For methods, also check that the value is callable.

```js
const { GetGlobalVariables } = require("globals");
const { LogInfo } = require("loggers");

const ReportGlobalVariableCapabilities = () => {
	const GlobalVariables = GetGlobalVariables();
	const GlobalVariableCapabilities = {
		HasAbsoluteFrameStartTimeStandardDeviation: Object.hasOwn(GlobalVariables, "AbsoluteFrameStartTimeStandardDeviation"),
		HasEdictArrayAddress: Object.hasOwn(GlobalVariables, "EdictArrayAddress"),
		HasGetNetworkBase: Object.hasOwn(GlobalVariables, "GetNetworkBase") && (typeof GlobalVariables.GetNetworkBase === "function"),
		HasIsClient: Object.hasOwn(GlobalVariables, "IsClient") && (typeof GlobalVariables.IsClient === "function"),
		HasMapGroupName: Object.hasOwn(GlobalVariables, "MapGroupName"),
		HasMapLoadFailed: Object.hasOwn(GlobalVariables, "MapLoadFailed"),
		HasNetworkProtocol: Object.hasOwn(GlobalVariables, "NetworkProtocol"),
		HasRemoteClient: Object.hasOwn(GlobalVariables, "IsRemoteClient") && (typeof GlobalVariables.IsRemoteClient === "function"),
		HasServerCount: Object.hasOwn(GlobalVariables, "ServerCount"),
		HasSimulatedTicksThisFrame: Object.hasOwn(GlobalVariables, "SimulatedTicksThisFrame"),
	};

	LogInfo("GlobalCapabilities %s", JSON.stringify(GlobalVariableCapabilities));
};

ReportGlobalVariableCapabilities();
```

## Methods

| Method | Return and contract |
| --- | --- |
| `IsClient()` | `boolean` from `CGlobalVarsBase::IsClient()` for the current engine process. |
| `GetNetworkBase(nTick, nEntityIndex)` | Signed integer network base computed synchronously. Both arguments must be exact signed 32-bit integers. The caller must validate any required entity existence or slot membership. |
| `IsRemoteClient()` | `boolean` from `CGlobalVarsBase::IsRemoteClient()` for the current engine process. |

These methods depend on the selected SDK. The example uses the current tick as input to `GetNetworkBase()` when that method is available. [Selected-SDK members](#selected-sdk-members)

```js
const { GetGlobalVariables } = require("globals");
const { LogInfo } = require("loggers");

const ReportGlobalNetworkDiagnostics = () => {
	const GlobalVariables = GetGlobalVariables();
	const NetworkDiagnostics = {};
	if (Object.hasOwn(GlobalVariables, "IsClient") && (typeof GlobalVariables.IsClient === "function")) {
		NetworkDiagnostics.IsClient = GlobalVariables.IsClient();
	}

	if (Object.hasOwn(GlobalVariables, "GetNetworkBase") && (typeof GlobalVariables.GetNetworkBase === "function")) {
		const nEntityIndex = 1;
		NetworkDiagnostics.NetworkBase = GlobalVariables.GetNetworkBase(GlobalVariables.TickCount, nEntityIndex);
	}

	if (Object.hasOwn(GlobalVariables, "IsRemoteClient") && (typeof GlobalVariables.IsRemoteClient === "function")) {
		NetworkDiagnostics.IsRemoteClient = GlobalVariables.IsRemoteClient();
	}

	LogInfo("GlobalNetwork %s", JSON.stringify(NetworkDiagnostics));
};

ReportGlobalNetworkDiagnostics();
```

## Strict values and address safety

- Floating-point setters require finite JavaScript numbers within the native `float` range. Conversion rounds to native `float`, so sufficiently small magnitudes may become zero. The caller must enforce domain constraints such as a positive tick interval.
- Integer setters and `GetNetworkBase()` arguments require exact signed 32-bit integers supplied as JavaScript numbers.
- Boolean setters require actual booleans. `0`, `1`, and strings are rejected.
- `MapLoadType` accepts only one of the four integer values exported by `MapLoadType`.
- Address setters accept only non-negative `bigint` values that fit the process's `uintptr_t` width. A negative or out-of-range address throws. `0n` represents a null address where the property permits it.

Run the rejection checks with live storage available in an isolated phase. A storage lookup failure can also throw during a write.

```js
"use strict";

const { GetGlobalVariables } = require("globals");
const { LogInfo } = require("loggers");

const VerifyInvalidGlobalVariableWrites = () => {
	const GlobalVariables = GetGlobalVariables();
	const vecInvalidGlobalVariableWrites = [
		["CurrentTime", "12.5"],
		["TickCount", 1.5],
		["MapLoadType", 99],
		["SaveRestoreDataAddress", -1n],
		["SaveRestoreDataAddress", 1],
	];
	if (Object.hasOwn(GlobalVariables, "MapLoadFailed")) {
		vecInvalidGlobalVariableWrites.push(["MapLoadFailed", 1]);
	}

	for (const vecInvalidPropertyEntry of vecInvalidGlobalVariableWrites) {
		const strPropertyName = vecInvalidPropertyEntry[0];
		const InvalidValue = vecInvalidPropertyEntry[1];
		let CaughtError = null;

		try {
			GlobalVariables[strPropertyName] = InvalidValue;
		} catch (ErrorValue) {
			CaughtError = ErrorValue;
		}

		if (!(CaughtError instanceof Error)) {
			throw new Error(`Property ${strPropertyName} did not reject ${String(InvalidValue)}.`);
		}

		LogInfo("GlobalRejectedWrite Property=%s Message=%s", strPropertyName, CaughtError.message);
	}
};

VerifyInvalidGlobalVariableWrites();
```

## Practical workflows

### Temporarily adjust timing and restore it

Capture the current timing fields before writing. The example verifies values after rounding to the native `float` representation. Cleanup tries each original value in reverse order, even when a write or verification fails partway through.

```js
const { GetGlobalVariables } = require("globals");

const VerifyTemporaryGlobalTiming = () => {
	const vecFailures = [];
	const GlobalVariables = GetGlobalVariables();
	const unGlobalVariablesAddress = GlobalVariables.Address;
	const PreviousGlobalTiming = {
		AbsoluteFrameTime: GlobalVariables.AbsoluteFrameTime,
		CurrentTime: GlobalVariables.CurrentTime,
		FrameTime: GlobalVariables.FrameTime,
		InterpolationAmount: GlobalVariables.InterpolationAmount,
		IntervalPerTick: GlobalVariables.IntervalPerTick,
		RealTime: GlobalVariables.RealTime,
	};

	const flTemporaryFrameInterval = 0.01;
	const TemporaryGlobalTiming = {
		AbsoluteFrameTime: Math.fround(flTemporaryFrameInterval),
		CurrentTime: Math.fround(PreviousGlobalTiming.CurrentTime + flTemporaryFrameInterval),
		FrameTime: Math.fround(flTemporaryFrameInterval),
		InterpolationAmount: Math.fround(0.5),
		IntervalPerTick: Math.fround(flTemporaryFrameInterval),
		RealTime: Math.fround(PreviousGlobalTiming.RealTime + flTemporaryFrameInterval),
	};

	try {
		if (GlobalVariables.Address !== unGlobalVariablesAddress) {
			throw new Error("Current global storage changed before the temporary write.");
		}

		Object.assign(GlobalVariables, TemporaryGlobalTiming);

		for (const vecTimingEntry of Object.entries(TemporaryGlobalTiming)) {
			const strPropertyName = vecTimingEntry[0];
			const flExpectedValue = vecTimingEntry[1];
			if (GlobalVariables[strPropertyName] !== flExpectedValue) {
				throw new Error(`Property ${strPropertyName} write did not reach CGlobalVars.`);
			}
		}
	} catch (Failure) {
		vecFailures.push(Failure);
	} finally {
		for (const vecTimingEntry of Object.entries(PreviousGlobalTiming).reverse()) {
			const strPropertyName = vecTimingEntry[0];
			const flExpectedValue = vecTimingEntry[1];

			try {
				if (GlobalVariables.Address !== unGlobalVariablesAddress) {
					throw new Error(`Current global storage changed before restoring ${strPropertyName}.`);
				}

				GlobalVariables[strPropertyName] = flExpectedValue;
				if (GlobalVariables[strPropertyName] !== flExpectedValue) {
					throw new Error(`Property ${strPropertyName} restoration failed.`);
				}
			} catch (CleanupFailure) {
				vecFailures.push(CleanupFailure);
			}
		}
	}

	if (vecFailures.length === 1) {
		throw vecFailures[0];
	}

	if (vecFailures.length > 1) {
		throw new AggregateError(vecFailures, "Temporary global writes and restoration failed.");
	}
};

VerifyTemporaryGlobalTiming();
```

### Verify integer setters without retaining changes

Exercise the integer setters by changing the frame and tick counters and writing captured values back to the other available integer fields. At the signed 32-bit maximum, subtract one to stay in range. The capacity, protocol, and server-count setters write individual fields without reconfiguring the engine.

```js
const { GetGlobalVariables } = require("globals");

const VerifyTemporaryGlobalIntegers = () => {
	const vecFailures = [];
	const GlobalVariables = GetGlobalVariables();
	const unGlobalVariablesAddress = GlobalVariables.Address;
	const PreviousGlobalIntegerValues = {
		FrameCount: GlobalVariables.FrameCount,
		MapVersion: GlobalVariables.MapVersion,
		MaximumClients: GlobalVariables.MaximumClients,
		MaximumEntities: GlobalVariables.MaximumEntities,
		TickCount: GlobalVariables.TickCount,
	};

	const vecOptionalIntegerPropertyNames = [
		"NetworkProtocol",
		"ServerCount",
		"SimulatedTicksThisFrame",
	];
	for (const strPropertyName of vecOptionalIntegerPropertyNames) {
		if (Object.hasOwn(GlobalVariables, strPropertyName)) {
			PreviousGlobalIntegerValues[strPropertyName] = GlobalVariables[strPropertyName];
		}
	}

	const nMaximumSigned32BitInteger = 2_147_483_647;
	const TemporaryGlobalIntegerValues = {
		...PreviousGlobalIntegerValues,
		FrameCount: (PreviousGlobalIntegerValues.FrameCount === nMaximumSigned32BitInteger) ? (PreviousGlobalIntegerValues.FrameCount - 1) : (PreviousGlobalIntegerValues.FrameCount + 1),
		TickCount: (PreviousGlobalIntegerValues.TickCount === nMaximumSigned32BitInteger) ? (PreviousGlobalIntegerValues.TickCount - 1) : (PreviousGlobalIntegerValues.TickCount + 1),
	};

	try {
		if (GlobalVariables.Address !== unGlobalVariablesAddress) {
			throw new Error("Current global storage changed before the temporary write.");
		}

		Object.assign(GlobalVariables, TemporaryGlobalIntegerValues);

		for (const vecIntegerEntry of Object.entries(TemporaryGlobalIntegerValues)) {
			const strPropertyName = vecIntegerEntry[0];
			const nExpectedValue = vecIntegerEntry[1];
			if (GlobalVariables[strPropertyName] !== nExpectedValue) {
				throw new Error(`Property ${strPropertyName} write did not reach CGlobalVars.`);
			}
		}
	} catch (Failure) {
		vecFailures.push(Failure);
	} finally {
		for (const vecIntegerEntry of Object.entries(PreviousGlobalIntegerValues).reverse()) {
			const strPropertyName = vecIntegerEntry[0];
			const nExpectedValue = vecIntegerEntry[1];

			try {
				if (GlobalVariables.Address !== unGlobalVariablesAddress) {
					throw new Error(`Current global storage changed before restoring ${strPropertyName}.`);
				}

				GlobalVariables[strPropertyName] = nExpectedValue;
				if (GlobalVariables[strPropertyName] !== nExpectedValue) {
					throw new Error(`Property ${strPropertyName} restoration failed.`);
				}
			} catch (CleanupFailure) {
				vecFailures.push(CleanupFailure);
			}
		}
	}

	if (vecFailures.length === 1) {
		throw vecFailures[0];
	}

	if (vecFailures.length > 1) {
		throw new AggregateError(vecFailures, "Temporary global writes and restoration failed.");
	}
};

VerifyTemporaryGlobalIntegers();
```

### Temporarily inspect mode transitions

Verify field writes using the `MapLoadType.TRANSITION` enum value and temporary mode flags. These writes change stored values. Engine map transitions are a separate operation.

```js
const { GetGlobalVariables, MapLoadType } = require("globals");
const { LogInfo } = require("loggers");

const VerifyTemporaryGlobalModes = () => {
	const vecFailures = [];
	const GlobalVariables = GetGlobalVariables();
	const unGlobalVariablesAddress = GlobalVariables.Address;
	const PreviousGlobalModes = {
		IsCooperative: GlobalVariables.IsCooperative,
		IsDeathmatch: GlobalVariables.IsDeathmatch,
		IsTeamplay: GlobalVariables.IsTeamplay,
		MapLoadType: GlobalVariables.MapLoadType,
	};

	const TemporaryGlobalModes = {
		IsCooperative: true,
		IsDeathmatch: false,
		IsTeamplay: true,
		MapLoadType: MapLoadType.TRANSITION,
	};
	if (Object.hasOwn(GlobalVariables, "MapLoadFailed")) {
		PreviousGlobalModes.MapLoadFailed = GlobalVariables.MapLoadFailed;
		TemporaryGlobalModes.MapLoadFailed = false;
	}

	try {
		if (GlobalVariables.Address !== unGlobalVariablesAddress) {
			throw new Error("Current global storage changed before the temporary write.");
		}

		Object.assign(GlobalVariables, TemporaryGlobalModes);

		for (const vecModeEntry of Object.entries(TemporaryGlobalModes)) {
			const strPropertyName = vecModeEntry[0];
			const ExpectedValue = vecModeEntry[1];
			if (GlobalVariables[strPropertyName] !== ExpectedValue) {
				throw new Error(`Property ${strPropertyName} mode write did not reach CGlobalVars.`);
			}
		}

		LogInfo("GlobalTemporaryModes %s", JSON.stringify(TemporaryGlobalModes));
	} catch (Failure) {
		vecFailures.push(Failure);
	} finally {
		for (const vecModeEntry of Object.entries(PreviousGlobalModes).reverse()) {
			const strPropertyName = vecModeEntry[0];
			const ExpectedValue = vecModeEntry[1];

			try {
				if (GlobalVariables.Address !== unGlobalVariablesAddress) {
					throw new Error(`Current global storage changed before restoring ${strPropertyName}.`);
				}

				GlobalVariables[strPropertyName] = ExpectedValue;
				if (GlobalVariables[strPropertyName] !== ExpectedValue) {
					throw new Error(`Property ${strPropertyName} restoration failed.`);
				}
			} catch (CleanupFailure) {
				vecFailures.push(CleanupFailure);
			}
		}
	}

	if (vecFailures.length === 1) {
		throw vecFailures[0];
	}

	if (vecFailures.length > 1) {
		throw new AggregateError(vecFailures, "Temporary global writes and restoration failed.");
	}
};

VerifyTemporaryGlobalModes();
```

### Inspect native addresses without replacing ownership

Inspect the borrowed addresses and verify each setter with a same-value write during an isolated engine phase. The log converts `bigint` values to decimal strings for JSON.

```js
const { GetGlobalVariables } = require("globals");
const { LogInfo } = require("loggers");

const InspectGlobalAddresses = () => {
	const GlobalVariables = GetGlobalVariables();
	const GlobalAddressInformation = {
		GlobalVariablesAddress: GlobalVariables.Address,
		SaveRestoreDataAddress: GlobalVariables.SaveRestoreDataAddress,
	};
	if (Object.hasOwn(GlobalVariables, "EdictArrayAddress")) {
		GlobalAddressInformation.EdictArrayAddress = GlobalVariables.EdictArrayAddress;
	}

	if (GlobalVariables.Address !== GlobalAddressInformation.GlobalVariablesAddress) {
		throw new Error("Current global storage changed before the SaveRestoreDataAddress write.");
	}

	GlobalVariables.SaveRestoreDataAddress = GlobalAddressInformation.SaveRestoreDataAddress;
	if (GlobalVariables.SaveRestoreDataAddress !== GlobalAddressInformation.SaveRestoreDataAddress) {
		throw new Error("Same-value write to SaveRestoreDataAddress failed.");
	}

	if (Object.hasOwn(GlobalAddressInformation, "EdictArrayAddress")) {
		if (GlobalVariables.Address !== GlobalAddressInformation.GlobalVariablesAddress) {
			throw new Error("Current global storage changed before the EdictArrayAddress write.");
		}

		GlobalVariables.EdictArrayAddress = GlobalAddressInformation.EdictArrayAddress;
		if (GlobalVariables.EdictArrayAddress !== GlobalAddressInformation.EdictArrayAddress) {
			throw new Error("Same-value write to EdictArrayAddress failed.");
		}
	}

	const GlobalAddressReport = {
		GlobalVariablesAddress: GlobalAddressInformation.GlobalVariablesAddress.toString(),
		SaveRestoreDataAddress: GlobalAddressInformation.SaveRestoreDataAddress.toString(),
	};
	if (Object.hasOwn(GlobalAddressInformation, "EdictArrayAddress")) {
		GlobalAddressReport.EdictArrayAddress = GlobalAddressInformation.EdictArrayAddress.toString();
	}

	LogInfo("GlobalAddresses %s", JSON.stringify(GlobalAddressReport));
};

InspectGlobalAddresses();
```

The setters leave address ownership with the engine. Keep the example isolated from engine callbacks and storage replacement. The guards detect a change of storage address. Reusing the same address for different storage can still invalidate a captured value.

### Pair a bounded timing override with cleanup

Call both helpers synchronously in one isolated engine phase. Complete cleanup before the next frame, a map change, plugin unload, or asynchronous work. The restore guard checks the current storage address immediately before the write. Keep the scope isolated from storage reuse at the same address too.

```js
const { GetGlobalVariables } = require("globals");
const { LogInfo } = require("loggers");

const GlobalVariables = GetGlobalVariables();
let flPreviousCurrentTime = 0;
let unCurrentTimeOverrideAddress = 0n;
let bCurrentTimeOverrideActive = false;

function BeginCurrentTimeOverride() {
	if (bCurrentTimeOverrideActive) {
		throw new Error("Current-time override is already active.");
	}

	unCurrentTimeOverrideAddress = GlobalVariables.Address;
	flPreviousCurrentTime = GlobalVariables.CurrentTime;

	if (GlobalVariables.Address !== unCurrentTimeOverrideAddress) {
		throw new Error("Current global storage changed before the timing override.");
	}

	bCurrentTimeOverrideActive = true;
	GlobalVariables.CurrentTime = 0;
	if (GlobalVariables.CurrentTime !== 0) {
		throw new Error("Current-time override failed.");
	}
}

function EndCurrentTimeOverride() {
	if (!bCurrentTimeOverrideActive) {
		return;
	}

	if (GlobalVariables.Address !== unCurrentTimeOverrideAddress) {
		throw new Error("Current global storage changed; refusing to restore an old timing value into replacement storage.");
	}

	GlobalVariables.CurrentTime = flPreviousCurrentTime;
	if (GlobalVariables.CurrentTime !== flPreviousCurrentTime) {
		throw new Error("Current-time override restoration failed.");
	}

	bCurrentTimeOverrideActive = false;
}

const vecCurrentTimeOverrideFailures = [];
const bCurrentTimeOverridePreviouslyActive = bCurrentTimeOverrideActive;

try {
	BeginCurrentTimeOverride();
	LogInfo("GlobalCurrentTimeOverride CurrentTime=%s", String(GlobalVariables.CurrentTime));
} catch (Failure) {
	vecCurrentTimeOverrideFailures.push(Failure);
} finally {
	if (!bCurrentTimeOverridePreviouslyActive) {
		try {
			EndCurrentTimeOverride();
		} catch (CleanupFailure) {
			vecCurrentTimeOverrideFailures.push(CleanupFailure);
		}
	}
}

if (vecCurrentTimeOverrideFailures.length === 1) {
	throw vecCurrentTimeOverrideFailures[0];
}

if (vecCurrentTimeOverrideFailures.length > 1) {
	throw new AggregateError(vecCurrentTimeOverrideFailures, "Current-time override and restoration failed.");
}
```

The caller records whether an override was already active and only attempts cleanup for its own override. A failed restoration keeps the active flag set. Resolve the cleanup failure and check storage lifetime before starting another override. When both the operation and restoration fail, the example reports both errors in attempt order.

## Lifecycle and related modules

- Use this synchronous API on the game thread while SourceJS and the engine interfaces are active. Discard the borrowed view on plugin unload.
- Pair temporary writes with `finally` in the same controlled engine phase. Complete restoration before the next frame or any asynchronous work.
- The engine server facade provides the same live view through `GetGlobalVariables()`, along with higher-level server operations. [Engine server API](engines-server.md)
- Use tick listeners to schedule work at a later tick. [Tick listeners](listeners-tick.md)
- For ordinary timing and map-state work, use the named accessors. Use the borrowed `bigint` address only with an operation that needs the native layout. [Memory API](memory.md)

On a live view, inspect the `writable` flag to distinguish read-only and writable native fields. V8 exposes these fields through data-property descriptors.

```js
const { GetGlobalVariables } = require("globals");
const { LogInfo } = require("loggers");

const ReportReadOnlyGlobalProperties = () => {
	const GlobalVariables = GetGlobalVariables();
	const MapNamePropertyDescriptor = Object.getOwnPropertyDescriptor(GlobalVariables, "MapName");
	const AddressPropertyDescriptor = Object.getOwnPropertyDescriptor(GlobalVariables, "Address");
	if ((MapNamePropertyDescriptor === undefined) || (AddressPropertyDescriptor === undefined)) {
		throw new Error("Mandatory global property descriptor is missing.");
	}

	const ReadOnlyPropertyReport = {
		MapNameWritable: MapNamePropertyDescriptor.writable === true,
		AddressWritable: AddressPropertyDescriptor.writable === true,
	};
	LogInfo("GlobalReadOnlyProperties %s", JSON.stringify(ReadOnlyPropertyReport));
};

ReportReadOnlyGlobalProperties();
```
