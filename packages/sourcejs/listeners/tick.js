"use strict";

const { GetModule } = require("internal/runtime");
const { RegisterListener, UnregisterListener } = require("listeners");
const { EXCEPTION_HOOKS } = require("memory/hooks/exceptions");

const g_TickRuntime = GetModule("listeners/tick");

const g_unMillisecondsPerSecond = 1000;
const g_RepeatStatus = Object.freeze({ STOPPED: 1, RUNNING: 2, PAUSED: 3 });

const g_vecScheduledDelays = [];
const g_mapDelayStates = new WeakMap();
const g_vecScheduledDelayTicks = [];
const g_mapDelayTicksStates = new WeakMap();
const g_setActiveRepeats = new Set();
let g_unFirstScheduledDelay = 0;
let g_unFirstScheduledDelayTick = 0;
let g_unCurrentTick = 0;
let g_bTickBridgeRegistered = false;
let g_bLevelEndBridgeRegistered = false;

function GetCurrentTimeSeconds() {
	// Public start/deadline getters expose wall-clock seconds; preserve their documented clock domain.
	return Date.now() / g_unMillisecondsPerSecond;
}

function GetMonotonicTimeSeconds() {
	const flTimeSeconds = g_TickRuntime.GetMonotonicTimeSeconds();
	if ((typeof flTimeSeconds !== "number") || !Number.isFinite(flTimeSeconds)) {
		throw new TypeError("Native tick monotonic time must be a finite number.");
	}

	return flTimeSeconds;
}

function GetDelayState(DelayValue) {
	return g_mapDelayStates.get(DelayValue);
}

function HasActiveTickBasedRepeats() {
	for (const ActiveRepeat of g_setActiveRepeats) {
		if (typeof ActiveRepeat.StopRepeatTicks === "function") {
			return true;
		}
	}

	return false;
}

function AdvanceCurrentTick() {
	if (g_unCurrentTick >= Number.MAX_SAFE_INTEGER) {
		if (g_vecScheduledDelayTicks.length || HasActiveTickBasedRepeats()) {
			throw new RangeError("Tick scheduler counter reached safe integer precision while tick-based work is active.");
		}

		// No tick-based state retains this epoch, so restarting the counter is lossless.
		g_unCurrentTick = 0;
	}

	++g_unCurrentTick;
}

function RequireDelaySeconds(flDelaySeconds, strValueName) {
	if ((typeof flDelaySeconds !== "number") || !Number.isFinite(flDelaySeconds) || (flDelaySeconds < 0)) {
		throw new TypeError(`${strValueName} must be a non-negative finite number.`);
	}

	return flDelaySeconds;
}

function RequireDelayTicks(unDelayTicks, strValueName) {
	if (!Number.isSafeInteger(unDelayTicks) || (unDelayTicks < 0)) {
		throw new TypeError(`${strValueName} must be a non-negative safe integer.`);
	}

	return unDelayTicks;
}

function RequireCallbackArguments(vecCallbackArguments) {
	if (!Array.isArray(vecCallbackArguments)) {
		throw new TypeError("vecCallbackArguments must be an array.");
	}

	return vecCallbackArguments;
}

function RequireCancelOnLevelEnd(bCancelOnLevelEnd) {
	if (typeof bCancelOnLevelEnd !== "boolean") {
		throw new TypeError("bCancelOnLevelEnd must be a boolean.");
	}

	return bCancelOnLevelEnd;
}

function FindScheduledDelayInsertionIndex(flDeadlineSeconds) {
	let unFirstIndex = g_unFirstScheduledDelay;
	let unEndIndex = g_vecScheduledDelays.length;

	while (unFirstIndex < unEndIndex) {
		const unMiddleIndex = unFirstIndex + Math.floor((unEndIndex - unFirstIndex) / 2);
		// Insert after equal deadlines so callbacks retain their registration order.
		if (g_vecScheduledDelays[unMiddleIndex].MonotonicExecutionTimeSeconds <= flDeadlineSeconds) {
			unFirstIndex = unMiddleIndex + 1;
		} else {
			unEndIndex = unMiddleIndex;
		}
	}

	return unFirstIndex;
}

function ReclaimConsumedDelays() {
	const unPendingCount = g_vecScheduledDelays.length - g_unFirstScheduledDelay;
	if (!g_unFirstScheduledDelay || (g_unFirstScheduledDelay < unPendingCount)) {
		return;
	}

	if (unPendingCount) {
		g_vecScheduledDelays.copyWithin(0, g_unFirstScheduledDelay);
	}

	g_vecScheduledDelays.length = unPendingCount;
	g_unFirstScheduledDelay = 0;
}

function RemoveScheduledDelay(DelayState) {
	const nDelayIndex = g_vecScheduledDelays.indexOf(DelayState, g_unFirstScheduledDelay);
	if (nDelayIndex < 0) {
		throw new Error("Delay is not running.");
	}

	g_vecScheduledDelays.splice(nDelayIndex, 1);
	ReclaimConsumedDelays();
}

function ExecuteScheduledDelays() {
	AdvanceCurrentTick();

	if (g_vecScheduledDelays.length) {
		const flCurrentTimeSeconds = GetMonotonicTimeSeconds();

		while (g_unFirstScheduledDelay < g_vecScheduledDelays.length) {
			const DelayState = g_vecScheduledDelays[g_unFirstScheduledDelay];
			if (DelayState.MonotonicExecutionTimeSeconds > flCurrentTimeSeconds) {
				break;
			}

			// Remove before invoking user code; callbacks may cancel, add or dispatch more delays.
			g_vecScheduledDelays[g_unFirstScheduledDelay] = null;
			++g_unFirstScheduledDelay;
			ReclaimConsumedDelays();
			DelayState.Running = false;

			try {
				DelayState.Delay.ExecuteDelayCallback();
			} catch (ErrorValue) {
				EXCEPTION_HOOKS.PrintException(ErrorValue, { Source: "delay" });
			}
		}
	}

	ExecuteScheduledDelayTicks();
}

