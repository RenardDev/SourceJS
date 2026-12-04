"use strict";

const { Begin, Close, Commit, Connect, Execute, Query, Rollback } = require("soci");

const g_unMaximumConnections = 32;
const g_unMaximumStatements = 128;
const g_unMaximumMigrationCount = 128;
const g_unMaximumPayloadCodeUnitCount = 262_144;
const g_nUnversioned = -1n;
const g_unMaximumMigrationStatements = 256;

function RequireRequest(Options, Callback) {
	if ((Options === null) || (typeof Options !== "object") || Array.isArray(Options) || (typeof Callback !== "function")) {
		throw new TypeError("Storage requests require Options and Callback.");
	}
}

function CallNative(InvokeNative, Callback) {
	let bCompleted = false;
	const Complete = (RequestError, Result) => {
		if (bCompleted) {
			return;
		}

		bCompleted = true;
		Callback(RequestError, Result);
	};

	try {
		InvokeNative(Complete);
	} catch (Failure) {
		if (bCompleted) {
			throw Failure;
		}

		Complete(Failure);
	}
}

function RunStatements(hSession, vecStatements, Options, Callback) {
	const vecResults = [];
	const CompleteStatement = (RequestError, Result) => {
		if (RequestError) {
			Callback(RequestError);
			return;
		}

		vecResults.push(Result);
		RunNext();
	};

	function RunNext() {
		if (vecResults.length === vecStatements.length) {
			Callback(null, vecResults);
			return;
		}

		const Statement = vecStatements[vecResults.length];
		const RunStatement = Statement.FetchRows ? Query : Execute;
		CallNative((Complete) => RunStatement(hSession, Statement.SQL, Statement.Parameters, Options, Complete), CompleteStatement);
	}

	RunNext();
}

function RunTransaction(hSession, Options, Callback, Operation) {
	CallNative((Complete) => Begin(hSession, Options, Complete), (BeginError) => {
		if (BeginError) {
			Callback(BeginError);
			return;
		}

		const Abort = (RequestError) => {
			CallNative((Complete) => Rollback(hSession, Options, Complete), (RollbackError) => {
				if (RollbackError) {
					Callback(new AggregateError([RequestError, RollbackError], "Storage transaction and rollback failed."));
					return;
				}

				Callback(RequestError);
			});
		};

		CallNative(Operation, (OperationError, Result) => {
			if (OperationError) {
				Abort(OperationError);
				return;
			}

			CallNative((Complete) => Commit(hSession, Options, Complete), (CommitError) => {
				if (CommitError) {
					Abort(CommitError);
					return;
				}

				Callback(null, Result);
			});
		});
	});
}

function CopyStatements(vecStatements) {
	if (!Array.isArray(vecStatements) || (vecStatements.length > g_unMaximumStatements)) {
		throw new RangeError("Storage expects an array of at most 128 statements.");
	}

	return Array.from(vecStatements, (Statement) => {
		if ((Statement === null) || (typeof Statement !== "object") || (typeof Statement.SQL !== "string") || !Statement.SQL.trim()) {
			throw new TypeError("Storage statements require a non-empty SQL string.");
		}

		const Parameters = Statement.Parameters ?? {};

		return {
			SQL: Statement.SQL,
			Parameters: Array.isArray(Parameters) ? [...Parameters] : { ...Parameters },
			FetchRows: Statement.FetchRows === true,
		};
	});
}

function CopyMigrations(vecMigrations) {
	if (!Array.isArray(vecMigrations) || (vecMigrations.length > g_unMaximumMigrationCount)) {
		throw new RangeError("Storage expects an array of at most 128 migrations.");
	}

	const vecSteps = [];
	let unPreviousVersion = 0;
	let unStatementCount = 0;

	for (const Migration of vecMigrations) {
		if ((Migration === null) || (typeof Migration !== "object")
			|| !Number.isSafeInteger(Migration.Version) || (Migration.Version <= unPreviousVersion)) {
			throw new TypeError("Storage migration versions must be positive increasing safe integers.");
		}

		const vecStatements = CopyStatements(Migration.Statements);
		vecStatements.push({
			SQL: "INSERT INTO sourcejs_migrations (version) VALUES (:Version)",
			Parameters: { Version: BigInt(Migration.Version) },
			FetchRows: false,
		});
		unStatementCount += vecStatements.length;
		if (unStatementCount > g_unMaximumMigrationStatements) {
			throw new RangeError("Storage migration batch has too many statements.");
		}

		vecSteps.push({ Version: BigInt(Migration.Version), Statements: vecStatements });
		unPreviousVersion = Migration.Version;
	}

	return vecSteps;
}

