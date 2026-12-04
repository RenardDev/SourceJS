# `require("core/cache")`

> Warning: this API reference is large for AI-agent processing. Use the table of contents to navigate directly to the relevant section.

## Table of contents

- [Location and purpose](#location-and-purpose)
- [Import](#import)
- [Exports](#exports)
- [`CachedProperty`](#cachedproperty)
- [Examples](#examples)
- [Safe use](#safe-use)
- [Related files](#related-files)

## Location and purpose

The implementation lives in [`packages/sourcejs/core/cache.js`](../../packages/sourcejs/core/cache.js). It stores property results on the receiving object under a symbol unique to each `CachedProperty` instance. Function wrappers store one result per object/function receiver in a `WeakMap`; arguments are not part of the cache key. Use it when a computed result should be reused until explicit invalidation. Cached objects are returned by reference, not copied or frozen, so their contents can still change.

## Import

```js
const { CachedProperty, CacheFunctionResult, ClearCachedProperty } = require("core/cache");
```

## Exports

| Export | Kind | Signature |
| --- | --- | --- |
| [`MODULE_NAME`](#module_name) | Constant | JavaScript module name (`"core/cache"`). |
| [`CachedProperty`](#cachedproperty-1) | Class | `new CachedProperty(Getter, Options = {})` |
| [`CacheFunctionResult`](#cachefunctionresult) | Function | `CacheFunctionResult(Callback)` |
| [`ClearAllCachedProperties`](#clearallcachedproperties) | Function | `ClearAllCachedProperties(Instance)` |
| [`ClearCachedProperty`](#clearcachedproperty) | Function | `ClearCachedProperty(Instance, PropertyValue)` |
| [`ClearFunctionCaches`](#clearfunctioncaches) | Function | `ClearFunctionCaches()` |
| [`CreateCachedProperty`](#createcachedproperty) | Function | `CreateCachedProperty(TargetOrGetter, PropertyKey = null, Descriptor = null)`; the decorator form also accepts a symbol property name. |

## `CachedProperty`

### Options

| Option | Signature |
| --- | --- |
| `Name` | Property name, or `null` to infer it from the getter name. |
| `CacheKey` | Description used for the cache symbol, or `null` to use the resolved property name, falling back to `"CachedProperty"`. The description does not share a cache with another property instance. |
| `Enumerable` | Whether the installed property is enumerable; defaults to `false`. |
| `Configurable` | Whether the installed property is configurable; defaults to `true`. |

### Members

| Member | Signature |
| --- | --- |
| `Getter` | Writable property containing the getter evaluated with the instance as `this`. |
| `Name` | Writable property containing the property name inferred from options or the getter. |
| `CacheKey` | Writable property containing the symbol used to store the cached value on an instance. |
| `Enumerable` | Writable property used by `GetPropertyDescriptor()`. |
| `Configurable` | Writable property used by `GetPropertyDescriptor()`. |
| `GetCachedValue` | `GetCachedValue(Instance)` returns the cached value, or calls the getter with `Instance` as its receiver and stores the result. `Instance` must be an object or function. |
| `ClearCachedValue` | `ClearCachedValue(Instance)` deletes the cached symbol property. It returns `true` when the deletion succeeds or the property was already absent. `Instance` must be an object or function. |
| `GetPropertyDescriptor` | `GetPropertyDescriptor()` returns an accessor descriptor with a `get` function and the current `enumerable` and `configurable` flags. |
| `InstallCachedProperty` | `InstallCachedProperty(Target, PropertyKey = undefined)`; accepts a non-empty string or symbol, defaults to `Name`, and returns this `CachedProperty`. |
| `WrapPropertyDescriptor` | Static `WrapPropertyDescriptor(PropertyDescriptor, Options = {})`; creates a `CachedProperty` from the descriptor getter and the supplied options, not from the descriptor flags. |

## Examples

### `CachedProperty`

```js
const { CachedProperty } = require("core/cache");

class MapConfiguration {
	constructor(mapValues) {
		this.Values = mapValues;
	}
}

function GetConfigurationSummary() {
	return `${this.Values.size} configuration overrides`;
}

const SummaryCachedProperty = new CachedProperty(GetConfigurationSummary, { Name: "Summary", Enumerable: true });
SummaryCachedProperty.InstallCachedProperty(MapConfiguration.prototype);

const MapConfigurationInstance = new MapConfiguration(new Map([
	["sv_gravity", "800"],
	["sv_alltalk", "0"],
]));
console.log(MapConfigurationInstance.Summary);
```

### `CreateCachedProperty`

```js
const { CreateCachedProperty } = require("core/cache");

class PluginRecord {
	constructor(strName) {
		this.Name = strName;
	}
}

function GetNormalizedPluginName() {
	return this.Name.trim().toLowerCase();
}

const NormalizedNameCachedProperty = CreateCachedProperty(GetNormalizedPluginName, "NormalizedName");
NormalizedNameCachedProperty.InstallCachedProperty(PluginRecord.prototype);

const PluginRecordInstance = new PluginRecord("  Match Stats  ");
console.log(PluginRecordInstance.NormalizedName);
```

The three-argument form returns a wrapped accessor descriptor for an existing getter.

```js
const { CreateCachedProperty } = require("core/cache");

class PlayerLabel {
	constructor(unClientIndex, strName) {
		this.ClientIndex = unClientIndex;
		this.Name = strName;
	}

	get DisplayName() {
		return `#${this.ClientIndex} ${this.Name}`;
	}
}

const DisplayNameDescriptor = Object.getOwnPropertyDescriptor(PlayerLabel.prototype, "DisplayName");
const CachedDisplayNameDescriptor = CreateCachedProperty(PlayerLabel.prototype, "DisplayName", DisplayNameDescriptor);
Object.defineProperty(PlayerLabel.prototype, "DisplayName", CachedDisplayNameDescriptor);
```

### `CacheFunctionResult`

`CacheFunctionResult(Callback)` returns a function that caches the result for each object or function receiver. The wrapper forwards arguments on a cache miss. An exception from `Callback` propagates before a result is stored.

```js
const { CacheFunctionResult } = require("core/cache");

function GetPlayerSummary() {
	return `${this.Name}: ${this.Kills} kills`;
}

const BuildPlayerSummary = CacheFunctionResult(GetPlayerSummary);
const RoundStatistics = { Name: "Ren", Kills: 7 };
const strFirstSummary = BuildPlayerSummary.call(RoundStatistics);

RoundStatistics.Kills = 8;

const strCachedSummary = BuildPlayerSummary.call(RoundStatistics);
console.log(strFirstSummary === strCachedSummary);
```

### `ClearAllCachedProperties`

```js
const { CachedProperty, ClearAllCachedProperties } = require("core/cache");

const PlayerState = { Name: "Ren", Kills: 4 };

function GetPlayerLabel() {
	return `${this.Name}: ${this.Kills}`;
}

function GetPlayerScore() {
	return this.Kills * 10;
}

const LabelCachedProperty = new CachedProperty(GetPlayerLabel);
const ScoreCachedProperty = new CachedProperty(GetPlayerScore);

LabelCachedProperty.GetCachedValue(PlayerState);
ScoreCachedProperty.GetCachedValue(PlayerState);

PlayerState.Kills = 5;

const unCacheDeletionCount = ClearAllCachedProperties(PlayerState);
console.log(`Successful cache deletions (including absent keys): ${unCacheDeletionCount}; score is now ${ScoreCachedProperty.GetCachedValue(PlayerState)}.`);
```

### `ClearCachedProperty`

`ClearCachedProperty(Instance, PropertyValue)` deletes the cache slot when given a `CachedProperty` instance. A string or symbol selects the exact property key to delete. The returned boolean follows JavaScript's `delete` operation, including `true` for a key that was already absent.

```js
const { CachedProperty, ClearCachedProperty } = require("core/cache");

const MapState = { Name: "c1m1_hotel" };

function GetUppercaseMapName() {
	return this.Name.toUpperCase();
}

const UppercaseNameCachedProperty = new CachedProperty(GetUppercaseMapName);
console.log(UppercaseNameCachedProperty.GetCachedValue(MapState));

MapState.Name = "c1m2_streets";

if (!ClearCachedProperty(MapState, UppercaseNameCachedProperty)) {
	throw new Error("Unable to clear the cached uppercase map name.");
}

console.log(UppercaseNameCachedProperty.GetCachedValue(MapState));
```

### `ClearFunctionCaches`

```js
const { CacheFunctionResult, ClearFunctionCaches } = require("core/cache");

let unCalculationCount = 0;

function GetTeamScore() {
	++unCalculationCount;

	return this.SurvivorScore + this.InfectedScore;
}

const CalculateTeamScore = CacheFunctionResult(GetTeamScore);
const TeamScores = { SurvivorScore: 620, InfectedScore: 280 };
CalculateTeamScore.call(TeamScores);
CalculateTeamScore.call(TeamScores);

const unClearedFunctionCacheCount = ClearFunctionCaches();
if (unClearedFunctionCacheCount < 1) {
	throw new Error("No function cache state was cleared.");
}

CalculateTeamScore.call(TeamScores);

console.log(`Score was calculated ${unCalculationCount} times.`);
```

### `MODULE_NAME`

```js
const { MODULE_NAME } = require("core/cache");

console.log(`Cache helpers loaded from ${MODULE_NAME}.`);
```

### `CachedProperty.ClearCachedValue`

```js
const { CachedProperty } = require("core/cache");

const NumericState = { Value: 10 };

function GetDoubledValue() {
	return this.Value * 2;
}

const DoubledValueCachedProperty = new CachedProperty(GetDoubledValue);
console.log(DoubledValueCachedProperty.GetCachedValue(NumericState));

NumericState.Value = 20;

if (!DoubledValueCachedProperty.ClearCachedValue(NumericState)) {
	throw new Error("Unable to clear the cached doubled value.");
}

console.log(DoubledValueCachedProperty.GetCachedValue(NumericState));
```

### `CachedProperty.GetPropertyDescriptor`

```js
const { CachedProperty } = require("core/cache");

function GetPlayerSummary() {
	return `${this.Players.length} connected players`;
}

const PlayerSummaryCachedProperty = new CachedProperty(GetPlayerSummary, { Enumerable: true });
const ServerState = { Players: [1, 2, 3] };
Object.defineProperty(ServerState, "Summary", PlayerSummaryCachedProperty.GetPropertyDescriptor());

console.log(Object.keys(ServerState).includes("Summary"));
console.log(ServerState.Summary);
```

### `CachedProperty.GetCachedValue`

```js
const { CachedProperty } = require("core/cache");

let g_unGetterReadCount = 0;

function GetPlayerName() {
	++g_unGetterReadCount;

	return this.Name;
}

const PlayerNameCachedProperty = new CachedProperty(GetPlayerName);
const PlayerState = { Name: "Ren" };
PlayerNameCachedProperty.GetCachedValue(PlayerState);
PlayerNameCachedProperty.GetCachedValue(PlayerState);

console.log(`Backing getter reads: ${g_unGetterReadCount}`);
```

### `CachedProperty.Getter`

```js
const { CachedProperty } = require("core/cache");

function GetNormalizedMapName() {
	return this.Name.toLowerCase();
}

const NormalizedMapNameCachedProperty = new CachedProperty(GetNormalizedMapName);
const MapState = { Name: "C1M1_HOTEL" };
console.log(NormalizedMapNameCachedProperty.Getter.call(MapState));
```

### `CachedProperty.InstallCachedProperty`

```js
const { CachedProperty } = require("core/cache");

class RoundResult {
	constructor(unSurvivorScore, unInfectedScore) {
		this.SurvivorScore = unSurvivorScore;
		this.InfectedScore = unInfectedScore;
	}
}

function GetTotalRoundScore() {
	return this.SurvivorScore + this.InfectedScore;
}

const TotalScoreCachedProperty = new CachedProperty(GetTotalRoundScore, { Name: "TotalScore" });
TotalScoreCachedProperty.InstallCachedProperty(RoundResult.prototype);

console.log(new RoundResult(620, 280).TotalScore);
```

### `CachedProperty.WrapPropertyDescriptor`

```js
const { CachedProperty } = require("core/cache");

class TeamState {
	constructor(vecPlayers) {
		this.Players = vecPlayers;
	}

	get PlayerCount() {
		return this.Players.length;
	}
}

const OriginalDescriptor = Object.getOwnPropertyDescriptor(TeamState.prototype, "PlayerCount");
const PlayerCountCachedProperty = CachedProperty.WrapPropertyDescriptor(OriginalDescriptor, { Name: "PlayerCount" });
PlayerCountCachedProperty.InstallCachedProperty(TeamState.prototype);

console.log(new TeamState([1, 2, 3, 4]).PlayerCount);
```

### `CachedProperty` metadata

```js
const { CachedProperty } = require("core/cache");

function GetSummaryValue() {
	return this.Value;
}

const SummaryCachedProperty = new CachedProperty(GetSummaryValue, { Name: "Summary", Enumerable: true, Configurable: false });
console.log({
	Name: SummaryCachedProperty.Name,
	CacheKeyType: typeof SummaryCachedProperty.CacheKey,
	Enumerable: SummaryCachedProperty.Enumerable,
	Configurable: SummaryCachedProperty.Configurable,
});
```

## Safe use

- Cached properties reuse the stored result until cleared; object results are shared references and can still be mutated. Invalidate the relevant cache immediately after changing any source field used by its getter.
- `CacheFunctionResult()` caches one result per receiver and does not include call arguments in the cache key. Do not use it for argument-dependent results unless the first result is intentionally reused.
- `ClearFunctionCaches()` resets every function cache created by this module, not only one wrapper.
- `ClearAllCachedProperties()` returns the number of successful cache-key deletions across registered `CachedProperty` instances. Deleting an absent key also succeeds; the count does not measure previously stored values. An exception interrupts the operation without rolling back earlier deletions.
- Deleting the installed getter by name leaves its cached value under the separate symbol. Object reflection can discover cache symbols.
- The module retains registered `CachedProperty` instances and function-cache state for its lifetime. Clearing cached results does not unregister those definitions. Create and reuse cache definitions deliberately; do not create new ones on every frame.
- `CachedProperty` exposes writable `Getter`, `Name`, `CacheKey`, `Enumerable`, and `Configurable` properties. Configure new instances through constructor options and prefer its public methods instead of mutating metadata after installation.

## Related files

- [`packages/sourcejs/core/cache.js`](../../packages/sourcejs/core/cache.js) contains the implementation documented here.
- [`core.md`](core.md) documents the aggregate core API and lifecycle helpers.
- [`packages/sourcejs/core.js`](../../packages/sourcejs/core.js) contains the surrounding core package implementation.
