# `require("players/teams")`

> AI navigation: read Selected Profile and Names And Numbers before using
> team selectors across SDK branches.

`players/teams` uses the selected Source 1 SDK's profile for team names,
numbers, classes, and team-manager class names. It also filters players and
calls the SDK to change teams. It does not export game-specific constants
such as `SURVIVOR`, `INFECTED`, `RED`, or `BLUE`.

Profile queries read the current file, normally at
`addons/sourcejs/data/sourcejs/teams/<profile>.ini`. Numeric selectors bypass
the file. The CommonJS entry returns the native module object. See
[`packages/sourcejs/players/teams.js`](../../packages/sourcejs/players/teams.js).

## Contents

- [Import](#import)
- [Selected Profile](#selected-profile)
- [Names And Numbers](#names-and-numbers)
- [Classes And Managers](#classes-and-managers)
- [Filtering Players](#filtering-players)
- [Changing Teams](#changing-teams)
- [Errors](#errors)
- [Lifecycle](#lifecycle)
- [Related Modules](#related-modules)

## Import

`InspectTeamProfile()` checks the installed branch and profile against the
current file. It returns `{ DataProfile, ProfileFromDisk, SDKBranch }`.

```js
const {
	DataProfile,
	GetTeamProfile,
	SDKBranch,
	GetTeamSupportedBranches,
} = require("players/teams");

function InspectTeamProfile() {
	const strProfileFromDisk = GetTeamProfile();
	const vecBranches = GetTeamSupportedBranches();

	if (strProfileFromDisk !== DataProfile) {
		throw new Error(`Installed profile ${DataProfile} does not match ${strProfileFromDisk} from disk.`);
	}

	if (!vecBranches.includes(SDKBranch)) {
		throw new Error(`The selected SDK branch is not supported: ${SDKBranch}.`);
	}

	return { DataProfile, ProfileFromDisk: strProfileFromDisk, SDKBranch };
}

module.exports = { InspectTeamProfile };
```

| Export | Result | Purpose |
| --- | --- | --- |
| `SDKBranch` | `string` | Build-time HL2SDK branch used by this binary. |
| `DataProfile` | `string` | Team-profile name selected when the module is installed. |
| `GetTeamProfile()` | `string` | Load the current file and return the profile name selected by this binary's SDK branch. |
| `GetTeamSupportedBranches()` | string array | Return the binary's static Source 1 branch list without reading the profile. |

Some branch identifiers map to Valve game names in filenames. `l4d2` uses
`left4dead2.ini`, `css` uses `cstrike.ini`, and `tf2` uses `tf.ini`.

## Selected Profile

| Function | Result | Purpose |
| --- | --- | --- |
| `GetTeamData()` | profile object | Return `{ Names, Numbers, ClassesByName, ClassesByNumber, Managers }` from the current profile file. |
| `GetTeamNames()` | object | Return public team name to integer number mappings. |
| `GetTeamNumbers()` | object | Return integer number to public team name mappings. |
| `GetTeamClassesByName()` | object | Return public player-class name to integer class mappings. |
| `GetTeamClassesByNumber()` | object | Return integer class to public player-class name mappings. |
| `GetTeamManagers()` | string array | Return configured team-manager entity class names. |

Each call builds a fresh object or array from the current profile. Changes
to a returned value stay in that JavaScript object.

Mapping entries, manager-array indexes, and the five `GetTeamData()` fields
are own writable, enumerable, configurable data properties. Definition
bypasses inherited setters. The binding converts team and class names to
PascalCase keys and reverse-map signed numbers to string keys. Manager class
names and SDK branch identifiers keep their original spelling.

Use own keys on the returned plain objects and arrays.
`GetTeamSupportedBranches()` also returns an array with own index properties.
Profile-loading errors propagate, and native construction publishes the
result after all fields have been created.

The example compares separate reads of the profile. Concurrent edits can
produce a mismatch. Parsing skips unrecognized or malformed entries.

```js
const {
	GetTeamClassesByName,
	GetTeamClassesByNumber,
	GetTeamData,
	GetTeamManagers,
	GetTeamNames,
	GetTeamNumbers,
} = require("players/teams");

function InspectTeamData() {
	const Profile = GetTeamData();
	const CurrentNames = GetTeamNames();
	const CurrentNumbers = GetTeamNumbers();
	const CurrentClassesByName = GetTeamClassesByName();
	const CurrentClassesByNumber = GetTeamClassesByNumber();
	const vecCurrentManagers = GetTeamManagers();

	if (JSON.stringify(Profile.Names) !== JSON.stringify(CurrentNames)) {
		throw new Error("GetTeamData().Names does not match GetTeamNames().");
	}

	if (JSON.stringify(Profile.Numbers) !== JSON.stringify(CurrentNumbers)) {
		throw new Error("GetTeamData().Numbers does not match GetTeamNumbers().");
	}

	if (JSON.stringify(Profile.ClassesByName) !== JSON.stringify(CurrentClassesByName)) {
		throw new Error("GetTeamData().ClassesByName does not match GetTeamClassesByName().");
	}

	if (JSON.stringify(Profile.ClassesByNumber) !== JSON.stringify(CurrentClassesByNumber)) {
		throw new Error("GetTeamData().ClassesByNumber does not match GetTeamClassesByNumber().");
	}

	if (JSON.stringify(Profile.Managers) !== JSON.stringify(vecCurrentManagers)) {
		throw new Error("GetTeamData().Managers does not match GetTeamManagers().");
	}

	return {
		ClassesByName: CurrentClassesByName,
		ClassesByNumber: CurrentClassesByNumber,
		Managers: vecCurrentManagers,
		Names: CurrentNames,
		Numbers: CurrentNumbers,
	};
}

module.exports = { InspectTeamData };
```

## Names And Numbers

| Function | Result | Purpose |
| --- | --- | --- |
| `GetTeamNumber(Team)` | signed Int32 `number` | Pass a primitive Int32 through without profile I/O, or load the profile to resolve a string. Missing, `undefined`, `null`, and unknown strings produce `-1`. |
| `GetTeamName(nTeamIndex)` | `string` | Require a primitive Int32 and load the profile to resolve its name. Unmapped numbers, including negative values, produce `""`. |

String lookup folds ASCII case and ignores `_`, `-`, and ordinary spaces.
It treats numeric strings as names. The native PascalCase conversion removes
those separators and capitalizes the initial character and each character
following a separator. Numeric selectors require a primitive signed 32-bit
integer.

Profile numbers are signed. Duplicate names, numbers, or normalized names
can break round trips. `InspectTeamMappings()` checks that the current
mappings are reversible and returns `{ Name, Number }` entries.

```js
const {
	GetTeamName,
	GetTeamNames,
	GetTeamNumber,
} = require("players/teams");

function InspectTeamMappings() {
	const vecTeamMappings = [];

	for (const [strTeamName, nTeamNumber] of Object.entries(GetTeamNames())) {
		const strTeamNameWithSeparators = strTeamName.replace(/[A-Z]/g, (strCharacter) => `_${strCharacter.toLowerCase()}`);
		const strResolvedName = GetTeamName(nTeamNumber);
		const nResolvedNumber = GetTeamNumber(strTeamName);
		const nNumberFromSeparatedName = GetTeamNumber(strTeamNameWithSeparators);

		if ((strResolvedName !== strTeamName) || (nResolvedNumber !== nTeamNumber) || (nNumberFromSeparatedName !== nTeamNumber)) {
			throw new Error(`Team mapping is not reversible: ${strTeamName}=${nTeamNumber}.`);
		}

		vecTeamMappings.push({ Name: strResolvedName, Number: nResolvedNumber });
	}

	return vecTeamMappings;
}

module.exports = { InspectTeamMappings };
```

## Classes And Managers

Class maps can be empty when the profile defines no player classes.
`InspectTeamClasses()` checks that each class number maps back to its name and returns
`{ ByName, ByNumber, ManagerClasses }`. `ManagerClasses` contains engine
server-class names.

```js
const {
	GetTeamClassesByName,
	GetTeamClassesByNumber,
	GetTeamManagers,
} = require("players/teams");

function InspectTeamClasses() {
	const ClassesByName = GetTeamClassesByName();
	const ClassesByNumber = GetTeamClassesByNumber();

	for (const [strClassName, nClassNumber] of Object.entries(ClassesByName)) {
		if (ClassesByNumber[nClassNumber] !== strClassName) {
			throw new Error(`Player-class mapping is not reversible: ${strClassName}=${nClassNumber}.`);
		}
	}

	return {
		ByName: ClassesByName,
		ByNumber: ClassesByNumber,
		ManagerClasses: GetTeamManagers(),
	};
}

module.exports = { InspectTeamClasses };
```

## Filtering Players

| Function | Result | Purpose |
| --- | --- | --- |
| `GetPlayersByTeam(Team?)` | native player array | Resolve an Int32 or configured name; include connected matching players. Omitted, `undefined`, `null`, unknown names, and **every negative Int32** select all connected players. |

`GetPlayersByTeam()` enumerates connected humans and bots in ascending
entity-index order and skips free slots. A nonnegative Int32 filters by
team number even if that number is absent from the profile. String selectors
read the profile. To filter fake clients, use [`players/bots`](players-bots.md)
or [`filters/players`](filters-players.md).

`InspectTeamRosters()` validates each configured name and its nonnegative
number before filtering. This prevents an unknown or negative selector from
broadening the query. It returns `Rosters` by team name and `AllConnected`
for the unfiltered query. Both contain player indexes.

```js
const {
	GetPlayersByTeam,
	GetTeamName,
	GetTeamNames,
	GetTeamNumber,
} = require("players/teams");

function InspectTeamRosters() {
	const Rosters = Object.create(null);

	for (const [strTeamName, nTeamNumber] of Object.entries(GetTeamNames())) {
		if ((nTeamNumber < 0) || (GetTeamNumber(strTeamName) !== nTeamNumber) || (GetTeamName(nTeamNumber) !== strTeamName)) {
			throw new Error(`Invalid team mapping: ${strTeamName}=${nTeamNumber}.`);
		}

		const vecRoster = GetPlayersByTeam(strTeamName);
		if (vecRoster.some((Player) => Player.Team !== nTeamNumber)) {
			throw new Error(`GetPlayersByTeam() returned a player outside ${strTeamName}.`);
		}

		Rosters[strTeamName] = vecRoster.map((Player) => Player.Index);
	}

	return {
		AllConnected: GetPlayersByTeam().map((Player) => Player.Index),
		Rosters,
	};
}

module.exports = { InspectTeamRosters };
```

## Changing Teams

| Function | Result | Purpose |
| --- | --- | --- |
| `ChangePlayerTeam(nEntityIndex, Team)` | `true` | Resolve an index or index-bearing player record, then a primitive Int32 or configured name; require a non-negative result and valid player information on a non-free edict before `IPlayerInfo::ChangeTeam()`. A throwing `Index` getter aborts before team resolution or the gameplay action. |

`MovePlayerToTeam(unPlayerIndex, strConfiguredTeamName)` resolves the name
with `GetTeamNumber()` before requesting the change. The native call also
accepts a nonnegative Int32 directly and bypasses the profile in that case.
`true` reports that the void SDK `ChangeTeam()` call returned. The game
decides the resulting team and any side effects. The example's `Changed`
field compares `PreviousTeam` with `TargetTeam`.

```js
const { Player } = require("players/entity");
const { ChangePlayerTeam, GetTeamNumber } = require("players/teams");

function MovePlayerToTeam(unPlayerIndex, strConfiguredTeamName) {
	const nMinimumInt32Value = -2_147_483_648;
	const nMaximumInt32Value = 2_147_483_647;

	if (!Number.isInteger(unPlayerIndex) || (unPlayerIndex <= 0) || (unPlayerIndex > nMaximumInt32Value)) {
		throw new TypeError("unPlayerIndex must be a positive Int32.");
	}

	if ((typeof strConfiguredTeamName !== "string") || (strConfiguredTeamName.length === 0)) {
		throw new TypeError("strConfiguredTeamName must be a non-empty string.");
	}

	const nTargetTeam = GetTeamNumber(strConfiguredTeamName);
	if (!Number.isInteger(nTargetTeam) || (nTargetTeam < 0) || (nTargetTeam > nMaximumInt32Value)) {
		throw new RangeError(`Unknown or invalid team name: ${strConfiguredTeamName}.`);
	}

	const CurrentPlayer = Player(unPlayerIndex);
	if ((CurrentPlayer === null) || (typeof CurrentPlayer !== "object") || Array.isArray(CurrentPlayer)) {
		throw new TypeError(`Player ${unPlayerIndex} did not return a player record.`);
	}

	const unResolvedPlayerIndex = CurrentPlayer.Index;
	if (unResolvedPlayerIndex !== unPlayerIndex) {
		throw new Error(`Player ${unPlayerIndex} returned a different index.`);
	}

	const IsConnected = CurrentPlayer.IsConnected;
	const GetTeam = CurrentPlayer.GetTeam;
	if ((typeof IsConnected !== "function") || (typeof GetTeam !== "function")) {
		throw new TypeError(`Player ${unPlayerIndex} requires IsConnected() and GetTeam().`);
	}

	const bConnected = IsConnected.call(CurrentPlayer);
	if (typeof bConnected !== "boolean") {
		throw new TypeError(`Player ${unPlayerIndex} returned an invalid connection status.`);
	}

	if (!bConnected) {
		throw new Error(`Player ${unPlayerIndex} is not connected.`);
	}

	const nPreviousTeam = GetTeam.call(CurrentPlayer);
	if (!Number.isInteger(nPreviousTeam) || (nPreviousTeam < nMinimumInt32Value) || (nPreviousTeam > nMaximumInt32Value)) {
		throw new TypeError(`Player ${unPlayerIndex} returned an invalid previous team.`);
	}

	if (ChangePlayerTeam(unPlayerIndex, nTargetTeam) !== true) {
		throw new Error(`Failed to request team ${strConfiguredTeamName} for player ${unPlayerIndex}.`);
	}

	return {
		Changed: nPreviousTeam !== nTargetTeam,
		Index: unResolvedPlayerIndex,
		PreviousTeam: nPreviousTeam,
		TargetTeam: nTargetTeam,
	};
}

module.exports = { MovePlayerToTeam };
```

## Errors

- For multi-SDK plugins, read `GetTeamNames()` and `GetTeamClassesByName()`
  or validate configured team names with `GetTeamNumber()`.
- `GetPlayersByTeam()` has no boolean bot-inclusion argument. It includes
  connected humans and bots that match the selector.
- `GetTeamNumber()` returns `-1` for an unknown name. It passes through
  primitive Int32 values, including negatives. `GetTeamName()` returns `""`
  for an unmapped number. Each negative selector disables filtering in
  `GetPlayersByTeam()`.
- The native callbacks attempt to convert C++ failures to JavaScript
  errors and preserve existing getter exceptions. Results are published
  after construction. Profile and SDK errors still propagate.
- `ChangePlayerTeam()` requires player information on a non-free edict.
  Negative numbers and unknown configured names throw. The example also
  checks `IsConnected()` before making the request. Nonnegative numeric
  teams are forwarded directly to the game DLL.
- A missing or unreadable profile, a profile with no usable `[names]`
  entries, or an unavailable runtime directory causes a profile lookup to
  fail. File errors include the attempted path. Parsing may skip malformed
  lines.

## Lifecycle

Profile accessors and string team lookups read the selected INI on every
call. Edit that file to persist configuration. `DataProfile` and `SDKBranch`
are installation metadata. `GetTeamSupportedBranches()` returns a fresh
array from the static branch list. Numeric, nullish, and omitted selectors
bypass file reads.

`GetPlayersByTeam()` reads the connected roster at call time.
`ChangePlayerTeam()` invokes `IPlayerInfo::ChangeTeam()` immediately. The
plugin owns any restoration while the same player remains valid.

Run player operations on the game thread after player interfaces and globals
are initialized. Player records borrow live engine state. Use the example
while the player stays in the same slot between validation and mutation.
Resolve the player again after disconnect, map transition, or callbacks
that can replace the slot occupant.

Call the exported helpers when you need to inspect team data or request a
change. They propagate read and mutation errors. The change helper uses its
checked numeric target directly, so it reads the name mapping once.

## Related Modules

- [`players/entity`](players-entity.md) exposes the current `Team` property and instance `SetTeam()` method.
- [`players/bots`](players-bots.md) separates current human and fake clients.
- [`filters/players`](filters-players.md) combines team, bot and alive-state filters.
- [`entities/classes`](entities-classes.md) finds team-manager entities by the configured server-class names.
