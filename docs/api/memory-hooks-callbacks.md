# `require("memory/hooks")`

> Use the contents list to review one section at a time. Callback identity and registration lifetime are part of the API contract.

`HookBase` is an `Array` subclass that stores callbacks in registration order. `HookDecorator` registers one callback in a collection and provides methods to invoke it and remove the registration.

Import both classes through `require("memory/hooks")`. The public entry point `packages/sourcejs/memory/hooks.js` re-exports them from `packages/sourcejs/memory/hooks/index.js`. The same entry point exposes the API described in [Native memory hooks](memory-hooks.md).

## Contents

- [Import](#import)
- [Runtime model](#runtime-model)
- [Exports](#exports)
- [Class members](#class-members)
- [Examples](#examples)

## Import

Constructing a decorator registers the supplied function immediately. This example checks the registered identity, calls the function, and removes it in `finally`.

```js
const { HookBase, HookDecorator } = require("memory/hooks");

function DoubleValue(nValue) {
	return nValue * 2;
}

const vecCallbacks = new HookBase();
const Decorator = new HookDecorator(DoubleValue, vecCallbacks);

const vecRegistrationErrors = [];
try {
	if ((vecCallbacks.length !== 1) || (vecCallbacks[0] !== DoubleValue) || (Decorator.Call(21) !== 42)) {
		throw new Error("memory/hooks registration or invocation failed.");
	}
} catch (OperationError) {
	vecRegistrationErrors.push(OperationError);
} finally {
	try {
		if ((Decorator.Dispose() !== DoubleValue) || (vecCallbacks.length !== 0)) {
			throw new Error("memory/hooks import cleanup failed.");
		}
	} catch (CleanupError) {
		vecRegistrationErrors.push(CleanupError);
	}
}

if (vecRegistrationErrors.length === 1) {
	throw vecRegistrationErrors[0];
}

if (vecRegistrationErrors.length > 1) {
	throw new AggregateError(vecRegistrationErrors, "Hook example and callback cleanup failed.");
}
```

## Runtime model

- `HookBase.Append()` requires a function and rejects a callback identity already in the collection. Inherited methods such as `push()` follow normal `Array` rules.
- `HookBase.Remove()` removes the first match using `indexOf()`. It can remove values added by inherited mutators. A missing match raises `Error`, and `NaN` is always unmatched.
- `HookDecorator` calls its owner's `Append(Callback)` during construction. Supply the owner explicitly or through a subclass's static `ClassInstance`. `Dispose()` calls the owner's `Remove()` with the current callback.
- With a `HookBase` owner, `Dispose()` returns the callback it removed. A second call raises `Error` unless the callback has been registered again.
- Keep callback collections within their JavaScript context. Cross-plugin messages use the [serialized plugin bus](plugins-bus.md).

Registration, removal, and decorator calls run synchronously in the calling context. Exceptions from owner methods, callback invocation, or diagnostic name reads and string conversions propagate unchanged. In particular, a user-defined diagnostic getter or conversion can throw before the usual validation `TypeError` or registration `Error` is constructed.

The examples use local demonstration labels for callbacks.

## Exports

| Export | Kind | Signature |
| --- | --- | --- |
| [`HookBase`](#hookbase-1) | Class | `new HookBase()` |
| [`HookDecorator`](#hookdecorator-1) | Class | `new HookDecorator(Callback, ClassInstance?)` |

## Class members

### `HookBase`

| Member | Kind | Description |
| --- | --- | --- |
| `length` | Writable property | Inherited array length. Indexes can include holes or values introduced through ordinary array mutation. |
| [`ClassName`](#hookbaseclassname) | Getter | Runtime constructor name used by registration diagnostics. |
| [`Append(Callback)`](#hookbaseappend) | Method | Registers and returns `Callback`. A non-function raises `TypeError`. A duplicate identity raises `Error`. |
| [`Remove(Callback)`](#hookbaseremove) | Method | Removes the first strict-equality match and returns the supplied `Callback`. A missing match raises `Error`. |
| [`Clear()`](#hookbaseclear) | Method | Removes every entry and returns `undefined`. |

### `HookDecorator`

| Member | Kind | Description |
| --- | --- | --- |
| `Callback` | Writable property | Function used by `Call()` and `Dispose()`. Dispose of the current registration before assigning another function. |
| `ClassInstance` | Writable property | Owner used for registration and removal. Dispose of the current registration before changing owners. |
| [`Call(...vecCallbackArguments)`](#hookdecoratorcall) | Method | Invokes `Callback` with the supplied arguments and returns its result. An ordinary function receives the decorator as `this`. Arrow and bound functions retain their usual receiver behavior. |
| [`Dispose()`](#hookdecoratordispose) | Method | Calls the current owner's `Remove()` with `Callback` and returns `Callback` on success. A `HookBase` owner raises `Error` if the callback is absent. |

## Examples

### `HookBase`

Register functions with `Append()` and iterate over the collection to invoke them in order. This example records the order observed by two callbacks and clears the collection afterward.

```js
const { HookBase } = require("memory/hooks");

const strEventName = "ServerActivate";
const vecCallbacks = new HookBase();
const vecObservedStages = [];

function ValidateEvent(Payload) {
	vecObservedStages.push(`validate:${Payload.Name}`);
}

function DispatchEvent(Payload) {
	vecObservedStages.push(`dispatch:${Payload.Name}`);
}

const vecDispatchErrors = [];
try {
	if ((vecCallbacks.Append(ValidateEvent) !== ValidateEvent) || (vecCallbacks.Append(DispatchEvent) !== DispatchEvent)) {
		throw new Error("HookBase.Append() did not return the registered callbacks.");
	}

	for (const Callback of vecCallbacks) {
		Callback({ Name: strEventName });
	}

	if (
		(vecCallbacks.length !== 2)
		|| (vecObservedStages.length !== 2)
		|| (vecObservedStages[0] !== `validate:${strEventName}`)
		|| (vecObservedStages[1] !== `dispatch:${strEventName}`)
	) {
		throw new Error("HookBase did not preserve callback registration order.");
	}
} catch (OperationError) {
	vecDispatchErrors.push(OperationError);
} finally {
	try {
		const ClearResult = vecCallbacks.Clear();
		if ((ClearResult !== undefined) || (vecCallbacks.length !== 0)) {
			throw new Error("HookBase cleanup did not empty the callback collection.");
		}
	} catch (CleanupError) {
		vecDispatchErrors.push(CleanupError);
	}
}

if (vecDispatchErrors.length === 1) {
	throw vecDispatchErrors[0];
}

if (vecDispatchErrors.length > 1) {
	throw new AggregateError(vecDispatchErrors, "Hook example and callback cleanup failed.");
}
```

### `HookDecorator`

A subclass can supply a shared collection through its static `ClassInstance` property. When construction omits the owner, the decorator registers the function in that collection.

```js
const { HookBase, HookDecorator } = require("memory/hooks");

class EventObserver extends HookDecorator {
}

EventObserver.ClassInstance = new HookBase();

function GetUppercaseEventName(Payload) {
	return Payload.Name.toUpperCase();
}

const Observer = new EventObserver(GetUppercaseEventName);

const vecObserverErrors = [];
try {
	if ((EventObserver.ClassInstance.length !== 1) || (Observer.Call({ Name: "PlayerSpawn" }) !== "PLAYERSPAWN")) {
		throw new Error("HookDecorator did not register or invoke its callback.");
	}

	if ((Observer.Dispose() !== GetUppercaseEventName) || (EventObserver.ClassInstance.length !== 0)) {
		throw new Error("HookDecorator.Dispose() did not remove and return its callback.");
	}
} catch (OperationError) {
	vecObserverErrors.push(OperationError);
} finally {
	try {
		if (EventObserver.ClassInstance.includes(GetUppercaseEventName) && (Observer.Dispose() !== GetUppercaseEventName)) {
			throw new Error("HookDecorator cleanup failed.");
		}
	} catch (CleanupError) {
		vecObserverErrors.push(CleanupError);
	}
}

if (vecObserverErrors.length === 1) {
	throw vecObserverErrors[0];
}

if (vecObserverErrors.length > 1) {
	throw new AggregateError(vecObserverErrors, "Hook example and callback cleanup failed.");
}
```

### `HookBase.Append`

`Append(Callback)` adds one function to the end of the collection and returns that function. A non-function raises `TypeError`, and registering the same function again raises `Error`.

```js
const { HookBase } = require("memory/hooks");

function DoubleValue(Payload) {
	return Payload.Value * 2;
}

const vecCallbacks = new HookBase();
const vecAppendErrors = [];
try {
	const RegisteredCallback = vecCallbacks.Append(DoubleValue);
	if (
		(RegisteredCallback !== DoubleValue)
		|| (vecCallbacks.length !== 1)
		|| (vecCallbacks[0] !== RegisteredCallback)
		|| (RegisteredCallback({ Value: 21 }) !== 42)
	) {
		throw new Error("HookBase.Append() did not register and return the supplied callback.");
	}
} catch (OperationError) {
	vecAppendErrors.push(OperationError);
} finally {
	try {
		if ((vecCallbacks.includes(DoubleValue) && (vecCallbacks.Remove(DoubleValue) !== DoubleValue)) || (vecCallbacks.length !== 0)) {
			throw new Error("HookBase.Append() example cleanup failed.");
		}
	} catch (CleanupError) {
		vecAppendErrors.push(CleanupError);
	}
}

if (vecAppendErrors.length === 1) {
	throw vecAppendErrors[0];
}

if (vecAppendErrors.length > 1) {
	throw new AggregateError(vecAppendErrors, "Hook example and callback cleanup failed.");
}
```

### `HookBase.ClassName`

`ClassName` is a read-only getter that returns `this.constructor.name`. By default it returns the concrete class name, including a subclass name. Duplicate and missing-registration errors use this value.

```js
const { HookBase } = require("memory/hooks");

class DamageHooks extends HookBase {
}

const vecCallbacks = new DamageHooks();
if (vecCallbacks.ClassName !== "DamageHooks") {
	throw new Error("HookBase.ClassName did not return the runtime constructor name.");
}
```

### `HookBase.Clear`

`Clear()` takes no arguments, removes every entry, and returns `undefined`. Use it when the same owner controls the entire collection.

```js
const { HookBase } = require("memory/hooks");

const vecCallbacks = new HookBase();
const FirstCallback = vecCallbacks.Append(() => "first");
const SecondCallback = vecCallbacks.Append(() => "second");

if ((typeof FirstCallback !== "function") || (typeof SecondCallback !== "function") || (vecCallbacks.length !== 2)) {
	throw new Error("HookBase.Clear() example setup failed.");
}

if ((vecCallbacks.Clear() !== undefined) || (vecCallbacks.length !== 0)) {
	throw new Error("HookBase.Clear() did not empty the callback collection.");
}
```

### `HookBase.Remove`

`Remove(Callback)` removes the first entry that strictly equals the supplied value and returns `Callback`. Pass the same function object used at registration. A missing match raises `Error`.

```js
const { HookBase } = require("memory/hooks");

function ObserveServerActivate(Payload) {
	return Payload.MapName;
}

const strMapName = "test_map";
const vecCallbacks = new HookBase();
if (vecCallbacks.Append(ObserveServerActivate) !== ObserveServerActivate) {
	throw new Error("HookBase.Remove() example registration failed.");
}

const RemovedCallback = vecCallbacks.Remove(ObserveServerActivate);
if ((RemovedCallback !== ObserveServerActivate) || (RemovedCallback({ MapName: strMapName }) !== strMapName) || (vecCallbacks.length !== 0)) {
	throw new Error("HookBase.Remove() did not remove and return the exact callback.");
}
```

### `HookDecorator.Call`

`Call(...vecCallbackArguments)` forwards the supplied arguments and returns the callback's result. An ordinary function receives the decorator as `this`. A callback exception propagates to the caller. The example uses an explicit owner and verifies the receiver as part of the result.

```js
const { HookBase, HookDecorator } = require("memory/hooks");

function DescribeEvent(strEventName, unPlayerIndex) {
	return { Decorator: this, Description: `${strEventName}:${unPlayerIndex}` };
}

const vecCallbacks = new HookBase();
const Decorator = new HookDecorator(DescribeEvent, vecCallbacks);

const vecCallErrors = [];
try {
	const CallResult = Decorator.Call("PlayerDisconnect", 3);
	if ((vecCallbacks.length !== 1) || (CallResult.Decorator !== Decorator) || (CallResult.Description !== "PlayerDisconnect:3")) {
		throw new Error("HookDecorator.Call() did not preserve the callback receiver and arguments.");
	}
} catch (OperationError) {
	vecCallErrors.push(OperationError);
} finally {
	try {
		if ((Decorator.Dispose() !== DescribeEvent) || (vecCallbacks.length !== 0)) {
			throw new Error("HookDecorator.Call() example cleanup failed.");
		}
	} catch (CleanupError) {
		vecCallErrors.push(CleanupError);
	}
}

if (vecCallErrors.length === 1) {
	throw vecCallErrors[0];
}

if (vecCallErrors.length > 1) {
	throw new AggregateError(vecCallErrors, "Hook example and callback cleanup failed.");
}
```

### `HookDecorator.Dispose`

`Dispose()` takes no arguments. It asks the current owner to remove `Callback` and returns `Callback` on success. With a `HookBase` owner, a repeated call raises the missing-registration `Error` unless the callback has been registered again.

```js
const { HookBase, HookDecorator } = require("memory/hooks");

function ObserveLevelEnd() {
	return "LevelEnd";
}

const vecCallbacks = new HookBase();
const Decorator = new HookDecorator(ObserveLevelEnd, vecCallbacks);
const unCallbackCountBeforeDisposal = vecCallbacks.length;
const RemovedCallback = Decorator.Dispose();
let RepeatedDisposeError = null;

try {
	Decorator.Dispose();
} catch (CaughtError) {
	RepeatedDisposeError = CaughtError;
}

if ((RemovedCallback !== ObserveLevelEnd) || (unCallbackCountBeforeDisposal !== 1) || (vecCallbacks.length !== 0)) {
	throw new Error("HookDecorator.Dispose() did not remove and return the owned callback.");
}

if ((RepeatedDisposeError?.name !== "Error") || !RepeatedDisposeError.message.includes("is not registered")) {
	throw new Error("HookDecorator.Dispose() did not report a missing registration on repeated disposal.");
}
```