function CancelScheduledRepeatsOnLevelEnd() {
	const vecFailures = [];
	for (const ActiveRepeat of g_setActiveRepeats) {
		try {
			if (!ActiveRepeat.CancelOnLevelEnd) {
				continue;
			}

			if (typeof ActiveRepeat.StopRepeat === "function") {
				ActiveRepeat.StopRepeat();
			} else {
				ActiveRepeat.StopRepeatTicks();
			}
		} catch (Failure) {
			vecFailures.push(Failure);
		}
	}

	for (let nDelayIndex = g_vecScheduledDelays.length - g_unFirstScheduledDelay - 1; nDelayIndex >= 0; --nDelayIndex) {
		try {
			// An overridden cancellation method can already have removed other pending delays.
			const ScheduledDelay = g_vecScheduledDelays[g_unFirstScheduledDelay + nDelayIndex]?.Delay;
			if (ScheduledDelay?.CancelOnLevelEnd && (ScheduledDelay.Repeat === null)) {
				ScheduledDelay.CancelDelay();
			}
		} catch (Failure) {
			vecFailures.push(Failure);
		}
	}

	for (let nDelayIndex = g_vecScheduledDelayTicks.length - g_unFirstScheduledDelayTick - 1; nDelayIndex >= 0; --nDelayIndex) {
		try {
			const ScheduledDelayTicks = g_vecScheduledDelayTicks[g_unFirstScheduledDelayTick + nDelayIndex]?.DelayTicks;
			if (ScheduledDelayTicks?.CancelOnLevelEnd && (ScheduledDelayTicks.RepeatTicks === null)) {
				ScheduledDelayTicks.CancelDelayTicks();
			}
		} catch (Failure) {
			vecFailures.push(Failure);
		}
	}

	if (vecFailures.length === 1) {
		throw vecFailures[0];
	}

	if (vecFailures.length > 1) {
		throw new AggregateError(vecFailures, "Level-end scheduler cleanup failed.");
	}
}

function EnsureTickListenersRegistered() {
	if (g_bTickBridgeRegistered && g_bLevelEndBridgeRegistered) {
		return;
	}

	if (!g_bTickBridgeRegistered) {
		if (!RegisterListener("Tick", ExecuteScheduledDelays)) {
			throw new Error("Tick scheduler bridge registration was rejected.");
		}

		g_bTickBridgeRegistered = true;
	}

	try {
		if (!g_bLevelEndBridgeRegistered) {
			if (!RegisterListener("LevelEnd", CancelScheduledRepeatsOnLevelEnd)) {
				throw new Error("LevelEnd scheduler bridge registration was rejected.");
			}

			g_bLevelEndBridgeRegistered = true;
		}
	} catch (RegistrationError) {
		try {
			// An already removed Tick bridge needs no additional rollback.
			UnregisterListener("Tick", ExecuteScheduledDelays);
			g_bTickBridgeRegistered = false;
		} catch (CleanupError) {
			throw new AggregateError([RegistrationError, CleanupError], "Tick scheduler registration and rollback failed.");
		}

		throw RegistrationError;
	}
}

function ScheduleDelay(DelayState) {
	EnsureTickListenersRegistered();
	DelayState.Running = true;

	const unPendingEndIndex = g_vecScheduledDelays.length;
	if (!unPendingEndIndex || (g_vecScheduledDelays[unPendingEndIndex - 1].MonotonicExecutionTimeSeconds <= DelayState.MonotonicExecutionTimeSeconds)) {
		g_vecScheduledDelays.push(DelayState);
		return;
	}

	const unDelayIndex = FindScheduledDelayInsertionIndex(DelayState.MonotonicExecutionTimeSeconds);
	g_vecScheduledDelays.splice(unDelayIndex, 0, DelayState);
}

function GetDelayTicksState(DelayTicksValue) {
	return g_mapDelayTicksStates.get(DelayTicksValue);
}

function FindScheduledDelayTicksInsertionIndex(unExecutionTick) {
	let unFirstIndex = g_unFirstScheduledDelayTick;
	let unEndIndex = g_vecScheduledDelayTicks.length;

	while (unFirstIndex < unEndIndex) {
		const unMiddleIndex = unFirstIndex + Math.floor((unEndIndex - unFirstIndex) / 2);
		// Insert after equal ticks so callbacks retain their registration order.
		if (g_vecScheduledDelayTicks[unMiddleIndex].ExecutionTick <= unExecutionTick) {
			unFirstIndex = unMiddleIndex + 1;
		} else {
			unEndIndex = unMiddleIndex;
		}
	}

	return unFirstIndex;
}

function ReclaimConsumedDelayTicks() {
	const unPendingCount = g_vecScheduledDelayTicks.length - g_unFirstScheduledDelayTick;
	if (!g_unFirstScheduledDelayTick || (g_unFirstScheduledDelayTick < unPendingCount)) {
		return;
	}

	if (unPendingCount) {
		g_vecScheduledDelayTicks.copyWithin(0, g_unFirstScheduledDelayTick);
	}

	g_vecScheduledDelayTicks.length = unPendingCount;
	g_unFirstScheduledDelayTick = 0;
}