function CreateStorage(strConnectionString, Configuration = {}) {
	const unDefaultMaximumConnections = 4;

	const strBackend = Configuration.Backend ?? "sqlite3";
	const unMaximumConnections = Configuration.MaximumConnections ?? unDefaultMaximumConnections;

	if ((typeof strConnectionString !== "string") || !strConnectionString.trim()
		|| (typeof strBackend !== "string") || !strBackend
		|| !Number.isInteger(unMaximumConnections) || (unMaximumConnections < 1) || (unMaximumConnections > g_unMaximumConnections)) {
		throw new TypeError("Invalid storage connection or pool configuration.");
	}

	const vecIdleSessions = [];
	let unSessionCount = 0;
	let unActiveOperations = 0;
	let bClosed = false;
	let bClosing = false;

	function WithSession(Options, Callback, Operation) {
		RequireRequest(Options, Callback);
		if (bClosed || (unActiveOperations >= unMaximumConnections)) {
			Callback(new Error(bClosed ? "Storage is closed." : "Storage connection pool is busy."));
			return;
		}

		++unActiveOperations;
		const UseSession = (hSession) => {
			CallNative((Complete) => Operation(hSession, Complete), (RequestError, Result) => {
				if (!RequestError) {
					vecIdleSessions.push(hSession);
					--unActiveOperations;
					Callback(null, Result);
					return;
				}

				CallNative((Complete) => Close(hSession, Options, Complete), (CloseError, bClosedSession) => {
					--unActiveOperations;
					if (CloseError || !bClosedSession) {
						bClosed = true;
						vecIdleSessions.push(hSession);

						const CleanupFailure = CloseError || new Error("Storage could not close the failed session.");
						Callback(new AggregateError([RequestError, CleanupFailure], "Storage request and session cleanup failed."));
						return;
					}

					--unSessionCount;
					Callback(RequestError);
				});
			});
		};

		if (vecIdleSessions.length > 0) {
			UseSession(vecIdleSessions.pop());
			return;
		}

		++unSessionCount;
		CallNative((Complete) => Connect(strConnectionString, strBackend, Options, Complete), (RequestError, hSession) => {
			if (RequestError) {
				--unSessionCount;
				--unActiveOperations;
				Callback(RequestError);
				return;
			}

			UseSession(hSession);
		});
	}

	return Object.freeze({
		Query(strSQL, Parameters, Options, Callback) {
			WithSession(Options, Callback, (hSession, Complete) => Query(hSession, strSQL, Parameters, Options, Complete));
		},
		Execute(strSQL, Parameters, Options, Callback) {
			WithSession(Options, Callback, (hSession, Complete) => Execute(hSession, strSQL, Parameters, Options, Complete));
		},
		Transaction(vecStatements, Options, Callback) {
			const vecStages = CopyStatements(vecStatements);
			WithSession(Options, Callback, (hSession, Complete) => RunTransaction(hSession, Options, Complete, (Finish) => RunStatements(hSession, vecStages, Options, Finish)));
		},
		Migrate(vecMigrations, Options, Callback) {
			const vecSteps = CopyMigrations(vecMigrations);
			WithSession(Options, Callback, (hSession, Complete) => {
				RunTransaction(hSession, Options, Complete, (Finish) => {
					const vecSetupStatements = [
						{ SQL: "CREATE TABLE IF NOT EXISTS sourcejs_migrations (version BIGINT PRIMARY KEY)", Parameters: {}, FetchRows: false },
						{ SQL: "SELECT version FROM sourcejs_migrations ORDER BY version DESC", Parameters: {}, FetchRows: true },
					];

					RunStatements(hSession, vecSetupStatements, Options, (RequestError, vecSetupResults) => {
						if (RequestError) {
							Finish(RequestError);
							return;
						}

						let nInstalledVersion;
						try {
							nInstalledVersion = BigInt(vecSetupResults[1][0]?.version ?? g_nUnversioned);
						} catch (Failure) {
							Finish(Failure);
							return;
						}

						const vecPendingMigrations = vecSteps.filter((Migration) => Migration.Version > nInstalledVersion);
						const vecMigrationStatements = vecPendingMigrations.flatMap((Migration) => Migration.Statements);
						RunStatements(hSession, vecMigrationStatements, Options, (MigrationError) => {
							Finish(MigrationError, vecPendingMigrations.map((Migration) => Migration.Version));
						});
					});
				});
			});
		},
		Backup(strDestination, Options, Callback) {
			if ((strBackend !== "sqlite3") || (typeof strDestination !== "string") || !strDestination.trim()) {
				throw new TypeError("Storage.Backup(strDestination, Options, Callback) requires SQLite and a destination path.");
			}

			WithSession(Options, Callback, (hSession, Complete) => Execute(hSession, "VACUUM INTO :Destination", { Destination: strDestination }, Options, Complete));
		},
		InitializeRecords(Options, Callback) {
			const strSQL = "CREATE TABLE IF NOT EXISTS sourcejs_records (scope VARCHAR(128) NOT NULL, record_key VARCHAR(128) NOT NULL, content TEXT NOT NULL, version BIGINT NOT NULL, PRIMARY KEY (scope, record_key))";
			WithSession(Options, Callback, (hSession, Complete) => Execute(hSession, strSQL, {}, Options, Complete));
		},
		GetRecord(strScope, strKey, Options, Callback) {
			const strSQL = "SELECT content, version FROM sourcejs_records WHERE scope = :Scope AND record_key = :Key";
			WithSession(Options, Callback, (hSession, Complete) => Query(hSession, strSQL, { Scope: strScope, Key: strKey }, Options, (RequestError, vecRows) => {
				if (RequestError || (vecRows.length === 0)) {
					Complete(RequestError, null);
					return;
				}

				let Record;
				try {
					Record = { Value: JSON.parse(vecRows[0].content), Version: BigInt(vecRows[0].version) };
				} catch (Failure) {
					Complete(Failure);
					return;
				}

				Complete(null, Record);
			}));
		},
		CompareAndSetRecord(strScope, strKey, Value, nExpectedVersion, Options, Callback) {
			if (((strBackend !== "sqlite3") && (strBackend !== "postgresql")) || (typeof nExpectedVersion !== "bigint") || (nExpectedVersion < g_nUnversioned)) {
				throw new TypeError("Versioned writes require SQLite or PostgreSQL and a valid bigint version.");
			}

			const strContent = JSON.stringify(Value);
			if ((typeof strContent !== "string") || (strContent.length > g_unMaximumPayloadCodeUnitCount)) {
				throw new RangeError("Storage record exceeds the JSON size limit or cannot be serialized.");
			}

			const strSQL = (nExpectedVersion === g_nUnversioned)
				? "INSERT INTO sourcejs_records (scope, record_key, content, version) VALUES (:Scope, :Key, :Content, 0) ON CONFLICT (scope, record_key) DO NOTHING"
				: "UPDATE sourcejs_records SET content = :Content, version = version + 1 WHERE scope = :Scope AND record_key = :Key AND version = :Version";
			const Parameters = { Scope: strScope, Key: strKey, Content: strContent };
			if (nExpectedVersion !== g_nUnversioned) {
				Parameters.Version = nExpectedVersion;
			}

			WithSession(Options, Callback, (hSession, Complete) => Execute(hSession, strSQL, Parameters, Options, (RequestError, unAffected) => {
				Complete(RequestError, !RequestError && ((unAffected === 1n) || (unAffected === 1)));
			}));
		},
		Close(Options, Callback) {
			RequireRequest(Options, Callback);
			if (bClosing || (unActiveOperations > 0)) {
				Callback(new Error("Storage has active operations."));
				return;
			}

			bClosed = true;
			bClosing = true;

			function CloseNext() {
				if (vecIdleSessions.length === 0) {
					bClosing = false;
					Callback(null, unSessionCount === 0);
					return;
				}

				const hSession = vecIdleSessions.pop();
				CallNative((Complete) => Close(hSession, Options, Complete), (RequestError, bClosedSession) => {
					if (RequestError || !bClosedSession) {
						vecIdleSessions.push(hSession);
						bClosing = false;
						Callback(RequestError ?? new Error("Storage could not close a session."));
						return;
					}

					--unSessionCount;
					CloseNext();
				});
			}

			CloseNext();
		},
	});
}

module.exports = { CreateStorage };
