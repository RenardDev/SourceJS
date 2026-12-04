# `require("players/voice")`

> AI navigation: read Direct Voice Control for receiver/sender order and
> Hook Ownership before creating a mute manager.

`players/voice` controls which clients hear one another. It can also control
engine proximity processing when the SDK supports it. A Detours pre-hook on
`IVoiceServer::SetClientListening()` enforces active mutes when the engine
updates a listening pair.

Direct operations use the compiled SDK's `IVoiceServer`. Mute state belongs
to the plugin context. See
[`packages/sourcejs/players/voice.js`](../../packages/sourcejs/players/voice.js).

## Contents

- [Import](#import)
- [Direct Voice Control](#direct-voice-control)
- [Voice Server Wrapper](#voice-server-wrapper)
- [Hook Ownership](#hook-ownership)
- [Global Mute Manager](#global-mute-manager)
- [Custom Mute Managers](#custom-mute-managers)
- [MuteManager API](#mutemanager-api)
- [Errors](#errors)
- [Lifecycle](#lifecycle)
- [Related Modules](#related-modules)

## Import

| Export | Kind | Purpose |
| --- | --- | --- |
| `VoiceServer` | live property | Return a fresh native wrapper with `bigint` interface and vtable addresses and direct SDK methods. |
| `GetClientListening(ReceiverReference, SenderReference)` | function | Query whether `ReceiverReference` currently hears `SenderReference`. |
| `SetClientListening(ReceiverReference, SenderReference, bListen = true)` | function | Change the pair while respecting every active SourceJS mute manager. |
| `SetClientProximity(ReceiverReference, SenderReference, bUseProximity = true)` | function | Toggle the selected SDK's proximity processing for the pair. |
| `GetSetClientListeningHookOptions()` | function | Return a fresh ABI definition for `IVoiceServer::SetClientListening()`. |
| `HookSetClientListening()` | function | Install or return the module-owned Detours hook handle. |
| `MuteManager` | class | Own an independent scoped-mute map and disconnect listener. |
| `MUTE_MANAGER` | singleton | Shared mute manager used by decorated `Player.Mute()` methods. |

Pass the receiver first and the sender second. Each selector can be a
one-based index or a live object whose `Index` resolves through
`players/helpers.GetPlayerIndex()`.

## Direct Voice Control

The pair order is `(ReceiverReference, SenderReference)`. The current
listening value describes whether the receiver hears sender audio. The
module checks both slot numbers using `GetPlayerIndex()` and
`GetMaximumClients()`. The example also verifies that each player is
connected, then passes the captured numeric indexes.

```js
const { Player } = require("players/entity");
const VoiceModule = require("players/voice");
const {
	GetClientListening,
	SetClientListening,
	SetClientProximity,
} = VoiceModule;

function RequireConnectedVoicePlayer(unPlayerIndex) {
	const unMaximumPlayerIndex = 2_147_483_647;

	if (!Number.isInteger(unPlayerIndex) || (unPlayerIndex <= 0) || (unPlayerIndex > unMaximumPlayerIndex)) {
		throw new TypeError("unPlayerIndex must be a positive Int32.");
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
	if (typeof IsConnected !== "function") {
		throw new TypeError(`Player ${unPlayerIndex} requires IsConnected().`);
	}

	const bConnected = IsConnected.call(CurrentPlayer);
	if (typeof bConnected !== "boolean") {
		throw new TypeError(`Player ${unPlayerIndex} returned an invalid connection status.`);
	}

	if (!bConnected) {
		throw new Error(`Player ${unPlayerIndex} is not connected.`);
	}

	return true;
}

function RequireConnectedVoicePair(unReceiverIndex, unSenderIndex) {
	RequireConnectedVoicePlayer(unReceiverIndex);
	RequireConnectedVoicePlayer(unSenderIndex);
}

function InspectVoicePair(unReceiverIndex, unSenderIndex) {
	RequireConnectedVoicePair(unReceiverIndex, unSenderIndex);

	const VoiceServer = VoiceModule.VoiceServer;
	const bListening = GetClientListening(unReceiverIndex, unSenderIndex);
	const bServerListening = VoiceServer.GetClientListening(unReceiverIndex, unSenderIndex);

	if ((typeof bListening !== "boolean") || (typeof bServerListening !== "boolean") || (bServerListening !== bListening)) {
		throw new Error(`Voice queries disagree or return invalid states for ${unReceiverIndex}<-${unSenderIndex}.`);
	}

	return {
		GetListeningIndex: VoiceServer.GetClientListeningIndex,
		GetListeningAddress: VoiceServer.GetClientListeningAddress,
		Listening: bListening,
		ReceiverIndex: unReceiverIndex,
		SenderIndex: unSenderIndex,
		SetListeningIndex: VoiceServer.SetClientListeningIndex,
		SetListeningAddress: VoiceServer.SetClientListeningAddress,
		SetProximityIndex: VoiceServer.SetClientProximityIndex,
		SetProximityAddress: VoiceServer.SetClientProximityAddress,
		VoiceServerAddress: VoiceServer.Address,
	};
}

function SetVoicePairListening(unReceiverIndex, unSenderIndex, bListen) {
	if (typeof bListen !== "boolean") {
		throw new TypeError("bListen must be a boolean.");
	}

	RequireConnectedVoicePair(unReceiverIndex, unSenderIndex);

	const bPreviousListening = GetClientListening(unReceiverIndex, unSenderIndex);
	if (typeof bPreviousListening !== "boolean") {
		throw new TypeError("GetClientListening() must return a boolean.");
	}

	if (SetClientListening(unReceiverIndex, unSenderIndex, bListen) !== true) {
		throw new Error(`Failed to update voice pair ${unReceiverIndex}<-${unSenderIndex}.`);
	}

	return bPreviousListening;
}

function SetVoicePairProximity(unReceiverIndex, unSenderIndex, bUseProximity) {
	if (typeof bUseProximity !== "boolean") {
		throw new TypeError("bUseProximity must be a boolean.");
	}

	RequireConnectedVoicePair(unReceiverIndex, unSenderIndex);

	if (SetClientProximity(unReceiverIndex, unSenderIndex, bUseProximity) !== true) {
		throw new Error(`Failed to update voice proximity ${unReceiverIndex}<-${unSenderIndex}.`);
	}

	return true;
}

function SetVoiceServerListening(unReceiverIndex, unSenderIndex, bListen) {
	if (typeof bListen !== "boolean") {
		throw new TypeError("bListen must be a boolean.");
	}

	RequireConnectedVoicePair(unReceiverIndex, unSenderIndex);

	const VoiceServer = VoiceModule.VoiceServer;
	const bPreviousListening = VoiceServer.GetClientListening(unReceiverIndex, unSenderIndex);
	if (typeof bPreviousListening !== "boolean") {
		throw new TypeError("VoiceServer.GetClientListening() must return a boolean.");
	}

	if (VoiceServer.SetClientListening(unReceiverIndex, unSenderIndex, bListen) !== true) {
		throw new Error(`IVoiceServer rejected voice pair ${unReceiverIndex}<-${unSenderIndex}.`);
	}

	return bPreviousListening;
}

function SetVoiceServerProximity(unReceiverIndex, unSenderIndex, bUseProximity) {
	if (typeof bUseProximity !== "boolean") {
		throw new TypeError("bUseProximity must be a boolean.");
	}

	RequireConnectedVoicePair(unReceiverIndex, unSenderIndex);

	const VoiceServer = VoiceModule.VoiceServer;
	if (VoiceServer.SetClientProximity(unReceiverIndex, unSenderIndex, bUseProximity) !== true) {
		throw new Error(`IVoiceServer rejected proximity pair ${unReceiverIndex}<-${unSenderIndex}.`);
	}

	return true;
}

module.exports = {
	InspectVoicePair,
	SetVoicePairListening,
	SetVoicePairProximity,
	SetVoiceServerListening,
	SetVoiceServerProximity,
};
```

`SetClientProximity()` is present in the JavaScript module on every build.
It throws if the selected SDK's `IVoiceServer` lacks proximity support.

Both listening helpers return the previous value for restoration by the
owner. The proximity helpers return `true` after a successful change. The
SDK has no proximity getter for reading the previous value.

## Voice Server Wrapper

Each `VoiceServer` read creates a fresh wrapper. Its address fields are
borrowed `bigint` snapshots. `0n` means the interface or optional method is
unavailable. Read the property again for current addresses and use them
within the interface and binary lifetimes. Methods resolve the native
interface on each call, independently of the wrapper's address metadata.
The binding defines metadata and methods as own data properties and bypasses
inherited setters. Use the proximity address to check for the optional
method. The slot index describes the selected platform layout.

| Member | Result | Purpose |
| --- | --- | --- |
| `Address` | `bigint` | Current `IVoiceServer*` address. |
| `GetClientListeningIndex` | number | Selected platform's `GetClientListening` vtable index. |
| `SetClientListeningIndex` | number | Selected platform's `SetClientListening` vtable index. |
| `SetClientProximityIndex` | number | Selected platform's `SetClientProximity` vtable index. |
| `GetClientListeningAddress` | `bigint` | Current `GetClientListening` function address. |
| `SetClientListeningAddress` | `bigint` | Current `SetClientListening` function address. |
| `SetClientProximityAddress` | `bigint` | Current `SetClientProximity` function address. |
| `GetClientListening(nReceiverIndex, nSenderIndex)` | `boolean` | Resolve the indexes and query the directed pair through `IVoiceServer`. |
| `SetClientListening(nReceiverIndex, nSenderIndex, bListen?)` | `boolean` | Resolve the indexes and call `IVoiceServer::SetClientListening()` directly. |
| `SetClientProximity(nReceiverIndex, nSenderIndex, bUseProximity?)` | `boolean` | Resolve the indexes and call the selected SDK's proximity method directly or throw when absent. |

The direct methods accept indexes or objects with an `Index`. They validate
setter booleans first and read the receiver before the sender. A throwing
getter propagates its original exception and stops validation. Omission
defaults the direct setter's boolean to `true`. Explicit `undefined` throws
for the direct setter and selects `true` for the module-level setter.

Module-level `SetClientListening()` applies the JavaScript mute check.
An installed Detours hook also enforces its owned pairs on direct SDK calls.

## Hook Ownership

`GetSetClientListeningHookOptions()` reads the current ABI definition.

| Field | Value |
| --- | --- |
| `Address` | Exact `bigint` address of the selected platform's `SetClientListening` vtable function. |
| `Convention` | `"thiscall"` |
| `Arguments` | `["address", "int", "int", "bool"]` for `this`, receiver, sender, and listen. |
| `ReturnType` | `"bool"` |

`HookSetClientListening()` creates or reuses the native function hook and
caches its handle in the module context. It registers one voice pre callback
and captures the `Created` boolean separately from the editable handle.
With `Created: false`, the module borrows the record. Cleanup unregisters
the voice callback and releases its reference to that record.

If callback registration fails on a newly created record, the module tries
to remove it. If removal also fails, an `AggregateError` contains the
registration error followed by the cleanup error. The handle remains
available for retry through `MUTE_MANAGER.Unload()` after other managers
finish. A cached handle can also retry registration after partial cleanup.
Release mute state through the manager's lifecycle so it can update the cache.

`Created` describes the result of the creation call. Keep voice-created
records exclusive or coordinate their final removal with every subscriber.
Native context teardown follows the hook manager's ownership rules.

The context owner can retry manual `Unload()` cleanup after `false` or a
thrown error while the context is live. The runtime proceeds with native
teardown after the unload callback finishes or throws. Finish required
cleanup before requesting context destruction.

The runtime dispatches the case-sensitive `Load` and `Unload` exports.

```js
const {
	MUTE_MANAGER,
	HookSetClientListening,
	GetSetClientListeningHookOptions,
} = require("players/voice");

function Load() {
	const HookOptions = GetSetClientListeningHookOptions();
	const ListeningHook = HookSetClientListening();

	return {
		Arguments: HookOptions.Arguments,
		Convention: HookOptions.Convention,
		ID: ListeningHook.ID,
		Address: ListeningHook.Address,
		ReturnType: HookOptions.ReturnType,
		TrampolineAddress: ListeningHook.TrampolineAddress,
	};
}

function Unload() {
	return MUTE_MANAGER.Unload();
}

module.exports = { Load, Unload };
```

## Global Mute Manager

`MUTE_MANAGER` is the context-local manager used by `Player.Mute()`,
`Player.Unmute()`, and `Player.IsMuted()`. A `null` receiver set covers slots
from `1` through the current `players.GetMaximumClients()`. Pass a receiver
or an array to scope the mute. `MuteForReceivers()` verifies connectivity
and reports mute status for all selected receivers and for the first one.

```js
const { Player } = require("players/entity");
const { MUTE_MANAGER } = require("players/voice");

function ResolveMutePlayers(unSenderIndex, vecReceiverIndexes) {
	if (!Array.isArray(vecReceiverIndexes) || (vecReceiverIndexes.length === 0)) {
		throw new TypeError("vecReceiverIndexes must be a non-empty array.");
	}

	const Sender = Player(unSenderIndex);
	const vecReceivers = vecReceiverIndexes.map((unReceiverIndex) => Player(unReceiverIndex));
	if (!Sender.IsConnected() || vecReceivers.some((Receiver) => !Receiver.IsConnected())) {
		throw new Error("Every mute participant must be connected.");
	}

	return { Receivers: vecReceivers, Sender };
}

function MuteForReceivers(unSenderIndex, vecReceiverIndexes) {
	const { Receivers: vecReceivers, Sender } = ResolveMutePlayers(unSenderIndex, vecReceiverIndexes);
	if (MUTE_MANAGER.MutePlayer(Sender, vecReceivers) !== true) {
		throw new Error(`Failed to mute sender ${unSenderIndex}.`);
	}

	return {
		AllSelectedMuted: MUTE_MANAGER.IsMuted(Sender, vecReceivers),
		FirstReceiverMuted: MUTE_MANAGER.IsMutedForReceiver(Sender, vecReceivers[0]),
	};
}

function UnmuteForReceivers(unSenderIndex, vecReceiverIndexes) {
	const { Receivers: vecReceivers, Sender } = ResolveMutePlayers(unSenderIndex, vecReceiverIndexes);

	return MUTE_MANAGER.UnmutePlayer(Sender, vecReceivers);
}

function Unload() {
	return MUTE_MANAGER.Unload();
}

module.exports = { MuteForReceivers, Unload, UnmuteForReceivers };
```

When the engine calls `SetClientListening(ReceiverReference, SenderReference, true)`,
the pre-hook changes `bListen` to `false` for a muted pair.
It does not skip the original function or replace its return value.

## Custom Mute Managers

A pair stays muted while any active manager owns the mute. The example's
`MuteScoped(unSenderIndex, vecReceiverIndexes)` lazily creates its own manager
and reports the resolved receivers and mute state for the first receiver.

```js
const { Player } = require("players/entity");
const { MuteManager } = require("players/voice");

let g_bLoaded = false;
let g_Manager = null;

function Load() {
	if (g_bLoaded) {
		throw new Error("The custom mute manager is already loaded.");
	}

	g_bLoaded = true;

	return true;
}

function MuteScoped(unSenderIndex, vecReceiverIndexes) {
	if (!g_bLoaded) {
		throw new Error("The custom mute manager is not loaded.");
	}

	if (!Array.isArray(vecReceiverIndexes) || (vecReceiverIndexes.length === 0)) {
		throw new TypeError("vecReceiverIndexes must be a non-empty array.");
	}

	const Sender = Player(unSenderIndex);
	const vecReceiverPlayers = vecReceiverIndexes.map((unReceiverIndex) => Player(unReceiverIndex));
	if (!Sender.IsConnected() || vecReceiverPlayers.some((Receiver) => !Receiver.IsConnected())) {
		throw new Error("Every custom-mute participant must be connected.");
	}

	if (g_Manager === null) {
		g_Manager = new MuteManager();
	}

	const vecResolvedReceiverIndexes = g_Manager.GetReceiverIndexes(vecReceiverPlayers);
	if ((g_Manager.MutePlayer(Sender, vecResolvedReceiverIndexes) !== true) || (g_Manager.ApplyMuteState(vecResolvedReceiverIndexes) !== true)) {
		throw new Error(`Failed to apply the custom mute for sender ${unSenderIndex}.`);
	}

	const setFirstReceiverSenders = g_Manager.GetMutedSenderIndexes(vecResolvedReceiverIndexes[0]);

	return {
		FirstReceiverSenders: [...setFirstReceiverSenders],
		MutedForFirst: g_Manager.IsMutedForReceiver(Sender, vecResolvedReceiverIndexes[0]),
		Receivers: vecResolvedReceiverIndexes,
	};
}

function ClearMutes() {
	return (g_Manager !== null) && g_Manager.ClearMuteState();
}

function Unload() {
	if (!g_bLoaded) {
		return false;
	}

	if (g_Manager !== null) {
		const bUnloaded = g_Manager.Unload();
		if (typeof bUnloaded !== "boolean") {
			throw new TypeError("MuteManager.Unload() must return a boolean.");
		}

		if (!bUnloaded) {
			return false;
		}
	}

	g_Manager = null;
	g_bLoaded = false;

	return true;
}

module.exports = { ClearMutes, Load, MuteScoped, Unload };
```

`GetMutedSenderIndexes(ReceiverReference)` creates a sender `Set` on demand
and returns the manager's mutable set. This only touches JavaScript state.
Use `MutePlayer()` and `UnmutePlayer()` to update native listening through
the manager and keep its cleanup state consistent.

`Load()` sets the example's loaded flag. The first mute creates the manager.
If manual unload fails or throws, the loaded flag and manager remain available
for a retry while the context is live.

## MuteManager API

| Member | Result | Purpose |
| --- | --- | --- |
| `MutedSenderIndexesByReceiver` | `Map<number, Set<number>>` | Current receiver-to-sender ownership map. |
| `DisconnectCallback` | function or `null` | Registered disconnect callback when this manager owns one. |
| `GetReceiverIndexes(ReceiverReferences = null)` | number array | Normalize all slots, one receiver, or an array to validated indexes. |
| `GetMutedSenderIndexes(ReceiverReference)` | sender `Set` | Return/create the sender set owned for one receiver. |
| `EnsureDisconnectListener()` | `undefined` | Register this manager's disconnect callback if absent. `MutePlayer()` also activates hook enforcement. |
| `IsMutedForReceiver(SenderReference, ReceiverReference)` | `boolean` | Test one directed pair in this manager. |
| `MutePlayer(SenderReference, ReceiverReferences = null)` | `true` | Set native listening false, register enforcement/listener ownership, then commit directed pairs after success. |
| `UnmutePlayer(SenderReference, ReceiverReferences = null)` | `true` | Remove directed pairs and restore listening only when no manager still owns them. |
| `IsMuted(SenderReference, ReceiverReferences = null)` | `boolean` | Return true only when this manager mutes the sender for every selected receiver. |
| `ApplyMuteState(ReceiverReferences = null)` | `true` | Reapply false to all stored pairs for selected receivers. |
| `ClearMuteState()` | `true` | Remove all owned pairs and restore each pair unless another manager still mutes it. |
| `Unload()` | `boolean` | Clear mute state, unregister the disconnect listener, remove this manager from the active set, then remove the module callback/hook when the active set is empty; `false`/exceptions can leave pending cleanup. |

On disconnect, the manager removes ownership for every pair involving the
departing slot before native writes. It attempts to restore listening for
the remaining receivers with no other mute owner. It logs write failures
and continues with the other pairs. Removing ownership prevents the hook
from applying the old mute to a replacement player.

If an explicit `UnmutePlayer()` write fails, the manager attempts to restore
its prior ownership and the saved native listening values. It retains the
original error and reports any additional cleanup failures.

## Errors

- Read `(ReceiverReference, SenderReference)` as "receiver hears sender".
  Both indexes must be in `1` through the current
  `players.GetMaximumClients()`.
- Direct setters require primitive booleans when the argument is supplied.
  Missing interfaces and unsupported proximity calls throw.
- Native methods and the `VoiceServer` callback attempt to translate C++
  exceptions to JavaScript errors, retaining any original `Index` getter
  failure. A wrapper is published after all fields have been installed.
- Use `MuteManager.Unload()` for voice cleanup. `memory/hooks.RemoveAll()`
  removes hooks across subsystems.
- An active mute overrides `SetClientListening(..., true)` for its pair.
- Keep `VoiceServer` and hook addresses as `bigint` values within the lifetime
  of the loaded binaries. Check the optional method's address for availability.

## Lifecycle

`MutePlayer()` installs the shared pre-hook and disconnect listener on its
first successful call, including an empty receiver array. `GetReceiverIndexes(null)`
enumerates every slot through `GetMaximumClients()`, including empty slots.
Array inputs keep order and duplicates. `ApplyMuteState()` repeats native
calls for repeated pairs and releases each pair's ownership once during
rollback. An empty receiver array makes `IsMuted()` return `true`.

Unmute and clear request listening `true` when the last mute owner releases
a pair. This can change game-managed listening. Mute, apply, unmute, and clear
attempt rollback after native failures. Successful rollback rethrows the
original value. If rollback also fails, `AggregateError` lists the original
operation error first.

Release temporary mutes using `try/finally` or the plugin's `Unload` export.
Unload each manager that installed mute state. The context owner unloads the
shared manager before context teardown. Unregistering the listener or hook
can fail after the mute state was cleared. Keep the manager for a retry
while the context is live. If the active set is empty and the hook is absent,
unload of an unused or already-unloaded manager returns `false`. A
successfully unloaded manager can be used again.

Run SDK calls and hook callbacks on the game thread with initialized
interfaces. Use a game phase where slots remain stable between validation
and mutation. Disconnects, map transitions, or reentrant callbacks can
change the occupants. Separate voice queries read separate states.

For temporary direct changes, save `GetClientListening()` and restore that
value when done. Choose the desired final proximity state explicitly.

## Related Modules

- [`players/entity`](players-entity.md) exposes `Mute()`, `Unmute()` and `IsMuted()` instance methods backed by `MUTE_MANAGER`.
- [`players/helpers`](players-helpers.md) defines the player/index conversions accepted by this module.
- [`listeners`](listeners.md) owns the disconnect listener manager used to clean reused slots.
- [`memory/hooks`](memory-hooks.md) documents the Detours function-hook and trampoline surface used internally.
