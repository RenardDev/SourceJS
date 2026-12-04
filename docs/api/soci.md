# `require("soci")`

> AI processing note: this page covers session ownership, bound SQL
> parameters, result conversion, and callback-based transactions.

`soci` runs each database request on a worker and delivers the result on
the game thread. A runtime shares its limit of 128 outstanding asynchronous
requests across native modules. Blocking requests use a dedicated worker
outside that queue limit. Invalid arguments and rejected submissions throw
synchronously. Database failures go to the callback. SourceJS requires the
SQLite3 and MySQL backends, and uses the MySQL backend for MariaDB servers.
See [SOCI](https://github.com/SOCI/soci).

If an argument or option getter removes the calling JavaScript context,
admission throws before starting the worker or retaining the callback.
This applies in both modes.

The game-frame pump caps its outer drain at the number of completions
ready at entry. Callback work, reentrant delivery, and blocking waits can
take additional game-thread time. A request submitted by a callback can
complete in the same frame.

Each connection has a positive numeric handle owned by the creating
plugin or the main runtime. SourceJS checks ownership when a handle is
used and cleans it up on plugin unload or runtime shutdown. Call
`Close(nSOCISessionHandle, Options, Callback)` to control when the session
closes.

## Contents

- [Import](#import)
- [Exports](#exports)
- [Sessions And Backends](#sessions-and-backends)
- [Parameters](#parameters)
- [Query Results](#query-results)
- [SQLite Workflow](#sqlite-workflow)
- [Transactions](#transactions)
- [Connection Recovery](#connection-recovery)
- [Generated IDs And Sequences](#generated-ids-and-sequences)
- [MySQL And MariaDB Workflow](#mysql-and-mariadb-workflow)
- [Errors Security And Lifecycle](#errors-security-and-lifecycle)
- [Related Modules](#related-modules)

## Import

```js
const {
	Begin,
	Close,
	Commit,
	Connect,
	Execute,
	GetBackendName,
	GetNextSequenceValue,
	IsConnected,
	LastInsertId,
	Query,
	Reconnect,
	Rollback,
} = require("soci");
```

## Exports

| Export | Callback result | Purpose |
| --- | --- | --- |
| `Connect(strSOCIConnectionString, strSOCIBackendName?, Options, Callback)` | Positive integer handle | Opens a session scoped to the current runtime owner. |
| `Close(nSOCISessionHandle, Options, Callback)` | `boolean` | Releases a live handle owned by the caller. Returns `false` through the callback for an absent or foreign-owner handle. |
| `Execute(nSOCISessionHandle, strSQLQuery, Parameters?, Options, Callback)` | `bigint` | Executes a statement and delivers its affected-row count. |
| `Query(nSOCISessionHandle, strSQLQuery, Parameters?, Options, Callback)` | `object[]` | Executes a row-producing statement and delivers all rows. |
| `GetBackendName(nSOCISessionHandle, Options, Callback)` | `string` | Delivers SOCI's name for the active backend. |
| `LastInsertId(nSOCISessionHandle, strSOCITableName, Options, Callback)` | `bigint` | Delivers the backend's most recent generated ID for the table. |
| `GetNextSequenceValue(nSOCISessionHandle, strSOCISequenceName, Options, Callback)` | `bigint` | Delivers the next value from a backend-supported sequence. |
| `Begin(nSOCISessionHandle, Options, Callback)` | `true` | Starts a transaction. |
| `Commit(nSOCISessionHandle, Options, Callback)` | `true` | Commits the active transaction. |
| `Rollback(nSOCISessionHandle, Options, Callback)` | `true` | Rolls back the active transaction. |
| `Reconnect(nSOCISessionHandle, Options, Callback)` | `true` | Reconnects the existing session through SOCI. |
| `IsConnected(nSOCISessionHandle, Options, Callback)` | `boolean` | Reports the session's connection state. |

Each method takes a trailing non-array `Options` object and `Callback`
function. Pass `{}` when using defaults. A missing, `null`, or `undefined`
`Blocking` means `false`. When `true`, the game thread waits for the worker
and invokes the callback before returning. `Callback(RequestError, Result)`
receives `null` as `RequestError` on success. Argument errors throw before
scheduling and database errors go to the callback.

Methods normally return `undefined` in either mode. The callback completes
the request when invoked. Work started by a callback continues under its
own lifetime, even if the callback returns a Promise. The runtime logs a
thrown callback exception.

## Sessions And Backends

```text
Connect(strSOCIConnectionString, strSOCIBackendName?, Options, Callback)
```

Pass a non-empty `strSOCIConnectionString`. With an explicit backend,
use the connection-string form for that backend.

| Database | Backend | Connection-string example |
| --- | --- | --- |
| SQLite3 | `"sqlite3"` | `"dbname=addons/sourcejs/data/plugin.sqlite3"` |
| MySQL | `"mysql"` | `"db=sourcejs user=sourcejs password=<password> host=127.0.0.1 port=3306"` |
| MariaDB | `"mysql"` | The same key/value form accepted by SOCI's MySQL backend. |

If `strSOCIBackendName` is omitted, nullish, or empty, SourceJS calls SOCI's
connection-string-only constructor. SOCI then resolves the backend from
that string.

Each successful `Connect()` creates a session and delivers a new handle as
a JavaScript `number`.

Connection workers synchronize backend registration and retry it on a later
connection if registration throws. `Connect()` validates the V8 result
before inserting a new entry in the game-thread registry. `Close()` releases
the native session on its worker and removes the matching registry entry
after validating the boolean result. A failure converting the close result
can therefore occur after the native session has closed.

Each `nSOCISessionHandle` argument accepts a positive signed 32-bit
`number` or an object whose `Handle` property holds that number. A missing or
malformed handle throws. `Close()` delivers `false` for an unknown or
foreign-owner handle. Other operations reject those handles before scheduling.

Workers serialize individual operations on a session with its mutex.
Acquisition order can differ from submission order. Await dependent
operations and pending work before closing. Keep exclusive use of the
session for the whole transaction, from `Begin()` through `Commit()` or
`Rollback()`.

## Parameters

`Execute()` and `Query()` take a non-empty `strSQLQuery` string. Invalid
arguments or parameters throw before scheduling. The selected backend
reports SQL syntax and execution errors through the callback.

Pass optional `Parameters` after `strSQLQuery` and before `Options` and
`Callback`. The bridge handles these forms.

- `null` or `undefined` binds no parameters.
- An array binds positional values in array order.
- An object binds its own string-named properties by name.
- An empty array or object binds no parameters.

Bound values use these types.

| JavaScript value | SOCI value |
| --- | --- |
| `null` or `undefined` | SQL `NULL` indicator. |
| `boolean` | Integer `1` or `0`. |
| `string` | Text. |
| Integer `number` within the signed 32-bit range | Signed 32-bit integer. |
| Other finite `number` | Double. |
| Signed 64-bit `bigint` | Signed 64-bit integer. |

`NaN`, infinities, objects, nested arrays, binary views, and out-of-range
`bigint` values throw. Use `bigint` to bind a signed 64-bit integer even at
small magnitudes. Finite `number` values outside the signed 32-bit integer
category bind as doubles.

Use non-empty parameter names and the placeholder syntax of the selected
backend. Bind data values as parameters. Select table names, column names,
and sort directions from fixed SQL or a strict allowlist.

Enumeration and reads preserve JavaScript getter exceptions. The bridge
reads each named value before converting its key to text and checks the
current array length for each positional entry. It publishes the converted
parameters only after all entries succeed. Getter side effects can persist
after a failure.

## Query Results

`Query()` delivers a new array of ordinary row objects. Column names become
keys. An unnamed column uses its zero-based position as text. For duplicate
names, the last column wins. Results larger than the maximum unsigned 32-bit
row count fail.

Column names and aliases retain their exact spelling. Use unique PascalCase
aliases for project-owned records and preserve external schema names.

The bridge installs columns and checked array indexes as own data properties
without invoking inherited setters. It publishes the array after every row,
value, and index succeeds. Column names such as `__proto__` are data keys.

The native bindings catch C++ exceptions at the boundary. Argument parsing
and dispatch preserve existing V8 exceptions. If result conversion fails,
the runtime delivers a new callback `Error` and an `undefined` result.

| SOCI column type | JavaScript value |
| --- | --- |
| SQL `NULL` | `null` |
| String | `string` |
| Date/time | `"YYYY-MM-DD HH:MM:SS"` text produced by `strftime`, or an empty string when formatting fails. |
| Double | `number` |
| Integer | `number` |
| Signed or unsigned 64-bit integer | `bigint` |
| Other SOCI type | SOCI string conversion result. |

Affected-row counts, generated IDs, and sequence values use signed 64-bit
`bigint` results. Query results also use `bigint` for unsigned 64-bit columns.

## SQLite Workflow

The workflow opens SQLite, creates a fixed schema, inserts a player with
named parameters, and reads the row by its generated ID.

```js
const {
	Close,
	Connect,
	Execute,
	GetBackendName,
	IsConnected,
	LastInsertId,
	Query,
} = require("soci");

function AwaitSOCIRequest(Options, StartRequest) {
	return new Promise((Resolve, Reject) => {
		StartRequest(Options, (RequestError, Result) => {
			if (RequestError !== null) {
				Reject(RequestError);
				return;
			}

			Resolve(Result);
		});
	});
}

async function StoreSQLitePlayer(strSOCIConnectionString, strPlayerName, nScore) {
	if ((typeof strPlayerName !== "string") || (strPlayerName.length === 0) || !Number.isSafeInteger(nScore)) {
		throw new TypeError("A non-empty player name and safe integer score are required.");
	}

	const nSOCISessionHandle = await AwaitSOCIRequest({}, (Options, Callback) => Connect(strSOCIConnectionString, "sqlite3", Options, Callback));
	let WorkflowResult = null;
	let OperationError = null;
	let bOperationFailed = false;

	try {
		await AwaitSOCIRequest({}, (Options, Callback) => Execute(nSOCISessionHandle, "CREATE TABLE IF NOT EXISTS SourceJSPlayers (ID INTEGER PRIMARY KEY AUTOINCREMENT, Name TEXT NOT NULL, Score INTEGER NOT NULL)", Options, Callback));

		const nAffectedRowCount = await AwaitSOCIRequest({}, (Options, Callback) => Execute(nSOCISessionHandle, "INSERT INTO SourceJSPlayers (Name, Score) VALUES (:Name, :Score)", { Name: strPlayerName, Score: nScore }, Options, Callback));
		const nInsertID = await AwaitSOCIRequest({}, (Options, Callback) => LastInsertId(nSOCISessionHandle, "SourceJSPlayers", Options, Callback));
		const vecRows = await AwaitSOCIRequest({}, (Options, Callback) => Query(nSOCISessionHandle, "SELECT ID, Name, Score FROM SourceJSPlayers WHERE ID = :ID", { ID: nInsertID }, Options, Callback));
		WorkflowResult = {
			Connected: await AwaitSOCIRequest({}, (Options, Callback) => IsConnected(nSOCISessionHandle, Options, Callback)),
			AffectedRowCount: nAffectedRowCount,
			InsertID: nInsertID,
			BackendName: await AwaitSOCIRequest({}, (Options, Callback) => GetBackendName(nSOCISessionHandle, Options, Callback)),
			Rows: vecRows,
		};
	} catch (RequestError) {
		OperationError = RequestError;
		bOperationFailed = true;
	}

	try {
		const bClosed = await AwaitSOCIRequest({}, (Options, Callback) => Close(nSOCISessionHandle, Options, Callback));
		if (bClosed !== true) {
			throw new Error("Close did not confirm release of the SQLite session.");
		}
	} catch (CloseError) {
		const vecErrors = bOperationFailed ? [OperationError, CloseError] : [CloseError];
		const CompletionError = new AggregateError(vecErrors, "SQLite workflow could not confirm session cleanup.", { cause: bOperationFailed ? OperationError : CloseError });
		CompletionError.SessionHandle = nSOCISessionHandle;
		throw CompletionError;
	}

	if (bOperationFailed) {
		throw OperationError;
	}

	return WorkflowResult;
}

module.exports = { StoreSQLitePlayer };
```

Choose a database the plugin owns through `strSOCIConnectionString`,
such as `"dbname=addons/sourcejs/data/my-plugin.sqlite3"`.

After connecting, the workflow attempts `Close()` once even if later work
fails. Confirmed cleanup preserves the original failure. If cleanup cannot
be confirmed, `AggregateError` carries the failures and `SessionHandle`.
Investigate the handle in its owner context, since result conversion can fail
after the native close. A later metadata or cleanup failure can occur after
the insert commits.

## Transactions

`Begin()`, `Commit()`, and `Rollback()` each take a session, `Options`, and
`Callback`. They deliver `true` when SOCI succeeds. The caller coordinates
the transaction and explicitly rolls back if work fails.

The transfer binds positional parameters and checks both affected-row counts
before committing. If rollback also fails, `AggregateError` carries both
failures and uses the original one as its cause.

Pass positive signed 64-bit `bigint` values for `unSourceID` and
`unDestinationID`, matching the generated ID type. `unAmount` is a positive
safe-integer `number`. Validation runs before `Begin()`.

```js
const {
	Begin,
	Commit,
	Execute,
	Rollback,
} = require("soci");

function AwaitSOCIRequest(Options, StartRequest) {
	return new Promise((Resolve, Reject) => {
		StartRequest(Options, (RequestError, Result) => {
			if (RequestError !== null) {
				Reject(RequestError);
				return;
			}

			Resolve(Result);
		});
	});
}

async function TransferScore(nSOCISessionHandle, unSourceID, unDestinationID, unAmount) {
	const nMaximumSQLInteger = (1n << 63n) - 1n;

	if ((typeof unSourceID !== "bigint") || (unSourceID <= 0n) || (unSourceID > nMaximumSQLInteger)
		|| (typeof unDestinationID !== "bigint") || (unDestinationID <= 0n) || (unDestinationID > nMaximumSQLInteger)
		|| !Number.isSafeInteger(unAmount) || (unAmount <= 0)) {
		throw new TypeError("Player IDs must be positive signed 64-bit BigInts, and the amount must be a positive safe integer.");
	}

	await AwaitSOCIRequest({}, (Options, Callback) => Begin(nSOCISessionHandle, Options, Callback));

	try {
		const nRemovedRowCount = await AwaitSOCIRequest({}, (Options, Callback) => Execute(nSOCISessionHandle, "UPDATE SourceJSPlayers SET Score = Score - :Amount WHERE ID = :ID AND Score >= :Minimum", [unAmount, unSourceID, unAmount], Options, Callback));
		const nAddedRowCount = await AwaitSOCIRequest({}, (Options, Callback) => Execute(nSOCISessionHandle, "UPDATE SourceJSPlayers SET Score = Score + :Amount WHERE ID = :ID", [unAmount, unDestinationID], Options, Callback));
		if ((nRemovedRowCount !== 1n) || (nAddedRowCount !== 1n)) {
			throw new Error("Score transfer did not update both players.");
		}

		const bCommitted = await AwaitSOCIRequest({}, (Options, Callback) => Commit(nSOCISessionHandle, Options, Callback));

		return {
			Committed: bCommitted,
			AddedRowCount: nAddedRowCount,
			RemovedRowCount: nRemovedRowCount,
		};
	} catch (TransactionError) {
		try {
			await AwaitSOCIRequest({}, (Options, Callback) => Rollback(nSOCISessionHandle, Options, Callback));
		} catch (RollbackError) {
			throw new AggregateError([TransactionError, RollbackError], "Score transfer failed and rollback also failed.", { cause: TransactionError });
		}

		throw TransactionError;
	}
}

module.exports = { TransferScore };
```

Use the session exclusively for this sequence. The caller owns cleanup
after the transfer. If rollback fails, recover or close the session before
using it again. Schema changes and transaction isolation follow the chosen
database backend.

## Connection Recovery

`IsConnected()` reports the connection state through its callback.
`Reconnect()` uses the session's existing handle and connection parameters.
It delivers `true` when the backend reconnects. Both methods take `Options`
and `Callback`.

```js
const {
	IsConnected,
	Reconnect,
} = require("soci");

function AwaitSOCIRequest(Options, StartRequest) {
	return new Promise((Resolve, Reject) => {
		StartRequest(Options, (RequestError, Result) => {
			if (RequestError !== null) {
				Reject(RequestError);
				return;
			}

			Resolve(Result);
		});
	});
}

async function EnsureSessionConnection(nSOCISessionHandle) {
	if (await AwaitSOCIRequest({}, (Options, Callback) => IsConnected(nSOCISessionHandle, Options, Callback)) === true) {
		return false;
	}

	await AwaitSOCIRequest({}, (Options, Callback) => Reconnect(nSOCISessionHandle, Options, Callback));

	const bConnected = await AwaitSOCIRequest({}, (Options, Callback) => IsConnected(nSOCISessionHandle, Options, Callback));
	if (bConnected !== true) {
		throw new Error("The SOCI session remained disconnected after Reconnect().");
	}

	return true;
}

module.exports = { EnsureSessionConnection };
```

`false` means the session was already connected. `true` means the helper
reconnected and observed a connected session. Reconnect restores the
connection for future work. A write that reported failure can have taken
effect, so check its outcome before replaying it.

## Generated IDs And Sequences

`LastInsertId(nSOCISessionHandle, strSOCITableName, Options, Callback)` and
`GetNextSequenceValue(nSOCISessionHandle, strSOCISequenceName, Options, Callback)`
delegate to the selected backend. Pass non-empty identifiers from the
application schema. If the backend lacks the operation, the callback
receives an error.

```js
const {
	GetBackendName,
	GetNextSequenceValue,
} = require("soci");

function AwaitSOCIRequest(Options, StartRequest) {
	return new Promise((Resolve, Reject) => {
		StartRequest(Options, (RequestError, Result) => {
			if (RequestError !== null) {
				Reject(RequestError);
				return;
			}

			Resolve(Result);
		});
	});
}

async function ReserveSequenceValue(nSOCISessionHandle, strSOCISequenceName) {
	if ((typeof strSOCISequenceName !== "string") || (strSOCISequenceName.length === 0)) {
		throw new TypeError("A non-empty sequence name is required.");
	}

	return {
		SequenceValue: await AwaitSOCIRequest({}, (Options, Callback) => GetNextSequenceValue(nSOCISessionHandle, strSOCISequenceName, Options, Callback)),
		BackendName: await AwaitSOCIRequest({}, (Options, Callback) => GetBackendName(nSOCISessionHandle, Options, Callback)),
	};
}

module.exports = { ReserveSequenceValue };
```

SQLite and MySQL/MariaDB commonly use auto-increment IDs and
`LastInsertId()`. Use `GetNextSequenceValue()` when the connected backend
and schema provide named sequences. If the later `GetBackendName()` request
fails, the sequence may already have advanced. Retrying can consume another
value.

## MySQL And MariaDB Workflow

MariaDB uses the `"mysql"` backend name. Supply a connection string at
runtime. The workflow inserts a JSON audit payload into a fixed table and
returns the stored row.

```js
const {
	Close,
	Connect,
	Execute,
	GetBackendName,
	LastInsertId,
	Query,
} = require("soci");

function AwaitSOCIRequest(Options, StartRequest) {
	return new Promise((Resolve, Reject) => {
		StartRequest(Options, (RequestError, Result) => {
			if (RequestError !== null) {
				Reject(RequestError);
				return;
			}

			Resolve(Result);
		});
	});
}

async function InsertMariaDBAudit(strSOCIConnectionString, strEventName, Payload) {
	const unMaximumEventNameLength = 128;

	if ((typeof strEventName !== "string") || (strEventName.length === 0) || (strEventName.length > unMaximumEventNameLength)) {
		throw new TypeError(`An audit event name containing 1 through ${unMaximumEventNameLength} UTF-16 code units is required.`);
	}

	const strPayloadJSON = JSON.stringify(Payload);
	if (typeof strPayloadJSON !== "string") {
		throw new TypeError("The audit payload must have a JSON representation.");
	}

	const nSOCISessionHandle = await AwaitSOCIRequest({}, (Options, Callback) => Connect(strSOCIConnectionString, "mysql", Options, Callback));
	let WorkflowResult = null;
	let OperationError = null;
	let bOperationFailed = false;

	try {
		await AwaitSOCIRequest({}, (Options, Callback) => Execute(nSOCISessionHandle, `CREATE TABLE IF NOT EXISTS SourceJSAudit (ID BIGINT NOT NULL AUTO_INCREMENT PRIMARY KEY, EventName VARCHAR(${unMaximumEventNameLength}) NOT NULL, PayloadJSON LONGTEXT NOT NULL)`, Options, Callback));

		const nAffectedRowCount = await AwaitSOCIRequest({}, (Options, Callback) => Execute(nSOCISessionHandle, "INSERT INTO SourceJSAudit (EventName, PayloadJSON) VALUES (:EventName, :PayloadJSON)", { EventName: strEventName, PayloadJSON: strPayloadJSON }, Options, Callback));
		const nInsertID = await AwaitSOCIRequest({}, (Options, Callback) => LastInsertId(nSOCISessionHandle, "SourceJSAudit", Options, Callback));
		const vecRows = await AwaitSOCIRequest({}, (Options, Callback) => Query(nSOCISessionHandle, "SELECT ID, EventName, PayloadJSON FROM SourceJSAudit WHERE ID = :ID", { ID: nInsertID }, Options, Callback));
		WorkflowResult = {
			AffectedRowCount: nAffectedRowCount,
			InsertID: nInsertID,
			BackendName: await AwaitSOCIRequest({}, (Options, Callback) => GetBackendName(nSOCISessionHandle, Options, Callback)),
			Rows: vecRows,
		};
	} catch (RequestError) {
		OperationError = RequestError;
		bOperationFailed = true;
	}

	try {
		const bClosed = await AwaitSOCIRequest({}, (Options, Callback) => Close(nSOCISessionHandle, Options, Callback));
		if (bClosed !== true) {
			throw new Error("Close did not confirm release of the MariaDB session.");
		}
	} catch (CloseError) {
		const vecErrors = bOperationFailed ? [OperationError, CloseError] : [CloseError];
		const CompletionError = new AggregateError(vecErrors, "MariaDB audit could not confirm session cleanup.", { cause: bOperationFailed ? OperationError : CloseError });
		CompletionError.SessionHandle = nSOCISessionHandle;
		throw CompletionError;
	}

	if (bOperationFailed) {
		throw OperationError;
	}

	return WorkflowResult;
}

module.exports = { InsertMariaDBAudit };
```

`JSON.stringify()` errors and unsupported top-level values reject the
workflow before opening a connection. Use versioned migrations for changes
to the schema.

The table uses a signed `BIGINT` ID to match `LastInsertId()`. Follow the
same close and handle recovery rules as in the SQLite workflow. A later
query, metadata, or cleanup error can occur after the insert commits.
Character-set and backend failures arrive through the native callback.

## Errors Security And Lifecycle

Validation and queue failures throw synchronously. SOCI failures reach the
error-first callback. The examples adapt that callback to Promise rejection.

- Requests require a registered SourceJS context. A plugin uses its own
  owner scope, and the main runtime uses a dedicated scope.
- Workers execute requests. The runtime delivers callbacks on the game
  thread. Blocking waits on that thread, so reserve it for work outside
  hot callbacks.
- Bind player text and request values as SQL parameters. Use fixed or
  allowlisted table and column names. Keep credentials out of logs.
- After a successful connect, attempt
  `Close(nSOCISessionHandle, Options, Callback)` on each workflow exit and
  check its result. Preserve work and cleanup failures, and retain an
  unconfirmed handle for owner recovery.
- Keep transactions short and handle rollback failure separately. Treat
  returned rows as query snapshots.
- Handle exhaustion during result conversion causes `Connect()` to report
  an error through its callback.

Session handles last for their owner context. Plugin unload releases its
sessions, and runtime shutdown releases main-runtime sessions. Obtain new
handles after plugin reload.

Use separate sessions for independent work and sequence dependent statements
through callbacks. Context unload discards pending callbacks. Running workers
can continue, and shutdown joins them before disposing the JavaScript
environment. Configure bounded database waits so teardown can finish.

## Related Modules

- [`settings/storage`](settings-storage.md) builds typed persistent settings namespaces on top of SOCI.
- [`redis`](redis.md) provides asynchronous redis++ connections and Redis data structures through required options and callbacks.
- [`cpr`](cpr.md) provides asynchronous HTTP/HTTPS requests with text and raw-byte response bodies through required options and callbacks.
