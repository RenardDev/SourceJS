# `require("extensions")`

> AI navigation: start with Lifecycle and Selectors before using the extension commands. See Errors and ownership for failed cleanup.

Use `extensions` to inspect native SourceJS libraries, including those
awaiting cleanup, and manage their lifecycle. Disabling an extension
persists its name across restarts. ABI 3 extensions can publish modules
with native V8 callbacks for plugins to load through `require()`.

Run administrative operations on the game thread. Library loading,
filesystem access, and extension callbacks are synchronous. Release
dependent plugin and extension references before unloading a library.
[Extension model](../architecture.md#extension-model) ·
[`sjs extensions` commands](../runtime-commands.md#extensions) ·
[Runtime paths](paths.md)

## Contents

- [Import](#import)
- [Extension layout](#extension-layout)
- [JavaScript modules](#javascript-modules)
- [Lifecycle](#lifecycle)
- [Selectors](#selectors)
- [Exports](#exports)
- [Inspect loaded extensions](#inspect-loaded-extensions)
- [Load from disk](#load-from-disk)
- [Unload and restore](#unload-and-restore)
- [Reload by name](#reload-by-name)
- [Reload by current index](#reload-by-current-index)
- [Disable and enable](#disable-and-enable)
- [Reload every enabled extension](#reload-every-enabled-extension)
- [Errors and ownership](#errors-and-ownership)

## Import

```js
const {
	DisableExtension,
	EnableExtension,
	GetLoadedExtensions,
	LoadExtension,
	ReloadAllExtensions,
	ReloadExtension,
	UnloadAllExtensions,
	UnloadExtension,
} = require("extensions");

function VerifyExtensionOperations() {
	const vecExtensionOperations = [
		DisableExtension,
		EnableExtension,
		GetLoadedExtensions,
		LoadExtension,
		ReloadAllExtensions,
		ReloadExtension,
		UnloadAllExtensions,
		UnloadExtension,
	];
	for (const ExtensionOperation of vecExtensionOperations) {
		if (typeof ExtensionOperation !== "function") {
			throw new Error("The native extensions module has an incomplete lifecycle surface.");
		}
	}
}

VerifyExtensionOperations();
```

Import binds all eight functions from the installed native module. It
throws if the module or any required function is unavailable. Each plugin
context gets its own API object backed by the runtime extension manager.

## Extension layout

An extension name identifies a directory below `addons/sourcejs/extensions`.

```text
addons/sourcejs/extensions/echo/
	extension.json
	bin/
		windows-x86/
			echo.dll
		windows-x64/
			echo.dll
		linux-x86/
			echo.so
		linux-x64/
			echo.so
```

An optional `extension.json` must be a valid UTF-8 JSON object. Use at most
one top-level `Binary` string and one `Autoload` boolean. The loader rejects
legacy `binary` and `autoload` keys, including manifests that also contain
the current keys. The directory determines the extension name.

If the `Binary` field is absent or empty, SourceJS looks for `<name>.dll`
or `<name>.so` in `bin/<platform>-<architecture>/` first and falls back
to `bin/` if the first candidate is absent. A non-empty `Binary` sets a
path relative to the extension directory. Absolute paths and `..`
components are rejected.
Both the path and its resolved target must end in `.dll` on Windows or
`.so` on Linux. The manifest and library must resolve inside the extension
directory, including when links or junctions are involved. Install only
extensions you trust to run native code in the server process.

`Autoload` defaults to `true`. Set it to `false` to skip automatic startup
and `ReloadAllExtensions()` scans while keeping explicit loading available.
Copies under `extensions/disabled` also require explicit loading, such as
`sjs extensions load disabled/<name>`. The normal and disabled copies share
one state record and the same `extensions/<name>/...` module names. Only one
copy can be loaded at a time. An unreadable or invalid manifest blocks both
automatic and explicit loading. Consult the server log for details.

The library exports `SourceJS_GetNativeExtensionAPI` and must match the
host's ABI version, record size, and V8 ABI tag. Build ABI 3 extensions with
the host's headers, architecture, toolchain ABI, and V8 build features.
Use the V8 engine provided by the host. The repository provides the public
headers and native examples for development.
[Extension ABI header](../../src/sourcejs/public/ISourceJSExtension.h)

The load context, its strings, and the local context handle are borrowed
until the callback returns. The addon root uses the host filesystem's
narrow encoding. SDK branch, platform, and architecture use ASCII.
Callbacks run on the owning game thread and must avoid re-entering the
manager or letting C++ exceptions escape. A load callback that returns
`false` must clean up partial state itself. Unload must release owned
persistent handles, unregister external callbacks, and finish owned work.
Keep V8 operations within the extension's isolate and owning thread and
leave process-wide V8 callbacks to the host.

## JavaScript modules

An ABI 3 library supplies native V8 callbacks through `m_pGetModuleCount`
and `m_pGetModule`. SourceJS reads the descriptors at load time. Each
extension must provide 1–128 uniquely named modules. Each module must
provide 1–256 uniquely named functions with a callback for each. Module and
function names must be shorter than 256 bytes.

Module names consist of slash-separated segments built from ASCII letters,
digits, `_`, `-`, and `.`. Each segment must be non-empty and different from
`.` and `..`. Function names begin with an uppercase letter and continue with
ASCII letters, digits, or `_`.

Each loaded extension owns a V8 isolate and context. SourceJS wraps its
callbacks in host functions, publishes them under the reserved namespace
`extensions/<extension-name>/<module-name>`, and caches the modules per
plugin context.

Build and load the native example before running this snippet.
[Echo extension](../../examples/extensions/echo/README.md)

```js
const { Echo } = require("extensions/echo/echo");

const g_strEchoInput = "SourceJS";
const g_strEchoResult = Echo(g_strEchoInput);
if (g_strEchoResult !== g_strEchoInput) {
	throw new Error("The extension did not return the supplied value.");
}
```

Calls run synchronously on the game thread. V8 structured cloning copies
arguments and results between isolates, preserving values such as `bigint`,
typed-array bytes, and object graphs in separate storage. SourceJS accepts
up to 1,024 arguments and limits each serialized input or result to 16 MiB.
Finish any work needed for the result inside the callback. SourceJS
serializes the value returned by the direct call. The boundary rejects
functions, promises, shared memory, and native wrappers with internal fields.

An unload invalidates the cached module and permanently revokes its host
functions. Saved function references throw on future calls. A later load
publishes new functions with new IDs. Data already copied into the plugin
context stays usable.

Retry an unload requested during an active call after that call returns.
During cleanup, SourceJS invokes the unload callback in the extension
isolate, clears its persistent handles, destroys the isolate, and releases
its library handle. On failure it retains the library for a cleanup retry
and keeps its functions revoked. If another owner still holds a loader
reference, release that reference before retrying.

## Lifecycle

At startup SourceJS scans the extension root for directories whose
manifests permit autoload. It skips records with `Disabled: true` in
`addons/sourcejs/data/ExtensionsState.json`. A missing state file or
record means enabled. An invalid or unreadable state file blocks new
loads. `GetLoadedExtensions()` reports the current records, including
libraries awaiting cleanup.

A successful unload removes the record. A subsequent load reads the
directory and manifest again. `ReloadAllExtensions()` attempts to unload
each current record, then runs the same load scan as startup.

## Selectors

`LoadExtension(strExtensionName)` takes a directory name or
`disabled/<name>`. It rejects decimal strings.

`UnloadExtension()`, `ReloadExtension()`, `DisableExtension()`, and
`EnableExtension()` take one of the following selectors.

- The exact extension name or `disabled/<name>` for the copy under
  `extensions/disabled`.
- A one-based decimal string from the current `GetLoadedExtensions()`
  order, such as `"2"`.

Refresh the list before selecting by index. Unloading can move the other
records. To enable an extension absent from the list, use its name.

## Exports

| Export | Signature | Result | Behavior |
| --- | --- | --- | --- |
| `GetLoadedExtensions` | `GetLoadedExtensions()` | `string[]` | Display lines for loaded or cleanup-pending extensions, or `["No extensions loaded."]`. |
| `LoadExtension` | `LoadExtension(strExtensionName)` | `boolean` | Loads one extension directory. Returns `true` if that copy is already loaded. |
| `UnloadExtension` | `UnloadExtension(strExtensionSelector)` | `boolean` | Attempts cleanup and library release. Removes the record on success. |
| `ReloadExtension` | `ReloadExtension(strExtensionSelector)` | `boolean` | Unloads the selected record, then loads the same copy from disk if unload succeeds. |
| `UnloadAllExtensions` | `UnloadAllExtensions()` | `true` | Attempts to unload every current record and continues after individual failures. |
| `ReloadAllExtensions` | `ReloadAllExtensions()` | `true` | Attempts to unload all, rescans disk, and attempts to load every enabled directory whose manifest permits autoload. |
| `DisableExtension` | `DisableExtension(strExtensionSelector)` | `boolean` | Unloads the selected extension when active and saves `Disabled: true`. |
| `EnableExtension` | `EnableExtension(strExtensionSelector)` | `boolean` | Saves `Disabled: false` and immediately attempts to load the extension. |

Name and selector arguments must be non-empty JavaScript strings. Invalid
arguments raise an error. Individual lifecycle failures return `false`
and have details in the server log. Native allocation or V8 installation
failures can raise a JavaScript error.

The bulk functions return `true` when the manager returns normally. Check
the current list and server log for the result of each library operation.

## Inspect loaded extensions

`GetLoadedExtensions()` returns display lines. Each shows the one-based
position, exact directory name, and a bracketed binary path relative to
`EXTENSION_ROOT`. When `extension.json` provides non-empty strings,
`Version` is printed as `[Version ...]` and `Author` as its bracketed value.
A library awaiting cleanup carries the marker `[cleanup pending]`.

```js
const { GetLoadedExtensions } = require("extensions");
const { LogInfo } = require("loggers");

function InspectLoadedExtensions() {
	const IsNonStringExtensionLine = (Line) => typeof Line !== "string";
	const vecLoadedExtensionLines = GetLoadedExtensions();
	if (!Array.isArray(vecLoadedExtensionLines) || vecLoadedExtensionLines.some(IsNonStringExtensionLine)) {
		throw new Error("GetLoadedExtensions() returned an invalid result.");
	}

	for (const strExtensionLine of vecLoadedExtensionLines) {
		LogInfo("GetLoadedExtensions %s", strExtensionLine);
	}
}

InspectLoadedExtensions();
```

A Windows listing can look like this.

```text
1. echo [.\echo\bin\windows-x86\echo.dll]
```

Treat the text as an administrative display contract. Keep the extension name separately when application logic needs a stable identifier.

## Load from disk

Load the installed `echo` extension by directory name.

```js
const { GetLoadedExtensions, LoadExtension } = require("extensions");

function VerifyExtensionLoad() {
	const strExtensionName = "echo";
	const strListSeparator = ". ";

	function HasActiveExtensionLine(strExtensionLine) {
		const nSeparatorIndex = strExtensionLine.indexOf(strListSeparator);

		return (nSeparatorIndex >= 0) && strExtensionLine.startsWith(`${strExtensionName} [`, nSeparatorIndex + strListSeparator.length);
	}

	if (!LoadExtension(strExtensionName)) {
		throw new Error(`Could not load the ${strExtensionName} extension.`);
	}

	const bExtensionActive = GetLoadedExtensions().some(HasActiveExtensionLine);
	if (!bExtensionActive) {
		throw new Error(`${strExtensionName} loaded but is absent from the active list.`);
	}
}

VerifyExtensionLoad();
```

A new load resolves the directory, manifest, and platform binary from disk
at call time. To refresh an active copy after changing its binary or
manifest, use `ReloadExtension()`.

## Unload and restore

A successful `UnloadExtension()` removes the record from the list. This
example prepares `echo`, checks that unload removes it, and reloads it
during cleanup even if the check fails.

```js
const { GetLoadedExtensions, LoadExtension, UnloadExtension } = require("extensions");

function VerifyExtensionUnloadAndRestore() {
	const strExtensionName = "echo";
	const strListSeparator = ". ";

	function HasSelectedExtensionLine(strExtensionLine) {
		const nSeparatorIndex = strExtensionLine.indexOf(strListSeparator);

		return (nSeparatorIndex >= 0) && strExtensionLine.startsWith(`${strExtensionName} [`, nSeparatorIndex + strListSeparator.length);
	}

	if (!LoadExtension(strExtensionName)) {
		throw new Error(`Could not prepare ${strExtensionName}.`);
	}

	let OperationFailure = null;
	try {
		if (!UnloadExtension(strExtensionName)) {
			throw new Error(`Could not unload ${strExtensionName}.`);
		}

		const bExtensionStillLoaded = GetLoadedExtensions().some(HasSelectedExtensionLine);
		if (bExtensionStillLoaded) {
			throw new Error(`${strExtensionName} remained in the active list.`);
		}
	} catch (ErrorValue) {
		OperationFailure = { Value: ErrorValue };
	} finally {
		try {
			if (!LoadExtension(strExtensionName)) {
				throw new Error(`Could not restore ${strExtensionName}.`);
			}
		} catch (RestorationError) {
			if (OperationFailure !== null) {
				throw new AggregateError([OperationFailure.Value, RestorationError], "Extension operation and restoration both failed.");
			}

			throw RestorationError;
		}
	}

	if (OperationFailure !== null) {
		throw OperationFailure.Value;
	}
}

VerifyExtensionUnloadAndRestore();
```

If both the operation and restoration fail, `AggregateError` contains
the operation failure first and the restoration failure second.

## Reload by name

`ReloadExtension()` requires a current record. The example uses
`LoadExtension()` to prepare the extension, then checks the list after
reloading it.

```js
const { GetLoadedExtensions, LoadExtension, ReloadExtension } = require("extensions");

function VerifyExtensionReloadByName() {
	const strExtensionName = "echo";
	const strListSeparator = ". ";

	function HasSelectedExtensionLine(strExtensionLine) {
		const nSeparatorIndex = strExtensionLine.indexOf(strListSeparator);

		return (nSeparatorIndex >= 0) && strExtensionLine.startsWith(`${strExtensionName} [`, nSeparatorIndex + strListSeparator.length);
	}

	if (!LoadExtension(strExtensionName)) {
		throw new Error(`Could not prepare ${strExtensionName}.`);
	}

	if (!ReloadExtension(strExtensionName)) {
		throw new Error(`Could not reload ${strExtensionName}.`);
	}

	if (!GetLoadedExtensions().some(HasSelectedExtensionLine)) {
		throw new Error(`${strExtensionName} disappeared after reload.`);
	}
}

VerifyExtensionReloadByName();
```

The load phase rereads `extension.json`, resolves the binary, and validates
the ABI again. The extension gets a fresh isolate and context. Plugins can
load the newly published functions with another `require()`.

## Reload by current index

When using a positional selector, derive it from a fresh list immediately
before reloading. The example finds the current entry and converts its
array position to the one-based decimal string required by the API.

```js
const { GetLoadedExtensions, LoadExtension, ReloadExtension } = require("extensions");

function VerifyExtensionReloadByCurrentIndex() {
	const strExtensionName = "echo";
	const strListSeparator = ". ";

	function IsSelectedExtensionLine(strExtensionLine) {
		const nSeparatorIndex = strExtensionLine.indexOf(strListSeparator);

		return (nSeparatorIndex >= 0) && strExtensionLine.startsWith(`${strExtensionName} [`, nSeparatorIndex + strListSeparator.length);
	}

	if (!LoadExtension(strExtensionName)) {
		throw new Error(`Could not prepare ${strExtensionName}.`);
	}

	const vecCurrentExtensionLines = GetLoadedExtensions();
	const nZeroBasedExtensionIndex = vecCurrentExtensionLines.findIndex(IsSelectedExtensionLine);
	if (nZeroBasedExtensionIndex < 0) {
		throw new Error(`${strExtensionName} has no current list index.`);
	}

	const strExtensionSelector = String(nZeroBasedExtensionIndex + 1);
	if (!ReloadExtension(strExtensionSelector)) {
		throw new Error(`Could not reload extension selector ${strExtensionSelector}.`);
	}
}

VerifyExtensionReloadByCurrentIndex();
```

## Disable and enable

`DisableExtension()` unloads a current record before saving
`Disabled: true` by directory name in `ExtensionsState.json`. If unloading
fails, it returns `false` before saving. If saving fails after a successful
unload, it returns `false` with the library already unloaded.

`EnableExtension()` saves `Disabled: false` first, then attempts an
immediate load. If loading fails, the saved state still allows later
autoload when the manifest and directory permit it.

The example attempts to enable `echo` again during cleanup. Run it on a
test extension whose final state should be enabled.

```js
const { DisableExtension, EnableExtension, GetLoadedExtensions, LoadExtension } = require("extensions");

function VerifyExtensionDisableAndEnable() {
	const strExtensionName = "echo";
	const strListSeparator = ". ";

	function HasSelectedExtensionLine(strExtensionLine) {
		const nSeparatorIndex = strExtensionLine.indexOf(strListSeparator);

		return (nSeparatorIndex >= 0) && strExtensionLine.startsWith(`${strExtensionName} [`, nSeparatorIndex + strListSeparator.length);
	}

	if (!LoadExtension(strExtensionName)) {
		throw new Error(`Could not prepare ${strExtensionName}.`);
	}

	let OperationFailure = null;
	try {
		if (!DisableExtension(strExtensionName)) {
			throw new Error(`Could not disable ${strExtensionName}.`);
		}

		if (GetLoadedExtensions().some(HasSelectedExtensionLine)) {
			throw new Error(`${strExtensionName} remained loaded after disable.`);
		}
	} catch (ErrorValue) {
		OperationFailure = { Value: ErrorValue };
	} finally {
		try {
			if (!EnableExtension(strExtensionName)) {
				throw new Error(`Could not enable and restore ${strExtensionName}.`);
			}
		} catch (RestorationError) {
			if (OperationFailure !== null) {
				throw new AggregateError([OperationFailure.Value, RestorationError], "Extension operation and restoration both failed.");
			}

			throw RestorationError;
		}
	}

	if (OperationFailure !== null) {
		throw OperationFailure.Value;
	}
}

VerifyExtensionDisableAndEnable();
```

The immediate load also runs when the manifest sets `"Autoload": false`.

## Reload every enabled extension

Stop dependent plugins before bulk maintenance. The example checks that
the list is empty after `UnloadAllExtensions()`, requests an autoload scan
in `finally`, and logs the current list after the scan. Use explicit loads
to restore extensions outside the scan, including copies under
`extensions/disabled` and entries with `"Autoload": false`.

```js
const { GetLoadedExtensions, ReloadAllExtensions, UnloadAllExtensions } = require("extensions");
const { LogInfo } = require("loggers");

function VerifyExtensionAutoloadScan() {
	let OperationFailure = null;
	try {
		if (UnloadAllExtensions() !== true) {
			throw new Error("The bulk unload did not return normally.");
		}

		const vecExtensionLinesAfterUnload = GetLoadedExtensions();
		if ((vecExtensionLinesAfterUnload.length !== 1) || (vecExtensionLinesAfterUnload[0] !== "No extensions loaded.")) {
			throw new Error("The active extension registry was not cleared.");
		}
	} catch (ErrorValue) {
		OperationFailure = { Value: ErrorValue };
	} finally {
		try {
			if (ReloadAllExtensions() !== true) {
				throw new Error("The autoload scan did not return normally.");
			}
		} catch (RestorationError) {
			if (OperationFailure !== null) {
				throw new AggregateError([OperationFailure.Value, RestorationError], "Extension operation and restoration both failed.");
			}

			throw RestorationError;
		}
	}

	if (OperationFailure !== null) {
		throw OperationFailure.Value;
	}

	const vecExtensionLinesAfterScan = GetLoadedExtensions();
	for (const strExtensionLine of vecExtensionLinesAfterScan) {
		LogInfo("GetLoadedExtensions %s", strExtensionLine);
	}
}

VerifyExtensionAutoloadScan();
```

A restoration call uses the files and settings available at the time of
the new load or scan. Newly loaded libraries initialize fresh native state.

## Errors and ownership

SourceJS owns the extension manager throughout the core lifecycle, so the
module is available before a map starts.

The native bindings preserve pending V8 errors and termination and
translate C++ exceptions at the JavaScript boundary. For
`GetLoadedExtensions()`, the binding checks the line count against the
signed length limit of `v8::Array::New` and creates each index as an own
data property. It returns the array after every line has been installed.

If unload cleanup fails after bindings are revoked, the library can remain
mapped and the record stays available for retry. Inspect the SourceJS log
for the failing step. The extension author owns any state and callbacks
outside the managed isolate and must release them during unload.
