# `require("effects/hooks")`

> Use the table of contents to review one section at a time.

`effects/hooks` registers JavaScript callbacks around managed temporary-entity creation. Use pre-create hooks to validate, modify, or cancel a request. Use post-create hooks to observe successful server-side creation.

`TemporaryEntity.CreateTemporaryEntity()` invokes these hooks, including when called through `effects.CreateTemporaryEntity()`. A direct call to `TemporaryEntityTemplate.CreateTemporaryEntity()` delegates to the native runtime and bypasses them. Hook coverage is limited to this managed JavaScript path.

## Table of contents

- [Location and purpose](#location-and-purpose)
- [Import](#import)
- [Exports](#exports)
- [Callback contract](#callback-contract)
- [Hook classes](#hook-classes)
- [Examples](#examples)
- [Errors and lifecycle](#errors-and-lifecycle)
- [Related modules](#related-modules)

## Location and purpose

Hook objects register callbacks in lists shared by all instances using the same template. The entity invokes those lists before and after the template's creation call. See [hook objects](../../packages/sourcejs/effects/hooks.js), [template lists](../../packages/sourcejs/effects/templates.js), and [entity creation](../../packages/sourcejs/effects/index.js).

## Import

```js
const {
	TemporaryEntityPostCreateHook,
	TemporaryEntityPreCreateHook,
	RegisterTemporaryEntityPostCreateHook,
	RegisterTemporaryEntityPreCreateHook,
} = require("effects/hooks");
```

## Exports

| Export | Signature | Result |
| --- | --- | --- |
| [`TemporaryEntityPostCreateHook`](#temporaryentitypostcreatehook) | `new TemporaryEntityPostCreateHook(strTemporaryEntityName)` | Unregistered post-create hook bound to one shared template. |
| [`TemporaryEntityPreCreateHook`](#temporaryentityprecreatehook) | `new TemporaryEntityPreCreateHook(strTemporaryEntityName)` | Unregistered pre-create hook bound to one shared template. |
| [`RegisterTemporaryEntityPostCreateHook`](#registertemporaryentitypostcreatehookstrtemporaryentityname-hookcallback) | `RegisterTemporaryEntityPostCreateHook(strTemporaryEntityName, HookCallback)` | Constructs a hook, registers the callback, and returns the `TemporaryEntityPostCreateHook`; lookup or registration failures throw. |
| [`RegisterTemporaryEntityPreCreateHook`](#registertemporaryentityprecreatehookstrtemporaryentityname-hookcallback) | `RegisterTemporaryEntityPreCreateHook(strTemporaryEntityName, HookCallback)` | Constructs a hook, registers the callback, and returns the `TemporaryEntityPreCreateHook`; lookup or registration failures throw. |

## Callback contract

Both phases receive the entity object and the original recipients argument supplied to managed creation. The example works with omitted recipients.

```js
function HandleTemporaryEntityCreation(TemporaryEntity, Recipients) {
	console.log(TemporaryEntity.Name, Recipients);
}
```

| Argument | Meaning |
| --- | --- |
| `TemporaryEntity` | Mutable `TemporaryEntity` whose `Values` are used by this creation request. |
| `Recipients` | Original recipients argument, possibly `undefined`. Pre-create callbacks receive it before native recipient validation. |

A pre-create callback cancels creation by returning the boolean `false`. Cancellation stops the pre-create loop and returns `false` from `TemporaryEntity.CreateTemporaryEntity()` before dispatch or post-create callbacks. Any other return value continues creation.

A post-create callback runs after the template's creation call returns a truthy result. Client delivery and visibility depend on the recipients. The callback's return value is ignored. Changes to the mutable entity can affect a later creation using that instance.

Callbacks run synchronously on the calling thread. Returned promises do not participate in cancellation. A synchronous exception stops the current loop and propagates to the caller. A post-create exception leaves the creation that already took place in effect.

## Hook classes

`TemporaryEntityPreCreateHook` and `TemporaryEntityPostCreateHook` expose the same lifecycle members.

| Field or method | Signature | Meaning |
| --- | --- | --- |
| `Template` | Property | Shared template resolved at construction. Assignments configure the next registration. |
| `Phase` | Property | Initially `"PreCreate"` or `"PostCreate"`. Registration accepts only these exact values. Assignments configure the next registration. |
| `Callback` | Property | Public mirror set to the callback after registration and reset to `null` after removal. Lifecycle methods use the privately tracked registration. |
| [`RegisterTemporaryEntityHook`](#registertemporaryentityhookhookcallback) | `RegisterTemporaryEntityHook(HookCallback)` | Validates the callback and phase, removes an existing registration, then registers the new callback and returns it. A failure during installation leaves the old callback unregistered. |
| [`UnregisterTemporaryEntityHook`](#unregistertemporaryentityhook) | `UnregisterTemporaryEntityHook()` | Removes the tracked callback from the template and phase captured at registration. Returns `false` when idle and `true` after successful removal. The standard template throws if the tracked callback was already removed externally. |

Constructing either class resolves the temporary-entity template immediately. An unknown name therefore throws before `RegisterTemporaryEntityHook()`.

Use the registration methods to modify the template lists. Assigning `Callback` only changes the public property.

## Examples

### `TemporaryEntityPreCreateHook`

Temporarily clamp the `LifeTime` alias during a managed `BeamPoints` creation. Run the example on an initialized server with the BeamPoints profile available. Omitting recipients uses the creation API's default policy. The assertion checks the value read back by this hook before subsequent hooks run.

```js
const { CreateTemporaryEntity } = require("effects");
const { TemporaryEntityPreCreateHook } = require("effects/hooks");

const flMaximumBeamLifetime = 2;
let flObservedBeamLifetime = null;

function ClampBeamLifetime(TemporaryEntity) {
	const flLifetime = TemporaryEntity.GetTemporaryEntityPropertyFloat("LifeTime");
	if (flLifetime > flMaximumBeamLifetime) {
		TemporaryEntity.SetTemporaryEntityPropertyFloat("LifeTime", flMaximumBeamLifetime);
	}

	flObservedBeamLifetime = TemporaryEntity.GetTemporaryEntityPropertyFloat("LifeTime");

	return true;
}

const BeamLifetimePreCreateHook = new TemporaryEntityPreCreateHook("BeamPoints");
BeamLifetimePreCreateHook.RegisterTemporaryEntityHook(ClampBeamLifetime);

try {
	const bBeamTemporaryEntityCreated = CreateTemporaryEntity("BeamPoints", { LifeTime: 5 });
	if (!bBeamTemporaryEntityCreated || (flObservedBeamLifetime !== flMaximumBeamLifetime)) {
		throw new Error("BeamPoints creation failed or the hook did not observe the expected lifetime.");
	}
} finally {
	if (!BeamLifetimePreCreateHook.UnregisterTemporaryEntityHook()) {
		throw new Error("The BeamPoints lifetime hook could not be removed.");
	}
}
```

### `TemporaryEntityPostCreateHook`

Count post-create callback invocations during one `BeamPoints` creation. Run the example on an initialized server without other `BeamPoints` creations during the test, including reentrant creations. Omitting recipients uses the creation API's default policy.

```js
const { CreateTemporaryEntity } = require("effects");
const { TemporaryEntityPostCreateHook } = require("effects/hooks");

let unBeamPostCreateCount = 0;

function AuditTemporaryEntityCreation(TemporaryEntity) {
	unBeamPostCreateCount += 1;
	console.log({ TemporaryEntityName: TemporaryEntity.Name, PostCreateCount: unBeamPostCreateCount });
}

const BeamAuditPostCreateHook = new TemporaryEntityPostCreateHook("BeamPoints");
BeamAuditPostCreateHook.RegisterTemporaryEntityHook(AuditTemporaryEntityCreation);

try {
	const bBeamTemporaryEntityCreated = CreateTemporaryEntity("BeamPoints", { LifeTime: 0.5 });
	if (!bBeamTemporaryEntityCreated || (unBeamPostCreateCount !== 1)) {
		throw new Error("BeamPoints creation failed or the audit hook did not run exactly once.");
	}
} finally {
	if (!BeamAuditPostCreateHook.UnregisterTemporaryEntityHook()) {
		throw new Error("The BeamPoints audit hook could not be removed.");
	}
}
```

The audit increments its counter after server-side creation, provided earlier callbacks return normally. A logging exception propagates from the audit callback after the counter has been incremented. An exception while unregistering in `finally` can mask an earlier error.

### `RegisterTemporaryEntityPreCreateHook(strTemporaryEntityName, HookCallback)`

Reject non-finite or non-positive profile widths. Run the example on an initialized server with the BeamPoints profile available. It requests a zero end width and expects this hook to cancel dispatch. Earlier hooks can prevent this callback from running. On a successful validation, later hooks can still change the widths.

```js
const { CreateTemporaryEntity } = require("effects");
const { RegisterTemporaryEntityPreCreateHook } = require("effects/hooks");

let bBeamWidthRejected = false;

function ValidateBeamWidth(TemporaryEntity) {
	const flStartWidth = TemporaryEntity.GetTemporaryEntityPropertyFloat("StartWidth");
	const flEndWidth = TemporaryEntity.GetTemporaryEntityPropertyFloat("EndWidth");
	const bValidWidths = Number.isFinite(flStartWidth) && Number.isFinite(flEndWidth) && (flStartWidth > 0) && (flEndWidth > 0);
	if (!bValidWidths) {
		bBeamWidthRejected = true;
		return false;
	}

	return true;
}

const BeamWidthPreCreateHook = RegisterTemporaryEntityPreCreateHook("BeamPoints", ValidateBeamWidth);
try {
	const bBeamTemporaryEntityCreated = CreateTemporaryEntity("BeamPoints", { EndWidth: 0, StartWidth: 4 });
	if ((bBeamTemporaryEntityCreated !== false) || !bBeamWidthRejected) {
		throw new Error("The width validator did not reject and cancel the invalid beam.");
	}
} finally {
	if (!BeamWidthPreCreateHook.UnregisterTemporaryEntityHook()) {
		throw new Error("The BeamPoints width hook could not be removed.");
	}
}
```

### `RegisterTemporaryEntityPostCreateHook(strTemporaryEntityName, HookCallback)`

Use the convenience function to register a callback that records the created entity's name. Run the example on an initialized server with the BeamPoints profile available and no other BeamPoints creations during the test, including reentrant creations. Omitting recipients uses the creation API's default policy.

```js
const { CreateTemporaryEntity } = require("effects");
const { RegisterTemporaryEntityPostCreateHook } = require("effects/hooks");

const vecObservedTemporaryEntityNames = [];

function RecordTemporaryEntityObservation(TemporaryEntity) {
	vecObservedTemporaryEntityNames.push(TemporaryEntity.Name);
}

const BeamObservationPostCreateHook = RegisterTemporaryEntityPostCreateHook("BeamPoints", RecordTemporaryEntityObservation);
try {
	const bBeamTemporaryEntityCreated = CreateTemporaryEntity("BeamPoints", { LifeTime: 0.25 });
	if (!bBeamTemporaryEntityCreated || (vecObservedTemporaryEntityNames.length !== 1) || (vecObservedTemporaryEntityNames[0] !== "BeamPoints")) {
		throw new Error("BeamPoints creation failed or exactly one matching observation was not recorded.");
	}
} finally {
	if (!BeamObservationPostCreateHook.UnregisterTemporaryEntityHook()) {
		throw new Error("The BeamPoints observation hook could not be removed.");
	}
}
```

### `RegisterTemporaryEntityHook(HookCallback)`

Replace the callback on an available `BeamPoints` template without creating an effect. The example changes only the lifetime upper bound and checks the public `Callback` mirror.

```js
const { TemporaryEntityPreCreateHook } = require("effects/hooks");

const flDevelopmentBeamLifetimeLimit = 10;
const flProductionBeamLifetimeLimit = 2;

function IsDevelopmentBeamAllowed(TemporaryEntity) {
	return TemporaryEntity.GetTemporaryEntityPropertyFloat("LifeTime") <= flDevelopmentBeamLifetimeLimit;
}

function IsProductionBeamAllowed(TemporaryEntity) {
	return TemporaryEntity.GetTemporaryEntityPropertyFloat("LifeTime") <= flProductionBeamLifetimeLimit;
}

const BeamPolicyPreCreateHook = new TemporaryEntityPreCreateHook("BeamPoints");
BeamPolicyPreCreateHook.RegisterTemporaryEntityHook(IsDevelopmentBeamAllowed);

try {
	BeamPolicyPreCreateHook.RegisterTemporaryEntityHook(IsProductionBeamAllowed);
	if (BeamPolicyPreCreateHook.Callback !== IsProductionBeamAllowed) {
		throw new Error("The hook's callback mirror does not match the production predicate.");
	}
} finally {
	// False is valid when failed replacement already removed the old callback.
	// With the standard template, an active removal failure throws.
	BeamPolicyPreCreateHook.UnregisterTemporaryEntityHook();
}
```

Registering a non-function throws `TypeError` before removal of the installed callback. If installing the replacement throws after removal, the hook is idle and `UnregisterTemporaryEntityHook()` returns `false`. Keep the template list under this example's control. External removal can make cleanup throw and mask an earlier error.

### `UnregisterTemporaryEntityHook()`

Check the normal idle → registered → idle lifecycle without creating an effect. An idle hook returns `false` from removal. The first removal of an installed hook returns `true`.

```js
const { TemporaryEntityPostCreateHook } = require("effects/hooks");

function IgnoreTemporaryEntityCreation() {
	return undefined;
}

const BeamPostCreateHook = new TemporaryEntityPostCreateHook("BeamPoints");
if (BeamPostCreateHook.UnregisterTemporaryEntityHook() !== false) {
	throw new Error("An idle hook must not report a removal.");
}

BeamPostCreateHook.RegisterTemporaryEntityHook(IgnoreTemporaryEntityCreation);
if (BeamPostCreateHook.UnregisterTemporaryEntityHook() !== true) {
	throw new Error("The BeamPoints post-create hook could not be removed.");
}

if (BeamPostCreateHook.UnregisterTemporaryEntityHook() !== false) {
	throw new Error("Hook cleanup did not transition to the idle state.");
}
```

### Full pre/post lifecycle

Verify cancellation and callback order on an initialized server with BeamPoints profiles. Run without other BeamPoints creations or reentrant calls during the test. The positive-lifetime case uses default recipients. Nested `finally` blocks attempt to remove the pre-create hook even if setting up or removing the post-create hook throws.

```js
const { CreateTemporaryEntity } = require("effects");
const { RegisterTemporaryEntityPostCreateHook, RegisterTemporaryEntityPreCreateHook } = require("effects/hooks");

const vecTemporaryEntityHookPhases = [];

function RecordPreCreatePhase(TemporaryEntity) {
	const flLifetime = TemporaryEntity.GetTemporaryEntityPropertyFloat("LifeTime");
	vecTemporaryEntityHookPhases.push(`pre:${flLifetime}`);

	return flLifetime > 0;
}

function RecordPostCreatePhase(TemporaryEntity) {
	vecTemporaryEntityHookPhases.push(`post:${TemporaryEntity.GetTemporaryEntityPropertyFloat("LifeTime")}`);
}

const BeamPreCreateHook = RegisterTemporaryEntityPreCreateHook("BeamPoints", RecordPreCreatePhase);
try {
	const BeamPostCreateHook = RegisterTemporaryEntityPostCreateHook("BeamPoints", RecordPostCreatePhase);
	try {
		const bZeroLifetimeBeamCreated = CreateTemporaryEntity("BeamPoints", { LifeTime: 0 });
		if (bZeroLifetimeBeamCreated !== false) {
			throw new Error("The zero-lifetime creation was not cancelled.");
		}

		const bPositiveLifetimeBeamCreated = CreateTemporaryEntity("BeamPoints", { LifeTime: 1 });
		if (!bPositiveLifetimeBeamCreated) {
			throw new Error("The positive-lifetime creation did not succeed.");
		}

		if (vecTemporaryEntityHookPhases.join(",") !== "pre:0,pre:1,post:1") {
			throw new Error(`Unexpected temporary-entity hook order HookPhases="${vecTemporaryEntityHookPhases.join(",")}"`);
		}

		console.log(vecTemporaryEntityHookPhases);
	} finally {
		if (!BeamPostCreateHook.UnregisterTemporaryEntityHook()) {
			throw new Error("The BeamPoints lifecycle post-hook could not be removed.");
		}
	}
} finally {
	if (!BeamPreCreateHook.UnregisterTemporaryEntityHook()) {
		throw new Error("The BeamPoints lifecycle pre-hook could not be removed.");
	}
}
```

## Errors and lifecycle

- Register and invoke these hooks in the SourceJS game-thread context. Use the temporary-entity name, such as `BeamPoints`, when resolving the template.
- Template lists compare callbacks by identity. Adding a callback already present in the same template and phase throws even through a second hook object. Re-registering through the same hook object first removes its current registration, which allows reusing the same callback.
- Hook loops iterate the live arrays. Change registrations outside dispatch because updates during iteration can change which callbacks run. Reentrant creation uses the same lists.
- Keep hook objects in plugin-owned state and call `UnregisterTemporaryEntityHook()` during unload or reload. Dropping the hook object leaves its callback in the shared template list.

## Related modules

- [`effects`](effects.md) exposes the managed root helpers and native temporary-entity operations.
- [The `TemporaryEntity` guide](effects-temp-entity.md) describes staging and creation through `effects`.
- [`effects/templates`](effects-templates.md) owns the shared template hook arrays and direct native template creation.
- [`memory/hooks`](memory-hooks.md) owns Detours function and vtable hooks.
