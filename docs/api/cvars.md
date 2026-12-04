# `require("cvars")`

> Warning: this API reference is large for AI-agent processing. Use the table of contents to navigate directly to the relevant section.

`cvars` exposes the selected Source SDK's `ICvar`, `ConVar`, and `ConCommandBase` state. Value operations access native variables; writes can invoke engine validation, clamping, and callbacks. Live wrappers borrow native objects. Registry enumeration also returns native-backed entries, not detached value snapshots.

## Table of contents

- [Location and purpose](#location-and-purpose)
- [Import](#import)
- [Exports](#exports)
- [Live ConVar objects](#live-convar-objects)
- [Lookup examples](#lookup-examples)
- [Typed values](#typed-values)
- [Creation](#creation)
- [Flags](#flags)
- [Registry introspection](#registry-introspection)
- [Safe use](#safe-use)
- [Related files](#related-files)

## Location and purpose

[`packages/sourcejs/cvars.js`](../../packages/sourcejs/cvars.js) returns the native `cvars` module installed by [`src/sourcejs/modules/ModuleBindings.cpp`](../../src/sourcejs/modules/ModuleBindings.cpp).

Use it when a plugin must inspect or change the live Source console registry, read typed ConVar values, create a ConVar on supported SDK branches, manipulate flags, or enumerate ConVar and ConCommand metadata. A live wrapper does not own or extend the native object's lifetime; do not retain or use it beyond that lifetime. Availability and failure results depend on the operation and SDK branch.

## Import

```js
const { DoesConVarExist, GetConVar, SetConVar } = require("cvars");
```

## Exports

`FindConVar`, `RequireConVar`, `DoesConVarExist`, `GetConCommandBaseRecords` and the four value getters (`GetConVar`, `GetConVarInteger`, `GetConVarFloat`, `GetConVarBoolean`) translate C++ exceptions at their native callback boundaries into contextual JavaScript errors without exposing the exception text. This does not guarantee native lifetime safety or recovery from an invalid ABI.

`SetConVar`, `RevertConVarToDefault`, `SetConVarFlags`, `AddConVarFlags`, `RemoveConVarFlags`, `CreateConVar`, `GetConVarNumericConstant` and `GetConVarObjectConstant` also translate C++ exceptions at their native callback boundaries. Completed native writes, registration or receiver getter side effects are not rolled back by a later error.

New ConVars keep their SDK-borrowed name, default-value and help strings in stable owned storage until DLL teardown. Creation storage and registration are game-thread-confined. A constructor failure removes only its provisional storage entry; a later registration or result-wrapper failure keeps the constructed native object alive for retry. SourceJS explicitly registers owned variables unless `FCVAR_UNREGISTERED` is set, while the selected SDK's own constructor behavior still applies. Runtime shutdown unregisters owned ConVars before engine interfaces disconnect, without deleting objects that SDK pending lists may still borrow. Modern console APIs use individual unregister operations; legacy builds use the existing SourceJS ownership flag and SDK unlink/re-register route. Externally owned variables are not adopted or removed.

`FindConVar`, `RequireConVar`, `GetConVar`, `CreateConVar` and command-record enumeration check result construction before publishing it. They preserve an existing JavaScript exception or report construction failure, including when a C++ failure occurs during result construction or append. Enumeration creates own writable, enumerable, configurable array elements without invoking inherited setters or respecting inherited non-writable elements; native order is preserved. It stops on a failed record or array write, advances its index only after a successful write, and rejects index overflow rather than returning a partial array. These checks do not extend the lifetime of borrowed native records or roll back completed registration.

`FindConVar`, `DoesConVarExist`, the four value getters, `RequireConVar`, `SetConVar`, `RevertConVarToDefault`, the three flag operations and `CreateConVar` require a primitive string name. They preserve its complete UTF-8 bytes without case normalization, reject embedded NUL characters, and throw on encoding failure before native lookup, writes or registration. Argument-type and unavailable-interface errors retain their earlier precedence. `CreateConVar` also rejects an empty name; other empty-name lookups and missing-name results keep their documented native/error policies. Flag operations accept either a ConVar or a command and use command-name diagnostics. These name restrictions do not change the existing C-string semantics of values, descriptions or default values.

| Export | Signature | Result |
| --- | --- | --- |
| [`FindConVar`](#findconvarstrconvarname) | `FindConVar(strConVarName)` | Live ConVar object or `{ Exists: false }`. |
| [`RequireConVar`](#requireconvarstrconvarname) | `RequireConVar(strConVarName)` | Live ConVar object; throws if missing. |
| [`DoesConVarExist`](#doesconvarexiststrconvarname) | `DoesConVarExist(strConVarName)` | Whether native `FindVar` finds a ConVar; a command is not a ConVar. Invalid argument types or unavailable native interface throw, not `false`. |
| [`GetConCommandBaseRecords`](#getconcommandbaserecords) | `GetConCommandBaseRecords()` | Array in native enumeration order, containing live ConVar wrappers and command records with live existence/flags but copied name/help/address metadata. Does not own native lifetimes; throws when the selected `ICvar` interface cannot enumerate. |
| [`GetConVar`](#getconvarstrconvarname) | `GetConVar(strConVarName)` | Native current string value; `null` if the variable is missing, not for an unavailable interface or invalid argument type. |
| [`GetConVarInteger`](#getconvarintegerstrconvarname) | `GetConVarInteger(strConVarName)` | Native `GetInt()` value as a JavaScript `number`; throws if the variable is missing. This reads the engine's integer representation, not a JavaScript string parse. |
| [`GetConVarFloat`](#getconvarfloatstrconvarname) | `GetConVarFloat(strConVarName)` | Native `GetFloat()` result as a JavaScript `number`; throws if the variable is missing. |
| [`GetConVarBoolean`](#getconvarbooleanstrconvarname) | `GetConVarBoolean(strConVarName)` | Native `GetBool()` result; throws if the variable is missing. Not JavaScript string truthiness. |
| [`SetConVar`](#setconvarstrconvarname-value) | `SetConVar(strConVarName, Value)` | `true` after the native setter call, without read-back verification. Int32 values use the integer setter; other `number` values must be finite and fit the native float range before narrowing; booleans become `1`/`0`. Other values use ordinary JavaScript string conversion; a conversion error reaches the caller unchanged and stops the write. Missing variables throw. |
| [`RevertConVarToDefault`](#revertconvartodefaultstrconvarname) | `RevertConVarToDefault(strConVarName)` | `true` after passing `GetDefault()` to the native setter, without read-back verification; throws if missing. Does not restore flags, bounds, or an earlier runtime value. |
| [`CreateConVar`](#createconvarstrconvarname-value-strdescription-nflags-flminimumvalue-flmaximumvalue) | `CreateConVar(strConVarName, Value?, strDescription?, nFlags?, flMinimumValue?, flMaximumValue?)` | Existing or newly created live wrapper. Existing variables ignore creation options; a command-name collision throws. New creation requires SDK support. New flags use JavaScript `ToInt32`; supplied bounds use numeric conversion before finite/native-float checks, with ordering checked by the caller. Default-value and description string-conversion errors stop creation and reach the caller unchanged. |
| [`SetConVarFlags`](#setconvarflagsstrcommandbasename-nflags) | `SetConVarFlags(strCommandBaseName, nFlags)` | `true` after requesting the signed 32-bit flag mask for a ConVar or ConCommand. Uses JavaScript `ToInt32`, including coercion, truncation, and wrapping; missing names, conversion errors, or unsupported required flag removal throw. No read-back verification. |
| [`AddConVarFlags`](#addconvarflagsstrcommandbasename-nflags) | `AddConVarFlags(strCommandBaseName, nFlags)` | `true` after requesting addition of the JavaScript `ToInt32`-converted mask for a ConVar or ConCommand; missing names or conversion errors throw. Coercion, truncation, and wrapping follow `ToInt32`; no read-back verification. |
| [`RemoveConVarFlags`](#removeconvarflagsstrcommandbasename-nflags) | `RemoveConVarFlags(strCommandBaseName, nFlags)` | `true` after requesting removal of the JavaScript `ToInt32`-converted mask from a ConVar or ConCommand. Coercion, truncation, and wrapping follow `ToInt32`; missing names, conversion errors, or an unsupported removal path throw. No read-back verification. |
| [`GetConVarNumericConstant`](#getconvarnumericconstantstrconstantname) | `GetConVarNumericConstant(strConstantName)` | Finite `number` property from the call receiver; requires a non-empty primitive string name and rejects missing/nullish, non-numeric, or non-finite values. Does not authenticate native constants. |
| [`GetConVarObjectConstant`](#getconvarobjectconstantstrconstantname) | `GetConVarObjectConstant(strConstantName)` | Object-valued property from the call receiver, returned by reference rather than copied. Requires a non-empty primitive string name; missing/nullish or non-object values throw. Does not authenticate native constants. |
| [`CVAR_DLL_IDENTIFIER`](#cvar_dll_identifier) | Constant | Integer captured from `ConCommandBase().GetDLLIdentifier()` during installation; absent when built with `SOURCEJS_OLD_CONSOLE_API`. |
| [`FLAGS`](#flags-1) | Object | Selected SDK's exported flag constants; individual properties depend on available SDK macros. This is an ordinary JavaScript object, not an immutable or authenticated constant registry. |

## Live ConVar objects

`FindConVar`, `RequireConVar`, and `CreateConVar` return a native-backed object with live properties:

| Property | Writable | Meaning |
| --- | --- | --- |
| `Exists` | No | Native `IsRegistered()` result. The getter dereferences the borrowed object; it cannot validate an expired native address. |
| `Name` | No | Engine ConVar name. |
| `Help` | No | Help text. |
| `Value` | Yes | Native string value; assignment converts the supplied value to a null-terminated native string. A conversion exception propagates unchanged, before the native setter is called. A nonthrowing conversion/encoding failure reports `ConVar.Value could not convert the supplied value to a native string.` |
| `DefaultValue` | No | Default string value. |
| `IntValue` | Yes | Native integer view; assignment requires an Int32 value. |
| `FloatValue` | Yes | Native float view as a JavaScript `number`; assignment requires a finite `number` within the native float range before narrowing. NaN, infinities, and overflow throw before the native setter is called. |
| `BooleanValue` | Yes | Native boolean view; assignment requires a boolean and writes integer `1` or `0`. |
| [`Flags`](#flags) | Yes when supported | Native `FCVAR_*` mask; assignment requires a signed 32-bit integer and can throw when required flag removal is unsupported. |
| `Address` | No | Borrowed native address returned as a JavaScript `bigint`; this is not a lifetime guarantee or an owning handle. |

Builds with `SOURCEJS_HAS_CONVAR_CREATION` also expose read-only `HasMinimum`, `HasMaximum`, `MinimumValue`, and `MaximumValue`. Check `HasMinimum` or `HasMaximum` before interpreting the corresponding bound. `MinimumValue` and `MaximumValue` return `undefined` when the native `GetMin`/`GetMax` call reports no bound; they do not substitute zero.

Native wrapper creation preserves a live-property installation exception and never returns a partially installed object. Nonthrowing failures report `Failed to install ConVar live properties.` or, for the optional bound fields, `Failed to install ConVar range properties.` These checks do not extend the borrowed native lifetime. The string-conversion catch ends before `SetValue()`; exceptions from native-setter callbacks are not swallowed by it.

Native live-property reads translate C++ failures into `Error("ConVar property failed because a native C++ exception occurred.")`; writes use `Error("ConVar property write failed because a native C++ exception occurred.")`. Existing JavaScript exceptions, including a thrown `Value.toString()` result, propagate unchanged. Numeric/boolean/flag writes require primitive values of the documented types, not boxed values or coercible strings. `Value` does perform string conversion; an embedded NUL ends the C string passed to the SDK. A write already performed, including native callback side effects, is not rolled back. Keep borrowed native objects alive throughout conversion and callbacks; `Address` and `Exists` cannot prove external native lifetime.

## Lookup examples

### `DoesConVarExist(strConVarName)`

Use `DoesConVarExist` to check for an optional game-specific ConVar before reading it. This is a point-in-time lookup, not a lifetime guarantee: the later read performs another native lookup and can still throw if the ConVar has been unregistered or the `ICvar` interface is unavailable.

```js
const { DoesConVarExist, GetConVarInteger } = require("cvars");

if (DoesConVarExist("sv_visiblemaxplayers")) {
	console.log(`Visible player limit: ${GetConVarInteger("sv_visiblemaxplayers")}`);
}
```

### `FindConVar(strConVarName)`

`FindConVar` represents an absent variable with `{ Exists: false }`; invalid arguments or an unavailable native interface still throw. The missing result owns one writable, enumerable, configurable data property, `Exists`, with value `false`; inherited setters and non-writable inherited properties cannot intercept or suppress its initialization. This sentinel is not a live native wrapper.

Use a returned live wrapper only while its native target remains alive:

```js
const { FindConVar } = require("cvars");

const HostnameConVar = FindConVar("hostname");
if (HostnameConVar.Exists) {
	console.log(`Current hostname: ${HostnameConVar.Value}`);
} else {
	console.log("hostname was not found or is not registered.");
}
```

### `RequireConVar(strConVarName)`

Use `RequireConVar` for a required dependency. A missing ConVar throws a native error. The wrapper remains valid only while the native variable exists.

```js
const { RequireConVar } = require("cvars");

const g_GravityConVar = RequireConVar("sv_gravity");
console.log(`${g_GravityConVar.Name}=${g_GravityConVar.FloatValue}, default=${g_GravityConVar.DefaultValue}`);
```

### `GetConVar(strConVarName)`

Read the current string without constructing a live ConVar wrapper. A missing ConVar returns `null`. A variable with an empty value returns `""`. Invalid arguments or an unavailable native interface throw.

```js
const { GetConVar } = require("cvars");

const strHostname = GetConVar("hostname");
if (strHostname !== null) {
	console.log(`Server hostname: ${strHostname}`);
}
```

`GetConVar()` is the only value getter that returns a missing-value sentinel. The typed getters throw when the ConVar does not exist.

## Typed values

### `GetConVarBoolean(strConVarName)`

```js
const { GetConVarBoolean } = require("cvars");

if (GetConVarBoolean("sv_cheats")) {
	console.log("The native boolean value of sv_cheats is true.");
}
```

### `GetConVarFloat(strConVarName)`

```js
const { GetConVarFloat } = require("cvars");

const flLowGravityThreshold = 400;
const flGravity = GetConVarFloat("sv_gravity");
if (flGravity < flLowGravityThreshold) {
	console.log(`sv_gravity is below the example's threshold: ${flGravity}.`);
}
```

### `GetConVarInteger(strConVarName)`

```js
const { GetConVarInteger } = require("cvars");

const nCheatMode = GetConVarInteger("sv_cheats");
console.log(`sv_cheats integer value: ${nCheatMode}`);
```

### `SetConVar(strConVarName, Value)`

`SetConVar` sends JavaScript `number` values that fit Int32 to the integer setter, other `number` values through a narrowing conversion to native float, booleans as `1` or `0`, and other values through string conversion. The `number` path rejects non-finite and out-of-float-range values before calling the native setter. Accepted values can still lose precision or underflow when converted to float. String writes use a null-terminated native string, so avoid embedded NUL characters.

The method returns `true` after the native setter returns. Read the value back if the exact applied value matters. Run this temporary change only with exclusive control of `hostname`. Callbacks can observe the temporary value, and an error while restoring the previous value can mask an earlier error.

```js
const { GetConVar, SetConVar } = require("cvars");

const strEventHostname = "SourceJS event server";
const strPreviousHostname = GetConVar("hostname");
if (strPreviousHostname === null) {
	throw new Error("hostname is required by this plugin.");
}

try {
	if (!SetConVar("hostname", strEventHostname)) {
		throw new Error("Failed to set the temporary hostname.");
	}

	if (GetConVar("hostname") !== strEventHostname) {
		throw new Error("The temporary hostname was not applied.");
	}

	console.log("Temporary event hostname is active.");
} finally {
	if (!SetConVar("hostname", strPreviousHostname) || (GetConVar("hostname") !== strPreviousHostname)) {
		throw new Error("Failed to restore the hostname.");
	}
}
```

### `RevertConVarToDefault(strConVarName)`

The method passes the native declared default to the string setter and returns `true` when the setter returns. Use a name you manage exclusively. An existing ConVar keeps its original default and bounds. If the example creates a new ConVar, it stays registered for the lifetime of SourceJS. An error in the `finally` block can mask an earlier error.

```js
const { SetConVar, RevertConVarToDefault, CreateConVar } = require("cvars");

const RoundDelayConVar = CreateConVar("sjs_round_end_delay", "5.0", "Delay before SourceJS advances the rotation.", 0, 0, 60);

try {
	if (!SetConVar(RoundDelayConVar.Name, 12.5)) {
		throw new Error("Failed to set sjs_round_end_delay.");
	}
} finally {
	if (!RevertConVarToDefault(RoundDelayConVar.Name)) {
		throw new Error("Failed to restore the sjs_round_end_delay default.");
	}

	if (RoundDelayConVar.Value !== RoundDelayConVar.DefaultValue) {
		throw new Error("sjs_round_end_delay did not return to its default value.");
	}
}
```

## Creation

### `CreateConVar(strConVarName, Value?, strDescription?, nFlags?, flMinimumValue?, flMaximumValue?)`

Create a ConVar under a stable plugin-prefixed name, or obtain the existing variable. Use a name the plugin exclusively manages: the assignment below intentionally changes its runtime value and does not restore it. Keep the wrapper only while the native object remains alive.

```js
const { CreateConVar } = require("cvars");

const VoteThresholdConVar = CreateConVar("sjs_vote_threshold", "0.60", "Fraction of eligible players required to pass a SourceJS vote.", 0, 0.0, 1.0);
VoteThresholdConVar.FloatValue = 0.66;
console.log(`Vote threshold is now ${VoteThresholdConVar.FloatValue}.`);
```

An existing ConVar retains its value, default, help text, flags, and bounds during `CreateConVar`. Existing bounds can clamp the assignment, and native float precision affects the read-back. A command-name collision throws. Creating a new variable requires SDK support.

ConVars created by a JavaScript plugin stay registered when the plugin unloads. SourceJS unregisters its owned variables at runtime shutdown and retains their cached objects and backing strings until the native library unloads. A subsequent `CreateConVar()` for the same owned name reuses the cached object with its previous state. Optional-value conversion can execute JavaScript. SourceJS checks the name again before construction to handle a command or ConVar registered during conversion.

## Flags

### `FLAGS`

The native installer populates `FLAGS` with a subset of the selected SDK's `FCVAR_*` constants as `UPPER_SNAKE_CASE` members. Each member is present only if the corresponding SDK macro exists. Check for the members needed by the plugin before combining a mask.

```js
const { FLAGS } = require("cvars");

const nReplicatedFlag = FLAGS.REPLICATED;
const nNotifyFlag = FLAGS.NOTIFY;

if (!Number.isInteger(nReplicatedFlag) || !Number.isInteger(nNotifyFlag)) {
	throw new Error("This Source SDK does not expose the required ConVar flags.");
}

const nReplicatedAndNotifyFlags = nReplicatedFlag | nNotifyFlag;
console.log(`Combined engine flag mask: ${nReplicatedAndNotifyFlags}`);
```

Legacy console-API builds reserve `0x80000000` on SourceJS-created ConVars for owned-registration cleanup. The bit may appear in the signed `Flags` result. Preserve it when combining masks. SourceJS skips explicit registration for `FCVAR_UNREGISTERED`. The selected SDK controls whether the variable is discoverable by name.

### `AddConVarFlags(strCommandBaseName, nFlags)`

`AddConVarFlags` adds the selected bits to a named ConVar or command and returns `true` after the native operation. This example creates or looks up an exclusively managed ConVar and leaves `NOTIFY` enabled.

```js
const { CreateConVar, AddConVarFlags, FLAGS } = require("cvars");

const nNotifyFlag = FLAGS.NOTIFY;
if (!Number.isInteger(nNotifyFlag)) {
	throw new Error("This Source SDK does not expose FCVAR_NOTIFY.");
}

const EventModeConVar = CreateConVar("sjs_event_mode", "0", "Enable the SourceJS event mode.");
if (!AddConVarFlags(EventModeConVar.Name, nNotifyFlag)) {
	throw new Error("Failed to add FCVAR_NOTIFY to sjs_event_mode.");
}

if ((EventModeConVar.Flags & nNotifyFlag) === 0) {
	throw new Error("Notify was not applied to sjs_event_mode.");
}
```

### `RemoveConVarFlags(strCommandBaseName, nFlags)`

`RemoveConVarFlags` clears the selected bits of a named ConVar or command on SDK branches with flag-removal support. It returns `true` on success. Run the example on a supported branch to clear `NOTIFY` if it is set on an exclusively managed ConVar.

```js
const { CreateConVar, RemoveConVarFlags, FLAGS } = require("cvars");

const nNotifyFlag = FLAGS.NOTIFY;
if (!Number.isInteger(nNotifyFlag)) {
	throw new Error("This Source SDK does not expose FCVAR_NOTIFY.");
}

const EventModeConVar = CreateConVar("sjs_event_mode", "0", "Enable the SourceJS event mode.");
if ((EventModeConVar.Flags & nNotifyFlag) !== 0) {
	if (!RemoveConVarFlags(EventModeConVar.Name, nNotifyFlag)) {
		throw new Error("Failed to remove FCVAR_NOTIFY from sjs_event_mode.");
	}

	if ((EventModeConVar.Flags & nNotifyFlag) !== 0) {
		throw new Error("Notify was not removed from sjs_event_mode.");
	}
}
```

On SDK branches without flag-removal support, `RemoveConVarFlags` throws for any nonzero mask, including bits that are already clear. A zero mask succeeds without removing any bits.

### `SetConVarFlags(strCommandBaseName, nFlags)`

`SetConVarFlags` replaces the complete mask of a named ConVar or command and returns `true` on success. If the change requires clearing bits and the SDK does not support removal, the method throws before adding bits. Run this temporary change on a branch with flag-removal support and use a ConVar name you manage exclusively. Restoring the mask can overwrite another writer's changes or mask an earlier error if restoration fails.

```js
const { CreateConVar, SetConVarFlags, FLAGS } = require("cvars");

const nNotifyFlag = FLAGS.NOTIFY;
if (!Number.isInteger(nNotifyFlag)) {
	throw new Error("This Source SDK does not expose FCVAR_NOTIFY.");
}

const EventModeConVar = CreateConVar("sjs_event_mode", "0", "Enable the SourceJS event mode.");
const nPreviousFlags = EventModeConVar.Flags;
const nTemporaryFlags = nPreviousFlags | nNotifyFlag;

try {
	if (!SetConVarFlags(EventModeConVar.Name, nTemporaryFlags)) {
		throw new Error("Failed to set the temporary sjs_event_mode flags.");
	}

	if (EventModeConVar.Flags !== nTemporaryFlags) {
		throw new Error("The temporary mask was not applied to sjs_event_mode.");
	}

	console.log(`Temporary flag mask: ${EventModeConVar.Flags}`);
} finally {
	if (!SetConVarFlags(EventModeConVar.Name, nPreviousFlags) || (EventModeConVar.Flags !== nPreviousFlags)) {
		throw new Error("Failed to restore the sjs_event_mode flags.");
	}
}
```

## Registry introspection

### `GetConCommandBaseRecords()`

Build a name-and-flags report from the current `ICvar` registry. The example uses the `sjs_` name prefix and logs only names and flags. Consume native-backed entries only while their native targets remain alive.

Command records retain live `Exists` and `Flags` accessors. `Name`, `Help`, `Address`, `Type`, and `IsCommand` are copied own data properties that are writable, enumerable, and configurable. `Type` and `IsCommand` on ConVar entries have the same descriptors. Initializing these fields bypasses inherited setters and inherited non-writable properties. Live accessor installation propagates an existing exception and otherwise throws `Failed to install ConCommand live properties.` on failure.

`Exists` is read-only. `Flags` writes require a primitive signed 32-bit integer and a supported SDK flag-update path. Native C++ failures become contextual `Error` values. Existing JavaScript exceptions propagate unchanged. A failure provides no rollback of earlier native writes.

| Accessor operation | Native C++ exception message |
| --- | --- |
| Read `Exists` | `ConCommand.Exists read failed because a native C++ exception occurred.` |
| Read `Flags` | `ConCommand.Flags read failed because a native C++ exception occurred.` |
| Write `Flags` | `ConCommand.Flags write failed because a native C++ exception occurred.` |
| Report a write to a read-only property | `ConCommand read-only property write failed because a native C++ exception occurred.` |

```js
const { GetConCommandBaseRecords } = require("cvars");

function HasSourceJSConVarName(ConCommandBaseRecord) {
	return !ConCommandBaseRecord.IsCommand && ConCommandBaseRecord.Name.startsWith("sjs_");
}

function CreateConVarReportEntry(ConVarRecord) {
	return { Name: ConVarRecord.Name, Flags: ConVarRecord.Flags };
}

function CompareConVarReportEntries(LeftConVarReport, RightConVarReport) {
	return LeftConVarReport.Name.localeCompare(RightConVarReport.Name);
}

const vecSourceJSVariables = GetConCommandBaseRecords().filter(HasSourceJSConVarName).map(CreateConVarReportEntry).sort(CompareConVarReportEntries);
console.log(vecSourceJSVariables);
```

If a selected SDK's `ICvar` interface exposes neither supported enumeration form (`Iterator` or `GetCommands()`), `GetConCommandBaseRecords()` throws instead of returning a fabricated empty array.

### `CVAR_DLL_IDENTIFIER`

Inspect the module's captured DLL identifier for diagnostics. The property is module-wide and writable from JavaScript. The example checks the current value's presence and type.

```js
const CVarsModule = require("cvars");
if (!Object.prototype.hasOwnProperty.call(CVarsModule, "CVAR_DLL_IDENTIFIER")) {
	console.log("This Source SDK does not expose a CVar DLL identifier.");
} else if (!Number.isInteger(CVarsModule.CVAR_DLL_IDENTIFIER)) {
	throw new Error("SourceJS received an invalid CVar DLL identifier.");
} else {
	console.log(`SourceJS CVar DLL identifier: ${CVarsModule.CVAR_DLL_IDENTIFIER}`);
}
```

### `GetConVarNumericConstant(strConstantName)`

Reflection tools can read a finite numeric property by its exact name. This example compares the reflected result with the current own `CVAR_DLL_IDENTIFIER` export.

```js
const CVarsModule = require("cvars");
if (Object.prototype.hasOwnProperty.call(CVarsModule, "CVAR_DLL_IDENTIFIER")) {
	const nReflectedCVarDLLIdentifier = CVarsModule.GetConVarNumericConstant("CVAR_DLL_IDENTIFIER");
	if (nReflectedCVarDLLIdentifier !== CVarsModule.CVAR_DLL_IDENTIFIER) {
		throw new Error("CVar numeric constant lookup returned inconsistent metadata.");
	}
}
```

Ordinary plugins can import an available named constant directly. Call `GetConVarNumericConstant` as a module method because it reads from its receiver. It requires a non-empty primitive string and returns any finite `number` property. It throws for missing, nullish, nonnumeric, or nonfinite values. Lookup includes inherited properties and getters and preserves embedded NUL bytes in the property name.

### `GetConVarObjectConstant(strConstantName)`

Read the module's `FLAGS` object through the reflection method and compare its identity with the named export.

```js
const CVarsModule = require("cvars");

const ReflectedConVarFlags = CVarsModule.GetConVarObjectConstant("FLAGS");
if (ReflectedConVarFlags !== CVarsModule.FLAGS) {
	throw new Error("CVar object constant lookup did not preserve object identity.");
}
```

`GetConVarObjectConstant` uses the same receiver and property lookup rules as the numeric method. A missing, nullish, or non-object value throws. Arrays and functions satisfy the native object check. The method returns the same shared object reference, so changes through it affect other callers.

## Safe use

- Perform these operations in the live SourceJS game-thread context. Native writes are synchronous and can invoke callbacks that reenter plugin code. Coordinate with other writers before changing shared state.
- Check `Exists` on a fresh `FindConVar()` result before reading other properties. Once you hold a live wrapper, `Exists` also dereferences its native target. Discard the wrapper before the native object can disappear. Use the `bigint` address only for diagnostics.
- Filter `IsCommand` before accessing ConVar-only fields on registry records. A name prefix alone cannot establish ownership or tell you whether a value is safe to log.

## Related files

- [`packages/sourcejs/cvars.js`](../../packages/sourcejs/cvars.js) — JavaScript entry point that returns the native module unchanged.
- [`src/sourcejs/modules/ModuleBindings.cpp`](../../src/sourcejs/modules/ModuleBindings.cpp) — live properties, callbacks, SDK feature gates, constants, and registry iteration.
- [`cvars-convar.md`](cvars-convar.md) — focused live ConVar lookup API.
- [`cvars-flags.md`](cvars-flags.md) — flag constants for the selected SDK.
- [`cvars-public.md`](cvars-public.md) — public-visibility controls for ConVars.
- [`cvars-tags.md`](cvars-tags.md) — server-tag helpers built on ConVar state.
