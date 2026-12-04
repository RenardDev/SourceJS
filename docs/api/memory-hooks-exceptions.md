# `require("memory/hooks/exceptions")`

> AI navigation: see Runtime model for native and process listeners, Class
> members for plugin-local observers, and Examples for registration and cleanup.

`memory/hooks/exceptions` normalizes thrown JavaScript values, emits them
through the native SourceJS exception channel, invokes plugin-local observers,
and writes diagnostics through `loggers.LogError()`.

The module lives at `packages/sourcejs/memory/hooks/exceptions.js`. See
[`memory/hooks` callback containers](memory-hooks-callbacks.md),
[`memory/hooks/warnings`](memory-hooks-warnings.md) and
[`memory/hooks` native detours](memory-hooks.md) for the adjacent APIs.

## Contents

- [Import](#import)
- [Runtime model](#runtime-model)
- [Exports](#exports)
- [Class members](#class-members)
- [Examples](#examples)
- [Errors and lifecycle](#errors-and-lifecycle)

## Import

```js
const {
	EXCEPTION_HOOKS,
	ExceptionHook,
	ExceptionHooks,
	Emit,
	Off,
	On,
} = require("memory/hooks/exceptions");

if (!(EXCEPTION_HOOKS instanceof ExceptionHooks) || (ExceptionHook.ClassInstance !== EXCEPTION_HOOKS)) {
	throw new Error("memory/hooks/exceptions did not expose its default live collection.");
}

if ((typeof Emit !== "function") || (typeof Off !== "function") || (typeof On !== "function")) {
	throw new Error("memory/hooks/exceptions did not expose its native-channel operations.");
}
```

## Runtime model

- `On(Callback)`, `Off(Callback)` and `Emit(Payload)` operate on the native
  `memory/hooks/exceptions` channel. The channel transports JSON, so each native
  observer receives a decoded copy of the payload.
- `EXCEPTION_HOOKS` is the default plugin-local collection for `ExceptionHook`.
  Dispose decorators and remove direct registrations when the plugin unloads.
  Pass the original callback to `Off` to remove a native registration.
- `PrintException(Value, Extra, bCallbacks)` normalizes a value, emits the
  record, optionally invokes a snapshot of the local callbacks, then logs the
  exception. Passing `false` for `bCallbacks` skips local dispatch and still
  emits and logs the record.
- The normalized record contains `Name`, `Message`, `Stack` and the original
  value in `Error`. `Extra` must be a non-null, non-array object. Its enumerable
  fields are spread last and can override the standard fields. The native
  payload contains their serialized representations.
- Omitting `Value` or passing `undefined` creates an
  `Error("Unknown exception")`. For other non-Error values, `String(Value)`
  supplies `Message` and `Error` retains `Value`. A `bigint` or circular
  reference encountered while serializing the record throws before emission.
  The `bCallbacks` argument must be a boolean.
- If a local callback throws, `PrintException` reports its value with
  `Source: "exception-callback"` and local dispatch disabled. If this reporting
  succeeds, the remaining callbacks run and the original exception is logged.
  A thrown reporting failure stops later phases. Earlier emissions and
  callbacks can already have taken effect.
- When `process.on` is available, import registers handlers for
  `uncaughtException` and `unhandledRejection`. Each reports through
  `EXCEPTION_HOOKS` with the process event name in `Source` and catches failures
  from the reporting pipeline.

## Exports

| Export | Kind | Signature |
| --- | --- | --- |
| [`EXCEPTION_HOOKS`](#exception_hooks) | Singleton | Live plugin-local `ExceptionHooks` collection. |
| [`ExceptionHook`](#exceptionhook-1) | Class | `new ExceptionHook(Callback, ClassInstance = EXCEPTION_HOOKS)` |
| [`ExceptionHooks`](#exceptionhooks-1) | Class | `new ExceptionHooks()` |
| [`Emit`](#emit) | Function | `Emit(Payload)` |
| [`Off`](#off) | Function | `Off(Callback)` |
| [`On`](#on) | Function | `On(Callback)` |

## Class members

### `ExceptionHooks`

`ExceptionHooks` inherits `length`, `ClassName`, `Append(Callback)`,
`Remove(Callback)` and `Clear()` from `HookBase`.

| Member | Kind | Description |
| --- | --- | --- |
| [`PrintException(Value = undefined, Extra = {}, bCallbacks = true)`](#exceptionhooksprintexception) | Method | Normalizes, emits, optionally dispatches and logs one exception; returns the normalized record. |

### `ExceptionHook`

`ExceptionHook` inherits `Callback`, `ClassInstance`,
`Call(...vecCallbackArguments)` and `Dispose()` from `HookDecorator`.
The default owner is `EXCEPTION_HOOKS`.

## Examples

Run each example with exclusive ownership of its registrations and keep shared
collections stable during the example. Shared cleanup removes only registrations
that the setup call confirmed. Examples with a private collection can clear that
collection during cleanup. Each example rethrows a single failure unchanged,
including primitive values. If the operation and cleanup both fail, the operation
failure precedes the cleanup failure in `AggregateError.errors`. If removal
fails, its owner must check whether the registration is still present.

### `EXCEPTION_HOOKS`

Register directly when one owner already controls the collection and can remove the exact callback itself.

```js
const { EXCEPTION_HOOKS } = require("memory/hooks/exceptions");

const unCallbackCountBefore = EXCEPTION_HOOKS.length;
const vecObservedExceptions = [];
const OriginalError = new Error("Unable to load command_tools");
const vecErrors = [];
let bCallbackRegistered = false;

function ObserveException(Exception) {
	vecObservedExceptions.push(Exception);
}

try {
	const RegisteredCallback = EXCEPTION_HOOKS.Append(ObserveException);
	if (RegisteredCallback !== ObserveException) {
		throw new Error("The exception collection did not retain the callback identity.");
	}

	bCallbackRegistered = true;

	const Exception = EXCEPTION_HOOKS.PrintException(OriginalError, { Source: "plugin-load" });
	if (
		(Exception.Error !== OriginalError)
		|| (Exception.Name !== OriginalError.name)
		|| (Exception.Message !== OriginalError.message)
		|| (Exception.Stack !== (OriginalError.stack || ""))
		|| (Exception.Source !== "plugin-load")
	) {
		throw new Error("PrintException() did not preserve the local Error record.");
	}

	if ((vecObservedExceptions.length !== 1) || (vecObservedExceptions[0] !== Exception)) {
		throw new Error("The local exception observer received the wrong record.");
	}
} catch (CaughtError) {
	vecErrors.push(CaughtError);
} finally {
	if (bCallbackRegistered) {
		try {
			const RemovedCallback = EXCEPTION_HOOKS.Remove(ObserveException);
			if ((RemovedCallback !== ObserveException) || (EXCEPTION_HOOKS.length !== unCallbackCountBefore)) {
				throw new Error("The exception collection did not restore its callback state.");
			}
		} catch (CaughtError) {
			vecErrors.push(CaughtError);
		}
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Exception observation and cleanup failed.");
}
```

### `ExceptionHook`

`ExceptionHook` owns one callback registration. `Call(...vecCallbackArguments)`
returns the callback's result. `Dispose()` removes and returns the registered
callback when removal succeeds.

```js
const { EXCEPTION_HOOKS, ExceptionHook } = require("memory/hooks/exceptions");

const unCallbackCountBefore = EXCEPTION_HOOKS.length;
const strManualSource = "manual-dispatch";
const strExceptionSource = "command:sjs_player";
const vecObservedSources = [];
const vecErrors = [];

function ObserveSource(Exception) {
	vecObservedSources.push(Exception.Source);

	return Exception.Source;
}

const Observer = new ExceptionHook(ObserveSource);

try {
	if (
		(Observer.Callback !== ObserveSource)
		|| (Observer.ClassInstance !== EXCEPTION_HOOKS)
		|| (EXCEPTION_HOOKS.length !== (unCallbackCountBefore + 1))
	) {
		throw new Error("ExceptionHook did not own exactly one default registration.");
	}

	if (Observer.Call({ Source: strManualSource }) !== strManualSource) {
		throw new Error("ExceptionHook.Call() returned an unexpected callback result.");
	}

	const OriginalError = new TypeError("player index must be an integer");
	const Exception = EXCEPTION_HOOKS.PrintException(OriginalError, { Source: strExceptionSource });
	if (
		(Exception.Name !== "TypeError")
		|| (vecObservedSources.length !== 2)
		|| (vecObservedSources[0] !== strManualSource)
		|| (vecObservedSources[1] !== strExceptionSource)
	) {
		throw new Error("ExceptionHook did not receive the normalized exception.");
	}
} catch (CaughtError) {
	vecErrors.push(CaughtError);
} finally {
	try {
		const RemovedCallback = Observer.Dispose();
		if ((RemovedCallback !== ObserveSource) || (EXCEPTION_HOOKS.length !== unCallbackCountBefore)) {
			throw new Error("ExceptionHook did not release its callback.");
		}
	} catch (CaughtError) {
		vecErrors.push(CaughtError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "ExceptionHook dispatch and cleanup failed.");
}
```

### `ExceptionHooks`

Create a separate collection when a subsystem needs its own local observers.
`PrintException` on that collection uses the same native channel and logger.

```js
const { EXCEPTION_HOOKS, ExceptionHooks } = require("memory/hooks/exceptions");

const vecCommandExceptions = new ExceptionHooks();
const vecObservedNames = [];
const OriginalError = new RangeError("duration must be non-negative");
const strExceptionSource = "ban-command";
const vecErrors = [];

function ObserveName(Exception) {
	vecObservedNames.push(Exception.Name);
}

try {
	const RegisteredCallback = vecCommandExceptions.Append(ObserveName);
	if (
		(RegisteredCallback !== ObserveName)
		|| (vecCommandExceptions.ClassName !== "ExceptionHooks")
		|| EXCEPTION_HOOKS.includes(ObserveName)
	) {
		throw new Error("The independent exception collection did not register its observer.");
	}

	const Exception = vecCommandExceptions.PrintException(OriginalError, { Source: strExceptionSource });
	if (
		(Exception.Error !== OriginalError)
		|| (Exception.Message !== OriginalError.message)
		|| (Exception.Source !== strExceptionSource)
		|| (vecObservedNames.length !== 1)
		|| (vecObservedNames[0] !== "RangeError")
	) {
		throw new Error("The independent collection did not normalize and dispatch the exception.");
	}
} catch (CaughtError) {
	vecErrors.push(CaughtError);
} finally {
	try {
		const ClearResult = vecCommandExceptions.Clear();
		if ((ClearResult !== undefined) || (vecCommandExceptions.length !== 0)) {
			throw new Error("The independent exception collection did not clear its observer.");
		}
	} catch (CaughtError) {
		vecErrors.push(CaughtError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Independent exception dispatch and cleanup failed.");
}
```

### `Emit`

`Emit(Payload)` serializes a non-null, non-array object as JSON, emits it
through the native exception channel and returns `undefined`. Observers receive
decoded copies of the payload. Use `PrintException` when you also need
normalization, local callbacks or logging.

```js
const { Emit, Off, On } = require("memory/hooks/exceptions");

const vecObservedPayloads = [];
const vecErrors = [];
let bCallbackRegistered = false;

function ObserveNativeException(Payload) {
	vecObservedPayloads.push(Payload);
}

try {
	const RegisteredCallback = On(ObserveNativeException);
	if (RegisteredCallback !== ObserveNativeException) {
		throw new Error("The native exception channel did not retain callback identity.");
	}

	bCallbackRegistered = true;

	const Payload = {
		Name: "Error",
		Message: "Native callback failed",
		Source: "memory-hook",
	};
	if (Emit(Payload) !== undefined) {
		throw new Error("The native exception emitter returned an unexpected value.");
	}

	if (
		(vecObservedPayloads.length !== 1)
		|| (vecObservedPayloads[0] === Payload)
		|| (JSON.stringify(vecObservedPayloads[0]) !== JSON.stringify(Payload))
	) {
		throw new Error("The native exception channel did not deliver an independent JSON copy.");
	}
} catch (CaughtError) {
	vecErrors.push(CaughtError);
} finally {
	if (bCallbackRegistered) {
		try {
			if (Off(ObserveNativeException) !== true) {
				throw new Error("The native exception channel did not remove its callback.");
			}
		} catch (CaughtError) {
			vecErrors.push(CaughtError);
		}
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Native exception emission and cleanup failed.");
}
```

### `Off`

`Off(Callback)` removes the native-channel registration for that exact
function. It returns `true` when the native channel confirms removal and
`false` when the wrapper has no such registration or the channel does not
confirm removal.

```js
const { Off, On } = require("memory/hooks/exceptions");

const vecErrors = [];
let bCallbackRegistered = false;

function ObserveNativeException() {
}

try {
	const RegisteredCallback = On(ObserveNativeException);
	if (RegisteredCallback !== ObserveNativeException) {
		throw new Error("The native exception channel did not register the callback.");
	}

	bCallbackRegistered = true;

	if (Off(RegisteredCallback) !== true) {
		throw new Error("Off() did not remove the registered callback.");
	}

	bCallbackRegistered = false;

	if (Off(ObserveNativeException) !== false) {
		throw new Error("Off() did not report exact callback ownership.");
	}
} catch (CaughtError) {
	vecErrors.push(CaughtError);
} finally {
	if (bCallbackRegistered) {
		try {
			if (Off(ObserveNativeException) !== true) {
				throw new Error("The native exception callback could not be cleaned up after the Off() check.");
			}
		} catch (CaughtError) {
			vecErrors.push(CaughtError);
		}
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Native exception removal and cleanup failed.");
}
```

### `On`

`On(Callback)` registers a function that receives a decoded JSON object as
`Callback(Payload)`. It returns the original function for use with `Off`.
Invalid callbacks, duplicate registration of the same function and a native
registration failure throw.

```js
const { Emit, Off, On } = require("memory/hooks/exceptions");

const strMessage = "Connection failed";
const vecErrors = [];
let unCallbackCount = 0;
let bObserverRegistered = false;

function ObserveConnectionFailure(Payload) {
	if ((Payload.Name !== "Error") || (Payload.Message !== strMessage)) {
		throw new Error("The native exception channel changed the emitted payload.");
	}

	unCallbackCount += 1;
}

try {
	const RegisteredCallback = On(ObserveConnectionFailure);
	if (RegisteredCallback !== ObserveConnectionFailure) {
		throw new Error("On() did not return the registered callback.");
	}

	bObserverRegistered = true;

	const EmitResult = Emit({ Name: "Error", Message: strMessage });
	if ((EmitResult !== undefined) || (unCallbackCount !== 1)) {
		throw new Error("The native exception callback was not invoked exactly once.");
	}

	if (Off(RegisteredCallback) !== true) {
		throw new Error("The native exception channel did not remove the observer.");
	}

	bObserverRegistered = false;
} catch (CaughtError) {
	vecErrors.push(CaughtError);
} finally {
	if (bObserverRegistered) {
		try {
			if (Off(ObserveConnectionFailure) !== true) {
				throw new Error("The native exception callback could not be removed during cleanup.");
			}
		} catch (CaughtError) {
			vecErrors.push(CaughtError);
		}
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Native exception observation and cleanup failed.");
}
```

### `ExceptionHooks.PrintException`

`PrintException(Value = undefined, Extra = {}, bCallbacks = true)` returns
the normalized record it passes to local callbacks. Set `bCallbacks` to
`false` to skip local callbacks while still emitting to the native channel
and logging the diagnostic.

```js
const { EXCEPTION_HOOKS, Off, On } = require("memory/hooks/exceptions");

const OriginalError = new Error("Database transaction rolled back");
const Extra = { Source: "soci", Operation: "save-settings" };
const unCallbackCountBefore = EXCEPTION_HOOKS.length;
const vecErrors = [];
let unLocalCallbackCount = 0;
let NativeException = null;
let bLocalObserverRegistered = false;
let bNativeObserverRegistered = false;

function ObserveLocalException() {
	unLocalCallbackCount += 1;
}

function ObserveNativeException(Payload) {
	NativeException = Payload;
}

try {
	const RegisteredLocalObserver = EXCEPTION_HOOKS.Append(ObserveLocalException);
	if (RegisteredLocalObserver !== ObserveLocalException) {
		throw new Error("The local exception collection did not register its observer.");
	}

	bLocalObserverRegistered = true;

	const RegisteredNativeObserver = On(ObserveNativeException);
	if (RegisteredNativeObserver !== ObserveNativeException) {
		throw new Error("The native exception channel did not register its observer.");
	}

	bNativeObserverRegistered = true;

	const Exception = EXCEPTION_HOOKS.PrintException(OriginalError, Extra, false);
	if (
		(Exception.Error !== OriginalError)
		|| (Exception.Name !== OriginalError.name)
		|| (Exception.Message !== OriginalError.message)
		|| (Exception.Source !== Extra.Source)
		|| (Exception.Operation !== Extra.Operation)
	) {
		throw new Error("PrintException() did not return the complete local record.");
	}

	if (
		(unLocalCallbackCount !== 0)
		|| (NativeException === null)
		|| (NativeException === Exception)
		|| (NativeException.Message !== OriginalError.message)
		|| (NativeException.Source !== Extra.Source)
		|| (NativeException.Operation !== Extra.Operation)
	) {
		throw new Error("bCallbacks=false did not isolate local dispatch from the native channel.");
	}
} catch (CaughtError) {
	vecErrors.push(CaughtError);
} finally {
	if (bNativeObserverRegistered) {
		try {
			if (Off(ObserveNativeException) !== true) {
				throw new Error("The native exception channel did not remove its observer.");
			}
		} catch (CaughtError) {
			vecErrors.push(CaughtError);
		}
	}

	if (bLocalObserverRegistered) {
		try {
			const RemovedCallback = EXCEPTION_HOOKS.Remove(ObserveLocalException);
			if ((RemovedCallback !== ObserveLocalException) || (EXCEPTION_HOOKS.length !== unCallbackCountBefore)) {
				throw new Error("The local exception collection did not restore its state.");
			}
		} catch (CaughtError) {
			vecErrors.push(CaughtError);
		}
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Exception reporting and observer cleanup failed.");
}
```

## Errors and lifecycle

- `Emit(Payload)` throws before native emission if serialization throws or
  `JSON.stringify(Payload)` returns `undefined`. If a custom `toJSON()` produces
  JSON that decodes to `null`, an array or a primitive, the native observer's
  adapter rejects the decoded value.
- `Off(Callback)` keeps its wrapper if native removal fails, allowing a retry.
- A JSON-safe `Extra.Error` can replace an unserializable original value in
  `PrintException`. The replacement also appears in the returned local record.
- A native observer may receive a report of a local callback failure. Calling
  `PrintException` from that observer can reenter the native channel even with
  `bCallbacks` set to `false`.
- `ExceptionHook.Dispose()` requires a matching registration in its collection.
  Calling it again after removing the callback throws while that callback is
  absent. Release the decorator when its registration ends.
- Native callbacks and local decorators belong to the current plugin context.
  Remove or dispose them during reloadable component teardown.
