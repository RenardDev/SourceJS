# `require("effects/fields")`

> Use the table of contents to review one section at a time.

`effects/fields` loads packaged temporary-entity field profiles for `TemporaryEntityTemplate`. It resolves configured aliases, sendprop paths, and type groups for an SDK branch. The results describe the packaged profiles. Live sendprop lookup happens when a temporary entity uses the definition.

Loading throws if an index or field file is missing, the index is invalid, the requested branch has no indexed group array, or a required string argument is invalid. A class with no matching profile definitions yields empty `Fields` and `Types` objects.

## Table of contents

- [Location and purpose](#location-and-purpose)
- [Import](#import)
- [Exports](#exports)
- [Data shapes](#data-shapes)
- [Examples](#examples)
- [Errors and lifecycle](#errors-and-lifecycle)
- [Related modules](#related-modules)

## Location and purpose

The loader joins `effects/index.json` and indexed profile paths with the runtime source-data directory. It normalizes slashes and preserves the leading pair in UNC paths such as `//server/share`. Use a trusted index because path joining accepts `..` components without checking directory containment. See the [loader implementation](../../packages/sourcejs/effects/fields.js) and [packaged index](../../packaging/runtime/addons/sourcejs/data/sourcejs/effects/index.json).

Use this module when a plugin must inspect field-profile availability, resolve readable effect fields for the running SDK, or diagnose the raw packaged profiles before constructing a temporary entity.

## Import

```js
const {
	ClearEffectsFieldCache,
	GetTemporaryEntityFieldData,
	GetTemporaryEntityFieldDefinition,
	GetTemporaryEntityFieldGroups,
	GetSupportedSDKBranches,
} = require("effects/fields");
```

## Exports

| Export | Signature | Result |
| --- | --- | --- |
| [`ClearEffectsFieldCache`](#cleareffectsfieldcache) | `ClearEffectsFieldCache()` | Returns `true` after clearing the module instance's caches. Files are loaded on the next lookup that needs them. Existing object references remain usable. |
| [`GetTemporaryEntityFieldData`](#gettemporaryentityfielddata) | `GetTemporaryEntityFieldData()` | Shared cached parsed profile data keyed by index group and class name. Loading may throw. |
| [`GetTemporaryEntityFieldDefinition`](#gettemporaryentityfielddefinitionstrtemporaryentityclassname-strsdkbranch) | `GetTemporaryEntityFieldDefinition(strTemporaryEntityClassName, strSDKBranch?)` | Shared cached merged `{ Fields, Types }` for a class and branch. Both maps are empty when no profile matches. |
| [`GetTemporaryEntityFieldGroups`](#gettemporaryentityfieldgroupsstrsdkbranch) | `GetTemporaryEntityFieldGroups(strSDKBranch?)` | New array containing `common` followed by the indexed branch groups in order, preserving duplicates. Throws if the indexed branch value is missing or fails the array check. |
| [`GetSupportedSDKBranches`](#getsupportedsdkbranches) | `GetSupportedSDKBranches()` | Same frozen array of 24 built-in Source 1 SDK branch names on each call, independent of the installed index. |

When `strSDKBranch` is omitted or `undefined`, both branch-dependent functions read `globals.GetGlobalVariables().SDKBranch`. The branch must be a non-empty string and is matched verbatim. Treat cached objects as read-only because mutations can affect later calls.

## Data shapes

### Merged definition

`GetTemporaryEntityFieldDefinition()` merges `common` first, followed by each branch-specific group in index order. Later entries replace earlier entries with the same alias within `Fields` or `Types`. Only groups with a definition for the requested class contribute entries. Index and definition lookups use own properties. The loader writes each result entry as an own data property without invoking inherited setters or changing the result's prototype.

```js
const { GetTemporaryEntityFieldDefinition } = require("effects/fields");

const BeamPointsFieldDefinition = GetTemporaryEntityFieldDefinition("CTEBeamPoints", "l4d2");
console.log(BeamPointsFieldDefinition.Fields.StartPoint); // m_vecStartPoint
console.log(BeamPointsFieldDefinition.Fields.LifeTime); // m_fLife
console.log(BeamPointsFieldDefinition.Types.Color); // { ValueFields: ["Red", "Green", "Blue", "Alpha"], Type: "color" }
console.log(BeamPointsFieldDefinition.Types.Model); // { ValueFields: "ModelIndex", Type: "model" }
```

`Fields` maps a profile alias to its configured sendprop path. `Types` maps a typed alias to a descriptor with `Type` and `ValueFields`. `ValueFields` is one field reference or an ordered array of references. To normalize aliases, the loader trims whitespace, replaces each underscore followed by a lowercase letter or digit with that character uppercased, removes remaining underscores, and capitalizes the first character. For example, `start_point` becomes `StartPoint`. Use compact lowercase discriminators such as `color` and `model` in project-owned profiles. The parser preserves discriminator text without checking whether the type is supported.

### Raw group data

`GetTemporaryEntityFieldData()` returns parsed records grouped by profile group. Use it to inspect how a specific file contributes to the merged definition.

```js
const { GetTemporaryEntityFieldData } = require("effects/fields");

function IsTemporaryEntityStartPointField(vecField) {
	return vecField[0] === "StartPoint";
}

function IsTemporaryEntityColorField(vecField) {
	return vecField[0] === "Color";
}

const TemporaryEntityFieldData = GetTemporaryEntityFieldData();
const CommonBeamPointsFieldProfile = TemporaryEntityFieldData.common.CTEBeamPoints;
console.log(CommonBeamPointsFieldProfile.Fields.find(IsTemporaryEntityStartPointField));
// ["StartPoint", "m_vecStartPoint"]
console.log(CommonBeamPointsFieldProfile.Types.find(IsTemporaryEntityColorField));
// ["Color", "color", ["Red", "Green", "Blue", "Alpha"]]
```

`Fields` contains `[strFieldAlias, strSendPropertyPath]` entries. `Types` contains `[strFieldAlias, strFieldType, FieldReferences]` entries with one field reference or an ordered array in `FieldReferences`. Cached records share nested reference arrays with the merged definitions, so leave those arrays unchanged.

## Examples

### `GetSupportedSDKBranches()`

Check whether the running SDK appears in the loader's declared branch list. This lookup uses the built-in array and can run before opening any profile files.

```js
const { GetGlobalVariables } = require("globals");
const { GetSupportedSDKBranches } = require("effects/fields");

const strSDKBranch = GetGlobalVariables().SDKBranch;
const vecSupportedSDKBranches = GetSupportedSDKBranches();
if (!vecSupportedSDKBranches.includes(strSDKBranch)) {
	throw new Error(`SDK branch is absent from the declared effects branch list: ${strSDKBranch}`);
}

console.log(`Effects declares ${vecSupportedSDKBranches.length} SDK branch names.`);
```

To check the installed index, call `GetTemporaryEntityFieldGroups()` for each declared branch. This opens the index and reports group names or lookup errors. Checking a specific class requires loading its field definitions.

```js
const { GetTemporaryEntityFieldGroups, GetSupportedSDKBranches } = require("effects/fields");

function CreateSDKGroupRecord(strSDKBranch) {
	try {
		return { HasGroupMapping: true, SDKBranch: strSDKBranch, FieldGroups: GetTemporaryEntityFieldGroups(strSDKBranch) };
	} catch (LookupError) {
		return { HasGroupMapping: false, ErrorMessage: String(LookupError), SDKBranch: strSDKBranch };
	}
}

const vecSDKGroupRecords = GetSupportedSDKBranches().map(CreateSDKGroupRecord);
console.log(vecSDKGroupRecords);
```

### `GetTemporaryEntityFieldGroups(strSDKBranch?)`

This assertion checks the precedence shipped for Left 4 Dead 2. A customized index can legitimately use another order.

```js
const { GetTemporaryEntityFieldGroups } = require("effects/fields");

const vecTemporaryEntityFieldGroups = GetTemporaryEntityFieldGroups("l4d2");
if (vecTemporaryEntityFieldGroups.join(" -> ") !== "common -> l4d2") {
	throw new Error(`Unexpected L4D2 effects profile order: ${vecTemporaryEntityFieldGroups.join(", ")}`);
}
```

Report the configured groups for the running SDK or raise a lookup error with the branch name.

```js
const { GetGlobalVariables } = require("globals");
const { GetTemporaryEntityFieldGroups } = require("effects/fields");

const strSDKBranch = GetGlobalVariables().SDKBranch;

try {
	const vecFieldGroups = GetTemporaryEntityFieldGroups(strSDKBranch);
	console.log(`Effects profile groups: ${vecFieldGroups.join(", ")}`);
} catch (LookupError) {
	throw new Error(`Cannot report effects group mapping SDKBranch="${strSDKBranch}" Error=${String(LookupError)}`);
}
```

`GetTemporaryEntityFieldGroups()` returns a new ordered array. Editing that array does not change the index or later lookups.

### `GetTemporaryEntityFieldDefinition(strTemporaryEntityClassName, strSDKBranch?)`

Check the profile aliases used by `BeamPoints` before constructing it. Run the example on an initialized server with the model available and a connected recipient at index `1`. The alias check uses packaged definitions. A successful creation call reports dispatch from the server, and the recipient's client determines whether the beam is visible.

```js
const { TemporaryEntity } = require("effects");
const { GetTemporaryEntityFieldDefinition } = require("effects/fields");
const { Vector } = require("mathlib");

const BeamPointsFieldDefinition = GetTemporaryEntityFieldDefinition("CTEBeamPoints");
const vecRequiredBeamPointsFields = ["Color", "EndPoint", "LifeTime", "Model", "StartPoint", "StartWidth"];
for (const strFieldName of vecRequiredBeamPointsFields) {
	if (!Object.hasOwn(BeamPointsFieldDefinition.Fields, strFieldName) && !Object.hasOwn(BeamPointsFieldDefinition.Types, strFieldName)) {
		throw new Error(`CTEBeamPoints is missing a required field Field="${strFieldName}"`);
	}
}

const BeamTemporaryEntity = new TemporaryEntity("BeamPoints", {
	Color: [80, 200, 255, 255],
	EndPoint: new Vector(256, 0, 64),
	LifeTime: 0.4,
	Model: "materials/sprites/laserbeam.vmt",
	StartPoint: new Vector(0, 0, 64),
	StartWidth: 2,
});
if (!BeamTemporaryEntity.CreateTemporaryEntity([1])) {
	throw new Error("BeamPoints creation was cancelled or failed to dispatch.");
}
```

Check the `Color` descriptor's type and number of component references.

```js
const { GetTemporaryEntityFieldDefinition } = require("effects/fields");

const BeamPointsFieldDefinition = GetTemporaryEntityFieldDefinition("CTEBeamPoints", "l4d2");
const BeamPointsColorTypeDefinition = BeamPointsFieldDefinition.Types.Color;
if (!Object.hasOwn(BeamPointsFieldDefinition.Types, "Color") || (BeamPointsColorTypeDefinition === null) || (typeof BeamPointsColorTypeDefinition !== "object") || Array.isArray(BeamPointsColorTypeDefinition)) {
	throw new TypeError("CTEBeamPoints must define a color descriptor.");
}

if ((BeamPointsColorTypeDefinition.Type !== "color") || !Array.isArray(BeamPointsColorTypeDefinition.ValueFields) || (BeamPointsColorTypeDefinition.ValueFields.length !== 4)) {
	throw new TypeError("CTEBeamPoints color profile must contain four Color components.");
}
```

Definitions are cached by concatenating the SDK branch and class name with `:`. Use actual SDK branch and server class names to avoid ambiguous keys. Leave cached objects unchanged. Component arrays can be shared with parsed records and existing templates.

### `GetTemporaryEntityFieldData()`

List class keys from the profiles for Left 4 Dead 2, including records with no parsed fields. `GetTemporaryEntityFieldData()` loads all indexed groups, so a file failure in any group can stop this report.

```js
const { GetTemporaryEntityFieldData, GetTemporaryEntityFieldGroups } = require("effects/fields");

const TemporaryEntityFieldData = GetTemporaryEntityFieldData();
const setTemporaryEntityClassNames = new Set();
for (const strFieldGroupName of GetTemporaryEntityFieldGroups("l4d2")) {
	for (const strTemporaryEntityClassName of Object.keys(TemporaryEntityFieldData[strFieldGroupName])) {
		setTemporaryEntityClassNames.add(strTemporaryEntityClassName);
	}
}

console.log(`L4D2 effects field profiles: ${setTemporaryEntityClassNames.size}`);
console.log([...setTemporaryEntityClassNames].sort().join("\n"));
```

Check that parsed field paths are non-empty strings before deploying a custom profile. Use the running engine to verify that the paths refer to real sendprops.

```js
const { GetTemporaryEntityFieldData } = require("effects/fields");

const vecInvalidTemporaryEntityFieldReferences = [];
for (const [strFieldGroupName, TemporaryEntityFieldProfiles] of Object.entries(GetTemporaryEntityFieldData())) {
	for (const [strTemporaryEntityClassName, FieldProfile] of Object.entries(TemporaryEntityFieldProfiles)) {
		for (const [strFieldName, strPropertyPath] of FieldProfile.Fields) {
			if ((typeof strPropertyPath !== "string") || (strPropertyPath.length === 0)) {
				vecInvalidTemporaryEntityFieldReferences.push(`${strFieldGroupName}/${strTemporaryEntityClassName}.${strFieldName}`);
			}
		}
	}
}

if (vecInvalidTemporaryEntityFieldReferences.length > 0) {
	throw new Error(`Effects field paths must be non-empty strings.\n${vecInvalidTemporaryEntityFieldReferences.join("\n")}`);
}
```

### `ClearEffectsFieldCache()`

After the profile files have been replaced, clear the caches and request a definition again. Coordinate the reload with other callers of the same module instance. The next request reads the new files and can throw. The loader has no automatic rollback.

```js
const { ClearEffectsFieldCache, GetTemporaryEntityFieldDefinition } = require("effects/fields");

const PreviousBeamPointsFieldDefinition = GetTemporaryEntityFieldDefinition("CTEBeamPoints", "l4d2");
if (!ClearEffectsFieldCache()) {
	throw new Error("Effects field caches were not cleared.");
}

const ReloadedBeamPointsFieldDefinition = GetTemporaryEntityFieldDefinition("CTEBeamPoints", "l4d2");
if (ReloadedBeamPointsFieldDefinition === PreviousBeamPointsFieldDefinition) {
	throw new Error("Effects field definition still has the previous object identity.");
}
```

The identity check confirms that the lookup returned a different definition object. Check its fields separately to verify that the expected profile loaded. Existing objects retain their data, and existing `TemporaryEntityTemplate` instances keep the descriptors they already loaded.

## Errors and lifecycle

- Pass exact non-empty branch and server class names such as `l4d2` and `CTEBeamPoints` to `GetTemporaryEntityFieldDefinition()`.
- `GetTemporaryEntityFieldGroups()` throws `ReferenceError` if the installed index has no array for the branch. An empty branch array is valid and yields only `common`.
- A missing index or INI file is a deployment error and throws `ReferenceError`.
- Failed object checks for the index, `Branches`, or `Groups` throw `TypeError`. A group file list must be an array. JSON parsing and filesystem reads can throw separately. The INI parser skips unrecognized lines and incomplete type sections.
- Validate all fields needed by the caller before building an effect. Use the template module's lifecycle contract when replacing templates after a coordinated file update.

## Related modules

- [`effects`](effects.md) exposes native temporary-entity discovery and high-level geometry helpers.
- [The `TemporaryEntity` guide](effects-temp-entity.md) explains staging typed values and creating temporary entities through `effects`.
- [`effects/templates`](effects-templates.md) turns these definitions into runtime field descriptors.