function RemoveScheduledDelayTicks(DelayState) {
	const nDelayIndex = g_vecScheduledDelayTicks.indexOf(DelayState, g_unFirstScheduledDelayTick);
	if (nDelayIndex < 0) {
		throw new Error("DelayTicks is not running.");
	}

	g_vecScheduledDelayTicks.splice(nDelayIndex, 1);
	ReclaimConsumedDelayTicks();
}

function ExecuteScheduledDelayTicks() {
	while (g_unFirstScheduledDelayTick < g_vecScheduledDelayTicks.length) {
		const DelayState = g_vecScheduledDelayTicks[g_unFirstScheduledDelayTick];
		if (DelayState.ExecutionTick > g_unCurrentTick) {
			break;
		}

		g_vecScheduledDelayTicks[g_unFirstScheduledDelayTick] = null;
		++g_unFirstScheduledDelayTick;
		ReclaimConsumedDelayTicks();
		DelayState.Running = false;

		try {
			DelayState.DelayTicks.ExecuteDelayTicksCallback();
		} catch (ErrorValue) {
			EXCEPTION_HOOKS.PrintException(ErrorValue, { Source: "delay-ticks" });
		}
	}
}

function ScheduleDelayTicks(DelayState) {
	EnsureTickListenersRegistered();
	DelayState.Running = true;

	const unPendingEndIndex = g_vecScheduledDelayTicks.length;
	if (!unPendingEndIndex || (g_vecScheduledDelayTicks[unPendingEndIndex - 1].ExecutionTick <= DelayState.ExecutionTick)) {
		g_vecScheduledDelayTicks.push(DelayState);
		return;
	}

	const unDelayIndex = FindScheduledDelayTicksInsertionIndex(DelayState.ExecutionTick);
	g_vecScheduledDelayTicks.splice(unDelayIndex, 0, DelayState);
}

class GameThreadTask {
	constructor(Callback, GameThreadTaskOptions = {}) {
		if (typeof Callback !== "function") {
			throw new TypeError("GameThreadTask Callback must be a function.");
		}

		if ((GameThreadTaskOptions === null) || (typeof GameThreadTaskOptions !== "object") || Array.isArray(GameThreadTaskOptions)) {
			throw new TypeError("GameThreadTask options must be an object.");
		}

		const strName = Object.hasOwn(GameThreadTaskOptions, "Name") ? GameThreadTaskOptions.Name : undefined;
		if ((strName !== undefined) && ((typeof strName !== "string") || (strName.length === 0))) {
			throw new TypeError("GameThreadTask Name must be a non-empty string.");
		}

		this.#m_Callback = Callback;
		this.#m_strName = strName ?? (Callback.name || "GameThreadTask");
		this.#m_unIdentifier = 0;
		this.#m_bRunning = false;
		this.#m_Promise = null;
	}

