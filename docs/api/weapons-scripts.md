# `require("weapons/scripts")`

Use the contents to find script lookup, catalog discovery or cache refresh.
`weapons/scripts` uses the selected SDK's native `KeyValues` implementation.
It checks `<GAME_ROOT>/scripts` for a loose file first, then uses the engine's
mounted search paths, including VPKs. The cache holds one owning record per
normalized class name within the current plugin context.

Stop consumers and discard their roots and child nodes before `ClearCache()`.
A thrown destruction error can leave part of the cache invalid. [Errors and Partial Cleanup](#errors-and-partial-cleanup)

## Contents

- [Import](#import)
- [Exports](#exports)
- [Name and Path Rules](#name-and-path-rules)
- [Script Record](#script-record)
- [Cache and Filesystem Semantics](#cache-and-filesystem-semantics)
- [Inspect a Requested Script](#inspect-a-requested-script)
- [Load a Native Script Record](#load-a-native-script-record)
- [Verify Cache Identity](#verify-cache-identity)
- [Build a Current-World Script Catalog](#build-a-current-world-script-catalog)
- [Refresh the Cache Deliberately](#refresh-the-cache-deliberately)
- [Ownership and Lifetime](#ownership-and-lifetime)
- [Errors and Partial Cleanup](#errors-and-partial-cleanup)
- [Related Modules](#related-modules)

## Import

```js
const {
	GetAll,
	GetClasses,
	ClearCache,
	Has,
	Load,
	GetNames,
	GetScriptPath,
} = require("weapons/scripts");
```

## Exports

| Export | Result |
| --- | --- |
| `GetScriptPath(strWeaponScriptName)` | Constructs the normalized absolute path for a loose script without checking the filesystem. |
| `Has(strWeaponScriptName)` | Checks whether a loose or mounted script exists now. |
| `Load(strWeaponScriptName)` | Returns the cached owning record or loads and caches a script through native `KeyValues`. Throws if the file is absent on a cache miss. |
| `GetAll()` | Returns a new array of cached or newly loaded records for current native classes with a script file. |
| `GetClasses()` | Direct native function returning distinct current live weapon class names. |
| `GetNames()` | Direct native function returning distinct current live weapon short names. |
| `ClearCache()` | Attempts to destroy cached roots. It ignores `false` results, clears the cache and returns `true` if no call throws. |

`GetClasses` and `GetNames` are the original native functions. Importing the
module loads their bindings and dependencies. Scans, file checks and
`KeyValues` operations happen on calls to the relevant functions.

Calls are synchronous in the plugin's game-thread context. Scans, file
checks and script loads can block that thread.

## Name and Path Rules

Every name-taking operation uses the same normalization:

1. Require a JavaScript string containing non-whitespace characters.
2. Trim surrounding whitespace and lowercase it.
3. Prepend `weapon_` if the name lacks that prefix.
4. Require the complete class name to match `^weapon_[a-z0-9_]+$`.

The loose path is `<GAME_ROOT>/scripts/<weapon-class-name>.txt`. Path
construction converts backslashes, collapses repeated slashes and preserves
a leading `//` on a UNC root. `GetScriptPath()` computes that path without
checking the filesystem. Script lookup checks the loose file first and
then searches mounted game paths.

## Script Record

`Load()` and `GetAll()` return script records with the following fields.

| Field | Result |
| --- | --- |
| `ClassName` | Canonical full class name, such as `weapon_rifle`. |
| `KeyValues` | Owning native `KeyValues` root parsed from `Path`. |
| `Name` | Canonical short name, such as `rifle`. |
| `Path` | Absolute path for a loose script, or an engine-relative `scripts/weapon_<name>.txt` path for a mounted script. |

Calls that reuse a cache entry return the same record. Leave its metadata
and root field intact. Replacing `KeyValues` changes the target of later cleanup
and can orphan the originally owned root.

## Cache and Filesystem Semantics

`Has()` checks the filesystem on each call. `Load()` checks the cache first.
On a miss it resolves the loose or mounted path and loads the file through
`KeyValues.CreateKeyValuesFromFile()`. It adds the record to the cache after
the factory succeeds. Call `ClearCache()` successfully before loading edited
files into new records.

`GetAll()` scans current classes with the native `GetClasses()` and checks
file availability for each one. The result includes only available scripts.
An available script can reuse its cached root after the file changes.

## Inspect a Requested Script

The example returns current script availability and the constructed loose-file
path for the requested name.

```js
const { Has, GetScriptPath } = require("weapons/scripts");

function InspectWeaponScript(strWeaponScriptName) {
	return { Exists: Has(strWeaponScriptName), WeaponScriptFilePath: GetScriptPath(strWeaponScriptName) };
}

module.exports = { InspectWeaponScript };
```

`Exists` can be `true` for a mounted file even when the loose path is absent.
`Load(strWeaponScriptName).Path` gives the path used to load that record and
can reflect an earlier cache entry.

## Load a Native Script Record

The cached record owns the native `KeyValues` root. The example returns that
root alongside copied fields.

```js
const { Load } = require("weapons/scripts");

function ReadWeaponScript(strWeaponScriptName) {
	const WeaponScriptRecord = Load(strWeaponScriptName);

	return {
		WeaponClassName: WeaponScriptRecord.ClassName,
		Damage: WeaponScriptRecord.KeyValues.GetKeyValuesInteger("Damage", 0),
		KeyValues: WeaponScriptRecord.KeyValues,
		WeaponName: WeaponScriptRecord.Name,
		WeaponScriptFilePath: WeaponScriptRecord.Path,
	};
}

module.exports = { ReadWeaponScript };
```

`Damage` is read at call time. Setters on `KeyValues` edit the cached tree.
To persist edits, pass a writable destination to `SaveKeyValuesToFile(strFileName)`
and check its boolean result. The module owns destruction of the cached root.

## Verify Cache Identity

Short, full, uppercase and whitespace-padded spellings of the same class
resolve to one cache entry.

```js
const { Load } = require("weapons/scripts");

function VerifyWeaponScriptCache(strWeaponScriptName) {
	const FirstWeaponScriptRecord = Load(strWeaponScriptName);
	const SecondWeaponScriptRecord = Load(`  ${FirstWeaponScriptRecord.ClassName.toUpperCase()}  `);

	return {
		WeaponClassName: FirstWeaponScriptRecord.ClassName,
		RecordShared: FirstWeaponScriptRecord === SecondWeaponScriptRecord,
		RootShared: FirstWeaponScriptRecord.KeyValues === SecondWeaponScriptRecord.KeyValues,
	};
}

module.exports = { VerifyWeaponScriptCache };
```

The example checks the current entry while its class name and root reference
are intact. A successful cache clear gives later loads a new entry.

## Build a Current-World Script Catalog

`GetAll()` scans current edicts and keeps classes with available scripts.
The example borrows each root and copies the scalar fields it needs.

```js
const { GetAll, GetClasses, GetNames } = require("weapons/scripts");

function BuildCurrentWeaponScriptCatalog() {
	const vecWeaponScriptRecords = GetAll();
	const vecWeaponScriptCatalog = [];
	for (const WeaponScriptRecord of vecWeaponScriptRecords) {
		vecWeaponScriptCatalog.push({
			WeaponClassName: WeaponScriptRecord.ClassName,
			Damage: WeaponScriptRecord.KeyValues.GetKeyValuesInteger("Damage", 0),
			KeyValues: WeaponScriptRecord.KeyValues,
			WeaponName: WeaponScriptRecord.Name,
			WeaponScriptFilePath: WeaponScriptRecord.Path,
		});
	}

	return { WeaponClassNames: GetClasses(), WeaponNames: GetNames(), WeaponScriptCatalog: vecWeaponScriptCatalog };
}

module.exports = { BuildCurrentWeaponScriptCatalog };
```

`GetAll()`, `GetClasses()` and `GetNames()` scan independently. Entity changes
between calls can produce different memberships.

## Refresh the Cache Deliberately

Validate the requested script name and stop consumers before refreshing.
The example returns the new record after clearing all cached roots.

```js
const { ClearCache, Load } = require("weapons/scripts");

function RefreshWeaponScript(strWeaponScriptName) {
	ClearCache();

	return Load(strWeaponScriptName);
}

module.exports = { RefreshWeaponScript };
```

Use this in controlled reload code. It affects every cached weapon script
in the plugin context.

Clear and reload are not transactional. A cleanup exception prevents `Load()`.
If the later load fails, the old entries are already gone. `ClearCache()`
returns `true` when the destroy loop completes, including when a destroy
call returns `false`.

## Ownership and Lifetime

The cache owns each root and keeps its records reachable within the plugin
context. Borrowed roots and child nodes are usable only until their owning
root is destroyed. Leave destruction to `ClearCache()` and discard old
roots before cleanup. Copy metadata you need to keep.

The scan methods return new arrays. `GetAll()` can reuse cached records.
Script records describe files independently of individual live weapons.
Keep cache operations on the game thread and finish cleanup before loading
new records.

## Errors and Partial Cleanup

- Invalid names throw `TypeError` before filesystem access. A cache miss
  in `Load()` can throw for a missing file, failed read or allocation.
  After a factory load failure, a cleanup error can replace the original.
- Native scans propagate runtime errors, including unavailable global
  state. `GetAll()` has no rollback. If a later load fails, earlier records
  remain cached and the call throws. Reads in the catalog example can also
  throw.
- `ClearCache()` destroys roots in insertion order. A thrown destroy call
  stops the loop and leaves the cache map in place. Earlier roots can be
  destroyed while their cache records are still present. A `false` destroy
  result allows cleanup to continue.

## Related Modules

- [`keyvalues`](keyvalues.md) documents the native owning root and typed tree operations.
- [`weapons`](weapons.md) exposes current live weapon entities and native class/name scans.
- [`weapons/data`](weapons-data.md) provides packaged profile metadata independent of live entities and script files.
- [`filesystem`](filesystem.md) documents the existence check used by `Has()` and cache-miss `Load()`.
