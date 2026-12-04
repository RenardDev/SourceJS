# `require("storage")`

## `CreateStorage`

Use `CreateStorage(strConnectionString, Configuration = {})` to create a
bounded pool. Sessions open on demand and return to the idle pool after
successful operations. `Configuration.Backend` defaults to `"sqlite3"`.
`Configuration.MaximumConnections` accepts integers from 1 to 32 and defaults
to 4. PostgreSQL requires a configured SOCI PostgreSQL backend. Use a SQLite
file when several sessions must share data. See [SOCI](soci.md).

| Method | Result |
| --- | --- |
| `Storage.Query(strSQL, Parameters, Options, Callback)` | Array of matching rows. |
| `Storage.Execute(strSQL, Parameters, Options, Callback)` | Native affected-row count as `bigint`. |
| `Storage.Transaction(vecStatements, Options, Callback)` | Ordered results on one session. Each statement contains `SQL`, optional `Parameters`, and optional boolean `FetchRows`. With `FetchRows: true`, the result is a row array. Other statements produce affected-row counts. A failed operation triggers a rollback attempt. |
| `Storage.Migrate(vecMigrations, Options, Callback)` | Applied versions as `bigint` values. Use one ordered history per database. Each entry contains an increasing positive safe-integer `Version` and its `Statements`. |
| `Storage.Backup(strDestination, Options, Callback)` | SQLite backup via `VACUUM INTO`, with the native execution count as result. Supply a new trusted path. |
| `Storage.InitializeRecords(Options, Callback)` | Creates the versioned record table and delivers the native execution count. |
| `Storage.GetRecord(strScope, strKey, Options, Callback)` | `{ Value, Version }` with a decoded JSON value and a `bigint` version, or `null` if absent. |
| `Storage.CompareAndSetRecord(strScope, strKey, Value, nExpectedVersion, Options, Callback)` | `true` when the version matches and the write succeeds, or `false` when it does not match. Use `-1n` to insert only if absent. Available for SQLite and PostgreSQL. The encoded JSON body is limited to 262,144 UTF-16 code units. |
| `Storage.Close(Options, Callback)` | Closes idle sessions and delivers a boolean indicating whether all sessions closed. Wait for active requests before closing. |

Requests return `undefined` and complete through an error-first callback.
If rollback or session cleanup fails while handling a request failure, the
callback receives an `AggregateError` with the original failure first. A
session that failed to close stays available for `Storage.Close()` to retry.
A saturated pool reports an error through that callback. Reserve
`Blocking: true` for controlled startup work. Bind player-controlled SQL
data as parameters. Close the pool when it is no longer needed.

```js
const { CreateStorage } = require("storage");

function PrepareStorage(strConnectionString, Callback) {
	if (typeof Callback !== "function") {
		throw new TypeError("A storage completion callback is required.");
	}

	const Storage = CreateStorage(strConnectionString);
	Storage.Migrate([
		{ Version: 1, Statements: [{ SQL: "CREATE TABLE IF NOT EXISTS scores (name TEXT PRIMARY KEY, score INTEGER NOT NULL)" }] },
	], {}, (RequestError, vecVersions) => Callback(RequestError, Storage, vecVersions));
}

exports.PrepareStorage = PrepareStorage;
```

`PrepareStorage()` passes `(RequestError, Storage, vecVersions)` to its
callback. It forwards the pool even if migration fails, so the caller
can close it during cleanup.
