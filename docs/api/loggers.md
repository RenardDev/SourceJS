# `require("loggers")`

> AI navigation: the contents link to severity and area settings, logger sources, formatting, and file ownership.

`loggers` provides severity helpers and a logger hierarchy with live level and area sources, printf-style formatting, and optional file appends. Formatting, source functions, and Source filesystem writes run synchronously on the server thread. The package routes formatted records to native sinks. [Package entry point](../../packages/sourcejs/loggers.js)

## Contents

- [Exports](#exports)
- [Levels and areas](#levels-and-areas)
- [Top-level functions](#top-level-functions)
- [`LogInstance`](#loginstance)
- [`LogManager`](#logmanager)
- [`ROOT_LOGGER`](#root_logger)
- [Formatting](#formatting)
- [Daily SourceJS logs](#daily-sourcejs-logs)
- [File ownership](#file-ownership)
- [Errors and common mistakes](#errors-and-common-mistakes)
- [Related modules](#related-modules)

## Exports

```js
const {
	LogArea,
	LogInstance,
	LogLevel,
	LogManager,
	ROOT_LOGGER,
	LogAtLevel,
	LogCritical,
	LogDebug,
	LogError,
	LogException,
	LogInfo,
	LogMessage,
	LogWarning,
} = require("loggers");
```

| Export | Kind | Purpose |
| --- | --- | --- |
| [`LogArea`](#logarea) | frozen object | Output destination bit mask. |
| [`LogInstance`](#loginstance) | class | Named child in a logger hierarchy. |
| [`LogLevel`](#loglevel) | frozen object | Severity and filtering values. |
| [`LogManager`](#logmanager) | class | Root logger with writable routing and format configuration. |
| [`ROOT_LOGGER`](#root_logger) | `LogManager` | Shared root used by the top-level formatted helpers. |
| `LogAtLevel` | function | Logs with an explicit level. |
| `LogCritical` | function | Logs at `LogLevel.CRITICAL`. |
| `LogDebug` | function | Logs at `LogLevel.DEBUG`. |
| `LogError` | function | Logs at `LogLevel.ERROR`. |
| `LogException` | function | Logs an error message plus an optional `Error` stack or message. |
| `LogInfo` | function | Logs a formatted root record at `LogLevel.INFO` through the native info sink. |
| `LogMessage` | function | Logs an ordinary message through the configured areas, bypassing severity filtering. |
| `LogWarning` | function | Logs a formatted root record at `LogLevel.WARNING` through the native warning sink. |

## Levels and areas

### `LogLevel`

| Member | Value | Native route |
| --- | ---: | --- |
| `LogLevel.DEBUG` | `10` | `LogInfo` |
| `LogLevel.INFO` | `20` | `LogInfo` |
| `LogLevel.WARNING` | `30` | `LogWarning` |
| `LogLevel.ERROR` | `40` | `LogError` |
| `LogLevel.CRITICAL` | `50` | `LogError` |
| `LogLevel.MESSAGE` | `60` | `LogInfo`, bypassing the minimum-level comparison |

The logger resolves its configured minimum level before comparing it with the record level. Levels below the minimum are filtered, with `LogLevel.MESSAGE` as the exception. A safe integer outside the enum uses its decimal text as the level name. Those custom levels route to native `LogError` at or above `LogLevel.ERROR`, `LogWarning` at or above `LogLevel.WARNING`, and `LogInfo` below both thresholds.

### `LogArea`

| Member | Value | Behavior |
| --- | ---: | --- |
| `LogArea.CONSOLE` | `1` | Sends the record to native SourceJS output. |
| `LogArea.MAIN` | `2` | Sends the record to native SourceJS output. |
| `LogArea.SOURCEJS` | `4` | Sends the record to native SourceJS output. |
| `LogArea.SCRIPT` | `8` | Appends the formatted record when `FilePath` is configured. |
| `LogArea.ALL` | `15` | Enables every bit above. |

Any combination of `LogArea.CONSOLE`, `LogArea.MAIN`, and `LogArea.SOURCEJS` produces one native line. `LogArea.SCRIPT` can add a separate file destination. Masks are safe integers interpreted with JavaScript's signed 32-bit bitwise operations. Unknown bits are ignored. A zero mask can return `true` with no destination selected.

The native `LogInfo`, `LogWarning`, and `LogError` bindings convert their first argument to a native string after package formatting. Omission produces an empty message. A JavaScript conversion exception propagates unchanged before output. A conversion or encoding failure without a pending exception reports `The log message could not be converted to a native string.`

Native formatting allocates larger message storage when needed. It passes the same complete formatted record to the client and server sinks, subject to their own limits. Embedded NUL in a JavaScript message throws `The log message must not contain embedded NUL characters.` before output. A native printf formatting failure, embedded-NUL result, or message-storage failure produces an `[ERROR]` record beginning `FormatLogMessage failed`. If engine-line allocation fails after formatting, the complete message falls back to standard output or error. The JavaScript result reports routing. Native delivery is best effort.

Caught C++ exceptions become JavaScript errors identifying the native callback.

When a log call runs synchronously inside a registered client-console or say-command callback's active reply scope, its native line is also mirrored to the issuing client's console. Synchronously nested calls inherit that scope; after it ends, output returns to the previous scope. Outside an active client reply scope, logs remain server-only. The server console receives the same record in either case.

Combine areas with bitwise operators. This example writes to native output and a disposable script log.

```js
const { DoesFileExist, RemoveFile } = require("filesystem");
const { LogArea, LogLevel, LogManager } = require("loggers");

const AuditLogManager = new LogManager("audit", {
	LogLevel: LogLevel.INFO,
	LogAreas: LogArea.CONSOLE | LogArea.SCRIPT,
	FilePath: "examples/audit",
});
const strAuditFilePath = AuditLogManager.FilePath;
const vecAuditErrors = [];
let bOwnAuditFile = false;

try {
	if (DoesFileExist(strAuditFilePath)) {
		throw new Error(`Refusing to append to existing file: ${strAuditFilePath}.`);
	}

	bOwnAuditFile = true;
	if (!AuditLogManager.LogInfo("Plugin audit started.")) {
		throw new Error("Audit record was unexpectedly filtered.");
	}
} catch (CaughtError) {
	vecAuditErrors.push(CaughtError);
} finally {
	try {
		if (!AuditLogManager.UnloadLogManager()) {
			throw new Error("Audit logger cleanup failed.");
		}
	} catch (CaughtError) {
		vecAuditErrors.push(CaughtError);
	}

	try {
		if (bOwnAuditFile && DoesFileExist(strAuditFilePath) && !RemoveFile(strAuditFilePath)) {
			throw new Error(`Failed to remove ${strAuditFilePath}.`);
		}
	} catch (CaughtError) {
		vecAuditErrors.push(CaughtError);
	}
}

if (vecAuditErrors.length === 1) {
	throw vecAuditErrors[0];
}

if (vecAuditErrors.length > 1) {
	throw new AggregateError(vecAuditErrors, "Audit logging or cleanup failed.");
}
```

The relative path resolves to `<paths.LOG_ROOT>/examples/audit.log`. Reserve each file example's temporary path for that run, since checking existence is separate from writing the file. The examples refuse an existing file, attempt manager cleanup and file removal independently, and preserve the original failure before cleanup failures. File cleanup removes only the owned file. Created directories and output already delivered can persist.

## Top-level functions

```js
LogAtLevel(LogLevel, strLogMessage, ...vecFormatArguments)
LogDebug(strMessage, ...vecFormatArguments)
LogInfo(strMessage, ...vecFormatArguments)
LogWarning(strMessage, ...vecFormatArguments)
LogError(strMessage, ...vecFormatArguments)
LogException(strMessage, ErrorValue = null, ...vecFormatArguments)
LogCritical(strMessage, ...vecFormatArguments)
LogMessage(strMessage, ...vecFormatArguments)
```

All helpers return `false` when severity filtering skips the record or `true` after processing its configured routes. Validation and file errors can throw. The formatter requires a string message. `LogAtLevel()` filters before formatting or area resolution. `LogException()` first validates the message and its `Error` or `null` argument, then reads error details even when the eventual record will be filtered.

The `LogLevel` argument accepts a safe integer or an object or function with `GetInteger()` returning one. The logger calls an integer source synchronously with that source as receiver. Any exception from the source propagates.

All top-level helpers use `ROOT_LOGGER`, including its live level, areas, prefix, and optional file configuration.

### Operational severity logging

These calls use current engine data for ordinary diagnostics and deliberately exercise a failed lookup and parse to show error records.

```js
const {
	LogLevel,
	LogAtLevel,
	LogCritical,
	LogDebug,
	LogError,
	LogException,
	LogInfo,
	LogMessage,
	LogWarning,
} = require("loggers");
const { GetAllEntities } = require("filters/entities");
const { GetAllPlayers } = require("filters/players");
const { GetGlobalVariables } = require("globals");
const { GetAllInterfaceNames, GetInterfaceRecord } = require("interfaces");

const GlobalVariables = GetGlobalVariables();
const vecInterfaceNames = GetAllInterfaceNames();
const strEngineServerInterfaceName = vecInterfaceNames.find((strInterfaceName) => /^VEngineServer[0-9]+$/.test(strInterfaceName));

LogDebug("Scanned %d current entities.", GetAllEntities().length);
LogInfo("Current map: %s.", GlobalVariables.MapName);

if (GlobalVariables.AbsoluteFrameTime > (GlobalVariables.IntervalPerTick * 1.5)) {
	LogWarning("Frame time is %f ms.", GlobalVariables.AbsoluteFrameTime * 1000);
}

if (GetInterfaceRecord("SourceJSMissingDiagnosticInterface") === null) {
	LogError("Diagnostic interface could not be resolved.");
}

if (strEngineServerInterfaceName === undefined) {
	LogCritical("Required VEngineServer interface is unavailable.");
}

LogMessage("Current server state inspected.");
LogAtLevel(LogLevel.INFO, "Active players: %d.", GetAllPlayers().length);

try {
	JSON.parse("{");
} catch (CaughtError) {
	LogException("Malformed diagnostic payload was rejected.", CaughtError);
}
```

`LogException()` appends the error's `stack`, or its `message` when no stack is available, before formatting. Tokens inside those details can consume remaining format arguments. The second argument accepts an `Error` or `null`. Other values throw `TypeError`.

## `LogInstance`

### Construction

Signature: `new LogInstance(ParentLogger = null, strLoggerName = "", LoggerOptions = {})`.

A direct `LogInstance` requires a parent logger. Use `LogManager` for a root. Pass a string name and a non-null, non-array options object. An own `Prefix` property must be a string. Without an own `Prefix`, the child copies the parent's current prefix.

| Use | Example |
| --- | --- |
| Construct a logger with an existing parent `RootLogger`. Import `LogInstance` from `loggers`. | `const RecordsLogger = new LogInstance(RootLogger, "records");` |

Children are normally created through `ParentLogger.GetOrCreateChildLogger(strLoggerName)`, which caches one instance per exact name.

### Fields and getters

These `LogInstance` getters are read-only. Assigning to them in strict mode throws. Backing storage is private. `LogManager` overrides the routing, file, and format properties with setters. `ChildLoggers` exposes the live map.

| Member | Type | Behavior |
| --- | --- | --- |
| `ParentLogger` | `LogInstance \| null` | Parent hierarchy node. The built-in `LogManager` root has `null`. |
| `LocalLoggerName` | `string` | Local hierarchy segment. |
| `ChildLoggers` | `Map<string, LogInstance>` | Read-only access to a mutable exact-name child registry. Use hierarchy methods to preserve a tree of valid logger instances. |
| `Prefix` | `string` | Text prepended to runtime output. Supply a custom prefix through constructor options. |
| `LoggerName` | `string` | Dot-joined hierarchy name. |
| `RootLogManager` | `LogInstance` | Highest node in the parent chain, normally a `LogManager`. The lookup allocates a temporary `Set` to detect cycles and throws on a cycle or invalid parent. |
| `LogAreas` | safe integer | Live value delegated to the root. |
| [`LogLevel`](#loglevel) | safe integer | Live value delegated to the root. |
| `FilePath` | `string \| null` | Normalized root file path. |
| `LogRecordFormat` | `string \| null` | Root record format. |
| `LogDateFormat` | `string \| null` | Root timestamp format. |

### Hierarchy methods

| Method | Result | Behavior |
| --- | --- | --- |
| `GetOrCreateChildLogger(strChildLoggerName)` | `LogInstance` | Returns the cached child for a non-empty exact name, creating and caching it on the first call. |
| `DeleteChildLogger(strChildLoggerName)` | `boolean` | Clears the child's descendants and removes the child. Returns `false` when the name is absent. |
| `ClearChildLoggers()` | `undefined` | Validates the reachable child tree, then clears all descendant registries. Invalid entries, repeated nodes, or cycles throw before clearing. |

### Logging methods

| Method | Result | Behavior |
| --- | --- | --- |
| `LogAtLevel(LogLevel, strLogMessage, ...vecFormatArguments)` | `boolean` | Resolves the supplied level source. Returns `false` when filtered or `true` after processing the selected areas. |
| `LogDebug(strMessage, ...vecFormatArguments)` | `boolean` | Uses `LogLevel.DEBUG`. |
| `LogInfo(strMessage, ...vecFormatArguments)` | `boolean` | Uses `LogLevel.INFO`. |
| `LogWarning(strMessage, ...vecFormatArguments)` | `boolean` | Uses `LogLevel.WARNING`. |
| `LogError(strMessage, ...vecFormatArguments)` | `boolean` | Uses `LogLevel.ERROR`. |
| `LogException(strMessage, ErrorValue = null, ...vecFormatArguments)` | `boolean` | Uses `LogLevel.ERROR` and appends an `Error` stack or message. |
| `LogCritical(strMessage, ...vecFormatArguments)` | `boolean` | Uses `LogLevel.CRITICAL`. |
| `LogMessage(strMessage, ...vecFormatArguments)` | `boolean` | Uses unfiltered `LogLevel.MESSAGE`. |

### Named plugin hierarchy

```js
const { LogArea, LogInfo, LogLevel, LogManager } = require("loggers");
const { GetAllPlayers } = require("filters/players");

const InventoryLogManager = new LogManager("inventory", {
	Prefix: "[Inventory] ",
	LogLevel: LogLevel.DEBUG,
	LogAreas: LogArea.CONSOLE,
});
const vecInventoryErrors = [];

try {
	const DatabaseLogInstance = InventoryLogManager.GetOrCreateChildLogger("database");
	const QueryLogInstance = DatabaseLogInstance.GetOrCreateChildLogger("query");
	const unCurrentPlayerCount = GetAllPlayers().length;
	if (!QueryLogInstance.LogDebug("Preparing item query for %d current players.", unCurrentPlayerCount)) {
		throw new Error("Query debug record was unexpectedly filtered.");
	}

	if (!DatabaseLogInstance.LogWarning("Database reconnect attempt %d.", 2)) {
		throw new Error("Database warning record was unexpectedly filtered.");
	}

	LogInfo(`LoggerName=${QueryLogInstance.LoggerName}.`);

	if (QueryLogInstance.RootLogManager !== InventoryLogManager) {
		throw new Error("Query logger resolved the wrong root.");
	}

	if (!InventoryLogManager.DeleteChildLogger("database")) {
		throw new Error("Database logger deletion failed.");
	}
} catch (CaughtError) {
	vecInventoryErrors.push(CaughtError);
} finally {
	try {
		if (!InventoryLogManager.UnloadLogManager()) {
			throw new Error("Inventory logger cleanup failed.");
		}
	} catch (CaughtError) {
		vecInventoryErrors.push(CaughtError);
	}
}

if (vecInventoryErrors.length === 1) {
	throw vecInventoryErrors[0];
}

if (vecInventoryErrors.length > 1) {
	throw new AggregateError(vecInventoryErrors, "Inventory logging or cleanup failed.");
}
```

The query logger's full name is `inventory.database.query`. Deleting `database` clears its descendant registries before removing it from the parent registry. Existing references keep their parent links and can still log through the original root.

## `LogManager`

### Construction

Signature: `new LogManager(strLoggerName = "sourcejs", LoggerOptions = {})`.

`LoggerOptions` must be a non-null, non-array object. The constructor reads the own properties listed below. An absent, `undefined`, or `null` level or area option selects its default. File and format options default on omission or `undefined`. A supplied own `Prefix` must be a string.

| Option | Type | Default | Meaning |
| --- | --- | --- | --- |
| `Prefix` | `string` | `""` | Runtime-output prefix. |
| [`LogLevel`](#loglevel) | safe integer or object/function with `GetInteger()` | `LogLevel.INFO` | Live minimum-level source. |
| `LogAreas` | safe integer or object/function with `GetInteger()` | `LogArea.CONSOLE` | Live area-mask source. |
| `FilePath` | `string \| null` | `null` | Non-empty absolute or log-root-relative path. `.log` is appended when absent. |
| `LogRecordFormat` | `string \| null` | `null` | Record format. Use `null` for the default. |
| `LogDateFormat` | `string \| null` | `null` | Timestamp format. Use `null` for the default. |

### Writable properties and sources

| Member | Type | Behavior |
| --- | --- | --- |
| `ValueLogLevelSource` | safe integer or object/function with `GetInteger()` | Gets or sets the unresolved live level source. |
| `ValueLogAreasSource` | safe integer or object/function with `GetInteger()` | Gets or sets the unresolved live area source. |
| [`LogLevel`](#loglevel) | safe integer on read, integer or source on assignment | Stores the source and resolves it on every read. |
| `LogAreas` | safe integer on read, integer or source on assignment | Stores the source and resolves it on every read. |
| `FilePath` | writable `string \| null` | Normalizes extension and root on every write. |
| `LogRecordFormat` | writable `string \| null` | Stores the format or selects the default with `null`. |
| `LogDateFormat` | writable `string \| null` | Stores the format or selects the default with `null`. |

Level and area sources are stored as supplied. Validation happens when a read or log call resolves the integer value. File and format setters validate immediately. The logger prefixes relative paths with `LOG_ROOT`, leaving any `..` segments in the path. An existing `.log` suffix is matched case-insensitively.

`UnloadLogManager()` validates and clears the child tree and returns `true`. It can throw for a corrupted tree. The manager remains usable for logging with its existing settings and file path.

### Live ConVar-backed threshold

A safe integer provides a fixed threshold. For a live threshold, supply a source with `GetInteger()`. This adapter reads the engine's integer value of `developer` and selects `DEBUG` when it is positive or `INFO` otherwise.

```js
const { GetConVarInteger } = require("cvars");
const { LogArea, LogLevel, LogManager } = require("loggers");

const DeveloperLogLevelSource = {
	GetInteger() {
		return (GetConVarInteger("developer") > 0) ? LogLevel.DEBUG : LogLevel.INFO;
	},
};
const DiagnosticLogManager = new LogManager("diagnostics", { LogLevel: DeveloperLogLevelSource, LogAreas: LogArea.CONSOLE });
const vecDiagnosticErrors = [];

try {
	const nDeveloperLogLevel = DeveloperLogLevelSource.GetInteger();
	const bDiagnosticRecordLogged = DiagnosticLogManager.LogDebug("Developer log level is %d.", nDeveloperLogLevel);
	const bExpectedDiagnosticRecordLogged = LogLevel.DEBUG >= nDeveloperLogLevel;
	if (bDiagnosticRecordLogged !== bExpectedDiagnosticRecordLogged) {
		throw new Error(`Debug routing disagrees with live threshold ${nDeveloperLogLevel}.`);
	}
} catch (CaughtError) {
	vecDiagnosticErrors.push(CaughtError);
} finally {
	try {
		if (!DiagnosticLogManager.UnloadLogManager()) {
			throw new Error("Diagnostic logger cleanup failed.");
		}
	} catch (CaughtError) {
		vecDiagnosticErrors.push(CaughtError);
	}
}

if (vecDiagnosticErrors.length === 1) {
	throw vecDiagnosticErrors[0];
}

if (vecDiagnosticErrors.length > 1) {
	throw new AggregateError(vecDiagnosticErrors, "Diagnostic logging or cleanup failed.");
}
```

Each level check calls `GetInteger()` again, so a change to `developer` affects subsequent records. Keep adapters short and return a safe integer synchronously.

### Reconfigure a manager safely

```js
const { DoesFileExist, RemoveFile } = require("filesystem");
const { GetGlobalVariables } = require("globals");
const { LogArea, LogLevel, LogManager } = require("loggers");

const GlobalVariables = GetGlobalVariables();
const RotatingLogManager = new LogManager("rounds");
const vecRotatingErrors = [];
let strRotatingFilePath = null;
let bOwnRotatingFile = false;

try {
	RotatingLogManager.LogLevel = LogLevel.WARNING;
	RotatingLogManager.LogAreas = LogArea.CONSOLE | LogArea.SCRIPT;
	RotatingLogManager.FilePath = "examples/rounds/current";
	RotatingLogManager.LogRecordFormat = "{Timestamp}|{LoggerName}|{LevelName}|{Message}";
	RotatingLogManager.LogDateFormat = "yyyy-MM-dd HH:mm:ss.SSS";

	strRotatingFilePath = RotatingLogManager.FilePath;
	if (DoesFileExist(strRotatingFilePath)) {
		throw new Error(`Refusing to append to existing file: ${strRotatingFilePath}.`);
	}

	bOwnRotatingFile = true;
	if (!RotatingLogManager.LogWarning("Map %s reached tick %d.", GlobalVariables.MapName, GlobalVariables.TickCount)) {
		throw new Error("Rotating warning was unexpectedly filtered.");
	}
} catch (CaughtError) {
	vecRotatingErrors.push(CaughtError);
} finally {
	try {
		if (!RotatingLogManager.UnloadLogManager()) {
			throw new Error("Rotating logger cleanup failed.");
		}
	} catch (CaughtError) {
		vecRotatingErrors.push(CaughtError);
	}

	try {
		if (bOwnRotatingFile && DoesFileExist(strRotatingFilePath) && !RemoveFile(strRotatingFilePath)) {
			throw new Error(`Failed to remove ${strRotatingFilePath}.`);
		}
	} catch (CaughtError) {
		vecRotatingErrors.push(CaughtError);
	}
}

if (vecRotatingErrors.length === 1) {
	throw vecRotatingErrors[0];
}

if (vecRotatingErrors.length > 1) {
	throw new AggregateError(vecRotatingErrors, "Rotating logging or cleanup failed.");
}
```

## `ROOT_LOGGER`

`ROOT_LOGGER` is the live `LogManager` used by the top-level helpers. It starts with the name `sourcejs`, level `LogLevel.DEBUG`, and area `LogArea.CONSOLE`.

Modules in the same plugin context share the root. Capture and restore its source objects when temporarily overriding the level or areas, so live configuration keeps working afterward.

```js
const { LogArea, LogDebug, LogLevel, ROOT_LOGGER } = require("loggers");

const ValuePreviousLogLevelSource = ROOT_LOGGER.ValueLogLevelSource;
const ValuePreviousLogAreasSource = ROOT_LOGGER.ValueLogAreasSource;
const vecRootErrors = [];

try {
	ROOT_LOGGER.LogLevel = LogLevel.DEBUG;
	ROOT_LOGGER.LogAreas = LogArea.CONSOLE;

	if ((ROOT_LOGGER.LogLevel !== LogLevel.DEBUG) || (ROOT_LOGGER.LogAreas !== LogArea.CONSOLE) || !LogDebug("Temporary diagnostic mode enabled.")) {
		throw new Error("Temporary root logger configuration failed.");
	}
} catch (CaughtError) {
	vecRootErrors.push(CaughtError);
} finally {
	try {
		ROOT_LOGGER.LogLevel = ValuePreviousLogLevelSource;
		if (ROOT_LOGGER.ValueLogLevelSource !== ValuePreviousLogLevelSource) {
			throw new Error("Root logger level restoration failed.");
		}
	} catch (CaughtError) {
		vecRootErrors.push(CaughtError);
	}

	try {
		ROOT_LOGGER.LogAreas = ValuePreviousLogAreasSource;
		if (ROOT_LOGGER.ValueLogAreasSource !== ValuePreviousLogAreasSource) {
			throw new Error("Root logger area restoration failed.");
		}
	} catch (CaughtError) {
		vecRootErrors.push(CaughtError);
	}
}

if (vecRootErrors.length === 1) {
	throw vecRootErrors[0];
}

if (vecRootErrors.length > 1) {
	throw new AggregateError(vecRootErrors, "Root logging or restoration failed.");
}
```

Use child deletion for a feature's own logger. `ROOT_LOGGER.UnloadLogManager()` clears the entire child hierarchy for the plugin context.

## Formatting

Formatted calls support the following tokens.

| Token | Conversion |
| --- | --- |
| `%s` | JavaScript string conversion. |
| `%d`, `%i` | Finite number truncated toward zero. |
| `%f` | Finite number without truncation. |
| `%j`, `%o`, `%O` | Strings remain unquoted. Other values use the JSON-like conversion below. |
| `%%` | Literal percent sign without consuming an argument. |

Unknown tokens and tokens missing an argument remain literal. `%%` produces one percent sign even without format arguments. Extra arguments use the same conversion as the JSON-like tokens and are appended with spaces. That conversion uses an `Error` stack or message, decimal text for a primitive `bigint`, and `JSON.stringify()` for other non-string values. If serialization returns `undefined`, it falls back to `String()`. Cyclic objects and objects containing `bigint` can raise a serialization error.

```js
const { GetAllPlayers } = require("filters/players");
const { GetGlobalVariables } = require("globals");
const { LogArea, LogLevel, LogManager } = require("loggers");

const vecCurrentPlayers = GetAllPlayers();
if (vecCurrentPlayers.length === 0) {
	throw new Error("Formatting example requires a connected player.");
}

const CurrentPlayer = vecCurrentPlayers[0];
const GlobalVariables = GetGlobalVariables();
const FormatLogManager = new LogManager("format", { LogLevel: LogLevel.DEBUG, LogAreas: LogArea.CONSOLE });
const vecFormatErrors = [];

try {
	if (!FormatLogManager.LogInfo(
		"Player %s has %d health at %f ms frame time, state %j, progress 100%%.",
		CurrentPlayer.Name, CurrentPlayer.Health, GlobalVariables.AbsoluteFrameTime * 1000,
		{ Dead: CurrentPlayer.Dead, FakeClient: CurrentPlayer.FakeClient })) {
		throw new Error("Format logger record was unexpectedly filtered.");
	}
} catch (CaughtError) {
	vecFormatErrors.push(CaughtError);
} finally {
	try {
		if (!FormatLogManager.UnloadLogManager()) {
			throw new Error("Format logger cleanup failed.");
		}
	} catch (CaughtError) {
		vecFormatErrors.push(CaughtError);
	}
}

if (vecFormatErrors.length === 1) {
	throw vecFormatErrors[0];
}

if (vecFormatErrors.length > 1) {
	throw new AggregateError(vecFormatErrors, "Formatting or cleanup failed.");
}
```

The default file record format is `{Timestamp} - {LoggerName}\t-\t{LevelName}\t{Message}`. Record templates support `{Name}` and Python-style `%(Name)s` forms for the case-sensitive names `Timestamp`, `LoggerName`, `LevelName`, and `Message`. The formatter expands tokens in the template. Substituted values preserve any token-like text and `$` sequences literally.

Date formats accept `yyyy`, `MM`, `dd`, `HH`, `mm`, `ss`, and `SSS`, plus `%Y`, `%m`, `%d`, `%H`, `%M`, and `%S`.

## Daily SourceJS logs

SourceJS mirrors native information, warning, and error records to the console and `addons/sourcejs/logs/SourceJS-YYYY-MM-DD.log`. Filenames and timestamps use UTC. A restart or reload on the same day appends to the existing file. The first record after midnight opens the next day's file, and earlier files are kept.

If opening or writing a daily file fails, SourceJS reports the error and continues logging to the console. It tries the next daily file when the UTC date changes. Reloading retries immediately.

File logging starts once SourceJS resolves its add-on directory. Earlier startup diagnostics go to the console. The `sjs` help text goes to the server console and RCON, while an unknown-command warning also reaches the daily log. SourceJS owns this daily routing independently of `-condebug` and `LogArea.SCRIPT`.

JavaScript exceptions reported by the runtime go to the server console and main daily log. SourceJS also appends a copy to `addons/sourcejs/logs/SourceJS-JavaScriptExceptions-YYYY-MM-DD.log`, created on the day's first reported exception. A load-time `SyntaxError` reports where parsing stopped. An execution-time `ReferenceError` includes the script, line, column, and stack where available. Detailed exception records stay on the server.

The dedicated file records exceptions caught by the runtime during loading or execution. V8's syntax error location is where detection occurred, which can follow the missing delimiter. Keep credentials out of exception messages and check logs before sharing them.

## File ownership

`LogArea.SCRIPT` appends each record synchronously through `SourceFile`. [Filesystem API](filesystem.md)

1. Ensure the parent directory.
2. Open the file in append-text mode.
3. Write the UTF-8 record with a final newline and require the complete byte count. Flush only after a complete write.
4. Close the opened handle even when writing or flushing fails.
5. Propagate a single failure unchanged. If both the operation and close fail, throw `AggregateError` with the operation error first.

A short write throws and may leave bytes in the file. The byte count covers the UTF-8 input to the filesystem API, including multibyte characters, embedded NUL characters, and the final newline.

The file record uses the formatted message before the runtime-output prefix is added. A `null` `FilePath` disables the script file destination. Relative paths resolve from `LOG_ROOT`. [Paths API](paths.md)

A call that passes severity filtering formats the record before routing, even with no file destination. The native output runs first. If it throws, the append is skipped. A later file error can leave the native record already delivered. Use disposable files you control for the examples.

```js
const { DoesFileExist, RemoveFile } = require("filesystem");
const { GetAllPlayers } = require("filters/players");
const { LogArea, LogLevel, LogManager } = require("loggers");
const { GetActiveWeapon } = require("players");
const { GetWeaponName } = require("weapons");

const vecCurrentPlayers = GetAllPlayers();
if (vecCurrentPlayers.length === 0) {
	throw new Error("Transaction logging example requires a connected player.");
}

const CurrentPlayer = vecCurrentPlayers[0];
const ActiveWeapon = GetActiveWeapon(CurrentPlayer);
const strWeaponName = (ActiveWeapon === null) ? "" : GetWeaponName(ActiveWeapon);
const strActiveWeaponName = (strWeaponName.length === 0) ? "none" : strWeaponName;
const TransactionLogManager = new LogManager("economy.transactions", {
	LogLevel: LogLevel.INFO,
	LogAreas: LogArea.SCRIPT,
	FilePath: "examples/economy/transactions.log",
	LogRecordFormat: "%(Timestamp)s|%(LevelName)s|%(Message)s",
	LogDateFormat: "%Y-%m-%d %H:%M:%S",
});
const strTransactionFilePath = TransactionLogManager.FilePath;
const vecTransactionErrors = [];
let bOwnTransactionFile = false;

try {
	if (DoesFileExist(strTransactionFilePath)) {
		throw new Error(`Refusing to append to existing file: ${strTransactionFilePath}.`);
	}

	bOwnTransactionFile = true;
	if (!TransactionLogManager.LogInfo("Current weapon %s belongs to account %s.", strActiveWeaponName, CurrentPlayer.NetworkID)) {
		throw new Error("Transaction record was unexpectedly filtered.");
	}
} catch (CaughtError) {
	vecTransactionErrors.push(CaughtError);
} finally {
	try {
		if (!TransactionLogManager.UnloadLogManager()) {
			throw new Error("Transaction logger cleanup failed.");
		}
	} catch (CaughtError) {
		vecTransactionErrors.push(CaughtError);
	}

	try {
		if (bOwnTransactionFile && DoesFileExist(strTransactionFilePath) && !RemoveFile(strTransactionFilePath)) {
			throw new Error(`Failed to remove ${strTransactionFilePath}.`);
		}
	} catch (CaughtError) {
		vecTransactionErrors.push(CaughtError);
	}
}

if (vecTransactionErrors.length === 1) {
	throw vecTransactionErrors[0];
}

if (vecTransactionErrors.length > 1) {
	throw new AggregateError(vecTransactionErrors, "Transaction logging or cleanup failed.");
}
```

## Errors and common mistakes

- Construct a root with `LogManager` and supply a parent for `LogInstance`.
- Use a safe integer or a source with `GetInteger()` for a level. Pass finite numbers to `%d`, `%i`, and `%f`.
- Combine areas with bitwise `|`. Any native-output bit selects the same severity sink. Set `FilePath` to enable `LogArea.SCRIPT` output.
- Use `UnloadLogManager()` to clear the child registry. File cleanup is the file owner's responsibility.
- Restore the original sources after a temporary `ROOT_LOGGER` override. Configure the prefix at construction and change root routing through its setters.
- Use hierarchy methods to keep `ChildLoggers` a tree of logger instances. Validation rejects cycles, repeated nodes, and invalid entries.
- Let the native sink supply the severity prefix. A context prefix such as `[Inventory]` identifies the logger.

## Related modules

- Script logs use `SourceFile` handles. [Filesystem API](filesystem.md)
- Relative log paths use `LOG_ROOT`. [Paths API](paths.md)
- `GetConVarInteger()` supplies the native integer value for a live level source. [CVar API](cvars.md)