	StartGameThreadTask(...vecCallbackArguments) {
		if (this.#m_bRunning) {
			throw new Error(`GameThreadTask "${this.#m_strName}" is already running.`);
		}

		this.#m_bRunning = true;
		this.#m_unIdentifier += 1;
		this.#m_Promise = Promise.resolve()
			.then(() => this.#m_Callback(...vecCallbackArguments))
			.catch((TaskFailure) => {
				try {
					EXCEPTION_HOOKS.PrintException(TaskFailure, { Source: "game-thread", ThreadName: this.#m_strName });
				} catch (ReportingFailure) {
					throw new AggregateError([TaskFailure, ReportingFailure], "GameThreadTask callback and exception reporting failed.");
				}

				throw TaskFailure;
			})
			.finally(() => {
				this.#m_bRunning = false;
			});

		return this;
	}

	JoinGameThreadTask() {
		return this.#m_Promise ?? Promise.resolve();
	}

	IsGameThreadTaskAlive() {
		return this.#m_bRunning;
	}

	get Name() {
		return this.#m_strName;
	}

	get Identifier() {
		return this.#m_unIdentifier;
	}

	get Running() {
		return this.#m_bRunning;
	}

	#m_Callback;
	#m_strName;
	#m_unIdentifier;
	#m_bRunning;
	#m_Promise;
}

class Delay {
	constructor(flDelaySeconds, Callback, vecCallbackArguments = [], bCancelOnLevelEnd = false) {
		if (typeof Callback !== "function") {
			throw new TypeError("Delay Callback must be a function.");
		}

		const flValidatedDelaySeconds = RequireDelaySeconds(flDelaySeconds, "Delay flDelaySeconds");
		const vecValidatedArguments = RequireCallbackArguments(vecCallbackArguments);
		const bValidatedCancelOnLevelEnd = RequireCancelOnLevelEnd(bCancelOnLevelEnd);

		const flStartTimeSeconds = GetCurrentTimeSeconds();
		const flMonotonicStartTimeSeconds = GetMonotonicTimeSeconds();

		this.#m_State = {
			Delay: this,
			DelaySeconds: flValidatedDelaySeconds,
			CallbackArguments: vecValidatedArguments,
			CancelOnLevelEnd: bValidatedCancelOnLevelEnd,
			StartTimeSeconds: flStartTimeSeconds,
			ExecutionTimeSeconds: flStartTimeSeconds + flValidatedDelaySeconds,
			MonotonicStartTimeSeconds: flMonotonicStartTimeSeconds,
			MonotonicExecutionTimeSeconds: flMonotonicStartTimeSeconds + flValidatedDelaySeconds,
			Callback,
			Repeat: null,
			Running: false,
		};

		g_mapDelayStates.set(this, this.#m_State);
		ScheduleDelay(this.#m_State);
	}

	InvokeDelayCallback() {
		this.CancelDelay();

		return this.ExecuteDelayCallback();
	}

	ExecuteDelayCallback() {
		return this.#m_State.Callback(...this.#m_State.CallbackArguments);
	}

	CancelDelay() {
		RemoveScheduledDelay(GetDelayState(this));
		this.#m_State.Running = false;

		return true;
	}

	DisposeDelay() {
		if (!this.#m_State.Running) {
			return false;
		}

		return this.CancelDelay();
	}

	get DelaySeconds() {
		return this.#m_State.DelaySeconds;
	}

	get CallbackArguments() {
		return this.#m_State.CallbackArguments;
	}

	get CancelOnLevelEnd() {
		return this.#m_State.CancelOnLevelEnd;
	}

	get Callback() {
		return this.#m_State.Callback;
	}

	get TimeRemainingSeconds() {
		return this.#m_State.Running ? Math.max(0, this.#m_State.MonotonicExecutionTimeSeconds - GetMonotonicTimeSeconds()) : 0;
	}

	get TimeElapsedSeconds() {
		return this.#m_State.Running ? Math.max(0, GetMonotonicTimeSeconds() - this.#m_State.MonotonicStartTimeSeconds) : 0;
	}

	get StartTimeSeconds() {
		return this.#m_State.StartTimeSeconds;
	}

	get ExecutionTimeSeconds() {
		return this.#m_State.ExecutionTimeSeconds;
	}

	get Repeat() {
		return this.#m_State.Repeat;
	}

	get Running() {
		return this.#m_State.Running;
	}

	#m_State;
}

class DelayTicks {
	constructor(unDelayTicks, Callback, vecCallbackArguments = [], bCancelOnLevelEnd = false) {
		if (typeof Callback !== "function") {
			throw new TypeError("DelayTicks Callback must be a function.");
		}

		const unValidatedDelayTicks = RequireDelayTicks(unDelayTicks, "DelayTicks unDelayTicks");
		const vecValidatedArguments = RequireCallbackArguments(vecCallbackArguments);
		const bValidatedCancelOnLevelEnd = RequireCancelOnLevelEnd(bCancelOnLevelEnd);

		const unStartTick = g_unCurrentTick;
		if (unValidatedDelayTicks >= (Number.MAX_SAFE_INTEGER - unStartTick)) {
			throw new RangeError("DelayTicks execution tick exceeds safe integer precision.");
		}

		// A zero-tick delay still runs on the next tick.
		const unExecutionTick = unStartTick + unValidatedDelayTicks + 1;
		this.#m_State = {
			DelayTicks: this,
			DelayTicksValue: unValidatedDelayTicks,
			CallbackArguments: vecValidatedArguments,
			CancelOnLevelEnd: bValidatedCancelOnLevelEnd,
			StartTick: unStartTick,
			ExecutionTick: unExecutionTick,
			Callback,
			RepeatTicks: null,
			Running: false,
		};

		g_mapDelayTicksStates.set(this, this.#m_State);
		ScheduleDelayTicks(this.#m_State);
	}

	InvokeDelayTicksCallback() {
		this.CancelDelayTicks();

		return this.ExecuteDelayTicksCallback();
	}

	ExecuteDelayTicksCallback() {
		return this.#m_State.Callback(...this.#m_State.CallbackArguments);
	}

	CancelDelayTicks() {
		RemoveScheduledDelayTicks(GetDelayTicksState(this));
		this.#m_State.Running = false;

		return true;
	}

	DisposeDelayTicks() {
		if (!this.#m_State.Running) {
			return false;
		}

		return this.CancelDelayTicks();
	}

	get DelayTicks() {
		return this.#m_State.DelayTicksValue;
	}

	get CallbackArguments() {
		return this.#m_State.CallbackArguments;
	}

	get CancelOnLevelEnd() {
		return this.#m_State.CancelOnLevelEnd;
	}

	get Callback() {
		return this.#m_State.Callback;
	}

	get TicksRemaining() {
		return this.#m_State.Running ? Math.max(0, this.#m_State.ExecutionTick - g_unCurrentTick) : 0;
	}

	get StartTick() {
		return this.#m_State.StartTick;
	}

	get ExecutionTick() {
		return this.#m_State.ExecutionTick;
	}

	get RepeatTicks() {
		return this.#m_State.RepeatTicks;
	}

	get Running() {
		return this.#m_State.Running;
	}

	#m_State;
}

class Repeat {
	constructor(Callback, vecCallbackArguments = [], bCancelOnLevelEnd = false) {
		if (typeof Callback !== "function") {
			throw new TypeError("Repeat Callback must be a function.");
		}

		this.#m_Callback = Callback;
		this.#m_vecCallbackArguments = RequireCallbackArguments(vecCallbackArguments);
		this.#m_bCancelOnLevelEnd = RequireCancelOnLevelEnd(bCancelOnLevelEnd);

		this.#m_flStoredIntervalSeconds = 0;
		this.#m_unStoredOriginalLoopCount = Infinity;
		this.#m_unInitialLoopCount = Infinity;
		this.#m_unElapsedLoopCount = 0;
		this.#m_nStoredLoopCountAdjustment = 0;
		this.#m_nStoredRepeatStatus = g_RepeatStatus.STOPPED;
		this.#m_CurrentDelay = null;
		this.#m_flPausedDelaySeconds = 0;
		this.#m_flOriginalStartTimeSeconds = 0;
		this.#m_flOriginalMonotonicStartTimeSeconds = null;
	}

	StartRepeat(flIntervalSeconds, unLoopCountLimit = Infinity, bExecuteCallbackOnStart = false) {
		if (this.#m_nStoredRepeatStatus === g_RepeatStatus.RUNNING) {
			return false;
		}

		RequireDelaySeconds(flIntervalSeconds, "Repeat flIntervalSeconds");

		if ((unLoopCountLimit !== Infinity) && (!Number.isSafeInteger(unLoopCountLimit) || (unLoopCountLimit < 0))) {
			throw new TypeError("Repeat unLoopCountLimit must be a non-negative integer or Infinity.");
		}

		if (typeof bExecuteCallbackOnStart !== "boolean") {
			throw new TypeError("bExecuteCallbackOnStart must be a boolean.");
		}

		// Rejected bridge setup must leave stopped/paused task state retryable.
		const flStartTimeSeconds = GetCurrentTimeSeconds();
		const flMonotonicStartTimeSeconds = GetMonotonicTimeSeconds();
		const NextDelay = (unLoopCountLimit === 0) ? null : this.CreateRepeatDelay(flIntervalSeconds);

		this.#m_flStoredIntervalSeconds = flIntervalSeconds;
		this.#m_unStoredOriginalLoopCount = unLoopCountLimit;
		this.#m_unInitialLoopCount = unLoopCountLimit;
		this.#m_unElapsedLoopCount = 0;
		this.#m_nStoredLoopCountAdjustment = 0;
		this.#m_flOriginalStartTimeSeconds = flStartTimeSeconds;
		this.#m_flOriginalMonotonicStartTimeSeconds = flMonotonicStartTimeSeconds;
		this.#m_nStoredRepeatStatus = (unLoopCountLimit === 0) ? g_RepeatStatus.STOPPED : g_RepeatStatus.RUNNING;
		this.#m_CurrentDelay = NextDelay;

		if (unLoopCountLimit > 0) {
			g_setActiveRepeats.add(this);
		} else {
			g_setActiveRepeats.delete(this);
		}

		if (bExecuteCallbackOnStart) {
			this.InvokeRepeatCallback();
		}

		return true;
	}

	StopRepeat() {
		if (this.#m_nStoredRepeatStatus === g_RepeatStatus.STOPPED) {
			return false;
		}

		if (this.#m_CurrentDelay?.Running) {
			this.#m_CurrentDelay.CancelDelay();
		}

		g_setActiveRepeats.delete(this);
		this.#m_nStoredRepeatStatus = g_RepeatStatus.STOPPED;
		this.#m_CurrentDelay = null;

		return true;
	}

	RestartRepeat() {
		const flIntervalSeconds = this.IntervalSeconds;
		const unLoopCount = this.TotalLoopCount;

		this.StopRepeat();

		return this.StartRepeat(flIntervalSeconds, unLoopCount);
	}

	PauseRepeat() {
		if (this.#m_nStoredRepeatStatus !== g_RepeatStatus.RUNNING) {
			return false;
		}

		this.#m_flPausedDelaySeconds = this.#m_CurrentDelay?.TimeRemainingSeconds ?? 0;
		this.#m_CurrentDelay?.CancelDelay();
		this.#m_CurrentDelay = null;
		this.#m_nStoredRepeatStatus = g_RepeatStatus.PAUSED;

		return true;
	}

	ResumeRepeat() {
		if (this.#m_nStoredRepeatStatus !== g_RepeatStatus.PAUSED) {
			return false;
		}

		this.#m_CurrentDelay = this.CreateRepeatDelay(this.#m_flPausedDelaySeconds);
		this.#m_nStoredRepeatStatus = g_RepeatStatus.RUNNING;

		return true;
	}

	ExtendRepeat(unLoopCountAdjustment) {
		if (!Number.isSafeInteger(unLoopCountAdjustment) || (unLoopCountAdjustment < 1)) {
			throw new TypeError("unLoopCountAdjustment must be a positive integer.");
		}

		if (this.TotalLoopCount === Infinity) {
			return false;
		}

		if (this.#m_nStoredLoopCountAdjustment > (Number.MAX_SAFE_INTEGER - unLoopCountAdjustment)) {
			throw new RangeError("Repeat loop count adjustment would exceed safe integer precision.");
		}

		const nNextLoopCountAdjustment = this.#m_nStoredLoopCountAdjustment + unLoopCountAdjustment;
		if (nNextLoopCountAdjustment > (Number.MAX_SAFE_INTEGER - this.#m_unStoredOriginalLoopCount)) {
			throw new RangeError("Repeat loop count adjustment would exceed safe integer precision.");
		}

		this.#m_nStoredLoopCountAdjustment = nNextLoopCountAdjustment;

		return true;
	}

	ReduceRepeat(unLoopCountAdjustment) {
		if (!Number.isSafeInteger(unLoopCountAdjustment) || (unLoopCountAdjustment < 1)) {
			throw new TypeError("unLoopCountAdjustment must be a positive integer.");
		}

		if (this.TotalLoopCount === Infinity) {
			return false;
		}

		if (this.#m_nStoredLoopCountAdjustment < (Number.MIN_SAFE_INTEGER + unLoopCountAdjustment)) {
			throw new RangeError("Repeat loop count adjustment would exceed safe integer precision.");
		}

		const nNextLoopCountAdjustment = this.#m_nStoredLoopCountAdjustment - unLoopCountAdjustment;
		if (nNextLoopCountAdjustment > (Number.MAX_SAFE_INTEGER - this.#m_unStoredOriginalLoopCount)) {
			throw new RangeError("Repeat loop count adjustment would exceed safe integer precision.");
		}

		this.#m_nStoredLoopCountAdjustment = nNextLoopCountAdjustment;

		if ((this.LoopsRemaining <= 0) && (this.#m_nStoredRepeatStatus !== g_RepeatStatus.STOPPED)) {
			this.StopRepeat();
		}

		return true;
	}

	DisposeRepeat() {
		return this.StopRepeat();
	}

	CreateRepeatDelay(flDelaySeconds) {
		const RepeatDelay = new Delay(flDelaySeconds, () => this.ExecuteRepeat(), [], this.#m_bCancelOnLevelEnd);
		GetDelayState(RepeatDelay).Repeat = this;

		return RepeatDelay;
	}

	InvokeRepeatCallback() {
		return this.#m_Callback(...this.#m_vecCallbackArguments);
	}

	ExecuteRepeat() {
		this.#m_unElapsedLoopCount += 1;

		if (this.LoopsRemaining > 0) {
			try {
				this.#m_CurrentDelay = this.CreateRepeatDelay(this.IntervalSeconds);
			} catch (ErrorValue) {
				this.StopRepeat();
				throw ErrorValue;
			}
		} else {
			g_setActiveRepeats.delete(this);
			this.#m_nStoredRepeatStatus = g_RepeatStatus.STOPPED;
			this.#m_CurrentDelay = null;
		}

		return this.InvokeRepeatCallback();
	}

	get Callback() {
		return this.#m_Callback;
	}

	get CallbackArguments() {
		return this.#m_vecCallbackArguments;
	}

	get CancelOnLevelEnd() {
		return this.#m_bCancelOnLevelEnd;
	}

	get StoredIntervalSeconds() {
		return this.#m_flStoredIntervalSeconds;
	}

	get StoredOriginalLoopCount() {
		return this.#m_unStoredOriginalLoopCount;
	}

	get InitialLoopCount() {
		return this.#m_unInitialLoopCount;
	}

	get ElapsedLoopCount() {
		return this.#m_unElapsedLoopCount;
	}

	get StoredLoopCountAdjustment() {
		return this.#m_nStoredLoopCountAdjustment;
	}

	get StoredRepeatStatus() {
		return this.#m_nStoredRepeatStatus;
	}

	get CurrentDelay() {
		return this.#m_CurrentDelay;
	}

	get PausedDelaySeconds() {
		return this.#m_flPausedDelaySeconds;
	}

	get OriginalStartTimeSeconds() {
		return this.#m_flOriginalStartTimeSeconds;
	}

	get IntervalSeconds() {
		return this.#m_flStoredIntervalSeconds;
	}

	get AdjustedLoopCount() {
		return this.#m_nStoredLoopCountAdjustment;
	}

	get LoopsRemaining() {
		return (this.TotalLoopCount === Infinity) ? Infinity : (this.TotalLoopCount - this.LoopsElapsed);
	}

	get LoopsElapsed() {
		return this.#m_unElapsedLoopCount;
	}

	get TotalLoopCount() {
		return (this.#m_unStoredOriginalLoopCount === Infinity) ? Infinity : (this.#m_unStoredOriginalLoopCount + this.#m_nStoredLoopCountAdjustment);
	}

	get OriginalLoopCount() {
		return this.#m_unStoredOriginalLoopCount;
	}

	get TotalTimeRemainingSeconds() {
		return (this.LoopsRemaining === Infinity)
			? Infinity
			: Math.max(0, (this.LoopsRemaining - 1) * this.IntervalSeconds + this.CurrentDelayTimeRemainingSeconds);
	}

	get TotalTimeElapsedSeconds() {
		return (this.#m_flOriginalMonotonicStartTimeSeconds === null)
			? 0
			: Math.max(0, GetMonotonicTimeSeconds() - this.#m_flOriginalMonotonicStartTimeSeconds);
	}

	get TotalTimeSeconds() {
		return (this.TotalLoopCount === Infinity) ? Infinity : (this.TotalLoopCount * this.IntervalSeconds);
	}

	get CurrentDelayTimeRemainingSeconds() {
		return this.#m_CurrentDelay?.TimeRemainingSeconds ?? 0;
	}

	get CurrentDelayTimeElapsedSeconds() {
		return this.#m_CurrentDelay?.TimeElapsedSeconds ?? 0;
	}

	get RepeatStatus() {
		return this.#m_nStoredRepeatStatus;
	}

	#m_Callback;
	#m_vecCallbackArguments;
	#m_bCancelOnLevelEnd;

	#m_flStoredIntervalSeconds;
	#m_unStoredOriginalLoopCount;
	#m_unInitialLoopCount;
	#m_unElapsedLoopCount;
	#m_nStoredLoopCountAdjustment;
	#m_nStoredRepeatStatus;
	#m_CurrentDelay;
	#m_flPausedDelaySeconds;
	#m_flOriginalStartTimeSeconds;
	#m_flOriginalMonotonicStartTimeSeconds;
}

class RepeatTicks {
	constructor(Callback, vecCallbackArguments = [], bCancelOnLevelEnd = false) {
		if (typeof Callback !== "function") {
			throw new TypeError("RepeatTicks Callback must be a function.");
		}

		this.#m_Callback = Callback;
		this.#m_vecCallbackArguments = RequireCallbackArguments(vecCallbackArguments);
		this.#m_bCancelOnLevelEnd = RequireCancelOnLevelEnd(bCancelOnLevelEnd);

		this.#m_unStoredIntervalTicks = 0;
		this.#m_unStoredOriginalLoopCount = Infinity;
		this.#m_unInitialLoopCount = Infinity;
		this.#m_unElapsedLoopCount = 0;
		this.#m_nStoredLoopCountAdjustment = 0;
		this.#m_nStoredRepeatStatus = g_RepeatStatus.STOPPED;
		this.#m_CurrentDelayTicks = null;
		this.#m_unPausedDelayTicks = 0;
		this.#m_unOriginalStartTick = 0;
	}

	StartRepeatTicks(unIntervalTicks, unLoopCountLimit = Infinity, bExecuteCallbackOnStart = false) {
		if (this.#m_nStoredRepeatStatus === g_RepeatStatus.RUNNING) {
			return false;
		}

		RequireDelayTicks(unIntervalTicks, "RepeatTicks unIntervalTicks");

		if ((unLoopCountLimit !== Infinity) && (!Number.isSafeInteger(unLoopCountLimit) || (unLoopCountLimit < 0))) {
			throw new TypeError("RepeatTicks unLoopCountLimit must be a non-negative integer or Infinity.");
		}

		if (typeof bExecuteCallbackOnStart !== "boolean") {
			throw new TypeError("bExecuteCallbackOnStart must be a boolean.");
		}

		const unStartTick = g_unCurrentTick;
		const NextDelayTicks = (unLoopCountLimit === 0) ? null : this.CreateRepeatTicksDelay(unIntervalTicks);

		this.#m_unStoredIntervalTicks = unIntervalTicks;
		this.#m_unStoredOriginalLoopCount = unLoopCountLimit;
		this.#m_unInitialLoopCount = unLoopCountLimit;
		this.#m_unElapsedLoopCount = 0;
		this.#m_nStoredLoopCountAdjustment = 0;
		this.#m_unOriginalStartTick = unStartTick;
		this.#m_nStoredRepeatStatus = (unLoopCountLimit === 0) ? g_RepeatStatus.STOPPED : g_RepeatStatus.RUNNING;
		this.#m_CurrentDelayTicks = NextDelayTicks;

		if (unLoopCountLimit > 0) {
			g_setActiveRepeats.add(this);
		} else {
			g_setActiveRepeats.delete(this);
		}

		if (bExecuteCallbackOnStart) {
			this.InvokeRepeatTicksCallback();
		}

		return true;
	}

	StopRepeatTicks() {
		if (this.#m_nStoredRepeatStatus === g_RepeatStatus.STOPPED) {
			return false;
		}

		if (this.#m_CurrentDelayTicks?.Running) {
			this.#m_CurrentDelayTicks.CancelDelayTicks();
		}

		g_setActiveRepeats.delete(this);
		this.#m_nStoredRepeatStatus = g_RepeatStatus.STOPPED;
		this.#m_CurrentDelayTicks = null;

		return true;
	}

	RestartRepeatTicks() {
		const unIntervalTicks = this.IntervalTicks;
		const unLoopCount = this.TotalLoopCount;

		this.StopRepeatTicks();

		return this.StartRepeatTicks(unIntervalTicks, unLoopCount);
	}

	PauseRepeatTicks() {
		if (this.#m_nStoredRepeatStatus !== g_RepeatStatus.RUNNING) {
			return false;
		}

		this.#m_unPausedDelayTicks = this.#m_CurrentDelayTicks?.TicksRemaining ?? 0;
		this.#m_CurrentDelayTicks?.CancelDelayTicks();
		this.#m_CurrentDelayTicks = null;
		this.#m_nStoredRepeatStatus = g_RepeatStatus.PAUSED;

		return true;
	}

	ResumeRepeatTicks() {
		if (this.#m_nStoredRepeatStatus !== g_RepeatStatus.PAUSED) {
			return false;
		}

		this.#m_CurrentDelayTicks = this.CreateRepeatTicksDelay(this.#m_unPausedDelayTicks);
		this.#m_nStoredRepeatStatus = g_RepeatStatus.RUNNING;

		return true;
	}

	ExtendRepeatTicks(unLoopCountAdjustment) {
		if (!Number.isSafeInteger(unLoopCountAdjustment) || (unLoopCountAdjustment < 1)) {
			throw new TypeError("unLoopCountAdjustment must be a positive integer.");
		}

		if (this.TotalLoopCount === Infinity) {
			return false;
		}

		if (this.#m_nStoredLoopCountAdjustment > (Number.MAX_SAFE_INTEGER - unLoopCountAdjustment)) {
			throw new RangeError("RepeatTicks loop count adjustment would exceed safe integer precision.");
		}

		const nNextLoopCountAdjustment = this.#m_nStoredLoopCountAdjustment + unLoopCountAdjustment;
		if (nNextLoopCountAdjustment > (Number.MAX_SAFE_INTEGER - this.#m_unStoredOriginalLoopCount)) {
			throw new RangeError("RepeatTicks loop count adjustment would exceed safe integer precision.");
		}

		this.#m_nStoredLoopCountAdjustment = nNextLoopCountAdjustment;

		return true;
	}

	ReduceRepeatTicks(unLoopCountAdjustment) {
		if (!Number.isSafeInteger(unLoopCountAdjustment) || (unLoopCountAdjustment < 1)) {
			throw new TypeError("unLoopCountAdjustment must be a positive integer.");
		}

		if (this.TotalLoopCount === Infinity) {
			return false;
		}

		if (this.#m_nStoredLoopCountAdjustment < (Number.MIN_SAFE_INTEGER + unLoopCountAdjustment)) {
			throw new RangeError("RepeatTicks loop count adjustment would exceed safe integer precision.");
		}

		const nNextLoopCountAdjustment = this.#m_nStoredLoopCountAdjustment - unLoopCountAdjustment;
		if (nNextLoopCountAdjustment > (Number.MAX_SAFE_INTEGER - this.#m_unStoredOriginalLoopCount)) {
			throw new RangeError("RepeatTicks loop count adjustment would exceed safe integer precision.");
		}

		this.#m_nStoredLoopCountAdjustment = nNextLoopCountAdjustment;

		if ((this.LoopsRemaining <= 0) && (this.#m_nStoredRepeatStatus !== g_RepeatStatus.STOPPED)) {
			this.StopRepeatTicks();
		}

		return true;
	}

	DisposeRepeatTicks() {
		return this.StopRepeatTicks();
	}

	CreateRepeatTicksDelay(unDelayTicks) {
		const RepeatTicksDelay = new DelayTicks(unDelayTicks, () => this.ExecuteRepeatTicks(), [], this.#m_bCancelOnLevelEnd);
		GetDelayTicksState(RepeatTicksDelay).RepeatTicks = this;

		return RepeatTicksDelay;
	}

	InvokeRepeatTicksCallback() {
		return this.#m_Callback(...this.#m_vecCallbackArguments);
	}

	ExecuteRepeatTicks() {
		this.#m_unElapsedLoopCount += 1;

		if (this.LoopsRemaining > 0) {
			try {
				this.#m_CurrentDelayTicks = this.CreateRepeatTicksDelay(this.IntervalTicks);
			} catch (ErrorValue) {
				this.StopRepeatTicks();
				throw ErrorValue;
			}
		} else {
			g_setActiveRepeats.delete(this);
			this.#m_nStoredRepeatStatus = g_RepeatStatus.STOPPED;
			this.#m_CurrentDelayTicks = null;
		}

		return this.InvokeRepeatTicksCallback();
	}

	get Callback() {
		return this.#m_Callback;
	}

	get CallbackArguments() {
		return this.#m_vecCallbackArguments;
	}

	get CancelOnLevelEnd() {
		return this.#m_bCancelOnLevelEnd;
	}

	get StoredIntervalTicks() {
		return this.#m_unStoredIntervalTicks;
	}

	get StoredOriginalLoopCount() {
		return this.#m_unStoredOriginalLoopCount;
	}

	get InitialLoopCount() {
		return this.#m_unInitialLoopCount;
	}

	get ElapsedLoopCount() {
		return this.#m_unElapsedLoopCount;
	}

	get StoredLoopCountAdjustment() {
		return this.#m_nStoredLoopCountAdjustment;
	}

	get StoredRepeatStatus() {
		return this.#m_nStoredRepeatStatus;
	}

	get CurrentDelayTicks() {
		return this.#m_CurrentDelayTicks;
	}

	get PausedDelayTicks() {
		return this.#m_unPausedDelayTicks;
	}

	get OriginalStartTick() {
		return this.#m_unOriginalStartTick;
	}

	get IntervalTicks() {
		return this.#m_unStoredIntervalTicks;
	}

	get AdjustedLoopCount() {
		return this.#m_nStoredLoopCountAdjustment;
	}

	get LoopsRemaining() {
		return (this.TotalLoopCount === Infinity) ? Infinity : (this.TotalLoopCount - this.LoopsElapsed);
	}

	get LoopsElapsed() {
		return this.#m_unElapsedLoopCount;
	}

	get TotalLoopCount() {
		return (this.#m_unStoredOriginalLoopCount === Infinity) ? Infinity : (this.#m_unStoredOriginalLoopCount + this.#m_nStoredLoopCountAdjustment);
	}

	get OriginalLoopCount() {
		return this.#m_unStoredOriginalLoopCount;
	}

	get TotalTicksRemaining() {
		return (this.LoopsRemaining === Infinity)
			? Infinity
			: Math.max(0, (this.LoopsRemaining - 1) * this.IntervalTicks + this.CurrentDelayTicksRemaining);
	}

	get TotalTicksElapsed() {
		return Math.max(0, g_unCurrentTick - this.#m_unOriginalStartTick);
	}

	get TotalTicks() {
		return (this.TotalLoopCount === Infinity) ? Infinity : (this.TotalLoopCount * this.IntervalTicks);
	}

	get CurrentDelayTicksRemaining() {
		return this.#m_CurrentDelayTicks?.TicksRemaining ?? 0;
	}

	get RepeatStatus() {
		return this.#m_nStoredRepeatStatus;
	}

	#m_Callback;
	#m_vecCallbackArguments;
	#m_bCancelOnLevelEnd;

	#m_unStoredIntervalTicks;
	#m_unStoredOriginalLoopCount;
	#m_unInitialLoopCount;
	#m_unElapsedLoopCount;
	#m_nStoredLoopCountAdjustment;
	#m_nStoredRepeatStatus;
	#m_CurrentDelayTicks;
	#m_unPausedDelayTicks;
	#m_unOriginalStartTick;
}

function DisposeTickListeners() {
	if (!g_bTickBridgeRegistered && !g_bLevelEndBridgeRegistered) {
		return false;
	}

	if (g_bTickBridgeRegistered) {
		const bTickUnregistered = UnregisterListener("Tick", ExecuteScheduledDelays);
		g_bTickBridgeRegistered = false;

		if (!bTickUnregistered) {
			throw new Error("Tick scheduler bridge could not be disposed.");
		}
	}

	if (g_bLevelEndBridgeRegistered) {
		const bLevelEndUnregistered = UnregisterListener("LevelEnd", CancelScheduledRepeatsOnLevelEnd);
		g_bLevelEndBridgeRegistered = false;

		if (!bLevelEndUnregistered) {
			throw new Error("LevelEnd scheduler bridge could not be disposed.");
		}
	}

	return true;
}

module.exports = {
	CancelScheduledTickTasksOnLevelEnd: CancelScheduledRepeatsOnLevelEnd,
	DisposeTickListeners,
	EmitTickEvent: g_TickRuntime.Emit,
	GameThreadTask,
	RegisterTickListener: g_TickRuntime.AddListener,
	Repeat,
	RepeatStatus: g_RepeatStatus,
	Delay,
	DelayTicks,
	RepeatTicks,
	UnregisterTickListener: g_TickRuntime.RemoveListener,
};
