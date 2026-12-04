# `require("weapons/data")`

Read [Branch Selection](#branch-selection) and [Cache and Ownership](#cache-and-ownership)
before loading profiles. [Profile Shape](#profile-shape) describes the
JavaScript fields produced from raw INI keys.

`weapons/data` reads SourceJS game profiles from
`<SOURCE_DATA_ROOT>/weapons/<strBranch>.ini`. Profiles describe class
prefixes, name and projectile mappings, tags, ammo and game-weapon metadata.
Each load uses the selected branch. The module parses files synchronously and
caches resolved profile data within the plugin context.

## Contents

- [Import](#import)
- [Export Reference](#export-reference)
- [Branch Selection](#branch-selection)
- [Loading a Packaged Profile](#loading-a-packaged-profile)
- [Cache and Ownership](#cache-and-ownership)
- [Building a Live Catalog](#building-a-live-catalog)
- [Formatting and Lookup](#formatting-and-lookup)
- [Profile Shape](#profile-shape)
- [Parsing Raw Configuration](#parsing-raw-configuration)
- [Parsing a Weapon Profile](#parsing-a-weapon-profile)
- [Errors and Security](#errors-and-security)
- [Common Mistakes](#common-mistakes)
- [Related Modules](#related-modules)

## Import

```js
const {
	SUPPORTED_BRANCHES,
	GetAll,
	GetClasses,
	ClearCache,
	GetDataPath,
	FormatName,
	Get,
	Has,
	Load,
	GetNames,
	ParseConfigurationObject,
	ParseWeaponINI,
	GetProjectiles,
	GetProperties,
	GetSpecialNames,
	GetTags,
} = require("weapons/data");
```

Run these imports inside SourceJS. The package uses `filesystem`, `globals`,
`paths` and `weapons/scripts`.

## Export Reference

| Export | Return | Ownership and effect |
| --- | --- | --- |
| `SUPPORTED_BRANCHES` | frozen `string[]` | Static list of profiles shipped in the runtime package. |
| `GetDataPath(strBranch?)` | `string` | Computes a slash-normalized path and preserves a leading `//` UNC root. |
| `Has(strBranch?)` | `boolean` | Checks whether the branch file exists on disk. |
| `Load(strBranch?)` | profile object | Returns the mutable cached profile. Reads and parses the file on a cache miss. |
| `ClearCache()` | `true` | Drops every branch entry from this plugin context's cache. |
| `GetAll(strBranch?)` | weapon record array | Live `Load(strBranch).Weapons` identity. |
| `GetNames(strBranch?)` | `string[]` | Fresh short-name array built from current live records. |
| `GetClasses(strBranch?)` | `string[]` | Fresh class-name array built from current live records. |
| `GetTags(strBranch?)` | tag array | Live `Load(strBranch).Tags` identity. |
| `GetProperties(strBranch?)` | property record | Live `Load(strBranch).Properties` identity. |
| `GetSpecialNames(strBranch?)` | special-name record | Live `Load(strBranch).SpecialNames` identity. |
| `GetProjectiles(strBranch?)` | projectile record | Live `Load(strBranch).Projectiles` identity. |
| `FormatName(strWeaponName, strBranch?)` | `string` | Applies special-name mappings, projectile mappings and class prefix. |
| `Get(strWeaponName, strBranch?)` | weapon record or `null` | Returns a matching live cached record or `null` when the loaded profile has no match. |
| `ParseConfigurationObject(strText)` | null-prototype record | Parses raw two-level INI records. |
| `ParseWeaponINI(strText)` | normalized profile | Parses and normalizes profile text without adding `Branch` or `Path`. |

Omit `strBranch` or pass `undefined` to use the current
`GetGlobalVariables().SDKBranch`. The default is evaluated on each call.
Explicit branch strings are trimmed and lowercased. Use the actual branch
name, such as `tf2`.

## Branch Selection

`SUPPORTED_BRANCHES` lists the bundled profile names.

- `blade`
- `bms`
- `csgo`
- `css`
- `dods`
- `gmod`
- `hl2dm`
- `l4d2`
- `tf2`

Use list membership to restrict a caller to bundled profile names. Use
`Has(strBranch)` to check whether the current installation contains the file.

After trimming and lowercasing, `strBranch` must contain one or more ASCII
letters, digits or underscores. Any other input raises `TypeError`. A valid
name can identify a locally supplied profile outside the bundled list.

## Loading a Packaged Profile

The example checks the branch against the bundled list and verifies that the
file exists before loading it. It returns `Profile`, `Branch` and `Path`.

```js
const {
	SUPPORTED_BRANCHES,
	GetDataPath,
	Has,
	Load,
} = require("weapons/data");
const { GetGlobalVariables } = require("globals");

function RequirePackagedWeaponProfile(strBranch = GetGlobalVariables().SDKBranch) {
	if (typeof strBranch !== "string") {
		throw new TypeError("Weapon profile branch must be a string");
	}

	const strNormalizedBranch = strBranch.trim().toLowerCase();
	if (strNormalizedBranch.length === 0) {
		throw new TypeError("Weapon profile branch must not be empty");
	}

	if (!SUPPORTED_BRANCHES.includes(strNormalizedBranch)) {
		throw new Error(`Weapon profile is not packaged for ${strNormalizedBranch}`);
	}

	const strProfilePath = GetDataPath(strNormalizedBranch);
	if (!Has(strNormalizedBranch)) {
		throw new Error(`Packaged weapon profile is missing: ${strProfilePath}`);
	}

	return { Profile: Load(strNormalizedBranch), Branch: strNormalizedBranch, Path: strProfilePath };
}
```

An existence check says nothing about the file contents. `Load(strBranch)`
can still throw during reading, parsing or normalization.

## Cache and Ownership

`Load(strBranch)` caches one mutable profile per normalized branch in this
plugin context. `Load("l4d2")` and `Load(" L4D2 ")` return the same object.
`GetAll()`, `GetTags()`, `GetProperties()`, `GetSpecialNames()` and
`GetProjectiles()` return live members of that object. Mutations can affect
later calls in the same context.

`ClearCache()` discards all cached branch entries. Existing JavaScript
references remain usable, and the next `Load(strBranch)` parses the file
into a new object. Use an explicit refresh when profile files change.

```js
const {
	ClearCache,
	Load,
} = require("weapons/data");

function RefreshWeaponProfiles(strBranch) {
	const PreviousProfile = Load(strBranch);
	ClearCache();

	const CurrentProfile = Load(strBranch);

	return { IdentityChanged: CurrentProfile !== PreviousProfile, CurrentProfile, PreviousProfile };
}
```

Coordinate refresh with other code in the plugin context that retains
profile or weapon records. Those references keep their old data even after
new lookups read the refreshed profile.

## Building a Live Catalog

This example indexes cached weapon records by class name.

```js
const {
	GetAll,
	GetClasses,
	GetNames,
	GetProjectiles,
	GetProperties,
	GetSpecialNames,
	GetTags,
} = require("weapons/data");

function BuildLiveWeaponCatalog(strBranch) {
	const vecWeapons = GetAll(strBranch);
	const mapWeaponsByClassName = new Map();
	for (const Weapon of vecWeapons) {
		mapWeaponsByClassName.set(Weapon.ClassName, Weapon);
	}

	return {
		MapWeaponsByClassName: mapWeaponsByClassName,
		Properties: GetProperties(strBranch),
		Projectiles: GetProjectiles(strBranch),
		SpecialNames: GetSpecialNames(strBranch),
		ClassNames: GetClasses(strBranch),
		Names: GetNames(strBranch),
		Tags: GetTags(strBranch),
		Weapons: vecWeapons,
	};
}
```

`Weapons`, `Tags`, `Properties`, `SpecialNames`, `Projectiles` and the map's
values refer to the current cached data. The name arrays and map keys reflect
the class and short names when the function ran. Rebuild the catalog after
`ClearCache()` or after changing record names.

## Formatting and Lookup

`FormatName(strWeaponName, strBranch?)` trims and lowercases the input and
rejects an empty name. It applies `SpecialNames`, then `Projectiles`, then
adds `Properties.Prefix` when needed.
If the final mapped name is empty, it returns `""` without adding a prefix.
Mapping keys retain their spelling. Use lowercase keys for normalized names.

`Get(strWeaponName, strBranch?)` compares the formatted class to `ClassName`
and the normalized input to `ClassName`, `Name`, `BaseName` and `Names`.
It returns the first matching live record or `null`. The example copies the
parsed record into a summary for messages or serialization.

```js
const {
	FormatName,
	Get,
} = require("weapons/data");

function CreateWeaponRecordSummary(Record) {
	return {
		AmmoProperty: Record.AmmoProperty,
		BaseName: Record.BaseName,
		ClassName: Record.ClassName,
		Classes: Record.Classes.slice(),
		Clip: Record.Clip,
		Cost: Record.Cost,
		Data: Object.assign(Object.create(null), Record.Data),
		ID: Record.ID,
		ItemDefinitionIndex: Record.ItemDefinitionIndex,
		MaximumAmmo: Record.MaximumAmmo,
		Name: Record.Name,
		Names: Record.Names.slice(),
		ParentClass: Record.ParentClass,
		SecondaryAmmoProperty: Record.SecondaryAmmoProperty,
		SecondaryMaximumAmmo: Record.SecondaryMaximumAmmo,
		Slot: Record.Slot,
		Tags: Record.Tags.slice(),
		Type: Record.Type,
	};
}

function ResolveWeaponMetadata(strWeaponName, strBranch) {
	const strClassName = FormatName(strWeaponName, strBranch);
	const Record = Get(strWeaponName, strBranch);
	let Weapon = null;
	if (Record !== null) {
		Weapon = CreateWeaponRecordSummary(Record);
	}

	return { Weapon, ClassName: strClassName };
}
```

The `Classes`, `Names` and `Tags` arrays and raw `Data` record are copied deliberately, but this is not a recursive
clone. If callers replace scalar fields or raw `Data` values with objects, those nested objects remain shared.
The summary skips `Script`, which loads a weapon script on access.

## Profile Shape

`Load(strBranch)` returns the parsed profile with `Branch` and `Path`.

| Field | Type and source |
| --- | --- |
| `Branch` | Normalized branch added by `Load(strBranch)`. |
| `Path` | Exact path added by `Load(strBranch)`. |
| `Properties` | Ordinary `{ AmmoProperty, MyWeaponsProperty, Prefix }` record. |
| `SpecialNames` | Raw `special names` value. Null or absence yields an empty null-prototype record. |
| `Projectiles` | Raw `projectiles` value. Null or absence yields an empty null-prototype record. |
| `Tags` | Live unique profile tags in first-seen order. |
| `Weapons` | Live normalized weapon-record array. |

`ParseWeaponINI(strText)` returns `Properties`, `SpecialNames`, `Projectiles`,
`Tags` and `Weapons` directly from the supplied text.

Each normalized weapon record has the following fields.

| Field | Value |
| --- | --- |
| `AmmoProperty` | Raw `ammo_property`, or `null` when empty/absent. |
| `BaseName` | Nested `[weapons]` section name exactly as parsed. |
| `ClassName` | `BaseName` with the configured prefix when needed. |
| `Classes` | New one-element array containing `ClassName`. |
| `Clip` | Finite numeric `clip`, or `null` when empty/absent. |
| `Cost` | Finite numeric `cost`, or `null` when empty/absent. |
| `Data` | Live null-prototype raw-record identity containing every parsed key. |
| `ID` | Raw scalar `id`, or `null` when empty/absent. |
| `ItemDefinitionIndex` | The parsed `id` if it is a finite `number`, otherwise `null`. |
| `MaximumAmmo` | Raw `maximum_ammo`, or `null` when empty/absent. |
| `Name` | `ClassName` with the configured prefix removed. |
| `Names` | New `[Name, BaseName]` array. |
| `ParentClass` | Raw `parent_class`, or `null` when empty/absent. |
| `Script` | Live getter for the current game's `weapons/scripts` record. |
| `SecondaryAmmoProperty` | Raw `secondary_fire_ammo_property`, or `null`. |
| `SecondaryMaximumAmmo` | Raw `secondary_fire_maximum_ammo`, or `null`. |
| `Slot` | Raw `slot`, or `null` when empty/absent. |
| `Tags` | Deduplicated comma-separated tags, defaulting to `["all"]`. |
| `Type` | Raw `type`, or `null` when empty/absent. |

When present and nonempty, `Clip` and `Cost` require finite numbers. Other
scalar metadata can be numeric or textual. Tag deduplication preserves case
and first-seen order both within a weapon and across the profile.

INI keys are case-sensitive. `Data` keeps their original spelling while the
normalized record uses PascalCase.

Missing property names default to `m_iAmmo.`, `m_hMyWeapons.` and `weapon_`.

Property names, prefixes and optional mapping contents are not type-checked by normalization.
Use strings for property names and prefixes, and records with string values
for optional mappings.

`Record.Script` calls `Load()` from `weapons/scripts` with the class name
captured when the record was created. It uses the running game's script
files and can throw if that class has no script in the current game.

## Parsing Raw Configuration

`ParseConfigurationObject(strText)` accepts root assignments, top-level
`[section]` headers and one level of `[[nested section]]` under the most recent
top-level section. It preserves keys as own properties of null-prototype
records.

- Unquoted decimal integers and fractions become JavaScript `number` values.
  A leading minus is allowed. Leading-plus and exponent forms remain strings.
- Double-quoted values remain strings after `\"` and `\\` unescaping. Quote
  numbers whose digits you need to preserve exactly.
- An unescaped `#` outside double quotes starts a comment.
- Duplicate keys or sections, malformed assignments, nameless sections,
  orphan nested sections and unterminated quotes raise `SyntaxError`.

The example checks for the top-level keys used by its custom raw format.

```js
const { ParseConfigurationObject } = require("weapons/data");

const g_strRawWeaponConfiguration = `
[Properties]
Prefix = "weapon_"
Description = "hash # remains data" # outside-quote comment

[Weapons]
[[SampleWeapon]]
Clip = 12
Cost = 400
Weight = 1.5
Tags = "all,secondary"
`;

function ParseRawWeaponConfiguration(strText = g_strRawWeaponConfiguration) {
	const Configuration = ParseConfigurationObject(strText);
	if (!Object.hasOwn(Configuration, "Properties") || !Object.hasOwn(Configuration, "Weapons")) {
		throw new SyntaxError("Raw weapon configuration requires Properties and Weapons sections");
	}

	return { Configuration, PropertyNames: Object.keys(Configuration.Properties), WeaponNames: Object.keys(Configuration.Weapons) };
}
```

The example's capitalized keys are part of its raw input. For a normalized
weapon profile, use `ParseWeaponINI(strText)` with the schema below.

## Parsing a Weapon Profile

`ParseWeaponINI(strText)` requires object-valued `[properties]` and
`[weapons]` sections. It normalizes the weapon records and collects their
tags without reading files or updating the cache.

```js
const { ParseWeaponINI } = require("weapons/data");

const g_strWeaponProfileText = `
[properties]
prefix = "weapon_"
ammo_property = "m_iAmmo."
my_weapons_property = "m_hMyWeapons."

[special names]
Sidearm = "pistol"

[projectiles]
Grenade = "grenade_projectile"

[weapons]
[[pistol]]
id = 7
clip = 12
cost = 400
maximum_ammo = "ammo_9mm_max"
ammo_property = 6
secondary_fire_ammo_property = 7
secondary_fire_maximum_ammo = 3
parent_class = "basecombatweapon"
slot = 1
tags = "all,secondary,all"
type = "PISTOL"
`;

function ParseWeaponProfileText(strText = g_strWeaponProfileText) {
	const Profile = ParseWeaponINI(strText);
	if (Profile.Weapons.length === 0) {
		throw new SyntaxError("Weapon profile contains no weapon records");
	}

	const Weapon = Profile.Weapons[0];

	return { Profile, Weapon, Projectile: Profile.Projectiles.Grenade, SpecialName: Profile.SpecialNames.Sidearm };
}
```

The returned `Weapon` references the first record in the new `Profile`.
Calling the parser does not cache that profile. `Load()` caches profiles.

This parsing-only example preserves `Sidearm` and `Grenade` as case-sensitive raw mapping keys. Use lowercase alias
keys in profiles intended for `FormatName(strWeaponName, strBranch?)` or `Get(strWeaponName, strBranch?)`, because those helpers lowercase lookup names.

## Errors and Security

- Invalid branch selectors cause `TypeError`. `FormatName(strWeaponName)`
  and `Get(strWeaponName)` also reject non-string or empty weapon names.
- On a cache miss, `Load(strBranch)` throws `Error` if the exact profile file
  is absent. Filesystem checks and reads are synchronous and can block the
  server thread. Load profiles during initialization or administration.
- `ParseConfigurationObject(strText)` throws `SyntaxError` for malformed INI.
  `ParseWeaponINI(strText)` also throws `SyntaxError` for missing required
  sections and `TypeError` for invalid records, tags, `Clip` or `Cost`.
- Parsing and normalization have no built-in size limit. Repeated
  tag-deduplication searches can take quadratic time. Bound untrusted text
  and tag counts before parsing.
- `Record.Script` propagates `weapons/scripts` errors when the script is
  absent or invalid in the current game.

## Common Mistakes

- Use `SUPPORTED_BRANCHES` for the bundled profile list and `Has()` for
  file presence. Check the contents by parsing the file text.
- Copy records for local edits when other consumers need the cached values.
  After `ClearCache()`, load again to obtain refreshed records.
- Use `ParseWeaponINI(strText)` when you need normalized records and
  defaults. Check scalar types before using `AmmoProperty`, `ID`, `Slot`
  or `Type` in numeric operations.

## Related Modules

- [`weapons`](weapons.md) documents live weapon entities and sendprop access.
- [`weapons/scripts`](weapons-scripts.md) documents engine weapon-script KeyValues.
- [`globals`](globals.md) documents the realtime selected-SDK branch.
- [`paths`](paths.md) documents `SOURCE_DATA_ROOT` and other runtime roots.
- [`filesystem`](filesystem.md) documents the synchronous path operations used by this module.
