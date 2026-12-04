# `require("interfaces")`

> AI navigation: the contents link to the connected interface inventory, exact-name lookup, and borrowed address lifetime.

`interfaces` exposes the Source 1 interfaces that SourceJS connected during VSP startup. The JavaScript package exports the native object backed by `EngineInterfaces`. [Package entry point](../../packages/sourcejs/interfaces.js)

The inventory contains the successful connections requested by SourceJS from the selected SDK's engine and game-server factories.

## Contents

- [Import and exports](#import-and-exports)
- [Interface names](#interface-names)
- [Interface records](#interface-records)
- [Strict lookup behavior](#strict-lookup-behavior)
- [Practical workflows](#practical-workflows)
- [Address and lifecycle safety](#address-and-lifecycle-safety)

## Import and exports

Report the connected names. The example groups names by recognizable prefixes for display.

```js
const { GetAllInterfaceNames } = require("interfaces");
const { LogInfo } = require("loggers");

const ReportInterfaceNames = () => {
	function IsEngineInterfaceName(strInterfaceName) {
		return strInterfaceName.startsWith("VEngine");
	}

	function IsGameServerInterfaceName(strInterfaceName) {
		return strInterfaceName.startsWith("Server") || strInterfaceName.startsWith("Player");
	}

	const vecInterfaceNames = GetAllInterfaceNames();
	const InterfaceInventory = {
		EngineInterfaceNames: vecInterfaceNames.filter(IsEngineInterfaceName),
		GameServerInterfaceNames: vecInterfaceNames.filter(IsGameServerInterfaceName),
		InterfaceCount: vecInterfaceNames.length,
	};
	LogInfo("Connected interface inventory " + JSON.stringify(InterfaceInventory));
};

ReportInterfaceNames();
```

| Export | Contract |
| --- | --- |
| `GetAllInterfaceNames()` | Returns a new array containing the exact names of currently connected interfaces. |
| `GetInterfaceRecord(strInterfaceName)` | Returns the exact connected interface record or `null` when that name was not loaded. |

Both operations query the current registry synchronously on the game thread. `GetAllInterfaceNames()` takes no arguments. Pass the exact interface name to `GetInterfaceRecord()`. The native callbacks ignore extra arguments.

Examples send complete diagnostic strings through `loggers.LogInfo`. Hexadecimal address text is only a logging presentation; API record addresses remain `bigint` values.

## Interface names

`GetAllInterfaceNames()` returns a fresh array of strings in first successful registration order, with one entry per name. You can sort or edit the array locally. The following prefixes may appear, depending on the selected SDK.

- `VEngineServer...`
- `GAMEEVENTSMANAGER...`
- `IEngineSoundServer...`
- `EngineTraceServer...`
- `VEngineServerStringTable...`
- `ServerGameDLL...`
- `VSERVERTOOLS...`
- `MDLCache...`
- `VFileSystem...`
- `ISERVERPLUGINHELPERS...`
- `VoiceServer...`
- `VPhysics...`
- `PlayerInfoManager...`
- `VEngineCvar...`

Read exact version suffixes from the running registry. This example reports the first registered version of `VEngineServer` and matches a numeric suffix to exclude related families such as `VEngineServerStringTable`.

```js
const { GetAllInterfaceNames, GetInterfaceRecord } = require("interfaces");
const { LogInfo } = require("loggers");

const ReportEngineServerInterface = () => {
	function IsEngineServerInterfaceName(strInterfaceName) {
		return /^VEngineServer[0-9]+$/.test(strInterfaceName);
	}

	const strEngineServerInterfaceName = GetAllInterfaceNames().find(IsEngineServerInterfaceName);
	if (strEngineServerInterfaceName === undefined) {
		throw new Error("VEngineServer is not connected.");
	}

	const EngineServerInterfaceRecord = GetInterfaceRecord(strEngineServerInterfaceName);
	if (EngineServerInterfaceRecord === null) {
		throw new Error(`${strEngineServerInterfaceName} disappeared from the registry.`);
	}

	LogInfo("Connected engine server interface Name=" + JSON.stringify(EngineServerInterfaceRecord.Name));
};

ReportEngineServerInterface();
```

## Interface records

`GetInterfaceRecord(strInterfaceName)` returns `null` for a missing connection or a fresh plain record with three own data properties.

| Property | Type | Contract |
| --- | --- | --- |
| `Name` | string | The exact registry key used for this lookup. |
| `Available` | boolean | Always `true` for a returned record; an unavailable name returns `null`. |
| `Address` | bigint | Non-zero native address of the interface object. |

```js
const { GetAllInterfaceNames, GetInterfaceRecord } = require("interfaces");
const { LogInfo } = require("loggers");

const ReportFirstInterface = () => {
	const vecInterfaceNames = GetAllInterfaceNames();
	if (vecInterfaceNames.length === 0) {
		throw new Error("No SourceJS engine interfaces are connected.");
	}

	const InterfaceRecord = GetInterfaceRecord(vecInterfaceNames[0]);
	if (InterfaceRecord === null) {
		throw new Error(`${vecInterfaceNames[0]} disappeared from the registry.`);
	}

	const InterfaceReport = {
		Available: InterfaceRecord.Available,
		Address: "0x" + InterfaceRecord.Address.toString(16).toUpperCase(),
		Name: InterfaceRecord.Name,
	};
	LogInfo("Connected interface " + JSON.stringify(InterfaceReport));
};

ReportFirstInterface();
```

Successive lookups of an unchanged entry return distinct records with the same native address. Editing a record changes only that snapshot. Its `Available` and `Address` fields reflect the lookup at creation. Recheck the registry before using the borrowed address after a lifecycle change. [Address lifetime](#address-and-lifecycle-safety)

## Strict lookup behavior

`GetInterfaceRecord(strInterfaceName)` requires a non-empty primitive JavaScript string. Missing arguments, empty strings, and values of other types throw a JavaScript `Error`. A valid unknown name returns `null`.

Lookup is case-sensitive and uses the complete UTF-8-encoded name, including whitespace and embedded NUL bytes. In a capability check, treat `null` as a missing connection and allow validation or native-operation errors to propagate.

```js
const { GetAllInterfaceNames, GetInterfaceRecord } = require("interfaces");
const { LogInfo } = require("loggers");

const ReportVoiceServerCapability = () => {
	function IsVoiceServerInterfaceName(strInterfaceName) {
		return /^VoiceServer[0-9]+$/.test(strInterfaceName);
	}

	const strVoiceServerInterfaceName = GetAllInterfaceNames().find(IsVoiceServerInterfaceName);
	const UnknownInterfaceRecord = GetInterfaceRecord("SourceJSUnknownInterface999");
	const VoiceServerInterfaceRecord = (strVoiceServerInterfaceName === undefined) ? null : GetInterfaceRecord(strVoiceServerInterfaceName);

	LogInfo("Interface capability " + JSON.stringify({ HasVoiceServerInterface: VoiceServerInterfaceRecord !== null, UnknownInterfaceRecord }));
};

ReportVoiceServerCapability();
```

## Practical workflows

### Require one interface with an actionable error

Use an exact-name lookup when the plugin requires a particular interface. The example resolves the first connected event-manager version for reporting and includes the required name in a lookup failure.

```js
const { GetAllInterfaceNames, GetInterfaceRecord } = require("interfaces");
const { LogInfo } = require("loggers");

const ReportRequiredEventManagerInterface = () => {
	function RequireInterfaceRecord(strInterfaceName) {
		const EngineInterfaceRecord = GetInterfaceRecord(strInterfaceName);
		if (EngineInterfaceRecord === null) {
			throw new Error(`Required engine interface is unavailable: ${strInterfaceName}.`);
		}

		return EngineInterfaceRecord;
	}

	function IsEventManagerInterfaceName(strInterfaceName) {
		return /^GAMEEVENTSMANAGER[0-9]+$/.test(strInterfaceName);
	}

	const strEventManagerInterfaceName = GetAllInterfaceNames().find(IsEventManagerInterfaceName);
	if (strEventManagerInterfaceName === undefined) {
		throw new Error("GAMEEVENTSMANAGER is not connected.");
	}

	const EventManagerInterfaceRecord = RequireInterfaceRecord(strEventManagerInterfaceName);
	LogInfo("Connected event manager interface Address=0x" + EventManagerInterfaceRecord.Address.toString(16).toUpperCase());
};

ReportRequiredEventManagerInterface();
```

For optional features, handle the missing connection as a capability check. [Strict lookup behavior](#strict-lookup-behavior)

### Group the current inventory by subsystem

Group names by recognizable prefixes for diagnostics. The groups are display categories based on naming conventions.

```js
const { GetAllInterfaceNames } = require("interfaces");
const { LogInfo } = require("loggers");

const ReportInterfaceGroups = () => {
	const InterfaceGroups = {
		EngineInterfaceNames: [],
		GameServerInterfaceNames: [],
		OtherInterfaceNames: [],
	};
	for (const strInterfaceName of GetAllInterfaceNames()) {
		if (/^(VEngine|GAMEEVENT|IEngineSound|EngineTrace|VoiceServer)/.test(strInterfaceName)) {
			InterfaceGroups.EngineInterfaceNames.push(strInterfaceName);

		} else if (/^(ServerGameDLL|VSERVERTOOLS|PlayerInfoManager)/.test(strInterfaceName)) {
			InterfaceGroups.GameServerInterfaceNames.push(strInterfaceName);

		} else {
			InterfaceGroups.OtherInterfaceNames.push(strInterfaceName);
		}
	}

	LogInfo("Connected interface groups " + JSON.stringify(InterfaceGroups));
};

ReportInterfaceGroups();
```

### Select a loaded version by prefix

```js
const { GetAllInterfaceNames, GetInterfaceRecord } = require("interfaces");
const { LogInfo } = require("loggers");

const ReportModelCacheInterface = () => {
	function GetInterfaceRecordByPrefix(strInterfaceNamePrefix) {
		function HasInterfaceNamePrefix(strInterfaceName) {
			return strInterfaceName.startsWith(strInterfaceNamePrefix);
		}

		const vecMatchingInterfaceNames = GetAllInterfaceNames().filter(HasInterfaceNamePrefix);
		if (vecMatchingInterfaceNames.length === 0) {
			return null;
		}

		if (vecMatchingInterfaceNames.length !== 1) {
			throw new Error(`Ambiguous interface prefix: ${strInterfaceNamePrefix}; Matches=${vecMatchingInterfaceNames.join(", ")}.`);
		}

		return GetInterfaceRecord(vecMatchingInterfaceNames[0]);
	}

	const ModelCacheInterfaceRecord = GetInterfaceRecordByPrefix("MDLCache");
	if (ModelCacheInterfaceRecord === null) {
		throw new Error("MDLCache is not connected.");
	}

	LogInfo("Connected model cache interface Address=0x" + ModelCacheInterfaceRecord.Address.toString(16).toUpperCase());
};

ReportModelCacheInterface();
```

The helper looks up an interface when exactly one loaded name matches. Zero matches return `null`, and multiple matches throw with the candidate names. A shared prefix can span families such as `VEngineServer` and `VEngineServerStringTable`. Check the exact selected name against the SDK or GameData ABI contract before using its address. [Numeric-version matching](#interface-names)

### Inspect the native virtual-table address

During an active engine phase, inspect the table address for a connected event-manager interface with the expected SDK layout.

```js
const { GetAllInterfaceNames, GetInterfaceRecord } = require("interfaces");
const { LogInfo } = require("loggers");
const { VirtualTable } = require("memory/helpers");

const ReportEventManagerVirtualTable = () => {
	function IsEventManagerInterfaceName(strInterfaceName) {
		return /^GAMEEVENTSMANAGER[0-9]+$/.test(strInterfaceName);
	}

	const strEventManagerInterfaceName = GetAllInterfaceNames().find(IsEventManagerInterfaceName);
	if (strEventManagerInterfaceName === undefined) {
		throw new Error("GAMEEVENTSMANAGER is not connected.");
	}

	const EventManagerInterfaceRecord = GetInterfaceRecord(strEventManagerInterfaceName);
	if (EventManagerInterfaceRecord === null) {
		throw new Error(`${strEventManagerInterfaceName} disappeared from the registry.`);
	}

	const unVirtualTableAddress = VirtualTable(EventManagerInterfaceRecord.Address);
	if ((typeof unVirtualTableAddress !== "bigint") || (unVirtualTableAddress <= 0n)) {
		throw new Error(`Invalid virtual-table address: ${unVirtualTableAddress}.`);
	}

	const strInterfaceAddress = EventManagerInterfaceRecord.Address.toString(16).toUpperCase();
	const strVirtualTableAddress = unVirtualTableAddress.toString(16).toUpperCase();
	LogInfo(`Connected event manager interface Address=0x${strInterfaceAddress} VirtualTableAddress=0x${strVirtualTableAddress}`);
};

ReportEventManagerVirtualTable();
```

The virtual-table address is borrowed from the engine. A callable entry requires the exact selected-SDK index and ABI. [Managed hook lifecycle](memory-hooks.md)

## Address and lifecycle safety

- `Address` is a `bigint` borrowing an interface from the engine or game server. Ownership stays with the native provider, which controls the object's lifetime.
- Name arrays have own indexed data properties. Records have own `Name`, `Available`, and `Address` data properties. Result construction defines these properties directly, bypassing inherited setters.
- C++ exceptions become JavaScript errors at the callback boundary. An ordinary lookup miss returns `null`.
- Call these synchronous APIs from the active SourceJS context on the game thread. Validate the selected SDK's layout, ABI, and object lifetime before using an address.
- Disconnect clears the native registry. While the context is still callable, fresh queries return an empty array or `null`. Previously returned objects retain their snapshot values. Discard saved addresses on SourceJS unload, engine shutdown, or a plugin reload that discards the runtime.
- Use typed operations when available. [Engine server](engines-server.md) | [Events](events.md) | [Physics](physics.md) | [Cvars](cvars.md) | [Filesystem](filesystem.md)
