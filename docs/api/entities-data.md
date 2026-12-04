# `require("entities/data")`

> Navigation: read Ownership and lifecycle before editing cached records. Files and SDK routing explains which profiles load for a branch. Descriptor records defines the metadata returned by the lookup functions.

The [`entities/data` package](../../packages/sourcejs/entities/data.js) loads
entity metadata from `addons/sourcejs/data/sourcejs/entities`. It merges the
required common files with the groups selected for one Source 1 SDK branch.
The lookup functions expose the resulting class and member descriptors as
mutable cached JavaScript records.

## Table of contents

- [Import](#import)
- [Ownership and lifecycle](#ownership-and-lifecycle)
- [Files and SDK routing](#files-and-sdk-routing)
- [Class records](#class-records)
- [Descriptor records](#descriptor-records)
- [API reference](#api-reference)
- [Practical workflows](#practical-workflows)
- [Errors and common mistakes](#errors-and-common-mistakes)

## Import

The module has exactly these 17 exports:

```js
const {
	ClearEntityDataCache,
	GetEntityBasedAttributeDescriptor,
	GetEntityClassData,
	GetEntityClassDataNames,
	GetEntityDataGroups,
	GetEntityDataPath,
	GetEntityDataSection,
	GetEntityFunctionDescriptor,
	GetEntityInputDescriptor,
	GetEntityInstanceAttributeDescriptor,
	GetEntityKeyValueDescriptor,
	GetEntityPropertyDescriptor,
	GetEntityVirtualFunctionDescriptor,
	GetSupportedEntityDataGroups,
	GetSupportedEntityDataSDKBranches,
	HasEntityClassData,
	LoadEntityData,
} = require("entities/data");
```

## Ownership and lifecycle

Each plugin context has its own module caches:

- One index record loaded from `index.json`.
- One merged class map per loaded SDK branch.

`LoadEntityData(strSDKBranch)` returns the cached object for that branch until
the cache is cleared. A successful `GetEntityClassData()`, `GetEntityDataSection()`,
or descriptor lookup returns a record from that object. That plugin's later
reads see any mutations to the record immediately.

Index and profile cache misses read files synchronously. Coordinate reloads
with the consumers that will reacquire their records.

`ClearEntityDataCache()` drops the module's references to every branch map
and the cached index. Objects already held by plugin code retain their contents. The next
index or branch lookup reads the files it needs and constructs new records.

Restore temporary metadata edits in `finally` so later lookups in the same
context recover the prior values.

## Files and SDK routing

### Data root

`GetEntityDataPath(strEntityDataPath = "index.json")` returns a string made by
joining `paths.SOURCE_DATA_ROOT`, `entities`, and `strEntityDataPath` with forward
slashes.

The join preserves a valid leading UNC pair such as `//server/share`. It formats
the path and leaves containment to the caller. Supply trusted relative profile
paths.

Typical installed paths are:

```text
addons/sourcejs/data/sourcejs/entities/index.json
addons/sourcejs/data/sourcejs/entities/CBaseEntity.ini
addons/sourcejs/data/sourcejs/entities/orangebox/CBaseEntity.ini
addons/sourcejs/data/sourcejs/entities/csgo/CCSPlayer.ini
```

On a cache miss the loader reads the index and the INI files for the selected
groups. A missing index entry for that route or a missing selected file throws.

### Supported branches

`GetSupportedEntityDataSDKBranches()` returns the shared, frozen array of Source 1
SDK branch names supported by the loader.

```text
bgt, blade, bms, contagion, csgo, css, darkm, dods, doi, episode1,
eye, gmod, hl2dm, insurgency, l4d, l4d2, mcv, nucleardawn,
orangebox, portal2, pvkii, sdk2013, swarm, tf2
```

### Group order

`GetEntityDataGroups(strSDKBranch?)` trims and lowercases the branch name. It
uses the active branch when omitted and throws for an unsupported branch. The
returned array starts with `common`, followed by the configured groups. The
loader merges files in that order, so later groups can override common fields.

| Branches | Groups after `common` |
| --- | --- |
| `bms` | `bms` |
| `csgo` | `csgo` |
| `css` | `orangebox`, `orangebox/cstrike` |
| `dods` | `orangebox`, `orangebox/dod` |
| `gmod` | `gmod` |
| `hl2dm` | `orangebox`, `orangebox/hl2mp` |
| `l4d2` | `l4d2` |
| `orangebox`, `sdk2013` | `orangebox` |
| `tf2` | `orangebox`, `orangebox/tf` |
| Other supported branches | no branch-specific group |

`GetSupportedEntityDataGroups()` returns a new array of all group keys from
the cached index, including groups unused by the installed branch routes.

## Class records

`LoadEntityData(strSDKBranch?)` returns a null-prototype object keyed by SDK
class name. Each class record has the following fields.

| Field | Type | Meaning |
| --- | --- | --- |
| `ClassName` | string | Class name derived from the INI filename. |
| `Binary` | string | Profile binary for function descriptors. Defaults to `server`. |
| `ServerCheckEnabled` | boolean | Profile setting for server-side signature checking. Defaults to `true`. |
| `BasedAttributes` | object | Normalized `based_attribute` descriptors. |
| `Functions` | object | Signature/symbol-based function descriptors. |
| `Inputs` | object | Entity input names and optional type metadata. |
| `InstanceAttributes` | object | Typed fields at fixed byte offsets from the native entity address. |
| `KeyValues` | object | Hammer/engine KeyValue descriptors. |
| `Properties` | object | Sendprop/datamap property paths. |
| `VirtualFunctions` | object | Virtual-table offsets and call metadata. |

Each of the seven descriptor maps has a null prototype. It is empty when the
selected profile contributes no members to that section.

For example, the TF2 `CBaseEntity` record merges the common, `orangebox`, and
`orangebox/tf` files in that order. The common file contributes inputs and
KeyValues. `orangebox/CBaseEntity.ini` adds virtual functions and another input.
`orangebox/tf/CBaseEntity.ini` supplies TF2-specific virtual-function offsets.

The loader merges descriptor maps by name. When two descriptors share a name,
later fields replace earlier fields and omitted fields retain their earlier
values. Each file assigns the class-level `Binary` and `ServerCheckEnabled`
values after applying defaults. A later file that omits these settings resets
them to `server` and `true`.

## Descriptor records

Outside double quotes, `#` starts a comment and the rest of the line is discarded.
Inside a quoted value, `\"` represents a quote and `\\` represents a backslash.

### Simple entries

Use a nonempty string value when the descriptor only needs a name.

```ini
[input]
	AddContext = AddContext
```

The loader uses the INI key to look up this input and stores the value in
the descriptor's `Name` field.

```js
const InputDescriptor = { Name: "AddContext", Section: "Input" };
```

### Nested entries

Use a nested section for a descriptor with multiple fields. The loader maps
recognized INI fields to the PascalCase names on the cached record.

```ini
[virtual_function]
	[[SetModel]]
		offset_linux = 27
		offset_windows = 26
		arguments = string
```

The loader produces this record.

```js
const VirtualFunctionDescriptor = {
	Name: "SetModel",
	Section: "VirtualFunction",
	Arguments: ["string"],
	OffsetLinux: 27,
	OffsetWindows: 26,
};
```

Every normalized descriptor contains `Name` and `Section`. The loader adds
the remaining fields when the INI entry supplies their values.

| Field | Type | Meaning |
| --- | --- | --- |
| `Name` | string | Public descriptor name or underlying property/input name. |
| `Section` | string | `BasedAttribute`, `Function`, `Input`, `InstanceAttribute`, `KeyValue`, `Property`, or `VirtualFunction`. |
| `Type` | string | Data type for a property, input, KeyValue, instance attribute, or based attribute. |
| `ReturnType` | string | Function or virtual-function return data type. |
| `Arguments` | string[] | Ordered function or virtual-function argument data types. |
| `Documentation` | string | Human-readable descriptor documentation. |
| `IdentifierWindows` | string | Windows signature or symbol identifier. |
| `IdentifierLinux` | string | Linux signature or symbol identifier. |
| `OffsetWindows` | number | Windows virtual-table index, or byte offset for an instance attribute. |
| `OffsetLinux` | number | Linux virtual-table index, or byte offset for an instance attribute. |
| `Base` | string | Base property used by a based attribute. |
| `Offset` | number | Byte offset relative to `Base` for a based attribute, or relative to the entity instance for an instance attribute. |

The loader discards unknown fields. It validates data-type names, argument
lists, and instance-attribute offsets. It copies fields such as identifiers and
based-attribute or virtual-table offsets as parsed. Check the selected values
against the current platform and native ABI before using them.

### Instance attributes

The `[instance_attribute]` section describes typed fields at byte offsets
relative to the entity. This profile describes the CS:GO sensor grenade timer
on both platforms.

```ini
[instance_attribute]
	[[Timer]]
		offset_windows = 0x570
		offset_linux = 0x588
		type = float
```

```js
const { GetEntityInstanceAttributeDescriptor } = require("entities/data");
const { LogInfo } = require("loggers");

const TimerInstanceAttributeDescriptor = GetEntityInstanceAttributeDescriptor("CSensorGrenadeProjectile", "Timer", "csgo");
if (TimerInstanceAttributeDescriptor === null) {
	throw new Error("The CS:GO sensor grenade profile has no Timer descriptor.");
}

LogInfo("%j", {
	Operation: "InspectEntityInstanceAttribute",
	LinuxByteOffset: TimerInstanceAttributeDescriptor.OffsetLinux,
	Type: TimerInstanceAttributeDescriptor.Type,
	WindowsByteOffset: TimerInstanceAttributeDescriptor.OffsetWindows,
});
```

The loader accepts `number` values and hexadecimal integer strings for offsets.
It returns a nonnegative safe-integer `number` for each supplied offset. Other
input forms throw `TypeError`. Negative, fractional, non-finite, or out-of-range
numbers throw `RangeError`.

Each value counts bytes relative to the entity. Check the current platform,
entity lifetime, and field bounds before using this metadata for native access.

### Type normalization

Use the compact lowercase names for new profiles. The loader trims whitespace,
accepts the exact legacy names below, and returns the canonical value. Preserve
the file-format spelling of section tags and nested keys.

| Legacy profile type | Canonical profile type / descriptor value |
| --- | --- |
| `BOOL` | `bool` |
| `Color` | `color` |
| `FLOAT` | `float` |
| `INT` | `int` |
| `ADDRESS` | `address` |
| `QAngle` | `qangle` |
| `SHORT` | `short` |
| `STRING` | `string` |
| `STRING_ARRAY` | `stringarray` |
| `UINT` | `uint` |
| `Vector` | `vector` |

An unknown type name throws `TypeError` during loading. The loader accepts an
array or comma-separated string for argument types, discards empty entries,
and returns the remaining canonical names in declaration order.

The CS:GO `CBaseEntity.Teleport` virtual-function descriptor declares `["address", "address", "address", "bool"]`
for position, angles, velocity, and the engine's boolean parameter.
Callers of the CS:GO raw descriptor must provide it explicitly. Select the
descriptor for the active branch.

## API reference

### Cache and paths

| Function | Result |
| --- | --- |
| `GetEntityDataPath(strEntityDataPath = "index.json")` | Joined path string with the entity-data prefix. See [Data root](#data-root) for the path contract. |
| `ClearEntityDataCache()` | Drops the cached index and branch maps. Returns `undefined`. |

### Inventory and loading

| Function | Result |
| --- | --- |
| `GetSupportedEntityDataSDKBranches()` | Shared frozen array of all 24 supported Source 1 branch names. |
| `GetSupportedEntityDataGroups()` | New array of group names from the cached index. |
| `GetEntityDataGroups(strSDKBranch?)` | New array containing `common` followed by the configured branch groups. |
| `LoadEntityData(strSDKBranch?)` | Shared merged class map for the branch. |
| `GetEntityClassDataNames(strSDKBranch?)` | New array of keys in the current class map. |

Omitting `strSDKBranch` selects the active global SDK branch. The loader trims
and lowercases the name. A non-string or empty result throws `TypeError`. An
unsupported name throws `RangeError`. For Left 4 Dead 2, the branch name is
`l4d2`.

### Class and section lookup

| Function | Result |
| --- | --- |
| `HasEntityClassData(strEntityClassName, strSDKBranch?)` | Boolean indicating whether the merged map owns the exact class key. |
| `GetEntityClassData(strEntityClassName, strSDKBranch?)` | Live class record or `null`. |
| `GetEntityDataSection(strEntityClassName, strEntityDataSectionName, strSDKBranch?)` | Live section object or `null`. |

Use the exact case-sensitive class key. Class and section lookup names must be
nonempty strings. A missing class or unknown logical section returns `null`.
The registered section names are `BasedAttributes`, `Functions`, `Inputs`,
`InstanceAttributes`, `KeyValues`, `Properties`, and `VirtualFunctions`. A
snake-case name such as `virtual_functions` normalizes to the same section.

### Descriptor lookup

| Function | Section | Result |
| --- | --- | --- |
| `GetEntityBasedAttributeDescriptor(strEntityClassName, strEntityDataDescriptorName, strSDKBranch?)` | `BasedAttributes` | Live descriptor or `null`. |
| `GetEntityFunctionDescriptor(strEntityClassName, strEntityDataDescriptorName, strSDKBranch?)` | `Functions` | Live descriptor or `null`. |
| `GetEntityInputDescriptor(strEntityClassName, strEntityDataDescriptorName, strSDKBranch?)` | `Inputs` | Live descriptor or `null`. |
| `GetEntityInstanceAttributeDescriptor(strEntityClassName, strEntityDataDescriptorName, strSDKBranch?)` | `InstanceAttributes` | Live instance-attribute descriptor or `null`. |
| `GetEntityKeyValueDescriptor(strEntityClassName, strEntityDataDescriptorName, strSDKBranch?)` | `KeyValues` | Live descriptor or `null`. |
| `GetEntityPropertyDescriptor(strEntityClassName, strEntityDataDescriptorName, strSDKBranch?)` | `Properties` | Live descriptor or `null`. |
| `GetEntityVirtualFunctionDescriptor(strEntityClassName, strEntityDataDescriptorName, strSDKBranch?)` | `VirtualFunctions` | Live descriptor or `null`. |

The lookup trims the input, removes leading underscores, and converts
snake-case segments to PascalCase. It then tests for an own key in the section.
Use the keys returned by `Object.keys(EntityDataSection)` when listing available
descriptors. A descriptor's `Name` field can differ from its key.

## Practical workflows

### Inspect installed paths and profile coverage

Run this diagnostic to see the index path, all available groups, and the
specific routes selected for L4D2 and TF2.

```js
const {
	GetEntityDataGroups,
	GetEntityDataPath,
	GetSupportedEntityDataGroups,
	GetSupportedEntityDataSDKBranches,
} = require("entities/data");
const { LogInfo } = require("loggers");

const vecSDKBranches = GetSupportedEntityDataSDKBranches();
LogInfo("%j", {
	Operation: "InspectEntityDataCoverage",
	EntityDataGroups: GetSupportedEntityDataGroups(),
	IndexPath: GetEntityDataPath(),
	L4D2EntityDataGroups: GetEntityDataGroups("l4d2"),
	SDKBranchCount: vecSDKBranches.length,
	TF2EntityDataGroups: GetEntityDataGroups("tf2"),
});
```

### Load one branch and inspect its classes

This example loads the TF2 profile explicitly and checks that the class lookup
returns the same record as the branch map.

```js
const {
	GetEntityClassData,
	GetEntityClassDataNames,
	HasEntityClassData,
	LoadEntityData,
} = require("entities/data");
const { LogInfo } = require("loggers");

const strSDKBranch = "tf2";
const strEntityClassName = "CBaseEntity";
const EntityClasses = LoadEntityData(strSDKBranch);
const vecEntityClassNames = GetEntityClassDataNames(strSDKBranch);
const EntityClassData = GetEntityClassData(strEntityClassName, strSDKBranch);
if (!HasEntityClassData(strEntityClassName, strSDKBranch) || !EntityClassData) {
	throw new Error("The required CBaseEntity profile is missing.");
}

LogInfo("%j", {
	Operation: "InspectEntityClassData",
	Binary: EntityClassData.Binary,
	EntityClassCount: vecEntityClassNames.length,
	SameRecord: EntityClasses[strEntityClassName] === EntityClassData,
	ServerCheckEnabled: EntityClassData.ServerCheckEnabled,
});
```

### Read input, KeyValue, property, and section metadata

Descriptor lookups take a class key, a member key, and an optional branch.
Check each returned record before reading its fields.

```js
const {
	GetEntityDataSection,
	GetEntityInputDescriptor,
	GetEntityKeyValueDescriptor,
	GetEntityPropertyDescriptor,
} = require("entities/data");
const { LogInfo } = require("loggers");

const strBaseEntityClassName = "CBaseEntity";
const strTF2SDKBranch = "tf2";
const EntityInputs = GetEntityDataSection(strBaseEntityClassName, "Inputs", strTF2SDKBranch);
const AddContextDescriptor = GetEntityInputDescriptor(strBaseEntityClassName, "AddContext", strTF2SDKBranch);
const RenderAmountDescriptor = GetEntityKeyValueDescriptor(strBaseEntityClassName, "RenderAmount", strTF2SDKBranch);
const MaximumSpeedDescriptor = GetEntityPropertyDescriptor("CFuncRotating", "MaximumSpeed", "l4d2");
if (!EntityInputs || !AddContextDescriptor || !RenderAmountDescriptor || !MaximumSpeedDescriptor) {
	throw new Error("The required TF2/L4D2 entity descriptors are incomplete.");
}

LogInfo("%j", {
	Operation: "InspectEntityDescriptors",
	AddContextDescriptor,
	InputCount: Object.keys(EntityInputs).length,
	MaximumSpeedDescriptor,
	RenderAmountDescriptor,
});
```

### Resolve function and based-attribute metadata

This diagnostic reads the argument lists, platform-specific identifiers and
indices, and the base property and byte offset for a based attribute.

```js
const {
	GetEntityBasedAttributeDescriptor,
	GetEntityFunctionDescriptor,
	GetEntityVirtualFunctionDescriptor,
} = require("entities/data");
const { LogInfo } = require("loggers");

const strPlayerClassName = "CCSPlayer";
const strCSGOSDKBranch = "csgo";
const SwitchTeamFunctionDescriptor = GetEntityFunctionDescriptor(strPlayerClassName, "SwitchTeam", strCSGOSDKBranch);
const ScoreBasedAttributeDescriptor = GetEntityBasedAttributeDescriptor(strPlayerClassName, "Score", strCSGOSDKBranch);
const SetModelVirtualFunctionDescriptor = GetEntityVirtualFunctionDescriptor("CBaseEntity", "SetModel", "tf2");
if (!SwitchTeamFunctionDescriptor || !ScoreBasedAttributeDescriptor || !SetModelVirtualFunctionDescriptor) {
	throw new Error("The selected entity metadata is incomplete.");
}

LogInfo("%j", {
	Operation: "InspectEntityCallableMetadata",
	ScoreBase: ScoreBasedAttributeDescriptor.Base,
	ScoreOffset: ScoreBasedAttributeDescriptor.Offset,
	SetModelArguments: SetModelVirtualFunctionDescriptor.Arguments,
	SetModelOffsets: { Linux: SetModelVirtualFunctionDescriptor.OffsetLinux, Windows: SetModelVirtualFunctionDescriptor.OffsetWindows },
	SwitchTeamArguments: SwitchTeamFunctionDescriptor.Arguments,
	SwitchTeamLinuxIdentifier: SwitchTeamFunctionDescriptor.IdentifierLinux,
});
```

Each lookup returns a record from the selected profile. A consumer that uses
it for native access must validate the platform, SDK, and ABI first.

### Apply a temporary live metadata override

The class map and descriptor lookup expose the same cached records. This
example changes a documentation field and restores its previous value or
absence in `finally`.

```js
const { GetEntityVirtualFunctionDescriptor, LoadEntityData } = require("entities/data");
const { LogInfo } = require("loggers");

const strSDKBranch = "tf2";
const strEntityClassName = "CBaseEntity";
const strVirtualFunctionName = "SetModel";
const EntityClassMap = LoadEntityData(strSDKBranch);
const SetModelVirtualFunctionDescriptor = GetEntityVirtualFunctionDescriptor(strEntityClassName, strVirtualFunctionName, strSDKBranch);
if (!SetModelVirtualFunctionDescriptor) {
	throw new Error("The TF2 CBaseEntity.SetModel descriptor is unavailable.");
}

const bHadSetModelDocumentation = Object.hasOwn(SetModelVirtualFunctionDescriptor, "Documentation");
const PreviousSetModelDocumentation = bHadSetModelDocumentation ? SetModelVirtualFunctionDescriptor.Documentation : undefined;

try {
	SetModelVirtualFunctionDescriptor.Documentation = "Temporary plugin-local note";

	const CachedDescriptor = EntityClassMap[strEntityClassName].VirtualFunctions[strVirtualFunctionName];
	if (CachedDescriptor.Documentation !== SetModelVirtualFunctionDescriptor.Documentation) {
		throw new Error("Entity metadata is no longer a live cache view.");
	}

	LogInfo("%j", { Operation: "OverrideEntityMetadata", Documentation: SetModelVirtualFunctionDescriptor.Documentation });
} finally {
	if (!bHadSetModelDocumentation) {
		delete SetModelVirtualFunctionDescriptor.Documentation;
	} else {
		SetModelVirtualFunctionDescriptor.Documentation = PreviousSetModelDocumentation;
	}
}
```

### Re-read profile files after clearing all entity-data caches

After clearing the cache, load the branch again to obtain a new class map.
Reacquire any descriptors needed for later work from that map.

```js
const { ClearEntityDataCache, LoadEntityData } = require("entities/data");
const { LogInfo } = require("loggers");

const strSDKBranch = "blade";
const PreviousEntityClassMap = LoadEntityData(strSDKBranch);

ClearEntityDataCache();

const CurrentEntityClassMap = LoadEntityData(strSDKBranch);
if (CurrentEntityClassMap === PreviousEntityClassMap) {
	throw new Error("ClearEntityDataCache() did not evict the branch-cache entry.");
}

LogInfo("%j", { Operation: "ReloadEntityMetadata", ClassNames: Object.keys(CurrentEntityClassMap) });
```

### Require metadata before installing a feature

Check required descriptors before installing the feature. Include the branch,
class, and descriptor name in a missing-record error.

```js
const { GetEntityFunctionDescriptor, GetEntityVirtualFunctionDescriptor } = require("entities/data");
const { LogInfo } = require("loggers");

function RequireEntityDataDescriptor(EntityDataDescriptor, strDescriptorLabel) {
	if (!EntityDataDescriptor) {
		throw new Error(`Required entity descriptor is missing: ${strDescriptorLabel}`);
	}

	return EntityDataDescriptor;
}

const SwitchTeamFunctionDescriptor = RequireEntityDataDescriptor(GetEntityFunctionDescriptor("CCSPlayer", "SwitchTeam", "csgo"), "csgo/CCSPlayer.SwitchTeam");
const SetModelVirtualFunctionDescriptor = RequireEntityDataDescriptor(GetEntityVirtualFunctionDescriptor("CBaseEntity", "SetModel", "tf2"), "tf2/CBaseEntity.SetModel");
LogInfo("%j", {
	Operation: "RequireEntityMetadata",
	SetModelVirtualFunctionDescriptor,
	SwitchTeamFunctionDescriptor,
});
```

## Errors and common mistakes

- Choose a branch from the frozen array returned by
  `GetSupportedEntityDataSDKBranches()`. Use `GetEntityDataGroups(strSDKBranch)`
  for its load order. Some branches load only `common`.
- Reacquire class and descriptor records after `ClearEntityDataCache()` when
  later work depends on the new cache.
- Treat function and virtual-function descriptors as metadata. Check required
  records before starting the feature that needs them.
- Use a supported type name in each INI descriptor. Unknown types fail profile
  loading.
- Keep temporary changes in the plugin-local cache and restore them in
  `finally`.

See [`entities/datamaps`](entities-datamaps.md), [`entities/outputs`](entities-outputs.md),
and [`entities/props`](entities-props.md) for runtime entity data. See
[`memory/gamedata`](memory-gamedata.md) and [`memory/manager`](memory-manager.md)
for the separate native metadata APIs.
