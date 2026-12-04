# `require("players")`

> AI navigation: start with Resolving Players for live identity, then read
> the section for the operation you need.

`players` resolves live engine clients on supported Source 1 branches. It
combines `IPlayerInfo` and native entity operations with SourceJS
authorization, voice, trace, netchannel, sound, team, and weapon services.

The facade and decorator share an implementation in
[`packages/sourcejs/players/index.js`](../../packages/sourcejs/players/index.js).
Use [`players/entity`](players-entity.md) for a decorated player object.

Operations that require an unavailable SDK property or capability throw.
`GetFrozen()` and `SetFrozen()` are exported when the compiled SDK defines
`FL_FROZEN`.

## Contents

- [Import](#import)
- [Resolving Players](#resolving-players)
- [Identity And Connection State](#identity-and-connection-state)
- [Teams And Classes](#teams-and-classes)
- [Commands, Chat, And Events](#commands-chat-and-events)
- [Moderation And Voice](#moderation-and-voice)
- [Movement And Player State](#movement-and-player-state)
- [View And Tracing](#view-and-tracing)
- [Client Networking](#client-networking)
- [Weapons And Ammunition](#weapons-and-ammunition)
- [Restrictions And Dropping](#restrictions-and-dropping)
- [Errors](#errors)
- [Lifecycle](#lifecycle)
- [Related Modules](#related-modules)

## Import

```js
const {
	Player,
	Ban,
	ChangeTeam,
	DecoratePlayer,
	DropWeapon,
	ExecuteClientCommand,
	FireGameEvent,
	FromUserID,
	GetActiveWeapon,
	GetAllPlayers,
	GetClientCVarValue,
	GetClientCount,
	GetEyeLocation,
	GetFlashlight,
	GetFrozen,
	GetGodMode,
	GetJetpack,
	GetLanguage,
	GetMaximumClients,
	GetName,
	GetNetInfo,
	GetNoBlock,
	GetNoClip,
	GetPermissions,
	GetPlayerClass,
	GetPlayerClassName,
	GetPrimaryWeapon,
	GetProjectileAmmo,
	GetProjectileIndexes,
	GetRawSteamID,
	GetSecondaryWeapon,
	GetSpectators,
	GetStuck,
	GetTeam,
	GetTeamName,
	GetTraceRay,
	GetViewCoordinates,
	GetViewEntity,
	GetViewPlayer,
	GetViewVector,
	GetWeapon,
	GetWeaponIndexes,
	GetWeapons,
	IsBot,
	IsConnected,
	IsDead,
	IsFakeClient,
	IsHLTV,
	IsInAVehicle,
	IsMuted,
	IsObserver,
	IsWeaponRestricted,
	Kick,
	Mute,
	PlaySound,
	Push,
	RestrictWeapons,
	Say,
	SayTeam,
	SendConVarValue,
	SetActiveWeapon,
	SetEyeLocation,
	SetFlashlight,
	SetFrozen,
	SetGodMode,
	SetJetpack,
	SetName,
	SetNoBlock,
	SetNoClip,
	SetPlayerClass,
	SetPlayerClassName,
	SetProjectileAmmo,
	SetStuck,
	SetTeam,
	SetTeamName,
	SetViewCoordinates,
	SetViewEntity,
	SetViewPlayer,
	Slay,
	Spawn,
	Unmute,
	UnrestrictWeapons,
} = require("players");

const g_vecMandatoryGroups = [
	[Player, GetAllPlayers, GetClientCount, DecoratePlayer, FromUserID, GetMaximumClients],
	[Ban, ChangeTeam, ExecuteClientCommand, FireGameEvent, Kick, Mute, PlaySound, Say, SayTeam, Slay, Spawn, GetSpectators, Unmute],
	[GetLanguage, GetName, GetPermissions, GetRawSteamID, IsBot, IsConnected, IsDead, IsFakeClient, IsHLTV, IsInAVehicle, IsMuted, IsObserver],
	[GetPlayerClass, GetPlayerClassName, GetTeam, GetTeamName, SetName, SetPlayerClass, SetPlayerClassName, SetTeam, SetTeamName],
	[GetEyeLocation, GetTraceRay, GetViewCoordinates, GetViewEntity, GetViewPlayer, GetViewVector, Push, SetEyeLocation, SetViewCoordinates, SetViewEntity, SetViewPlayer],
	[GetClientCVarValue, GetNetInfo, SendConVarValue],
	[GetFlashlight, GetGodMode, GetJetpack, GetNoBlock, GetNoClip, GetStuck, SetFlashlight, SetGodMode, SetJetpack, SetNoBlock, SetNoClip, SetStuck],
	[DropWeapon, GetActiveWeapon, GetProjectileAmmo, GetWeapon, IsWeaponRestricted, GetPrimaryWeapon, GetProjectileIndexes, RestrictWeapons, GetSecondaryWeapon, SetActiveWeapon, SetProjectileAmmo, UnrestrictWeapons, GetWeaponIndexes, GetWeapons],
];

if (g_vecMandatoryGroups.flat().some((PlayerOperation) => typeof PlayerOperation !== "function")) {
	throw new Error("The players module does not expose its complete mandatory API.");
}

if ((typeof GetFrozen === "function") !== (typeof SetFrozen === "function")) {
	throw new Error("The selected SDK exposes an incomplete frozen-state capability.");
}
```

For standalone operations that take a player, pass a decorated wrapper or
an index if the operation accepts one. `Player()`, `FromUserID()`, and
`GetAllPlayers()` return wrappers that borrow engine state. Resolve and
validate players on the game thread while their slots are current.

## Resolving Players

| Export | Result | Purpose |
| --- | --- | --- |
| `Player(PlayerReference)` | decorated player | Resolve a positive Int32 index or an object whose `Index` matches that type. The decorator throws if the native lookup returns `null`. |
| `FromUserID(nUserID)` | decorated player | Resolve a connected player by signed Int32 engine user ID. Missing or invalid IDs fail native resolution. |
| `GetAllPlayers()` | decorated player array | Return connected players in ascending entity-index order, excluding free edict slots. |
| `GetMaximumClients()` | `number` | Read the live server client-slot limit. |
| `GetClientCount()` | `number` | Read the current connected-client count. |
| `DecoratePlayer(NativePlayer)` | same player object | Check the required native-method shape, then add SourceJS helper methods. Pass a live native wrapper. |

Wrappers borrow the engine player at their slot. Methods can resolve a
replacement occupant after disconnect or map change. Resolve the current
player again before further use.

Native construction defines `Slay`, `ExecuteClientCommand`, `SetName`, `Say`,
`SayTeam`, `Kick`, `Ban`, and `ChangeTeam` as own writable, enumerable,
configurable data properties. It also defines `GiveNamedItem` on SDKs with
base-entity support. Property definition bypasses inherited setters and
prototype fields. `DecoratePlayer()` checks method shape and accepts callable
inherited methods.

Enumeration defines own array indexes and publishes the completed roster.
Missing player-manager, engine, or global-variable dependencies throw.
Wrapper construction failure propagates the original exception.

`ReadRoster()` checks the live counts and resolves each player by slot and
user ID. It returns `{ Index, UserID }` records. The checks use separate
engine reads, so run the example while the roster is stable.

```js
const {
	Player,
	GetAllPlayers,
	GetClientCount,
	DecoratePlayer,
	FromUserID,
	GetMaximumClients,
} = require("players");

function ReadRoster() {
	const unSlotCount = GetMaximumClients();
	const unConnectedClientCount = GetClientCount();
	const vecRoster = GetAllPlayers();

	if (
		!Number.isInteger(unSlotCount) || (unSlotCount < 0)
		|| !Number.isInteger(unConnectedClientCount) || (unConnectedClientCount < 0)
		|| (unConnectedClientCount > unSlotCount) || (vecRoster.length > unSlotCount)
	) {
		throw new Error("The engine returned inconsistent player counts.");
	}

	return vecRoster.map((CurrentPlayer) => {
		const unPlayerIndex = CurrentPlayer.Index;
		const PlayerByIndex = Player(unPlayerIndex);
		const PlayerByUserID = FromUserID(CurrentPlayer.UserID);
		const DecoratedPlayer = DecoratePlayer(PlayerByIndex);

		if ((DecoratedPlayer !== PlayerByIndex) || (DecoratedPlayer.Index !== PlayerByUserID.Index) || (DecoratedPlayer.UserID !== PlayerByUserID.UserID)) {
			throw new Error(`Player resolution disagrees for slot ${unPlayerIndex}.`);
		}

		return {
			Index: DecoratedPlayer.Index,
			UserID: DecoratedPlayer.UserID,
		};
	});
}

ReadRoster();

module.exports = { ReadRoster };
```

## Identity And Connection State

| Export | Result | Purpose |
| --- | --- | --- |
| `GetName(PlayerReference)` / `SetName(PlayerReference, strPlayerName)` | `string` / `boolean` | Read the current name or request a new name. The native `SetName()` binding preserves an exception from an object reference's `Index` getter and stops before requesting the name change. |
| `GetRawSteamID(PlayerReference)` | `SteamID \| null` | Parse the current network ID; null/empty IDs and `BOT` (case-insensitive) return `null`; invalid non-string IDs throw. |
| `GetPermissions(PlayerReference)` | `PlayerPermissions \| null` | Resolve the live authorization map for the player's network ID; `BOT` returns `null`, and malformed IDs can throw. |
| `GetLanguage(PlayerReference)` | `string` | Read the language of a connected human through `players/helpers`. |
| `IsConnected(PlayerReference)` | `boolean` | Query current connection state. |
| `IsFakeClient(PlayerReference)` | `boolean` | Query the SDK fake-client flag. |
| `IsHLTV(PlayerReference)` | `boolean` | Query the SDK HLTV flag. |
| `IsBot(PlayerReference)` | `boolean` | Treat fake clients and the `BOT` network ID as bots. |
| `IsInAVehicle(PlayerReference)` | `boolean` | Query the selected SDK vehicle handle. |
| `IsObserver(PlayerReference)` | `boolean` | Query observer state. |
| `IsDead(PlayerReference)` | `boolean` | Query current death state. |

Native identity properties read current `IPlayerInfo` values. Standalone
queries such as `GetName()` and `IsConnected()` resolve the player for each
call.

The native `SetName()` validates the primitive string before reading the
selector and requires a connected player. It dispatches a server-side client
`name` command. The binding quotes the name, escapes quotes and backslashes,
and replaces CR/LF with spaces. An embedded NUL terminates the C string sent
to the SDK. The boolean reports dispatch. Read the name again to check the
resulting value. A later error leaves a dispatched command in effect.

The native queries propagate an `Index` getter's original exception before
player lookup. Standalone queries throw if the player-information provider
cannot resolve the player. Native callback boundaries attempt to report C++
failures as contextual JavaScript errors and preserve pending exceptions or
termination. Null native name and network-ID strings become `""`. Native
`GetOrigin()` returns a detached snapshot with own `X`, `Y`, and `Z` fields.

`GetPermissions()` returns a live `PlayerPermissions` map or `null` for
`BOT`. The example copies direct permission names. Use the authorization API
to query effective permissions.

`ReadIdentity(CurrentPlayer)` returns identity and connection fields for
the supplied player. Its `Language` field is `null` for disconnected or
fake clients.

```js
const {
	GetAllPlayers,
	GetLanguage,
	GetName,
	GetPermissions,
	GetRawSteamID,
	IsBot,
	IsConnected,
	IsDead,
	IsFakeClient,
	IsHLTV,
	IsInAVehicle,
	IsObserver,
} = require("players");

function ReadIdentity(CurrentPlayer) {
	const SteamID = GetRawSteamID(CurrentPlayer);
	const mapPermissions = GetPermissions(CurrentPlayer);

	if ((mapPermissions !== null) && !(mapPermissions instanceof Map)) {
		throw new Error(`Player ${CurrentPlayer.Index} has no valid permissions record.`);
	}

	const bBot = IsBot(CurrentPlayer);
	const bConnected = IsConnected(CurrentPlayer);
	const bDead = IsDead(CurrentPlayer);
	const bFakeClient = IsFakeClient(CurrentPlayer);
	const bCanReadLanguage = (bConnected === true) && (bFakeClient === false);
	const Identity = {
		Bot: bBot,
		Connected: bConnected,
		Dead: bDead,
		FakeClient: bFakeClient,
		HLTV: IsHLTV(CurrentPlayer),
		InVehicle: IsInAVehicle(CurrentPlayer),
		Language: bCanReadLanguage ? GetLanguage(CurrentPlayer) : null,
		Name: GetName(CurrentPlayer),
		Observer: IsObserver(CurrentPlayer),
		Permissions: (mapPermissions === null) ? null : [...mapPermissions.keys()],
		SteamID: (SteamID === null) ? null : SteamID.Render(),
	};
	const vecBooleanValues = [Identity.Bot, Identity.Connected, Identity.Dead, Identity.FakeClient, Identity.HLTV, Identity.InVehicle, Identity.Observer];
	if (vecBooleanValues.some((bIdentityFlag) => typeof bIdentityFlag !== "boolean") || (bCanReadLanguage && (typeof Identity.Language !== "string")) || (typeof Identity.Name !== "string")) {
		throw new Error(`Player ${CurrentPlayer.Index} returned invalid identity state.`);
	}

	return Identity;
}

for (const CurrentPlayer of GetAllPlayers()) {
	ReadIdentity(CurrentPlayer);
}

module.exports = { ReadIdentity };
```

`RenamePlayerTemporarily(CurrentPlayer, strTemporaryName)` saves the current
name and verifies both the temporary name and its restoration. If both
operations fail, `AggregateError.errors` keeps the original failure first.
Run the example on the game thread while the selected player's slot is stable.

```js
const { GetAllPlayers, GetName, SetName } = require("players");

function RenamePlayerTemporarily(CurrentPlayer, strTemporaryName) {
	const strPreviousName = GetName(CurrentPlayer);
	if ((typeof strPreviousName !== "string") || (typeof strTemporaryName !== "string")) {
		throw new TypeError("Player names must be strings.");
	}

	let bOperationFailed = false;
	let OperationFailure = null;

	try {
		if ((SetName(CurrentPlayer, strTemporaryName) !== true) || (GetName(CurrentPlayer) !== strTemporaryName)) {
			throw new Error("The temporary player name was not applied.");
		}
	} catch (Failure) {
		bOperationFailed = true;
		OperationFailure = Failure;
		throw Failure;
	} finally {
		try {
			if ((SetName(CurrentPlayer, strPreviousName) !== true) || (GetName(CurrentPlayer) !== strPreviousName)) {
				throw new Error("The original player name could not be restored.");
			}
		} catch (CleanupFailure) {
			if (bOperationFailed) {
				throw new AggregateError([OperationFailure, CleanupFailure], "Temporary rename and restoration both failed.");
			}

			throw CleanupFailure;
		}
	}

	return true;
}

const CurrentPlayer = GetAllPlayers().find((Candidate) => Candidate.IsConnected());
if (CurrentPlayer) {
	RenamePlayerTemporarily(CurrentPlayer, "SourceJS Guest");
}

module.exports = { RenamePlayerTemporarily };
```

## Teams And Classes

Read team and class names from the selected SDK's profile when writing a
plugin for multiple branches. The example requests the current team and
class again and checks the result. Run it in a controlled game phase because
team and class requests can have SDK-specific effects.

| Export | Result | Purpose |
| --- | --- | --- |
| `GetTeam(PlayerReference)` | `number` | Read the current SDK team number. |
| `SetTeam(PlayerReference, TeamReference)` | `boolean` | Set a numeric or profile-backed team through the native change-team method. |
| `ChangeTeam(PlayerReference, TeamReference)` | `boolean` | Perform the native team transition. |
| `GetTeamName(PlayerReference)` | `string` | Resolve the current number through the selected team profile. |
| `SetTeamName(PlayerReference, strTeamName)` | `boolean` | Change to an exact profile team name. |
| `GetPlayerClass(PlayerReference)` / `SetPlayerClass(PlayerReference, nPlayerClass)` | `number` / `boolean` | Read or write `m_iClass`. |
| `GetPlayerClassName(PlayerReference)` / `SetPlayerClassName(PlayerReference, strPlayerClassName)` | `string` / `boolean` | Resolve or write a class through the selected profile. |

```js
const {
	GetAllPlayers,
	ChangeTeam,
	GetPlayerClass,
	GetPlayerClassName,
	GetTeam,
	GetTeamName,
	SetPlayerClass,
	SetPlayerClassName,
	SetTeam,
	SetTeamName,
} = require("players");
const { GetTeamClassesByNumber } = require("players/teams");

const CurrentPlayer = GetAllPlayers()[0];

if (CurrentPlayer) {
	const nTeamNumber = GetTeam(CurrentPlayer);
	const strTeamName = GetTeamName(CurrentPlayer);
	if (strTeamName.length === 0) {
		throw new RangeError(`The current team has no name in the selected profile: ${nTeamNumber}.`);
	}

	const vecTeamResults = [SetTeam(CurrentPlayer, nTeamNumber), ChangeTeam(CurrentPlayer, nTeamNumber), SetTeamName(CurrentPlayer, strTeamName)];

	if (vecTeamResults.some((bResult) => bResult !== true) || (GetTeam(CurrentPlayer) !== nTeamNumber) || (GetTeamName(CurrentPlayer) !== strTeamName)) {
		throw new Error("The current team could not be round-tripped through the selected profile.");
	}

	const ClassesByNumber = GetTeamClassesByNumber();
	const nPlayerClass = (Object.keys(ClassesByNumber).length === 0) ? null : GetPlayerClass(CurrentPlayer);

	if ((nPlayerClass !== null) && Object.hasOwn(ClassesByNumber, nPlayerClass)) {
		const strPlayerClassName = GetPlayerClassName(CurrentPlayer);
		const vecClassResults = [SetPlayerClass(CurrentPlayer, nPlayerClass), SetPlayerClassName(CurrentPlayer, strPlayerClassName)];

		if (vecClassResults.some((bResult) => bResult !== true) || (GetPlayerClass(CurrentPlayer) !== nPlayerClass) || (GetPlayerClassName(CurrentPlayer) !== strPlayerClassName)) {
			throw new Error("The current class could not be round-tripped through the selected profile.");
		}
	}
}
```

## Commands, Chat, And Events

| Export | Result | Purpose |
| --- | --- | --- |
| `ExecuteClientCommand(PlayerReference, strCommandText, bServerSide = false)` | `boolean` | Send a client command or execute it through the server-side client command path. |
| `Say(PlayerReference, strChatMessage)` | `boolean` | Make the client issue `say`. The native binding preserves an exception from an object reference's `Index` getter and stops before command dispatch. |
| `SayTeam(PlayerReference, strChatMessage)` | `boolean` | Make the client issue `say_team`. The native binding preserves an exception from an object reference's `Index` getter and stops before command dispatch. |
| `PlaySound(PlayerReference, strSoundSample, SoundOptions = {})` | `boolean` | Play a `Sound` or `StreamSound` according to `SoundOptions.Stream`. Return `false` for fake clients. |
| `FireGameEvent(PlayerReference, strEventName, EventPayload = {}, bDoNotBroadcast = false)` | `boolean` | Dispatch through `events.FireEvent()`. Seed the native `userid` from the player, then copy own enumerable string-keyed payload fields, which can override `userid`. |

Use the event fields from the current engine schema. Run the example with
`player_say` registered and `buttons/button14.wav` available.

```js
const {
	GetAllPlayers,
	ExecuteClientCommand,
	FireGameEvent,
	GetName,
	PlaySound,
	Say,
	SayTeam,
} = require("players");

const g_CurrentPlayer = GetAllPlayers().find((CandidatePlayer) => CandidatePlayer.IsConnected() && !CandidatePlayer.IsFakeClient());
if (g_CurrentPlayer) {
	const bCommandSent = ExecuteClientCommand(g_CurrentPlayer, "echo SourceJS player example", false);
	const bPublicMessageSent = Say(g_CurrentPlayer, "SourceJS is active.");
	const bTeamMessageSent = SayTeam(g_CurrentPlayer, "This message uses team chat.");
	const bSoundPlayed = PlaySound(g_CurrentPlayer, "buttons/button14.wav", { Volume: 0.7 });
	const bEventFired = FireGameEvent(g_CurrentPlayer, "player_say", { text: `SourceJS event from ${GetName(g_CurrentPlayer)}` }, true);

	if ((bCommandSent !== true) || (bPublicMessageSent !== true) || (bTeamMessageSent !== true) || (bSoundPlayed !== true) || (bEventFired !== true)) {
		throw new Error("One or more player communication operations failed.");
	}
}
```

## Moderation And Voice

| Export | Result | Purpose |
| --- | --- | --- |
| `Slay(PlayerReference)` | `boolean` | Kill the player through the native player method. |
| `Spawn(PlayerReference, bForce = false)` | `boolean` | Spawn the player; `bForce` must be a boolean. |
| `Kick(PlayerReference, strKickMessage = "")` | `boolean` | Disconnect the player with exactly the supplied reason. |
| `Ban(PlayerReference, unBanDuration = 0, bKickPlayer = true, bWriteBan = true)` | `boolean` | Dispatch a user-ID ban with optional kick and ban-list write. The duration is a primitive integer from `0` through `2_147_483_647` minutes. `0` is permanent. The result combines the requested command dispatch statuses. The facade applies defaults to explicit `undefined`. See the [native contract](players-entity.md). |
| `Mute(PlayerReference, ReceiverReferences = null)` | `boolean` | Mute this sender for all or selected receivers. |
| `Unmute(PlayerReference, ReceiverReferences = null)` | `boolean` | Remove the corresponding mute entries. |
| `IsMuted(PlayerReference, ReceiverReferences = null)` | `boolean` | Test whether every selected receiver has the sender muted. |
| `GetSpectators(PlayerReference)` | player array | Return current players whose observer target is this player. |

Call `ApplyAdministrativeAction(PlayerReference, strAction)` after the
administrator authorizes and confirms the action. It returns the selected
operation's boolean result and throws `RangeError` for an unknown action.

```js
const { Ban, Kick, Slay, Spawn } = require("players");

function ApplyAdministrativeAction(PlayerReference, strAction) {
	switch (strAction) {
		case "BAN30":
			return Ban(PlayerReference, 30, true, true);

		case "KICK":
			return Kick(PlayerReference, "Removed by an administrator");

		case "RESPAWN":
			return Spawn(PlayerReference, true);

		case "SLAY":
			return Slay(PlayerReference);

		default:
			throw new RangeError(`Unknown administrative action: ${strAction}`);
	}
}

module.exports = { ApplyAdministrativeAction };
```

The example uses the shared manager to mute one sender for one receiver.
It checks the pair and removes it if the example added it. The context owner
handles shared-manager teardown. Releasing the last mute for the pair requests
listening `true`. If cleanup fails, resolve it before either slot is reused.
An `AggregateError` keeps the operation failure first when cleanup also fails.

```js
const { GetAllPlayers, IsMuted, Mute, GetSpectators, Unmute } = require("players");

const g_vecRoster = GetAllPlayers();
const g_Sender = g_vecRoster[0];
const g_Receiver = g_vecRoster[1];
if (g_Sender && g_Receiver) {
	const vecReceiverIndexes = [g_Receiver.Index];
	const bWasMuted = IsMuted(g_Sender, vecReceiverIndexes);
	if (typeof bWasMuted !== "boolean") {
		throw new TypeError("IsMuted() must return a boolean.");
	}

	let bOperationFailed = false;
	let OperationFailure = null;

	try {
		if (!bWasMuted && (Mute(g_Sender, vecReceiverIndexes) !== true)) {
			throw new Error("The selected receiver could not mute the sender.");
		}

		if (IsMuted(g_Sender, vecReceiverIndexes) !== true) {
			throw new Error("The mute state was not applied.");
		}

		const vecSpectatorIndexes = GetSpectators(g_Sender).map((CurrentPlayer) => CurrentPlayer.Index);
		if (vecSpectatorIndexes.some((unPlayerIndex) => !Number.isSafeInteger(unPlayerIndex) || (unPlayerIndex <= 0))) {
			throw new Error("GetSpectators() returned an invalid player index.");
		}
	} catch (Failure) {
		bOperationFailed = true;
		OperationFailure = Failure;
		throw Failure;
	} finally {
		try {
			if (!bWasMuted && ((Unmute(g_Sender, vecReceiverIndexes) !== true) || (IsMuted(g_Sender, vecReceiverIndexes) !== false))) {
				throw new Error("The temporary mute state could not be removed.");
			}
		} catch (CleanupFailure) {
			if (bOperationFailed) {
				throw new AggregateError([OperationFailure, CleanupFailure], "Temporary mute and cleanup both failed.");
			}

			throw CleanupFailure;
		}
	}
}
```

## Movement And Player State

| Export | Result | Purpose |
| --- | --- | --- |
| `GetEyeLocation(PlayerReference)` / `SetEyeLocation(PlayerReference, EyeLocation)` | `Vector` / `boolean` | Read the eye world position or move the origin so the eye reaches that position. |
| `Push(PlayerReference, flHorizontalMultiplier, flVerticalMultiplier, bVerticalOverride = false)` | `boolean` | Write base velocity using the view direction. Scale `X` and `Y` by `flHorizontalMultiplier`. Scale `Z` by `flVerticalMultiplier`, or set `Z` directly to it when `bVerticalOverride` is `true`. |
| `GetNoClip(PlayerReference)` / `SetNoClip(PlayerReference, bEnabled)` | `boolean` / `boolean` | Query or select `MoveType.NoClip`; disabling selects `MoveType.Walk`. |
| `GetJetpack(PlayerReference)` / `SetJetpack(PlayerReference, bEnabled)` | `boolean` / `boolean` | Query or select `MoveType.Fly`; disabling selects `MoveType.Walk`. |
| `GetStuck(PlayerReference)` / `SetStuck(PlayerReference, bEnabled)` | `boolean` / `boolean` | Query or select `MoveType.None`; disabling selects `MoveType.Walk`. |
| `GetGodMode(PlayerReference)` / `SetGodMode(PlayerReference, bEnabled)` | `boolean` / `boolean` | Read or write the damage mode. |
| `GetNoBlock(PlayerReference)` / `SetNoBlock(PlayerReference, bEnabled)` | `boolean` / `boolean` | Toggle the player/debris-trigger collision group. |
| `GetFlashlight(PlayerReference)` / `SetFlashlight(PlayerReference, bEnabled)` | `boolean` / `boolean` | Toggle `EntityEffects.DimLight`. |
| `GetFrozen(PlayerReference)` / `SetFrozen(PlayerReference, bEnabled)` | `boolean` / `boolean` | Capability-conditioned `FL_FROZEN` accessors. |

Noclip, jetpack, and stuck share the move-type property. Each `false` setter
selects `MoveType.Walk`. `SetGodMode(false)` selects `TakeDamage.Yes`, and
`SetNoBlock(false)` selects the player collision group. To restore a custom
mode exactly, capture and restore the raw property with the entity API.

Use the temporary-state example on the game thread with a stable player slot
and standard damage and collision modes. It attempts each restoration and
reports cleanup failures together with the original error. Keep the saved
values with the player session when cleanup may need a retry.

```js
const {
	GetAllPlayers,
	GetFlashlight,
	GetFrozen,
	GetGodMode,
	GetNoBlock,
	SetFlashlight,
	SetFrozen,
	SetGodMode,
	SetNoBlock,
} = require("players");

if ((typeof GetFrozen === "function") !== (typeof SetFrozen === "function")) {
	throw new Error("The selected SDK exposes an incomplete frozen-state capability.");
}

const g_CurrentPlayer = GetAllPlayers()[0];
if (g_CurrentPlayer) {
	const PreviousState = {
		Flashlight: GetFlashlight(g_CurrentPlayer),
		GodMode: GetGodMode(g_CurrentPlayer),
		NoBlock: GetNoBlock(g_CurrentPlayer),
	};
	const bCanFreeze = (typeof GetFrozen === "function") && (typeof SetFrozen === "function");
	const bWasFrozen = bCanFreeze ? GetFrozen(g_CurrentPlayer) : false;
	if ([PreviousState.Flashlight, PreviousState.GodMode, PreviousState.NoBlock, bWasFrozen].some((bState) => typeof bState !== "boolean")) {
		throw new TypeError("Player-state getters must return booleans.");
	}

	let bOperationFailed = false;
	let OperationFailure = null;

	try {
		const vecUpdateResults = [
			SetFlashlight(g_CurrentPlayer, !PreviousState.Flashlight),
			SetGodMode(g_CurrentPlayer, !PreviousState.GodMode),
			SetNoBlock(g_CurrentPlayer, !PreviousState.NoBlock),
		];

		if (bCanFreeze) {
			vecUpdateResults.push(SetFrozen(g_CurrentPlayer, !bWasFrozen));
		}

		const bFlashlightApplied = GetFlashlight(g_CurrentPlayer) === !PreviousState.Flashlight;
		const bGodModeApplied = GetGodMode(g_CurrentPlayer) === !PreviousState.GodMode;
		const bNoBlockApplied = GetNoBlock(g_CurrentPlayer) === !PreviousState.NoBlock;
		const bFrozenApplied = !bCanFreeze || (GetFrozen(g_CurrentPlayer) === !bWasFrozen);
		if (vecUpdateResults.some((bResult) => bResult !== true) || !bFlashlightApplied || !bGodModeApplied || !bNoBlockApplied || !bFrozenApplied) {
			throw new Error("The temporary player-state changes were not applied.");
		}
	} catch (Failure) {
		bOperationFailed = true;
		OperationFailure = Failure;
		throw Failure;
	} finally {
		const vecCleanupErrors = [];
		const Restore = (Setter, Getter, bPreviousValue) => {
			try {
				if ((Setter(g_CurrentPlayer, bPreviousValue) !== true) || (Getter(g_CurrentPlayer) !== bPreviousValue)) {
					throw new Error("The original player state could not be restored.");
				}
			} catch (CleanupFailure) {
				vecCleanupErrors.push(CleanupFailure);
			}
		};

		Restore(SetFlashlight, GetFlashlight, PreviousState.Flashlight);
		Restore(SetGodMode, GetGodMode, PreviousState.GodMode);
		Restore(SetNoBlock, GetNoBlock, PreviousState.NoBlock);

		if (bCanFreeze) {
			Restore(SetFrozen, GetFrozen, bWasFrozen);
		}

		if (vecCleanupErrors.length !== 0) {
			if (bOperationFailed) {
				throw new AggregateError([OperationFailure, ...vecCleanupErrors], "Player-state update and restoration failed.");
			}

			if (vecCleanupErrors.length === 1) {
				throw vecCleanupErrors[0];
			}

			throw new AggregateError(vecCleanupErrors, "Multiple player-state restorations failed.");
		}
	}
}
```

`SelectMovementMode(PlayerReference, strMode)` accepts `JETPACK`, `NOCLIP`,
`STUCK`, or `WALK`. It returns `true` after the setter succeeds and the
boolean movement queries agree with the selection.

```js
const {
	GetJetpack,
	GetNoClip,
	GetStuck,
	SetJetpack,
	SetNoClip,
	SetStuck,
} = require("players");

function SelectMovementMode(PlayerReference, strMode) {
	let bChanged = false;

	if (strMode === "JETPACK") {
		bChanged = SetJetpack(PlayerReference, true);
	} else if (strMode === "NOCLIP") {
		bChanged = SetNoClip(PlayerReference, true);
	} else if (strMode === "STUCK") {
		bChanged = SetStuck(PlayerReference, true);
	} else if (strMode === "WALK") {
		bChanged = SetNoClip(PlayerReference, false);
	} else {
		throw new RangeError(`Unknown movement mode: ${strMode}`);
	}

	const bSelected = ((strMode === "JETPACK") && (GetJetpack(PlayerReference) === true))
		|| ((strMode === "NOCLIP") && (GetNoClip(PlayerReference) === true))
		|| ((strMode === "STUCK") && (GetStuck(PlayerReference) === true))
		|| ((strMode === "WALK") && (GetJetpack(PlayerReference) === false) && (GetNoClip(PlayerReference) === false) && (GetStuck(PlayerReference) === false));
	if ((bChanged !== true) || !bSelected) {
		throw new Error(`The ${strMode} movement mode was not applied.`);
	}

	return true;
}

module.exports = { SelectMovementMode };
```

`LaunchPlayer(PlayerReference)` writes the current eye location back, then
sets view-relative base velocity with a fixed vertical component. It returns
the captured eye location after both writes succeed.

```js
const { GetEyeLocation, Push, SetEyeLocation } = require("players");

function LaunchPlayer(PlayerReference) {
	const EyeLocation = GetEyeLocation(PlayerReference);
	if ((SetEyeLocation(PlayerReference, EyeLocation) !== true) || (Push(PlayerReference, 240, 180, true) !== true)) {
		throw new Error("The player could not be launched.");
	}

	return EyeLocation;
}

module.exports = { LaunchPlayer };
```

## View And Tracing

| Export | Result | Purpose |
| --- | --- | --- |
| `GetViewVector(PlayerReference)` | `Vector` | Convert current eye angles to a forward vector. |
| `GetTraceRay(PlayerReference, unContentMask?, TraceFilter?)` | trace record | Trace from the eye along the view vector for `MAX_TRACE_LENGTH`. The default mask is `ContentMasks.All`. A null or omitted filter excludes the viewer. |
| `GetViewCoordinates(PlayerReference, unContentMask?, TraceFilter?)` | `Vector \| null` | Return the trace end position on a hit, or `null` on a miss. |
| `GetViewEntity(PlayerReference, unContentMask?, TraceFilter?)` | entity or `null` | Return the hit non-world entity; world index `0` maps to `null`. |
| `GetViewPlayer(PlayerReference, unContentMask?, TraceFilter?)` | player or `null` | Return a connected hit player, or `null` for a miss, world hit, non-player, or disconnected player; native dependency/wrapper failures still throw. |
| `SetViewCoordinates(PlayerReference, ViewCoordinates)` | `boolean` | Turn the player's eye angles toward world coordinates, preserving roll. |
| `SetViewEntity(PlayerReference, EntityReference)` | `boolean` | Turn toward the entity origin. |
| `SetViewPlayer(PlayerReference, TargetPlayer)` | `boolean` | Turn toward another player's eye location. |

Each query reads the live engine independently. Keep the viewer and target
valid on the game thread throughout the calls. `AimPlayer()` takes a player
target for its eye location. For trace record fields, see
[`engines/trace`](engines-trace.md).

`ReadViewTarget(PlayerReference)` checks the trace and direction, then
returns coordinates, indexes, direction, and fraction. Its `EntityIndex`
and `PlayerIndex` fields are `null` when the query cannot resolve the
corresponding entity or connected player.

```js
const {
	GetAllPlayers,
	GetTraceRay,
	GetViewCoordinates,
	GetViewEntity,
	GetViewPlayer,
	GetViewVector,
} = require("players");

function ReadViewTarget(PlayerReference) {
	const TraceResult = GetTraceRay(PlayerReference);
	const ViewCoordinates = GetViewCoordinates(PlayerReference);
	const ViewEntity = GetViewEntity(PlayerReference);
	const ForwardVector = GetViewVector(PlayerReference);
	const TargetPlayer = GetViewPlayer(PlayerReference);

	if ((TraceResult === null) || (typeof TraceResult !== "object") || Array.isArray(TraceResult)) {
		throw new Error("The player view trace returned invalid data.");
	}

	if ((ForwardVector === null) || (typeof ForwardVector !== "object") || Array.isArray(ForwardVector)) {
		throw new Error("The player view vector returned invalid data.");
	}

	const flTraceFraction = TraceResult.Fraction;
	const flForwardX = ForwardVector.X;
	const flForwardY = ForwardVector.Y;
	const flForwardZ = ForwardVector.Z;
	const bForwardVectorIsFinite = Number.isFinite(flForwardX) && Number.isFinite(flForwardY) && Number.isFinite(flForwardZ);
	if (!Number.isFinite(flTraceFraction) || !bForwardVectorIsFinite) {
		throw new Error("The player view trace returned invalid data.");
	}

	if (ViewCoordinates !== null) {
		if ((typeof ViewCoordinates !== "object") || Array.isArray(ViewCoordinates)) {
			throw new Error("The player view coordinates returned invalid data.");
		}

		const flCoordinateX = ViewCoordinates.X;
		const flCoordinateY = ViewCoordinates.Y;
		const flCoordinateZ = ViewCoordinates.Z;
		const bCoordinatesAreFinite = Number.isFinite(flCoordinateX) && Number.isFinite(flCoordinateY) && Number.isFinite(flCoordinateZ);
		if (!bCoordinatesAreFinite) {
			throw new Error("The player view coordinates are not finite.");
		}
	}

	let unViewEntityIndex = null;

	if (ViewEntity !== null) {
		if ((typeof ViewEntity !== "object") || Array.isArray(ViewEntity)) {
			throw new Error("The player view entity returned invalid data.");
		}

		unViewEntityIndex = ViewEntity.Index;
		if (!Number.isSafeInteger(unViewEntityIndex) || (unViewEntityIndex <= 0)) {
			throw new Error("The player view trace returned an invalid entity index.");
		}
	}

	let unTargetPlayerIndex = null;

	if (TargetPlayer !== null) {
		if ((typeof TargetPlayer !== "object") || Array.isArray(TargetPlayer)) {
			throw new Error("The player view target returned invalid data.");
		}

		unTargetPlayerIndex = TargetPlayer.Index;
		if (!Number.isSafeInteger(unTargetPlayerIndex) || (unTargetPlayerIndex <= 0)) {
			throw new Error("The player view trace returned an invalid player index.");
		}
	}

	return {
		Coordinates: ViewCoordinates,
		EntityIndex: unViewEntityIndex,
		Forward: ForwardVector,
		Fraction: flTraceFraction,
		PlayerIndex: unTargetPlayerIndex,
	};
}

const g_CurrentPlayer = GetAllPlayers()[0];
if (g_CurrentPlayer !== undefined) {
	ReadViewTarget(g_CurrentPlayer);
}

module.exports = { ReadViewTarget };
```

`AimPlayer(PlayerReference, TargetPlayer = null)` aims at resolved trace
coordinates when present, then at the target's origin and eye position when
provided. It returns `false` when the trace misses and no target is supplied.
After the requested writes succeed, it returns `true`.

```js
const {
	GetViewCoordinates,
	SetViewCoordinates,
	SetViewEntity,
	SetViewPlayer,
} = require("players");

function AimPlayer(PlayerReference, TargetPlayer = null) {
	const Coordinates = GetViewCoordinates(PlayerReference);
	if ((Coordinates !== null) && (SetViewCoordinates(PlayerReference, Coordinates) !== true)) {
		throw new Error("The player could not aim at the current trace point.");
	}

	if (TargetPlayer !== null) {
		if ((SetViewEntity(PlayerReference, TargetPlayer) !== true) || (SetViewPlayer(PlayerReference, TargetPlayer) !== true)) {
			throw new Error("The player could not aim at the target entity and eye position.");
		}
	}

	return (Coordinates !== null) || (TargetPlayer !== null);
}

module.exports = { AimPlayer };
```

## Client Networking

| Export | Result | Purpose |
| --- | --- | --- |
| `GetClientCVarValue(PlayerReference, strConVarName)` | `string` | Query a client ConVar through `IVEngineServer`. |
| `GetNetInfo(PlayerReference)` | netchannel info or `null` | Resolve the client's live `INetChannelInfo` wrapper. |
| `SendConVarValue(PlayerReference, strConVarName, strConVarValue)` | `boolean` | Send the selected SDK's client ConVar update message. The name and value must be strings. |

`SendConVarValue()` reports the send status for a client-side update. Use
live players and channels on the game thread, and resolve them again after
disconnect or map change.

```js
const { NET_FLOW } = require("netchannel");
const {
	GetAllPlayers,
	GetClientCVarValue,
	GetNetInfo,
	SendConVarValue,
} = require("players");

const g_vecAvailablePlayers = GetAllPlayers();
let g_CurrentPlayer = null;

for (const CandidatePlayer of g_vecAvailablePlayers) {
	if (!CandidatePlayer.IsConnected() || CandidatePlayer.IsFakeClient()) {
		continue;
	}

	g_CurrentPlayer = CandidatePlayer;
	break;
}

if (g_CurrentPlayer !== null) {
	const NetChannelInfo = GetNetInfo(g_CurrentPlayer);
	if ((NetChannelInfo === null) || (typeof NetChannelInfo !== "object") || Array.isArray(NetChannelInfo) || (typeof NetChannelInfo.GetNetChannelLatency !== "function")) {
		throw new Error("The player has no active network channel.");
	}

	const strLanguageConVarName = "cl_language";
	const strClientLanguage = GetClientCVarValue(g_CurrentPlayer, strLanguageConVarName);
	const flOutgoingLatency = NetChannelInfo.GetNetChannelLatency(NET_FLOW.Outgoing);
	if ((typeof strClientLanguage !== "string") || !Number.isFinite(flOutgoingLatency)) {
		throw new Error("The client networking state could not be read.");
	}

	if (SendConVarValue(g_CurrentPlayer, strLanguageConVarName, strClientLanguage) !== true) {
		throw new Error("The client ConVar update could not be sent.");
	}
}
```

## Weapons And Ammunition

| Export | Result | Purpose |
| --- | --- | --- |
| `GetActiveWeapon(PlayerReference)` | native weapon or `null` | Resolve the current active-weapon handle. |
| `SetActiveWeapon(PlayerReference, WeaponReference)` | `true \| undefined` | Replace the active-weapon handle; a failed storage write returns `undefined`, while argument/dependency errors still throw. |
| `GetWeaponIndexes(PlayerReference, strClassName = null, RequiredWeaponFilters = null, ExcludedWeaponFilters = null)` | number array | Enumerate owned weapon indexes and apply class/filter constraints. |
| `GetWeapons(PlayerReference, strClassName = null, RequiredWeaponFilters = null, ExcludedWeaponFilters = null)` | weapon array | Return decorated owned weapons. |
| `GetWeapon(PlayerReference, strClassName = null, RequiredWeaponFilters = null, ExcludedWeaponFilters = null)` | weapon or `null` | Return the first matching owned weapon. |
| `GetPrimaryWeapon(PlayerReference)` / `GetSecondaryWeapon(PlayerReference)` | weapon or `null` | Return the first weapon matching the selected profile filter. |
| `GetProjectileIndexes(PlayerReference, strProjectileName)` | number array | Resolve owned projectiles or matching weapons. |
| `GetProjectileAmmo(PlayerReference, strProjectileName)` | `number \| undefined` | Read the profile-backed signed 32-bit ammo property; a failed complete-value read returns `undefined`. |
| `SetProjectileAmmo(PlayerReference, strProjectileName, nAmmoValue)` | `true \| undefined` | Write a signed 32-bit ammunition value; a failed complete-value write returns `undefined`. The caller chooses a game-valid amount. |

The example queries the inventory several times. Run it on the game thread
while the inventory is stable and both selected weapons remain live. Keep
the original weapon and player identity if restoration must be retried.

```js
const {
	GetAllPlayers,
	GetActiveWeapon,
	GetWeapon,
	GetPrimaryWeapon,
	GetSecondaryWeapon,
	SetActiveWeapon,
	GetWeaponIndexes,
	GetWeapons,
} = require("players");

function ReadOptionalWeaponIndex(WeaponReference, strWeaponRole) {
	if (WeaponReference === null) {
		return null;
	}

	if ((typeof WeaponReference !== "object") || Array.isArray(WeaponReference)) {
		throw new Error(`${strWeaponRole} is not a valid weapon.`);
	}

	const unWeaponIndex = WeaponReference.Index;
	if (!Number.isSafeInteger(unWeaponIndex) || (unWeaponIndex <= 0)) {
		throw new Error(`${strWeaponRole} is not a valid weapon.`);
	}

	return unWeaponIndex;
}

const g_CurrentPlayer = GetAllPlayers()[0];
if (g_CurrentPlayer !== undefined) {
	const ActiveWeapon = GetActiveWeapon(g_CurrentPlayer);
	const vecOwnedWeapons = GetWeapons(g_CurrentPlayer);
	const vecOwnedWeaponIndexes = GetWeaponIndexes(g_CurrentPlayer);
	const FirstWeapon = GetWeapon(g_CurrentPlayer);
	const PrimaryWeapon = GetPrimaryWeapon(g_CurrentPlayer);
	const SecondaryWeapon = GetSecondaryWeapon(g_CurrentPlayer);

	if (!Array.isArray(vecOwnedWeapons) || !Array.isArray(vecOwnedWeaponIndexes)) {
		throw new Error("The player weapon enumerators returned invalid collections.");
	}

	if (vecOwnedWeaponIndexes.length !== vecOwnedWeapons.length) {
		throw new Error("The player weapon enumerators returned different collection lengths.");
	}

	for (let unWeaponPosition = 0; unWeaponPosition < vecOwnedWeapons.length; unWeaponPosition += 1) {
		const OwnedWeapon = vecOwnedWeapons[unWeaponPosition];
		const unOwnedWeaponIndex = vecOwnedWeaponIndexes[unWeaponPosition];
		if (OwnedWeapon === null) {
			throw new Error(`Owned weapon ${unWeaponPosition} is missing.`);
		}

		const unResolvedWeaponIndex = ReadOptionalWeaponIndex(OwnedWeapon, `Owned weapon ${unWeaponPosition}`);
		if (!Number.isSafeInteger(unOwnedWeaponIndex) || (unOwnedWeaponIndex !== unResolvedWeaponIndex)) {
			throw new Error(`Owned weapon ${unWeaponPosition} has an inconsistent index.`);
		}
	}

	const unActiveWeaponIndex = ReadOptionalWeaponIndex(ActiveWeapon, "Active weapon");
	ReadOptionalWeaponIndex(FirstWeapon, "First matching weapon");
	ReadOptionalWeaponIndex(PrimaryWeapon, "Primary weapon");
	ReadOptionalWeaponIndex(SecondaryWeapon, "Secondary weapon");

	if ((unActiveWeaponIndex !== null) && (vecOwnedWeapons.length > 0)) {
		const SelectedWeapon = vecOwnedWeapons[0];
		const unSelectedWeaponIndex = vecOwnedWeaponIndexes[0];
		let bOperationFailed = false;
		let OperationFailure = null;

		try {
			const bWeaponSelected = SetActiveWeapon(g_CurrentPlayer, SelectedWeapon);
			const unConfirmedWeaponIndex = ReadOptionalWeaponIndex(GetActiveWeapon(g_CurrentPlayer), "Confirmed selected weapon");

			if ((bWeaponSelected !== true) || (unConfirmedWeaponIndex !== unSelectedWeaponIndex)) {
				throw new Error("The selected owned weapon could not become active.");
			}
		} catch (Failure) {
			bOperationFailed = true;
			OperationFailure = Failure;
			throw Failure;
		} finally {
			try {
				const bWeaponRestored = SetActiveWeapon(g_CurrentPlayer, ActiveWeapon);
				const unRestoredWeaponIndex = ReadOptionalWeaponIndex(GetActiveWeapon(g_CurrentPlayer), "Restored active weapon");

				if ((bWeaponRestored !== true) || (unRestoredWeaponIndex !== unActiveWeaponIndex)) {
					throw new Error("The original active weapon could not be restored.");
				}
			} catch (CleanupFailure) {
				if (bOperationFailed) {
					throw new AggregateError([OperationFailure, CleanupFailure], "Active-weapon selection and restoration failed.");
				}

				throw CleanupFailure;
			}
		}
	}
}
```

Pass a projectile key from the selected SDK's weapon profile. The example
selects a record with an ammo property, then writes back the same nonnegative
count and reads it again. The profile must supply a valid native ammo-property
prefix. Native reads and writes use signed 32-bit values.

```js
const { WEAPON_MANAGER } = require("weapons/manager");
const {
	GetAllPlayers,
	GetProjectileAmmo,
	GetProjectileIndexes,
	SetProjectileAmmo,
} = require("players");

const g_CurrentPlayer = GetAllPlayers()[0];
let g_strProjectileName = null;

for (const strAvailableProjectileName in WEAPON_MANAGER.Projectiles) {
	if (!Object.hasOwn(WEAPON_MANAGER.Projectiles, strAvailableProjectileName)) {
		continue;
	}

	const WeaponInformation = WEAPON_MANAGER.Get(WEAPON_MANAGER.Projectiles[strAvailableProjectileName]);
	if (!WeaponInformation) {
		continue;
	}

	const AmmoProperty = WeaponInformation.AmmoProperty;
	if ((AmmoProperty === null) || (AmmoProperty === undefined) || (AmmoProperty === "")) {
		continue;
	}

	g_strProjectileName = strAvailableProjectileName;
	break;
}

if ((g_CurrentPlayer !== undefined) && (g_strProjectileName !== null)) {
	const nProjectileAmmo = GetProjectileAmmo(g_CurrentPlayer, g_strProjectileName);
	const vecOwnedProjectileIndexes = GetProjectileIndexes(g_CurrentPlayer, g_strProjectileName);
	if (!Array.isArray(vecOwnedProjectileIndexes)) {
		throw new Error("The projectile enumerator returned an invalid collection.");
	}

	if (!Number.isSafeInteger(nProjectileAmmo) || (nProjectileAmmo < 0)) {
		throw new Error(`Projectile ammo is invalid for ${g_strProjectileName}.`);
	}

	for (const unOwnedProjectileIndex of vecOwnedProjectileIndexes) {
		if (!Number.isSafeInteger(unOwnedProjectileIndex) || (unOwnedProjectileIndex <= 0)) {
			throw new Error(`Projectile index is invalid for ${g_strProjectileName}.`);
		}
	}

	const bProjectileAmmoWritten = SetProjectileAmmo(g_CurrentPlayer, g_strProjectileName, nProjectileAmmo);
	const nConfirmedProjectileAmmo = GetProjectileAmmo(g_CurrentPlayer, g_strProjectileName);
	if ((bProjectileAmmoWritten !== true) || (nConfirmedProjectileAmmo !== nProjectileAmmo)) {
		throw new Error(`Projectile ammo could not be round-tripped for ${g_strProjectileName}.`);
	}
}
```

## Restrictions And Dropping

| Export | Result | Purpose |
| --- | --- | --- |
| `RestrictWeapons(PlayerReference, ...vecWeaponsToRestrict)` | `true` | Add player-owned restrictions for every supplied weapon name/object. |
| `UnrestrictWeapons(PlayerReference, ...vecWeaponsToUnrestrict)` | `true` | Remove the corresponding player restrictions. |
| `IsWeaponRestricted(PlayerReference, WeaponReference)` | `boolean` | Return the inverse of the restriction manager's `CanUse()` result. |
| `DropWeapon(PlayerReference, WeaponReference, DropTarget = null, DropVelocity = null)` | `true` after dispatch | Call the selected SDK's void `Weapon_Drop()` operation. Invalid inputs and native failures throw. Check the current inventory for the result. |

Temporary restrictions belong to the current player session. Pass a player
object. The restriction API interprets numeric selectors as engine user IDs.
The example captures weapon names before applying restrictions. Adding a
restriction can remove a matching active weapon, so cleanup uses those names
to release only the restrictions the example added. Run the example when
inventory removal is intended. Keep the player session valid throughout the
game-thread calls and resolve any cleanup failure before slot reuse.

```js
const {
	GetAllPlayers,
	IsWeaponRestricted,
	RestrictWeapons,
	UnrestrictWeapons,
	GetWeapons,
} = require("players");

const g_CurrentPlayer = GetAllPlayers()[0];
if (g_CurrentPlayer !== undefined) {
	const vecOwnedWeapons = GetWeapons(g_CurrentPlayer);
	if (!Array.isArray(vecOwnedWeapons)) {
		throw new Error("The weapon enumerator returned an invalid collection.");
	}

	const mapPreviousRestrictionStates = new Map();
	const vecNewlyRestrictedWeaponNames = [];
	const unSelectedWeaponCount = Math.min(vecOwnedWeapons.length, 2);
	for (let unWeaponPosition = 0; unWeaponPosition < unSelectedWeaponCount; unWeaponPosition += 1) {
		const strWeaponName = vecOwnedWeapons[unWeaponPosition]?.Weapon;
		if ((typeof strWeaponName !== "string") || (strWeaponName.trim().length === 0)) {
			throw new Error(`Weapon ${unWeaponPosition} returned an invalid name.`);
		}

		if (mapPreviousRestrictionStates.has(strWeaponName)) {
			continue;
		}

		const bWeaponWasRestricted = IsWeaponRestricted(g_CurrentPlayer, strWeaponName);
		if (typeof bWeaponWasRestricted !== "boolean") {
			throw new Error(`Weapon ${unWeaponPosition} returned an invalid restriction state.`);
		}

		mapPreviousRestrictionStates.set(strWeaponName, bWeaponWasRestricted);

		if (!bWeaponWasRestricted) {
			vecNewlyRestrictedWeaponNames.push(strWeaponName);
		}
	}

	let bOperationFailed = false;
	let OperationFailure = null;

	try {
		if ((vecNewlyRestrictedWeaponNames.length > 0) && (RestrictWeapons(g_CurrentPlayer, ...vecNewlyRestrictedWeaponNames) !== true)) {
			throw new Error("The temporary weapon restrictions were not applied.");
		}

		for (const strWeaponName of vecNewlyRestrictedWeaponNames) {
			if (IsWeaponRestricted(g_CurrentPlayer, strWeaponName) !== true) {
				throw new Error("A temporary weapon restriction was not applied.");
			}
		}
	} catch (Failure) {
		bOperationFailed = true;
		OperationFailure = Failure;
		throw Failure;
	} finally {
		const vecCleanupErrors = [];

		for (const strWeaponName of vecNewlyRestrictedWeaponNames) {
			try {
				if (UnrestrictWeapons(g_CurrentPlayer, strWeaponName) !== true) {
					throw new Error("An original weapon restriction could not be restored.");
				}
			} catch (CleanupFailure) {
				vecCleanupErrors.push(CleanupFailure);
			}
		}

		for (const [strWeaponName, bPreviousRestrictionState] of mapPreviousRestrictionStates) {
			try {
				const bRestoredRestrictionState = IsWeaponRestricted(g_CurrentPlayer, strWeaponName);
				if (bRestoredRestrictionState !== bPreviousRestrictionState) {
					throw new Error("An original weapon restriction state was not restored.");
				}
			} catch (CleanupFailure) {
				vecCleanupErrors.push(CleanupFailure);
			}
		}

		if (vecCleanupErrors.length !== 0) {
			if (bOperationFailed) {
				throw new AggregateError([OperationFailure, ...vecCleanupErrors], "Weapon restriction update and cleanup failed.");
			}

			if (vecCleanupErrors.length === 1) {
				throw vecCleanupErrors[0];
			}

			throw new AggregateError(vecCleanupErrors, "Multiple weapon restriction cleanup operations failed.");
		}
	}
}
```

`DropActiveWeapon(PlayerReference)` requests a drop toward the trace hit.
It returns `false` when the active weapon or hit coordinates are absent,
and otherwise reports SDK dispatch. Keep the player and weapon live during
the game-thread call.

```js
const { Vector } = require("mathlib");
const {
	DropWeapon,
	GetActiveWeapon,
	GetViewCoordinates,
} = require("players");

function DropActiveWeapon(PlayerReference) {
	const ActiveWeapon = GetActiveWeapon(PlayerReference);
	const DropTarget = GetViewCoordinates(PlayerReference);
	if ((ActiveWeapon === null) || (DropTarget === null)) {
		return false;
	}

	const DropVelocity = new Vector(0, 0, 120);
	const bDropDispatched = DropWeapon(PlayerReference, ActiveWeapon, DropTarget, DropVelocity);
	if (typeof bDropDispatched !== "boolean") {
		throw new Error("DropWeapon() returned an invalid result.");
	}

	return bDropDispatched;
}

module.exports = { DropActiveWeapon };
```

## Errors

- Loading requires the native `players` module and its composed dependencies.
  Missing SDK properties, profiles, and capabilities throw from the owning
  modules.
- `Player()` and `FromUserID()` throw if resolution fails. Nullable weapon and
  trace lookups return `null` where documented. Decoration requires callable
  native-shaped methods and accepts inherited methods. Pass live wrappers
  obtained from the engine.
- Check the result documented for each operation. Boolean operations can
  return `false` on rejection. Active-weapon writes and ammunition access can
  return `undefined` on storage failure. Restriction wrappers return `true`
  after delegation. `DropWeapon()` reports SDK dispatch.
- Native callback boundaries attempt to report C++ failures as contextual
  JavaScript errors. An original selector, handle, property-name conversion,
  or vector-component exception propagates intact. Error reporting depends
  on the runtime being able to construct an error.
- Native integer access checks the complete `int` range. Handle and vector
  paths also check the required alignment. These checks rely on live SDK
  storage. Invalid ranges return the documented `null` or no-result sentinel
  or skip the affected slot. Index arrays publish own numeric data properties.
- Property lookup revalidates the original entity after coercing names.
  Weapon-prefix and integer-property paths require NUL-free names. The
  binding reacquires the entity before accessing its storage.
- `SetActiveWeapon()` resolves the player before reading the weapon and
  validates both handles before a write. Removal, slot reuse, or a detached
  weapon stops the write. `DropWeapon()` revalidates both handles after reading
  the optional vectors and reacquires the originals before SDK dispatch.
  Side effects from an input getter can persist after failure.
- `Spawn()` applies the selected SDK's eligibility checks. A later error
  leaves dispatched spawn effects in place. Vehicle and observer checks can
  use a positive-integer fallback for unresolved handles. `IsObserver()`
  resolves the index once and uses it for both mode and target queries.

## Lifecycle

- Resolve players again after disconnect or map change. Read live state when
  you need it.
- `SetEyeLocation()` changes the player's position. Track the raw move type
  when combining noclip, jetpack, and stuck operations.
- `SendConVarValue()` requires string inputs. A selector or conversion
  exception propagates immediately, before later conversions or the send.
  The selected SDK message must fit the 256-byte bit-writer buffer including
  its header. An oversized or overflowed message returns `false` before
  sending.
- Release owned voice mutes and weapon restrictions during plugin unload.
- Authorize `Kick()`, `Ban()`, `Slay()`, forced spawn, and team changes before
  dispatch.

## Related Modules

- [`players/entity`](players-entity.md) documents decorated player instance methods.
- [`players/teams`](players-teams.md) exposes the selected SDK's team and class profile.
- [`players/voice`](players-voice.md) owns sender/receiver mute state.
- [`netchannel`](netchannel.md) documents the live channel wrappers returned by `GetNetInfo()`.
- [`weapons`](weapons.md) and [`weapons/manager`](weapons-manager.md) provide decorated weapons and selected-profile metadata.
- [`entities`](entities.md) exposes the raw properties and collision state
  used to preserve custom values.
