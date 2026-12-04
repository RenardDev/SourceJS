# `require("listeners/tick")`

> AI navigation: the contents link to the timing model, raw callbacks, schedulers, and cleanup contracts.

`listeners/tick` provides simulated-frame callbacks and schedulers in the current plugin context. The native bindings supply the fixed tick channel and monotonic clock. [Package entry point](../../packages/sourcejs/listeners/tick.js)

## Contents

- [Timing model](#timing-model)
- [Exports](#exports)
- [Raw tick channel](#raw-tick-channel)
- [`Delay`](#delay)
- [`DelayTicks`](#delayticks)
- [`GameThreadTask`](#gamethreadtask)
- [`Repeat`](#repeat)
- [`RepeatTicks`](#repeatticks)
- [Level changes and cleanup](#level-changes-and-cleanup)
- [Errors and common mistakes](#errors-and-common-mistakes)
- [Related modules](#related-modules)

## Timing model

SourceJS automatically emits the native `Tick` event from VSP `GameFrame` while loaded and unpaused, on frames the engine marks as simulating.

`Delay` and `Repeat` measure queued deadlines and durations with the native `GetMonotonicTimeSeconds()` clock, backed by `std::chrono::steady_clock`. `DelayTicks` and `RepeatTicks` count managed `Tick` dispatches. All four schedulers run on a managed dispatch. The monotonic clock advances during pauses in engine simulation, so a five-second delay can become overdue in the main menu and run on the first simulating frame after a map starts. With the bridge installed, manual `EmitTickEvent()` dispatches the scheduler even on a nonsimulating frame.

The public `StartTimeSeconds`, `ExecutionTimeSeconds`, and `OriginalStartTimeSeconds` getters expose calendar timestamps derived from `Date.now() / 1000` at construction or start. They retain those values after a clock adjustment. Dispatch, remaining time, and elapsed durations use the required native steady-clock binding, whose origin is opaque and independent of the calendar.

A scheduler pass advances the tick counter once. If the time-based delay queue is nonempty, it reads the monotonic clock once for that queue. A `Delay` queued outside dispatch waits for a `Tick`. A zero-second operation queued inside a callback can execute during the current pass if its deadline is at or before that captured time. `DelayTicks(0, Callback)` waits for the next managed dispatch. Its general target is `CurrentTick + DelayTicks + 1`.

Raw and scheduled callbacks run synchronously in the plugin's V8 context on the game thread. Keep callbacks short. A scheduled delay is removed before invocation, and a synchronous throw is reported through `EXCEPTION_HOOKS.PrintException(ErrorValue, { Source: "delay" })`. Handle any returned Promise's rejection explicitly.

The first `Delay`, `DelayTicks`, started `Repeat`, or started `RepeatTicks` lazily registers internal root [`listeners`](listeners.md) callbacks for `Tick` and `LevelEnd`. The registration remains until `DisposeTickListeners()` is called.

While loaded and unpaused, `GameFrame` delivers native request completions before checking its simulating flag. `EmitTickEvent()` dispatches the tick event only.

## Exports

```js
const {
	Delay,
	DelayTicks,
	GameThreadTask,
	Repeat,
	RepeatTicks,
	RepeatStatus,
	CancelScheduledTickTasksOnLevelEnd,
	DisposeTickListeners,
	EmitTickEvent,
	RegisterTickListener,
	UnregisterTickListener,
} = require("listeners/tick");
```

| Export | Signature | Result |
| --- | --- | --- |
| [`Delay`](#delay) | `new Delay(flDelaySeconds, Callback, vecCallbackArguments = [], bCancelOnLevelEnd = false)` | Scheduled delay. |
| [`DelayTicks`](#delayticks) | `new DelayTicks(unDelayTicks, Callback, vecCallbackArguments = [], bCancelOnLevelEnd = false)` | Scheduled delay measured in managed ticks. |
| [`GameThreadTask`](#gamethreadtask) | `new GameThreadTask(Callback, GameThreadTaskOptions = {})` | Promise-backed task controller. |
| [`Repeat`](#repeat) | `new Repeat(Callback, vecCallbackArguments = [], bCancelOnLevelEnd = false)` | Stopped repeating task. |
| [`RepeatTicks`](#repeatticks) | `new RepeatTicks(Callback, vecCallbackArguments = [], bCancelOnLevelEnd = false)` | Stopped repeating task measured in managed ticks. |
| `RepeatStatus` | namespace | Frozen `STOPPED`, `RUNNING`, and `PAUSED` numeric values. |
| `CancelScheduledTickTasksOnLevelEnd` | `CancelScheduledTickTasksOnLevelEnd()` | Cancels active delays and repeats marked `CancelOnLevelEnd`, including time- and tick-based tasks. Returns `undefined` on success. Attempts all eligible timers and throws the original failure or an `AggregateError` for multiple failures. |
| `DisposeTickListeners` | `DisposeTickListeners()` | Returns `true` after removing the installed scheduler bridges or `false` when neither is registered. Throws if an installed bridge cannot be unregistered. |
| `EmitTickEvent` | `EmitTickEvent(ValuePayload?)` | Synchronously emits the fixed native `Tick` channel and returns `undefined`. |
| `RegisterTickListener` | `RegisterTickListener(Callback)` | Native boolean registration result. |
| `UnregisterTickListener` | `UnregisterTickListener(Callback)` | Native boolean removal result. |

`RepeatStatus` exposes these values:

| Member | Value | Meaning |
| --- | ---: | --- |
| `RepeatStatus.STOPPED` | `1` | The controller is stopped. |
| `RepeatStatus.RUNNING` | `2` | The controller is running. |
| `RepeatStatus.PAUSED` | `3` | Remaining delay is stored for `ResumeRepeat()` or `ResumeRepeatTicks()`. |

## Raw tick channel

The raw registration, removal, and emission functions operate on the fixed `Tick` channel through the native `AddListener`, `RemoveListener`, and `Emit` bindings.

```js
const { LogInfo } = require("core/logger");
const { EmitTickEvent, RegisterTickListener, UnregisterTickListener } = require("listeners/tick");

const TickCallback = (strEventName, strPayload) => {
	LogInfo(`${strEventName}: ${strPayload}`);
};

if (!RegisterTickListener(TickCallback)) {
	throw new Error("Could not register the raw tick callback.");
}

const vecRawTickFailures = [];
try {
	EmitTickEvent();
} catch (Failure) {
	vecRawTickFailures.push(Failure);
}

try {
	if (!UnregisterTickListener(TickCallback)) {
		throw new Error("Could not remove the raw tick callback.");
	}
} catch (CleanupFailure) {
	vecRawTickFailures.push(CleanupFailure);
}

if (vecRawTickFailures.length === 1) {
	throw vecRawTickFailures[0];
}

if (vecRawTickFailures.length > 1) {
	throw new AggregateError(vecRawTickFailures, "Raw tick dispatch or cleanup failed.");
}
```

A raw callback receives `(strEventName, strPayload)`. The event name is always `"Tick"`. Automatic game-frame ticks carry the native serialized listener envelope for an empty argument list. Manual `EmitTickEvent(ValuePayload)` converts the supplied payload to a native string.

Omit the payload to send an empty string. Explicit `undefined` and `null` become `"undefined"` and `"null"`. A `Symbol` throws `TypeError`. If conversion throws, its original JavaScript exception propagates before emission. A conversion or encoding failure without a pending exception reports `The event payload could not be converted to a native string.` The callback boundary translates caught C++ exceptions into operation-specific JavaScript errors.

Always remove the exact function object that was registered:

```js
const { LogInfo } = require("core/logger");
const { EmitTickEvent, RegisterTickListener, UnregisterTickListener } = require("listeners/tick");

const RunRawTickDiagnostic = () => {
	function InspectTickEvent(strEventName, strPayload) {
		LogInfo(`${strEventName}: ${strPayload}`);
	}

	if (!RegisterTickListener(InspectTickEvent)) {
		throw new Error("Could not register the raw tick callback.");
	}

	const vecFailures = [];
	try {
		EmitTickEvent(JSON.stringify({ Source: "manual-diagnostic" }));
	} catch (Failure) {
		vecFailures.push(Failure);
	}

	try {
		if (!UnregisterTickListener(InspectTickEvent)) {
			throw new Error("Could not remove the raw tick callback.");
		}
	} catch (CleanupFailure) {
		vecFailures.push(CleanupFailure);
	}

	if (vecFailures.length === 1) {
		throw vecFailures[0];
	}

	if (vecFailures.length > 1) {
		throw new AggregateError(vecFailures, "Raw tick diagnostic or cleanup failed.");
	}
};

RunRawTickDiagnostic();
```

Use the managed `RegisterTickListener` for ordinary frame callbacks and the raw channel when you need the native payload text. [Managed listeners](listeners.md)

## `Delay`

### Construction

`new Delay(flDelaySeconds, Callback, vecCallbackArguments = [], bCancelOnLevelEnd = false)`

- `flDelaySeconds` must be a non-negative finite number.
- `Callback` must be a function.
- `vecCallbackArguments` must be an array. The same live array is retained.
- `bCancelOnLevelEnd` must be a boolean.

Construction queues the delay immediately. Scheduling uses a monotonic deadline, while the public timestamp getters expose calendar start and deadline values.

The delay is queued after bridge registration succeeds. A failed `LevelEnd` registration attempts to roll back the `Tick` registration from that attempt. If rollback also fails, `AggregateError` contains both errors. The scheduler tracks any bridge still installed for reuse on retry or removal through `DisposeTickListeners()`.

### Read-only getters

| Member | Type | Behavior |
| --- | --- | --- |
| `DelaySeconds` | `number` | Original requested delay. |
| `CallbackArguments` | `Array` | Live positional arguments used on every execution. |
| `CancelOnLevelEnd` | `boolean` | Whether the delay opts into level-end cancellation. |
| `StartTimeSeconds` | `number` | Wall-clock start in seconds. |
| `ExecutionTimeSeconds` | `number` | Wall-clock deadline in seconds. |
| `Callback` | `Function` | Exact callback object. |
| [`Repeat`](#repeat) | `Repeat \| null` | Owning repeating task for scheduler-created delays; `null` for ordinary delays. |
| `Running` | `boolean` | Whether the delay is still in the scheduler queue. |
| `TimeRemainingSeconds` | `number` | Non-negative monotonic seconds until the queued deadline, or `0` when not queued. |
| `TimeElapsedSeconds` | `number` | Non-negative monotonic age, or `0` when not queued. |

All listed properties are read-only getters. Primitive results are point-in-time values. `CallbackArguments` returns the same mutable array and `Repeat` returns the live controller. Use the lifecycle methods to change queue membership.

### Methods

| Method | Result | Behavior |
| --- | --- | --- |
| [`InvokeDelayCallback()`](#invokedelaycallback-versus-executedelaycallback) | callback result | Cancels the queued delay, then invokes `Callback`. Throws if the delay is no longer running. |
| `ExecuteDelayCallback()` | callback result | Invokes `Callback` directly, even after completion/cancellation, without changing queue membership. Direct throws propagate to the caller. |
| `CancelDelay()` | `true` | Removes a running delay. Throws if it is not queued. |
| `DisposeDelay()` | `boolean` | Cancels a queued delay and returns `true`. Returns `false` once the delay has completed or been cancelled. |

### Delayed player action

Capture the player's index and engine user ID. When the delay fires, resolve the current player at that index and check that the user ID and connection still match.

```js
const { Delay } = require("listeners/tick");
const { LogInfo } = require("core/logger");
const { GetAllPlayers } = require("filters/players");
const { Player } = require("players/entity");

function WelcomePlayer(unPlayerIndex, nUserID, strMessage) {
	const CurrentPlayer = Player(unPlayerIndex);
	if ((CurrentPlayer === null) || (CurrentPlayer.UserID !== nUserID) || !CurrentPlayer.Connected) {
		return;
	}

	if (!CurrentPlayer.Say(strMessage)) {
		throw new Error(`Failed to greet player #${unPlayerIndex}.`);
	}
}

function CreateWelcomeDelay() {
	const vecCurrentPlayers = GetAllPlayers();
	if (vecCurrentPlayers.length === 0) {
		throw new Error("Welcome-delay example requires a connected player.");
	}

	const SelectedPlayer = vecCurrentPlayers[0];

	return new Delay(2, WelcomePlayer, [SelectedPlayer.Index, SelectedPlayer.UserID, "Welcome to the server."], true);
}

const WelcomeDelay = CreateWelcomeDelay();
try {
	LogInfo(`Welcome scheduled for ${WelcomeDelay.ExecutionTimeSeconds}.`);
} catch (Failure) {
	const vecFailures = [Failure];
	try {
		if (WelcomeDelay.Running && !WelcomeDelay.DisposeDelay()) {
			throw new Error("Welcome tick delay cleanup failed.");
		}
	} catch (CleanupFailure) {
		vecFailures.push(CleanupFailure);
	}

	if (vecFailures.length === 1) {
		throw vecFailures[0];
	}

	throw new AggregateError(vecFailures, "Welcome scheduling or cleanup failed.");
}

function UnloadPlugin() {
	if (WelcomeDelay.Running && !WelcomeDelay.DisposeDelay()) {
		throw new Error("Welcome tick delay cleanup failed.");
	}
}

module.exports = { Unload: UnloadPlugin };
```

The level-end handler cancels the queued greeting because `bCancelOnLevelEnd` is `true`. The plugin's unload hook also disposes pending work.

### Inspect and cancel pending work

Queue a round-restart diagnostic, read the remaining monotonic time, then dispose the delay if it is still running.

```js
const { LogInfo } = require("core/logger");
const { Delay } = require("listeners/tick");

const RunPendingRestartInspection = () => {
	function RestartRound() {
		LogInfo("Restarting the round.");
	}

	const PendingRestartDelay = new Delay(15, RestartRound, [], true);
	const vecFailures = [];

	try {
		LogInfo(`Restart in ${PendingRestartDelay.TimeRemainingSeconds.toFixed(2)} seconds.`);
	} catch (Failure) {
		vecFailures.push(Failure);
	}

	try {
		if (PendingRestartDelay.Running && !PendingRestartDelay.DisposeDelay()) {
			throw new Error("Pending restart cancellation failed.");
		}
	} catch (CleanupFailure) {
		vecFailures.push(CleanupFailure);
	}

	if (vecFailures.length === 1) {
		throw vecFailures[0];
	}

	if (vecFailures.length > 1) {
		throw new AggregateError(vecFailures, "Pending restart inspection or cleanup failed.");
	}
};

RunPendingRestartInspection();
```

### `InvokeDelayCallback()` versus `ExecuteDelayCallback()`

`InvokeDelayCallback()` removes the queued operation before invoking its callback. `ExecuteDelayCallback()` invokes the callback immediately and preserves the current queue state. Both return the callback result.

```js
const { Delay } = require("listeners/tick");
const { LogInfo } = require("core/logger");

const CompareDelayExecution = () => {
	let unExecutionCount = 0;

	function CountDelayExecution() {
		unExecutionCount += 1;

		return unExecutionCount;
	}

	function GetImmediateDelayResult() {
		return "executed-now";
	}

	const QueuedDelay = new Delay(10, CountDelayExecution);
	const vecFailures = [];
	let ImmediateDelay = null;

	try {
		const unDirectDelayExecutionResult = QueuedDelay.ExecuteDelayCallback();
		if ((unDirectDelayExecutionResult !== 1) || !QueuedDelay.Running) {
			throw new Error("ExecuteDelayCallback() did not preserve the queued operation.");
		}

		LogInfo(`Direct result ${unDirectDelayExecutionResult}; still queued: ${QueuedDelay.Running}.`);

		if (!QueuedDelay.CancelDelay()) {
			throw new Error("Queued delay cancellation failed.");
		}

		ImmediateDelay = new Delay(10, GetImmediateDelayResult);
		const strImmediateDelayExecutionResult = ImmediateDelay.InvokeDelayCallback();
		if ((strImmediateDelayExecutionResult !== "executed-now") || ImmediateDelay.Running) {
			throw new Error("InvokeDelayCallback() did not consume the queued operation.");
		}

		LogInfo(`${strImmediateDelayExecutionResult}; still queued: ${ImmediateDelay.Running}.`);
	} catch (Failure) {
		vecFailures.push(Failure);
	}

	for (const DelayInstance of [ImmediateDelay, QueuedDelay]) {
		if (DelayInstance !== null) {
			try {
				if (DelayInstance.Running && !DelayInstance.DisposeDelay()) {
					throw new Error("Tick delay comparison cleanup failed.");
				}
			} catch (CleanupFailure) {
				vecFailures.push(CleanupFailure);
			}
		}
	}

	if (vecFailures.length === 1) {
		throw vecFailures[0];
	}

	if (vecFailures.length > 1) {
		throw new AggregateError(vecFailures, "Tick delay comparison or cleanup failed.");
	}
};

CompareDelayExecution();
```

Executing a callback directly while its delay is queued leaves a second execution due at the original deadline. Cancel the delay if that second execution is unwanted.

## `DelayTicks`

### Construction

`new DelayTicks(unDelayTicks, Callback, vecCallbackArguments = [], bCancelOnLevelEnd = false)`

- `unDelayTicks` must be a non-negative safe integer.
- `Callback` must be a function.
- `vecCallbackArguments` must be an array. The same live array is retained.
- `bCancelOnLevelEnd` must be a boolean.

Construction queues the delay immediately. `DelayTicks(0, Callback)` targets the next managed tick. A positive value waits that many additional managed ticks. Construction throws `RangeError` if the target tick would exceed safe integer precision.

### Read-only getters

| Member | Type | Behavior |
| --- | --- | --- |
| `DelayTicks` | `number` | Original requested tick delay. |
| `CallbackArguments` | `Array` | Live positional arguments used on execution. |
| `CancelOnLevelEnd` | `boolean` | Whether the delay opts into level-end cancellation. |
| `Callback` | `Function` | Exact callback object. |
| `TicksRemaining` | `number` | Non-negative ticks until execution, or `0` when not queued. |
| `StartTick` | `number` | Scheduler tick at construction. |
| `ExecutionTick` | `number` | Target scheduler tick. |
| `RepeatTicks` | `RepeatTicks \| null` | Owning tick-based repeating task, or `null` for ordinary delays. |
| `Running` | `boolean` | Whether the delay remains queued. |

### Methods

| Method | Result | Behavior |
| --- | --- | --- |
| `InvokeDelayTicksCallback()` | callback result | Cancels the queued delay, then invokes `Callback`. Throws if the delay is no longer queued. |
| `ExecuteDelayTicksCallback()` | callback result | Invokes `Callback` directly without changing queue membership. |
| `CancelDelayTicks()` | `true` | Removes a queued delay. Throws if it is no longer queued. |
| `DisposeDelayTicks()` | `boolean` | Cancels a queued delay and returns `true`. Returns `false` once the delay has completed or been cancelled. |

```js
const { LogInfo } = require("core/logger");
const { DelayTicks } = require("listeners/tick");

const NextTickDelay = new DelayTicks(0, () => {
	LogInfo("This runs on the next managed tick.");
});

if (!NextTickDelay.Running) {
	throw new Error("The next-tick delay was not queued.");
}
```

## `GameThreadTask`

### Construction

`new GameThreadTask(Callback, GameThreadTaskOptions = {})`

`Callback` must be a function. `GameThreadTaskOptions` accepts a non-null, non-array object. Supply an own `Name` with a non-empty primitive string for an explicit name. Otherwise, when `Name` is absent or `undefined`, SourceJS retains a truthy `Callback.name` as supplied or uses `"GameThreadTask"`. Property access errors propagate.

`StartGameThreadTask()` queues the callback through `Promise.resolve().then(...)` in the same V8 isolate on the game thread. The task Promise adopts the callback's value or Promise. Synchronous JavaScript, filesystem access, and engine calls still run on the game thread.

Native request APIs use a separate native thread per request and still require `Options` and `Callback` inside a task. They are asynchronous by default. With `{ Blocking: true }`, the game thread waits for that request and runs its callback there. [CPR](cpr.md) | [Redis](redis.md) | [SOCI](soci.md) | [Socket](socket.md)

To join on native request completion, return a Promise settled by the request's callback. `JoinGameThreadTask()` returns the task Promise immediately.

### Read-only getters

| Member | Type | Behavior |
| --- | --- | --- |
| `Name` | Normally `string` | Explicit name or the retained callback-name value used in diagnostics. |
| `Identifier` | `number` | Per-instance start sequence, incremented on each accepted start. |
| `Running` | `boolean` | `true` from `StartGameThreadTask()` until the current promise settles. |

### Methods

| Method | Result | Behavior |
| --- | --- | --- |
| `StartGameThreadTask(...vecCallbackArguments)` | this `GameThreadTask` | Starts one task. Throws while another run is active. |
| `JoinGameThreadTask()` | `Promise` | Exact current task Promise, or an already-resolved Promise yielding `undefined` before the first start. |
| `IsGameThreadTaskAlive()` | `boolean` | Returns the current `Running` value. |

`JoinGameThreadTask()` rejects with the callback failure. The scheduler reports it through `EXCEPTION_HOOKS.PrintException()` with `Source: "game-thread"` and the task's `Name` in `ThreadName`. If reporting also fails, the rejection is an `AggregateError` containing the callback failure followed by the reporting failure.

### Promise-backed task lifecycle

Capture the index and user ID before starting the task. This lookup suspends once, then resolves the current player at that index and checks the user ID before reading the name.

```js
const { GameThreadTask } = require("listeners/tick");
const { GetAllPlayers } = require("filters/players");
const { LogInfo, LogWarning } = require("core/logger");
const { Player } = require("players/entity");

const RunPlayerLookupTask = () => {
	async function LookupPlayer(unPlayerIndex, nUserID) {
		await Promise.resolve();

		const CurrentPlayer = Player(unPlayerIndex);
		if ((CurrentPlayer === null) || (CurrentPlayer.UserID !== nUserID)) {
			throw new Error(`Player #${unPlayerIndex} changed during lookup.`);
		}

		return CurrentPlayer.Name;
	}

	const vecCurrentPlayers = GetAllPlayers();
	if (vecCurrentPlayers.length === 0) {
		throw new Error("GameThreadTask player lookup requires a connected player.");
	}

	const SelectedPlayer = vecCurrentPlayers[0];
	const PlayerLookupGameThreadTask = new GameThreadTask(LookupPlayer, { Name: "player-lookup" });

	function HandlePlayerLookupResolved(strPlayerName) {
		LogInfo(`Resolved ${strPlayerName} in task #${PlayerLookupGameThreadTask.Identifier}.`);
	}

	function HandlePlayerLookupRejected(ErrorValue) {
		try {
			LogWarning(`Player lookup failed: ${String(ErrorValue)}`);
		} catch (ReportingFailure) {
			throw new AggregateError([ErrorValue, ReportingFailure], "Player lookup and reporting failed.");
		}
	}

	if (PlayerLookupGameThreadTask.StartGameThreadTask(SelectedPlayer.Index, SelectedPlayer.UserID) !== PlayerLookupGameThreadTask) {
		throw new Error("StartGameThreadTask() did not return the controller.");
	}

	return PlayerLookupGameThreadTask.JoinGameThreadTask().then(HandlePlayerLookupResolved).catch(HandlePlayerLookupRejected);
};

module.exports = { RunPlayerLookupTask };
```

Await the exported `RunPlayerLookupTask()` helper from an async caller. Its chain reports lookup or success-logging failures through `LogWarning`. If warning also throws, the caller receives both failures in `AggregateError`. A Promise obtained for one run continues to represent that run after a later start.

## `Repeat`

### Construction

`new Repeat(Callback, vecCallbackArguments = [], bCancelOnLevelEnd = false)`

Construction creates a stopped time-based repeating task. Pass a function, an argument array retained by reference, and a boolean level-end policy. Call `StartRepeat()` to schedule loops on managed ticks.

### Stored-state getters

| Member | Type | Behavior |
| --- | --- | --- |
| `Callback` | `Function` | Exact loop callback. |
| `CallbackArguments` | `Array` | Live positional callback arguments. |
| `CancelOnLevelEnd` | `boolean` | Stops both running and paused repeating tick tasks at level end. |
| `StoredIntervalSeconds` | `number` | Stored interval used by `IntervalSeconds`. |
| `StoredOriginalLoopCount` | `number` | Original finite loop limit or `Infinity`. |
| `InitialLoopCount` | `number` | Snapshot of the latest initial finite loop limit or `Infinity`; it currently mirrors `StoredOriginalLoopCount`. |
| `ElapsedLoopCount` | `number` | Number of counted loop advances. Each advance increments the count before calling the loop callback. |
| `StoredLoopCountAdjustment` | `number` | Net result of `ExtendRepeat()` and `ReduceRepeat()`. |
| `StoredRepeatStatus` | `RepeatStatus` value | Backing status used by `RepeatStatus`. |
| `CurrentDelay` | `Delay \| null` | Current scheduler delay while running. |
| `PausedDelaySeconds` | `number` | Remaining delay captured by `PauseRepeat()`. |
| `OriginalStartTimeSeconds` | `number` | Most recent wall-clock start in seconds, or `0` before start. |

These read-only getters expose scheduler state. `CallbackArguments` returns the live array, `CurrentDelay` returns the live controller, and primitive results are snapshots. Use the repeat lifecycle methods to control scheduling.

### Getters

| Getter | Meaning |
| --- | --- |
| `IntervalSeconds` | Current interval in seconds. |
| `AdjustedLoopCount` | Net loop adjustment. |
| `LoopsRemaining` | `TotalLoopCount - LoopsElapsed`, or `Infinity`. |
| `LoopsElapsed` | Counted loop advances. The optional start callback leaves this count at zero. |
| `TotalLoopCount` | Original plus adjusted loops, or `Infinity`. |
| `OriginalLoopCount` | Loop limit passed to the most recent `StartRepeat()`. |
| `TotalTimeRemainingSeconds` | Estimate computed as `(LoopsRemaining - 1) * IntervalSeconds + CurrentDelayTimeRemainingSeconds`, clamped to zero, or `Infinity`. During a pause the current-delay component is zero. |
| `TotalTimeElapsedSeconds` | Non-negative monotonic seconds since the most recent `StartRepeat()`, or `0` before start. This continues while paused or stopped, including when the captured calendar start is zero. |
| `TotalTimeSeconds` | `TotalLoopCount * IntervalSeconds`, or `Infinity`. |
| `CurrentDelayTimeRemainingSeconds` | Remaining time on `CurrentDelay`, or `0` when paused/stopped. |
| `CurrentDelayTimeElapsedSeconds` | Elapsed time on `CurrentDelay`, or `0` when paused/stopped. |
| `RepeatStatus` | Current `RepeatStatus` value. |

### Lifecycle methods

| Method | Result | Behavior |
| --- | --- | --- |
| `StartRepeat(flIntervalSeconds, unLoopCountLimit = Infinity, bExecuteCallbackOnStart = false)` | `boolean` | Resets the controller and schedules a time-based repeat. Returns `false` if already running. A zero limit enters `STOPPED` and removes the controller from the active-task registry. |
| `StopRepeat()` | `boolean` | Stops running or paused work. Returns `false` if already stopped. |
| `RestartRepeat()` | `boolean` | Stops and starts with the current interval and total loop count. Throws after stopping if an earlier reduction left a negative total. |
| `PauseRepeat()` | `boolean` | Captures the remaining delay and enters `PAUSED`. Returns `false` unless running. |
| `ResumeRepeat()` | `boolean` | Queues the captured remaining delay. Returns `false` unless paused. |
| `ExtendRepeat(unLoopCountAdjustment)` | `boolean` | Requires a positive safe-integer adjustment (`TypeError` otherwise). After validation, returns `false` for an infinite task; otherwise adds loops. Throws `RangeError` without mutation if the accumulated adjustment or resulting total would lose integer precision. |
| `ReduceRepeat(unLoopCountAdjustment)` | `boolean` | Requires a positive safe-integer adjustment (`TypeError` otherwise). After validation, returns `false` for an infinite task. A finite task subtracts loops and stops when none remain. An accumulated adjustment or resulting total outside safe-integer precision throws `RangeError` before updating the state. An overshoot can leave a negative total or remaining count. |
| `DisposeRepeat()` | `boolean` | Delegates to `StopRepeat()`. |

When not already running, `StartRepeat()` requires a finite non-negative interval, a non-negative safe-integer loop limit or `Infinity`, and a strict boolean start flag. It returns `false` before validating new arguments when already running. A rejected scheduler bridge leaves prior stopped/paused state unchanged, so a valid retry or resume remains possible.

Setting `bExecuteCallbackOnStart` to `true` invokes the callback immediately in addition to the requested scheduled loops, even with a zero limit. It leaves `LoopsElapsed` at zero and the loop budget intact. An immediate callback throw propagates after scheduling has taken effect.

### Advanced methods

| Method | Result | Behavior |
| --- | --- | --- |
| `CreateRepeatDelay(flDelaySeconds)` | `Delay` | Creates and queues a separate delay whose callback invokes `ExecuteRepeat()`. The caller owns cleanup of that extra delay. |
| `InvokeRepeatCallback()` | callback result | Invokes the callback directly, preserving counters and scheduling. |
| `ExecuteRepeat()` | callback result | Increments the loop count, schedules the next delay or stops, then invokes the callback. If scheduling fails, stops tracked work and throws before callback invocation. The consumed loop remains counted. |

These operations bypass ordinary lifecycle guards. The read-only `CurrentDelay` is the delay managed by the controller. Stopping the parent or cancelling on level end only disposes that tracked delay. Retain the handles of extra manually created delays and dispose pending ones before a level transition.

### Finite countdown

```js
const { Repeat, RepeatStatus } = require("listeners/tick");
const { LogInfo } = require("core/logger");

const CountdownState = { Value: 3 };

function UpdateCountdown(State) {
	LogInfo(`Round starts in ${State.Value}.`);
	State.Value -= 1;
}

const CountdownRepeat = new Repeat(UpdateCountdown, [CountdownState], true);
try {
	if (!CountdownRepeat.StartRepeat(1, 3, true)) {
		throw new Error("Countdown start failed.");
	}
} catch (Failure) {
	const vecFailures = [Failure];
	try {
		if ((CountdownRepeat.RepeatStatus !== RepeatStatus.STOPPED) && !CountdownRepeat.DisposeRepeat()) {
			throw new Error("Countdown cleanup failed.");
		}
	} catch (CleanupFailure) {
		vecFailures.push(CleanupFailure);
	}

	if (vecFailures.length === 1) {
		throw vecFailures[0];
	}

	throw new AggregateError(vecFailures, "Countdown start or cleanup failed.");
}

function UnloadPlugin() {
	if ((CountdownRepeat.RepeatStatus !== RepeatStatus.STOPPED) && !CountdownRepeat.DisposeRepeat()) {
		throw new Error("Countdown cleanup failed.");
	}
}

module.exports = { Unload: UnloadPlugin };
```

The start callback logs `3` immediately. The three scheduled callbacks log `2`, `1`, and `0` and advance `CountdownRepeat.LoopsElapsed` to `3`. Level-end cancellation and the unload hook stop pending work.

### Pause, resume, and restart

```js
const { Repeat, RepeatStatus } = require("listeners/tick");
const { LogInfo } = require("core/logger");

function LogHeartbeat() {
	LogInfo("Heartbeat");
}

const HeartbeatRepeat = new Repeat(LogHeartbeat, [], true);
const vecHeartbeatFailures = [];

try {
	if (!HeartbeatRepeat.StartRepeat(5, 4)) {
		throw new Error("Heartbeat start failed.");
	}

	if (!HeartbeatRepeat.PauseRepeat() || (HeartbeatRepeat.RepeatStatus !== RepeatStatus.PAUSED)) {
		throw new Error("Heartbeat pause failed.");
	}

	LogInfo(`Paused with ${HeartbeatRepeat.PausedDelaySeconds} seconds remaining.`);

	if (!HeartbeatRepeat.ResumeRepeat() || (HeartbeatRepeat.RepeatStatus !== RepeatStatus.RUNNING)) {
		throw new Error("Heartbeat resume failed.");
	}

	if (!HeartbeatRepeat.StopRepeat() || !HeartbeatRepeat.RestartRepeat()) {
		throw new Error("Heartbeat restart lifecycle failed.");
	}
} catch (Failure) {
	vecHeartbeatFailures.push(Failure);
}

try {
	if ((HeartbeatRepeat.RepeatStatus !== RepeatStatus.STOPPED) && !HeartbeatRepeat.DisposeRepeat()) {
		throw new Error("Heartbeat cleanup failed.");
	}
} catch (CleanupFailure) {
	vecHeartbeatFailures.push(CleanupFailure);
}

if (vecHeartbeatFailures.length === 1) {
	throw vecHeartbeatFailures[0];
}

if (vecHeartbeatFailures.length > 1) {
	throw new AggregateError(vecHeartbeatFailures, "Heartbeat lifecycle or cleanup failed.");
}
```

`RestartRepeat()` uses the current `TotalLoopCount` as the new original limit, including previous extensions and reductions. If a reduction left a negative total, restart throws during limit validation after stopping the prior task. To schedule more work in that case, call `StartRepeat()` with a valid limit.

### Adjust a running loop budget

Start with two scheduled loops, add two, then remove one. Before the first callback runs, the resulting budget is three remaining loops. Read the monotonic time estimate before stopping the task.

```js
const { LogInfo } = require("core/logger");
const { Repeat, RepeatStatus } = require("listeners/tick");

function PollActiveVote() {
	LogInfo("Polling the active vote.");
}

const VotePollRepeat = new Repeat(PollActiveVote, [], true);
const vecVotePollFailures = [];

try {
	if (!VotePollRepeat.StartRepeat(2, 2) || !VotePollRepeat.ExtendRepeat(2) || !VotePollRepeat.ReduceRepeat(1)) {
		throw new Error("Vote-poll loop adjustment failed.");
	}

	LogInfo(`${VotePollRepeat.LoopsRemaining}/${VotePollRepeat.TotalLoopCount} polls remain.`);
	LogInfo(`${VotePollRepeat.TotalTimeRemainingSeconds.toFixed(2)} seconds remain.`);
} catch (Failure) {
	vecVotePollFailures.push(Failure);
}

try {
	if ((VotePollRepeat.RepeatStatus !== RepeatStatus.STOPPED) && !VotePollRepeat.StopRepeat()) {
		throw new Error("Vote-poll stop failed.");
	}
} catch (CleanupFailure) {
	vecVotePollFailures.push(CleanupFailure);
}

if (vecVotePollFailures.length === 1) {
	throw vecVotePollFailures[0];
}

if (vecVotePollFailures.length > 1) {
	throw new AggregateError(vecVotePollFailures, "Vote-poll adjustment or cleanup failed.");
}
```

### Controlled advanced execution

Use an isolated test context for this example. The manually emitted tick can dispatch other listeners and scheduled work.

```js
const { EmitTickEvent, Repeat, RepeatStatus } = require("listeners/tick");
const { LogInfo } = require("core/logger");

let unCallbackCount = 0;

function CountControlledRepeatExecution() {
	unCallbackCount += 1;

	return unCallbackCount;
}

const ControlledRepeat = new Repeat(CountControlledRepeatExecution);
const vecControlledFailures = [];
let ManualDelay = null;

try {
	if (!ControlledRepeat.StartRepeat(10, 2)) {
		throw new Error("Controlled repeating tick task start failed.");
	}

	const unDirectRepeatCallbackResult = ControlledRepeat.InvokeRepeatCallback();
	if ((unDirectRepeatCallbackResult !== 1) || (unCallbackCount !== 1) || (ControlledRepeat.LoopsElapsed !== 0)) {
		throw new Error("Direct repeating tick task callback changed scheduler counters.");
	}

	if (ControlledRepeat.CurrentDelay === null) {
		throw new Error("Controlled repeating tick task did not create its initial delay.");
	}

	if (!ControlledRepeat.CurrentDelay.CancelDelay()) {
		throw new Error("Controlled repeating tick task delay cancellation failed.");
	}

	ManualDelay = ControlledRepeat.CreateRepeatDelay(0);
	EmitTickEvent("manual-scheduler-tick");

	if ((unCallbackCount !== 2) || (ControlledRepeat.LoopsElapsed !== 1)) {
		throw new Error("Manual scheduler tick did not execute one loop.");
	}

	LogInfo(`Callbacks: ${unCallbackCount}; loops: ${ControlledRepeat.LoopsElapsed}.`);
} catch (Failure) {
	vecControlledFailures.push(Failure);
}

try {
	if ((ManualDelay !== null) && ManualDelay.Running && !ManualDelay.DisposeDelay()) {
		throw new Error("Manual tick delay cleanup failed.");
	}
} catch (CleanupFailure) {
	vecControlledFailures.push(CleanupFailure);
}

try {
	if ((ControlledRepeat.RepeatStatus !== RepeatStatus.STOPPED) && !ControlledRepeat.DisposeRepeat()) {
		throw new Error("Controlled repeating tick task cleanup failed.");
	}
} catch (CleanupFailure) {
	vecControlledFailures.push(CleanupFailure);
}

if (vecControlledFailures.length === 1) {
	throw vecControlledFailures[0];
}

if (vecControlledFailures.length > 1) {
	throw new AggregateError(vecControlledFailures, "Controlled tick execution or cleanup failed.");
}
```

`InvokeRepeatCallback()` increments the sample's callback counter and leaves the scheduler's loop count at zero. The extra zero-second delay invokes `ExecuteRepeat()` on the manually emitted tick, advancing the loop count to one.

## `RepeatTicks`

### Construction

`new RepeatTicks(Callback, vecCallbackArguments = [], bCancelOnLevelEnd = false)`

Construction creates a stopped tick-based repeating task. Pass a function, an argument array retained by reference, and a boolean level-end policy. Call `StartRepeatTicks()` to schedule loops.

### Getters and lifecycle

`RepeatTicks` uses the same loop counters and status values as `Repeat`, with timing in managed dispatches. [Repeat](#repeat)

| Member | Type | Behavior |
| --- | --- | --- |
| `IntervalTicks` | `number` | Current non-negative tick interval. |
| `StoredIntervalTicks` | `number` | Stored interval used by `IntervalTicks`. |
| `PausedDelayTicks` | `number` | Remaining delay captured by `PauseRepeatTicks()`. |
| `CurrentDelayTicks` | `DelayTicks \| null` | Current queued tick delay. |
| `CurrentDelayTicksRemaining` | `number` | Remaining ticks on `CurrentDelayTicks`, or `0`. |
| `OriginalStartTick` | `number` | Scheduler tick at the most recent start. Defaults to `0`. |
| `TotalTicksRemaining` | `number` | Estimate computed as `(LoopsRemaining - 1) * IntervalTicks + CurrentDelayTicksRemaining`, clamped to zero, or `Infinity`. |
| `TotalTicksElapsed` | `number` | Current scheduler tick minus `OriginalStartTick`, clamped to zero. |
| `TotalTicks` | `number` | `TotalLoopCount * IntervalTicks`, or `Infinity`. |
| `RepeatStatus` | `RepeatStatus` value | Current stopped/running/paused state. |

The class also exposes `Callback`, `CallbackArguments`, `CancelOnLevelEnd`, `StoredOriginalLoopCount`, `InitialLoopCount`, `ElapsedLoopCount`, `StoredLoopCountAdjustment`, `StoredRepeatStatus`, `AdjustedLoopCount`, `LoopsRemaining`, `LoopsElapsed`, `TotalLoopCount`, and `OriginalLoopCount` with the same meanings as `Repeat`.

| Method | Result | Behavior |
| --- | --- | --- |
| `StartRepeatTicks(unIntervalTicks, unLoopCountLimit = Infinity, bExecuteCallbackOnStart = false)` | `boolean` | Requires a non-negative safe-integer interval and schedules tick-based loops. Returns `false` if already running. A zero limit leaves the controller stopped after resetting its state. |
| `StopRepeatTicks()` | `boolean` | Stops running or paused work. Returns `false` if already stopped. |
| `RestartRepeatTicks()` | `boolean` | Restarts with the current interval and total loop count. A negative total throws after stopping. |
| `PauseRepeatTicks()` | `boolean` | Stores remaining ticks and enters `PAUSED`. Returns `false` unless running. |
| `ResumeRepeatTicks()` | `boolean` | Uses the stored remaining ticks to construct a new `DelayTicks`, which applies the usual additional dispatch. Returns `false` unless paused. |
| `ExtendRepeatTicks(unLoopCountAdjustment)` | `boolean` | Adds a positive safe-integer loop adjustment. Returns `false` for an infinite task after argument validation. |
| `ReduceRepeatTicks(unLoopCountAdjustment)` | `boolean` | Subtracts a positive safe-integer loop adjustment. Returns `false` for an infinite task after argument validation and stops a finite task when no loops remain. |
| `DisposeRepeatTicks()` | `boolean` | Delegates to `StopRepeatTicks()`. |
| `CreateRepeatTicksDelay(unDelayTicks)` | `DelayTicks` | Creates an extra tick delay. The caller owns cleanup of that extra delay. |
| `InvokeRepeatTicksCallback()` | callback result | Invokes the callback without changing counters or scheduling. |
| `ExecuteRepeatTicks()` | callback result | Advances the loop, schedules the next tick delay or stops, then invokes the callback. A scheduling failure leaves the loop counted and stops tracked work before throwing. |

Loop-limit validation, adjustment overflow, and optional start callbacks follow the same contract as the time-based controller. [Repeat lifecycle methods](#lifecycle-methods)

```js
const { RepeatTicks, RepeatStatus } = require("listeners/tick");

let unPulseCount = 0;
const Pulse = new RepeatTicks(() => {
	++unPulseCount;
});

if (!Pulse.StartRepeatTicks(1, 3)) {
	throw new Error("Could not start the tick repeat.");
}

if (Pulse.RepeatStatus !== RepeatStatus.RUNNING) {
	throw new Error("The tick repeat did not enter the running state.");
}
```

`StartRepeatTicks(0)` schedules one loop per managed tick, starting on the next dispatch. An optional immediate callback runs during the start call. All callbacks run synchronously on the game thread.

## Level changes and cleanup

`CancelScheduledTickTasksOnLevelEnd()` applies the internal `LevelEnd` policy immediately. It cancels ordinary time- and tick-based delays with `CancelOnLevelEnd` enabled, and stops opted-in repeats whether running or paused.

```js
const { CancelScheduledTickTasksOnLevelEnd, Repeat, RepeatStatus, Delay } = require("listeners/tick");
const { LogInfo } = require("core/logger");

function LogPersistentDelay() {
	LogInfo("Persistent tick delay fired.");
}

function LogMapDelay() {
	LogInfo("Map tick delay fired.");
}

function LogMapRepeat() {
	LogInfo("Map repeating tick task fired.");
}

const PersistentDelay = new Delay(30, LogPersistentDelay);
const vecLevelCleanupFailures = [];
let MapDelay = null;
let PausedMapRepeat = null;

try {
	MapDelay = new Delay(30, LogMapDelay, [], true);
	PausedMapRepeat = new Repeat(LogMapRepeat, [], true);
	if (!PausedMapRepeat.StartRepeat(10) || !PausedMapRepeat.PauseRepeat()) {
		throw new Error("Map repeating tick task setup failed.");
	}

	CancelScheduledTickTasksOnLevelEnd();

	if (!PersistentDelay.Running || MapDelay.Running || (PausedMapRepeat.RepeatStatus !== RepeatStatus.STOPPED)) {
		throw new Error("Map-scoped scheduler cleanup failed.");
	}
} catch (Failure) {
	vecLevelCleanupFailures.push(Failure);
}

try {
	if ((PausedMapRepeat !== null) && (PausedMapRepeat.RepeatStatus !== RepeatStatus.STOPPED) && !PausedMapRepeat.DisposeRepeat()) {
		throw new Error("Map repeating tick task cleanup failed.");
	}
} catch (CleanupFailure) {
	vecLevelCleanupFailures.push(CleanupFailure);
}

for (const DelayInstance of [MapDelay, PersistentDelay]) {
	try {
		if ((DelayInstance !== null) && DelayInstance.Running && !DelayInstance.DisposeDelay()) {
			throw new Error("Level example tick delay cleanup failed.");
		}
	} catch (CleanupFailure) {
		vecLevelCleanupFailures.push(CleanupFailure);
	}
}

if (vecLevelCleanupFailures.length === 1) {
	throw vecLevelCleanupFailures[0];
}

if (vecLevelCleanupFailures.length > 1) {
	throw new AggregateError(vecLevelCleanupFailures, "Level cancellation or cleanup failed.");
}
```

Call `DisposeDelay()` or `StopRepeat()` for a plugin feature's own work. Use `DisposeTickListeners()` for scheduler teardown after all work in that scheduler has been stopped.

```js
const { DisposeTickListeners, Delay } = require("listeners/tick");
const { LogInfo } = require("core/logger");

function LogOwnedWork() {
	LogInfo("Owned work fired.");
}

const OwnedDelay = new Delay(60, LogOwnedWork, [], true);
if (!OwnedDelay.DisposeDelay()) {
	throw new Error("Owned tick delay cleanup failed; scheduler remains attached.");
}

if (!DisposeTickListeners()) {
	throw new Error("Owned scheduler teardown failed after delay cleanup.");
}
```

`DisposeTickListeners()` detaches the bridges and leaves the queue intact. Queued work becomes dormant until new scheduling registers the bridges again. During ordinary feature cleanup, dispose the feature's resources and leave the context's shared scheduler attached.

Each bridge has its own registration state. Successful removal clears that state. If unregistration returns `false`, the scheduler marks that bridge detached and throws. A later call can then release the remaining bridge.

## Errors and common mistakes

- Automatic dispatch requires a simulating frame. Use monotonic remaining and elapsed getters to measure durations and `DelayTicks(0, Callback)` to target the next managed dispatch.
- `GameThreadTask` runs on the game thread. Return a Promise that the request callback settles when joining on native request completion.
- For delayed player work, capture the index and `UserID`. Re-resolve the player and verify identity at execution time.
- Use `DisposeDelay()` for cleanup that may run after completion or cancellation. `CancelDelay()` throws once the delay has left the queue.
- Before manually calling `ExecuteRepeat()` to advance a loop, account for the ordinary delay already queued. Retain the handles of manually created delays so you can dispose them.
- Supply callback arguments as an array. Pass the original registered function to `UnregisterTickListener()`.
- Control scheduling through lifecycle methods and dispose queued work before detaching the scheduler bridges.

## Related modules

- Managed VSP lifecycle listeners include `RegisterTickListener` and `RegisterLevelEndListener`. [Listeners API](listeners.md)
- Scheduler and task exceptions go to the exception hooks. [Exception hooks](memory-hooks-exceptions.md)
