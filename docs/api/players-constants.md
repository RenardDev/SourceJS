# `require("players/constants")`

> AI navigation: use the table for the relevant constant family. Check property
> presence at runtime when a constant's availability depends on the SDK.

`players/constants` returns the native module for the compiled HL2SDK branch.
Its properties come from the selected SDK headers. The tables include values
across SDK branches.

The CommonJS entry point is in
[`packages/sourcejs/players/constants.js`](../../packages/sourcejs/players/constants.js).
See [`listeners`](listeners.md) for button transitions and
[`entities/props`](entities-props.md) for typed player-property access.

## Contents

- [Import](#import)
- [Indexes and capacity](#indexes-and-capacity)
- [Input buttons](#input-buttons)
- [Player and HUD flags](#player-and-hud-flags)
- [Hit groups](#hit-groups)
- [Life and observer state](#life-and-observer-state)
- [Fix angles and animation](#fix-angles-and-animation)
- [Capability discovery](#capability-discovery)
- [Errors](#errors)
- [Lifecycle](#lifecycle)
- [Related modules](#related-modules)

## Import

```js
const g_Constants = require("players/constants");

const g_RequiredExports = {
	INVALID_PLAYER_INDEX: "number",
	INVALID_PLAYER_USERID: "number",
	WORLD_INDEX: "number",
	FIRST_PLAYER_INDEX: "number",
	FixAngle: "object",
	PlayerStates: "object",
	HideHUDFlags: "object",
	HitGroup: "object",
	PlayerButtons: "object",
	LifeState: "object",
	GetMaximumClients: "function",
	GetClientCount: "function",
};
for (const [strExportName, strExportType] of Object.entries(g_RequiredExports)) {
	const Export = g_Constants[strExportName];
	if (!Object.hasOwn(g_Constants, strExportName) || (typeof Export !== strExportType) || ((strExportType === "object") && ((Export === null) || Array.isArray(Export)))) {
		throw new Error(`players/constants has an invalid ${strExportName} export.`);
	}
}

if ((g_Constants.INVALID_PLAYER_INDEX !== -1) || (g_Constants.INVALID_PLAYER_USERID !== -1) || (g_Constants.WORLD_INDEX !== 0) || (g_Constants.FIRST_PLAYER_INDEX !== 1)) {
	throw new Error("players/constants has invalid index sentinels.");
}

module.exports = { Constants: g_Constants };
```

Keep the module object when testing which exports the compiled SDK provides.
Standalone constants use `UPPER_CASE` export names. Grouped constants use
PascalCase members such as `PlayerButtons.Attack` and `HitGroup.Head`.

## Indexes and capacity

| Export | Meaning |
| --- | --- |
| `INVALID_PLAYER_INDEX` | Sentinel `-1` for an invalid entity/player index. |
| `INVALID_PLAYER_USERID` | Sentinel `-1` for an invalid engine user ID. |
| `WORLD_INDEX` | World entity index `0`. |
| `FIRST_PLAYER_INDEX` | First valid player entity index `1`. |
| `ABSOLUTE_PLAYER_LIMIT` | Compile-time player limit when declared by the selected SDK. |
| `MAX_EDICTS` | Compile-time edict limit when declared by the selected SDK. |
| `GetMaximumClients()` | Current live `CGlobalVars::maxClients`. |
| `GetClientCount()` | Count of non-free player edicts with connected `IPlayerInfo` records in the current live slot range; includes humans and bots. |

`ABSOLUTE_PLAYER_LIMIT` and `MAX_EDICTS` are optional compile-time ceilings.
Check their presence before comparing a live limit or index against them.

| Use | Example |
| --- | --- |
| Compare the live client limit to the SDK ceiling. | `const bWithinSDKPlayerLimit = (typeof ABSOLUTE_PLAYER_LIMIT === "number") && (GetMaximumClients() <= ABSOLUTE_PLAYER_LIMIT);` |
| Check the candidate edict index `nEdictIndex` against the SDK range. | `const bWithinSDKEdictRange = (typeof MAX_EDICTS === "number") && Number.isInteger(nEdictIndex) && (nEdictIndex >= 0) && (nEdictIndex < MAX_EDICTS);` |

Use the live slot range to validate a player entity index. Then check the
slot's occupancy and identity when resolving the player. The two functions
read live state separately. Call them on the game thread while the server
interfaces are available.

```js
const {
	FIRST_PLAYER_INDEX,
	INVALID_PLAYER_INDEX,
	WORLD_INDEX,
	GetClientCount,
	GetMaximumClients,
} = require("players/constants");

function NormalizePlayerIndex(nCandidatePlayerIndex) {
	if (!Number.isSafeInteger(nCandidatePlayerIndex)) {
		return INVALID_PLAYER_INDEX;
	}

	const unSlotCount = GetMaximumClients();
	if (!Number.isSafeInteger(unSlotCount) || (unSlotCount < 0)) {
		throw new Error("GetMaximumClients() returned an invalid slot count.");
	}

	return ((nCandidatePlayerIndex >= FIRST_PLAYER_INDEX) && (nCandidatePlayerIndex <= unSlotCount)) ? nCandidatePlayerIndex : INVALID_PLAYER_INDEX;
}

const g_unSlotCount = GetMaximumClients();
const g_unConnectedClientCount = GetClientCount();

if (!Number.isSafeInteger(g_unSlotCount) || (g_unSlotCount < 0)) {
	throw new Error("GetMaximumClients() returned an invalid slot count.");
}

if (!Number.isSafeInteger(g_unConnectedClientCount) || (g_unConnectedClientCount < 0) || (g_unConnectedClientCount > g_unSlotCount)) {
	throw new Error("GetClientCount() returned an invalid connected-client count.");
}

if (NormalizePlayerIndex(WORLD_INDEX) !== INVALID_PLAYER_INDEX) {
	throw new Error("The world index must not normalize to a player index.");
}

if ((g_unSlotCount >= FIRST_PLAYER_INDEX) && (NormalizePlayerIndex(FIRST_PLAYER_INDEX) !== FIRST_PLAYER_INDEX)) {
	throw new Error("The first player slot must be accepted by the live range.");
}

module.exports = {
	ConnectedClientCount: g_unConnectedClientCount,
	NormalizePlayerIndex,
	SlotCount: g_unSlotCount,
};
```

## Input buttons

`PlayerButtons` groups the input bits defined by the compiled SDK. Each
available bit has a matching `IN_*` export.

The native binding defines both forms as own, mutable data properties.
Property definition bypasses inherited setters.

Use a captured integer `nButtons` from a run-command callback; import the named flat constant from `players/constants`.

| `PlayerButtons` member | Flat SDK constant | Example |
| --- | --- | --- |
| `Attack` | `IN_ATTACK` | `(typeof IN_ATTACK === "number") && ((nButtons & IN_ATTACK) !== 0)` |
| `Jump` | `IN_JUMP` | `(typeof IN_JUMP === "number") && ((nButtons & IN_JUMP) !== 0)` |
| `Duck` | `IN_DUCK` | `(typeof IN_DUCK === "number") && ((nButtons & IN_DUCK) !== 0)` |
| `Forward` | `IN_FORWARD` | `(typeof IN_FORWARD === "number") && ((nButtons & IN_FORWARD) !== 0)` |
| `Back` | `IN_BACK` | `(typeof IN_BACK === "number") && ((nButtons & IN_BACK) !== 0)` |
| `Use` | `IN_USE` | `(typeof IN_USE === "number") && ((nButtons & IN_USE) !== 0)` |
| `Cancel` | `IN_CANCEL` | `(typeof IN_CANCEL === "number") && ((nButtons & IN_CANCEL) !== 0)` |
| `Left` | `IN_LEFT` | `(typeof IN_LEFT === "number") && ((nButtons & IN_LEFT) !== 0)` |
| `Right` | `IN_RIGHT` | `(typeof IN_RIGHT === "number") && ((nButtons & IN_RIGHT) !== 0)` |
| `MoveLeft` | `IN_MOVELEFT` | `(typeof IN_MOVELEFT === "number") && ((nButtons & IN_MOVELEFT) !== 0)` |
| `MoveRight` | `IN_MOVERIGHT` | `(typeof IN_MOVERIGHT === "number") && ((nButtons & IN_MOVERIGHT) !== 0)` |
| `Attack2` | `IN_ATTACK2` | `(typeof IN_ATTACK2 === "number") && ((nButtons & IN_ATTACK2) !== 0)` |
| `Run` | `IN_RUN` | `(typeof IN_RUN === "number") && ((nButtons & IN_RUN) !== 0)` |
| `Reload` | `IN_RELOAD` | `(typeof IN_RELOAD === "number") && ((nButtons & IN_RELOAD) !== 0)` |
| `Alt1` | `IN_ALT1` | `(typeof IN_ALT1 === "number") && ((nButtons & IN_ALT1) !== 0)` |
| `Alt2` | `IN_ALT2` | `(typeof IN_ALT2 === "number") && ((nButtons & IN_ALT2) !== 0)` |
| `Score` | `IN_SCORE` | `(typeof IN_SCORE === "number") && ((nButtons & IN_SCORE) !== 0)` |
| `Speed` | `IN_SPEED` | `(typeof IN_SPEED === "number") && ((nButtons & IN_SPEED) !== 0)` |
| `Walk` | `IN_WALK` | `(typeof IN_WALK === "number") && ((nButtons & IN_WALK) !== 0)` |
| `Zoom` | `IN_ZOOM` | `(typeof IN_ZOOM === "number") && ((nButtons & IN_ZOOM) !== 0)` |
| `Weapon1` | `IN_WEAPON1` | `(typeof IN_WEAPON1 === "number") && ((nButtons & IN_WEAPON1) !== 0)` |
| `Weapon2` | `IN_WEAPON2` | `(typeof IN_WEAPON2 === "number") && ((nButtons & IN_WEAPON2) !== 0)` |
| `BullRush` | `IN_BULLRUSH` | `(typeof IN_BULLRUSH === "number") && ((nButtons & IN_BULLRUSH) !== 0)` |
| `Grenade1` | `IN_GRENADE1` | `(typeof IN_GRENADE1 === "number") && ((nButtons & IN_GRENADE1) !== 0)` |
| `Grenade2` | `IN_GRENADE2` | `(typeof IN_GRENADE2 === "number") && ((nButtons & IN_GRENADE2) !== 0)` |
| `LookSpin` | `IN_LOOKSPIN` when provided by the SDK. | `(typeof IN_LOOKSPIN === "number") && ((nButtons & IN_LOOKSPIN) !== 0)` |

Combine flags with bitwise OR. Read the current mask from callbacks registered
through `RegisterPlayerRunCommandListener` or
`RegisterPlayerPostRunCommandListener`. The example releases its subscription
through the plugin's `Unload` export.

```js
const { RegisterPlayerRunCommandListener } = require("listeners");
const { PlayerButtons } = require("players/constants");

if (!Object.hasOwn(PlayerButtons, "Jump") || !Object.hasOwn(PlayerButtons, "Attack")) {
	throw new Error("This plugin requires the Jump and Attack input constants.");
}

const g_unJumpAttackButtonCombination = PlayerButtons.Jump | PlayerButtons.Attack;

const g_ButtonSubscription = RegisterPlayerRunCommandListener((Player, UserCommand) => {
	if (((UserCommand.Buttons & g_unJumpAttackButtonCombination) === g_unJumpAttackButtonCombination) && !Player.Say("Jump + attack active")) {
		throw new Error("Unable to send the button-state message.");
	}
});

function Unload() {
	if (!g_ButtonSubscription.DisposeListener()) {
		throw new Error("Unable to remove the button-state listener.");
	}
}

module.exports = { Unload };
```

Build an action mask from the required `Attack` and `Use` bits. Add
`Grenade1` when the selected SDK publishes it.

```js
const g_Constants = require("players/constants");

if (!Object.hasOwn(g_Constants.PlayerButtons, "Attack") || !Object.hasOwn(g_Constants.PlayerButtons, "Use")) {
	throw new Error("This action requires the Attack and Use input constants.");
}

let g_unActionMask = g_Constants.PlayerButtons.Attack | g_Constants.PlayerButtons.Use;

if (Object.hasOwn(g_Constants.PlayerButtons, "Grenade1")) {
	g_unActionMask |= g_Constants.PlayerButtons.Grenade1;
}

if (!Number.isSafeInteger(g_unActionMask) || (g_unActionMask === 0)) {
	throw new Error("The selected SDK produced an invalid action mask.");
}

module.exports = { ActionMask: g_unActionMask };
```

## Player and HUD flags

`PlayerStates` contains the following `FL_*` bits when the SDK defines them.

| Member | SDK flag |
| --- | --- |
| `OnGround` | `FL_ONGROUND` |
| `Ducking` | `FL_DUCKING` |
| `WaterJump` | `FL_WATERJUMP` |
| `OnTrain` | `FL_ONTRAIN` |
| `InRain` | `FL_INRAIN` |
| `Frozen` | `FL_FROZEN` |
| `AtControls` | `FL_ATCONTROLS` |
| `Client` | `FL_CLIENT` |
| `FakeClient` | `FL_FAKECLIENT` |
| `InWater` | `FL_INWATER` |

`HideHUDFlags` contains the SDK's `HIDEHUD_*` bits. It can expose
`WeaponSelection`, `Flashlight`, `All`, `Health`, `PlayerDead`, `NeedSuit`,
`MiscStatus`, `Chat`, `Crosshair`, `VehicleCrosshair`, `InVehicle`,
`BonusProgress`, and `Radar`.

The example tests the ground bit and sets the crosshair bit in a HUD mask.
Pass signed 32-bit integer masks. JavaScript bitwise operators work within
that width, so the HUD operation preserves the other 32-bit flags. Use the
SDK values from the constant records when interpreting engine data.

```js
const { HideHUDFlags, PlayerStates } = require("players/constants");

const g_nMinimumBitFieldValue = -(2 ** 31);
const g_nMaximumBitFieldValue = (2 ** 31) - 1;

function HasPlayerState(nFlags, strStateName) {
	if (!Number.isInteger(nFlags) || (nFlags < g_nMinimumBitFieldValue) || (nFlags > g_nMaximumBitFieldValue)) {
		throw new TypeError("Player flags must be a signed 32-bit integer.");
	}

	if (!Object.hasOwn(PlayerStates, strStateName)) {
		throw new RangeError(`Player state is unavailable: ${strStateName}`);
	}

	return (nFlags & PlayerStates[strStateName]) !== 0;
}

function SetHUDFlag(nFlags, strFlagName, bEnabled) {
	if (!Number.isInteger(nFlags) || (nFlags < g_nMinimumBitFieldValue) || (nFlags > g_nMaximumBitFieldValue)) {
		throw new TypeError("HUD flags must be a signed 32-bit integer.");
	}

	if (!Object.hasOwn(HideHUDFlags, strFlagName)) {
		throw new RangeError(`HUD flag is unavailable: ${strFlagName}`);
	}

	if (typeof bEnabled !== "boolean") {
		throw new TypeError("HUD flag state must be a boolean.");
	}

	const nMask = HideHUDFlags[strFlagName];

	return bEnabled ? (nFlags | nMask) : (nFlags & ~nMask);
}

if (!Object.hasOwn(PlayerStates, "OnGround") || !Object.hasOwn(HideHUDFlags, "Crosshair")) {
	throw new Error("This example requires OnGround and Crosshair constants.");
}

if (!HasPlayerState(PlayerStates.OnGround, "OnGround")) {
	throw new Error("The OnGround state mask did not match itself.");
}

const g_nHiddenFlags = SetHUDFlag(0, "Crosshair", true);
const g_nRestoredFlags = SetHUDFlag(g_nHiddenFlags, "Crosshair", false);
if (((g_nHiddenFlags & HideHUDFlags.Crosshair) === 0) || (g_nRestoredFlags !== 0)) {
	throw new Error("The Crosshair HUD flag did not round-trip.");
}

module.exports = { HasPlayerState, SetHUDFlag };
```

To apply `SetHUDFlag()` to `m_iHideHUD`, read and write the SDK's send
property through [`entities/props`](entities-props.md). Save its original
integer and restore it during unload while the entity is still valid.

## Hit groups

`HitGroup` contains SDK damage-location values, including `Generic`, `Head`,
`Chest`, `Stomach`, `LeftArm`, `RightArm`, `LeftLeg`, `RightLeg`, and `Gear`.

On branches where `player_hurt` carries `hitgroup`, the example records the
affected player's user ID after a head hit. `GetLastHeadHitUserID()` returns
`null` until the first matching event. `Unload` unregisters the callback.

```js
const { RegisterEventListener, UnregisterEventListener } = require("events");
const { HitGroup } = require("players/constants");

let g_nLastHeadHitUserID = null;

function OnPlayerHurt(PlayerHurtEvent) {
	const nHitGroup = PlayerHurtEvent.GetEventInteger("hitgroup");
	if (Object.hasOwn(HitGroup, "Head") && (nHitGroup === HitGroup.Head)) {
		g_nLastHeadHitUserID = PlayerHurtEvent.GetEventInteger("userid");
	}
}

if (!RegisterEventListener("player_hurt", OnPlayerHurt)) {
	throw new Error("Unable to subscribe to player_hurt.");
}

function Unload() {
	if (!UnregisterEventListener("player_hurt", OnPlayerHurt)) {
		throw new Error("Unable to unsubscribe from player_hurt.");
	}
}

module.exports = {
	GetLastHeadHitUserID() {
		return g_nLastHeadHitUserID;
	},
	Unload,
};
```

## Life and observer state

`LifeState` groups the selected SDK's `LIFE_*` values. A defined macro is
published as an own data property in the group and under its flat SDK name.
Property definition bypasses inherited setters in both forms.

Compare a current SDK life-state value `nLifeState` against a named import from `players/constants`.

| `LifeState` member | Flat SDK constant | Example |
| --- | --- | --- |
| `Alive` | `LIFE_ALIVE` | `(typeof LIFE_ALIVE === "number") && (nLifeState === LIFE_ALIVE)` |
| `Dying` | `LIFE_DYING` | `(typeof LIFE_DYING === "number") && (nLifeState === LIFE_DYING)` |
| `Dead` | `LIFE_DEAD` | `(typeof LIFE_DEAD === "number") && (nLifeState === LIFE_DEAD)` |
| `Respawnable` | `LIFE_RESPAWNABLE` | `(typeof LIFE_RESPAWNABLE === "number") && (nLifeState === LIFE_RESPAWNABLE)` |
| `DiscardBody` | `LIFE_DISCARDBODY` | `(typeof LIFE_DISCARDBODY === "number") && (nLifeState === LIFE_DISCARDBODY)` |

`ObserverMode` is available when the selected SDK supplies shared player
definitions. It can expose `None`, `DeathCam`, `FreezeCam`, `Fixed`, `InEye`,
`Chase`, and `Roaming`.

`NameForValue(Namespace, nValue)` looks up the first matching constant name
in the supplied record. It returns `null` for an unknown value. The example
also returns `null` for `ChaseModeName` when the selected SDK lacks that mode.

```js
const { LifeState, ObserverMode } = require("players/constants");

function NameForValue(Namespace, nValue) {
	if ((Namespace === null) || (typeof Namespace !== "object") || Array.isArray(Namespace)) {
		throw new TypeError("A constant namespace object is required.");
	}

	for (const [strName, nConstantValue] of Object.entries(Namespace)) {
		if (nConstantValue === nValue) {
			return strName;
		}
	}

	return null;
}

if (!Object.hasOwn(LifeState, "Alive") || (NameForValue(LifeState, LifeState.Alive) !== "Alive")) {
	throw new Error("The selected SDK does not expose a consistent Alive state.");
}

let g_strChaseModeName = null;

if (ObserverMode && Object.hasOwn(ObserverMode, "Chase")) {
	g_strChaseModeName = NameForValue(ObserverMode, ObserverMode.Chase);
	if (g_strChaseModeName !== "Chase") {
		throw new Error("The selected SDK exposes an inconsistent Chase observer mode.");
	}
}

module.exports = { ChaseModeName: g_strChaseModeName, NameForValue };
```

## Fix angles and animation

`FixAngle` groups the SDK's `FIXANGLE_*` values as `None`, `Absolute`, and
`Relative` when available.

`PlayerAnimation` requires shared player definitions. It can expose `Idle`,
`Walk`, `Jump`, `SuperJump`, `Die`, `Attack1`, `InVehicle`, `Reload`,
`StartAiming`, and `LeaveAiming`.

The example's `CommandMetadata(strAnimationName, strAngleModeName)` builds a
record with signed 32-bit `Animation` and `FixAngle` fields. It throws
`RangeError` for a missing named constant and `TypeError` for an invalid value.
The sample `Metadata` is `null` when the SDK lacks the animation group.

```js
const { FixAngle, PlayerAnimation } = require("players/constants");

const g_nMinimumSDKValue = -(2 ** 31);
const g_nMaximumSDKValue = (2 ** 31) - 1;

function BuildCommandMetadata(strAnimationName, strAngleModeName) {
	if (!Object.hasOwn(FixAngle, strAngleModeName)) {
		throw new RangeError(`Fix-angle mode is unavailable: ${strAngleModeName}`);
	}

	if (!PlayerAnimation || !Object.hasOwn(PlayerAnimation, strAnimationName)) {
		throw new RangeError(`Player animation is unavailable: ${strAnimationName}`);
	}

	const nAnimation = PlayerAnimation[strAnimationName];
	const nFixAngle = FixAngle[strAngleModeName];
	if (
		!Number.isInteger(nAnimation) || (nAnimation < g_nMinimumSDKValue) || (nAnimation > g_nMaximumSDKValue)
		|| !Number.isInteger(nFixAngle) || (nFixAngle < g_nMinimumSDKValue) || (nFixAngle > g_nMaximumSDKValue)
	) {
		throw new TypeError("Animation metadata must contain signed 32-bit SDK values.");
	}

	return {
		Animation: nAnimation,
		FixAngle: nFixAngle,
	};
}

const g_strAngleModeName = Object.keys(FixAngle)[0];
if (!g_strAngleModeName) {
	throw new Error("The selected SDK does not expose a fix-angle mode.");
}

let g_Metadata = null;

if (PlayerAnimation) {
	const strAnimationName = Object.keys(PlayerAnimation)[0];
	if (!strAnimationName) {
		throw new Error("PlayerAnimation exists but contains no animation values.");
	}

	g_Metadata = BuildCommandMetadata(strAnimationName, g_strAngleModeName);
}

module.exports = { CommandMetadata: BuildCommandMetadata, Metadata: g_Metadata };
```

## Capability discovery

Use `Object.hasOwn()` to discover which constants the running build supplies.
Each field in the example's `Capabilities` result is a boolean.

```js
const g_Constants = require("players/constants");

const g_Capabilities = {
	AbsolutePlayerLimit: Object.hasOwn(g_Constants, "ABSOLUTE_PLAYER_LIMIT"),
	GrenadeInput: Object.hasOwn(g_Constants.PlayerButtons, "Grenade1"),
	MaximumEdicts: Object.hasOwn(g_Constants, "MAX_EDICTS"),
	ObserverModes: Object.hasOwn(g_Constants, "ObserverMode"),
	PlayerAnimation: Object.hasOwn(g_Constants, "PlayerAnimation"),
};

module.exports = { Capabilities: g_Capabilities };
```

Run the check again when loading an artifact built for a different SDK.

## Errors

- `require("players/constants")` throws if the plugin context lacks a native
  module record or exposes `null`, an array, or a nonobject value.
- `GetMaximumClients()` requires `CGlobalVars` and the `IVEngineServer` edict
  interface. `GetClientCount()` also requires `IPlayerInfoManager`. Calls
  throw when a required interface is unavailable.
- Use an own-property check for optional constants. The examples throw
  `RangeError` for a requested name that is absent and `TypeError` for an
  invalid value where the example validates its input.

## Lifecycle

The module and its constant records belong to the current plugin context.
Repeated imports in that context return the same native module object. Treat
its values as read-only so other comparisons in that context can rely on them.

`GetMaximumClients()` and `GetClientCount()` perform separate game-thread
reads. Read them again when current state matters. Resolve the current player
before use because the engine can reuse slots after a disconnect.

Use borrowed player and event values on the game thread within the callback.
Copy any primitive data needed later. During plugin unload, call
`DisposeListener()` on the button subscription and unregister the exact event
callback passed to `RegisterEventListener()`.

## Related modules

- [`players`](players.md) provides live player queries and operations that consume these values.
- [`players/entity`](players-entity.md) wraps a current player entity and exposes typed behavior.
- [`listeners`](listeners.md) exposes button masks in run-command callbacks
  and returns subscriptions with `DisposeListener()`.
- [`events`](events.md) delivers game events such as `player_hurt`.
- [`entities/props`](entities-props.md) reads and writes SDK send properties
  and data-map fields that store these flags.
