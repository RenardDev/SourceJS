# `require("redis")`

> AI processing note: this page covers asynchronous redis++ clients owned
> by SourceJS, connection lifetime, Redis key cleanup, and reply conversion.

`redis` provides native asynchronous access to Redis through redis++.
Every supported SourceJS build requires redis++.

Methods keep the lowercase Redis command spellings, including `get`, `set`,
`hgetall`, and `incrby`. See [External libraries](../external-libraries.md).

## Contents

- [Import](#import)
- [Exports](#exports)
- [Connection And Commands](#connection-and-commands)
- [Strings Counters And Keys](#strings-counters-and-keys)
- [Hashes](#hashes)
- [Lists](#lists)
- [Sets And Publish](#sets-and-publish)
- [Return Values](#return-values)
- [Errors](#errors)
- [Lifecycle](#lifecycle)
- [Related Modules](#related-modules)

## Import

```js
const g_Redis = require("redis");
```

Every method takes a trailing `Options` object and `Callback`. Pass `{}` for
default options. A missing, `null`, or `undefined` `Options.Blocking` means
`false`. The native request runs on a worker thread and calls
`Callback(RequestError, Result)` on the game thread. With `{ Blocking: true }`,
the game thread waits and invokes the callback before the method returns.

On success, `RequestError` is `null`. A native operation or result conversion
failure passes an `Error` and `undefined` as `Result`. The runtime logs an
exception from the callback. Argument conversion, request admission, result
conversion, and callback execution use the game thread. Start dependent
requests from the previous callback or await a Promise wrapper, as in the
examples below.

Invalid arguments and rejected requests throw synchronously. If an argument
or options getter removes the calling context, admission fails before it
starts the worker or retains the callback. This applies in both modes.

Each runtime allows up to 128 outstanding asynchronous requests, shared with
other native APIs and cleanup tasks. The game-frame pump counts ready
completions at the start and uses that count to cap the outer drain.
Individual callbacks, blocking waits, and reentrant delivery can take
additional game-thread time.

## Exports

| Method | Callback result | Purpose |
| --- | --- | --- |
| `connect(strRedisURI, Options, Callback)` | Positive integer client handle | Creates a redis++ client scoped to the current runtime owner from a non-empty URI. |
| `close(nRedisClientHandle, Options, Callback)` | `boolean` | Closes the current runtime owner's client. |
| `command(nRedisClientHandle, strRedisCommand, ...strRedisCommandArguments, Options, Callback)` | Reply-dependent value | Executes the supplied command with string arguments. The command and its arguments can also be passed as a single string array beginning with a non-empty command name. |
| `ping(nRedisClientHandle, strRedisPingMessage?, Options, Callback)` | `string` | Runs `PING` without a payload when the message is omitted or nullish. Otherwise echoes the supplied string, including an empty string. |
| `get(nRedisClientHandle, strRedisKey, Options, Callback)` | `string \| null` | Reads one string key. |
| `set(nRedisClientHandle, strRedisKey, strRedisValue, Options, Callback)` | `true` | Writes one string value. |
| `del(nRedisClientHandle, strRedisKey, Options, Callback)` | `bigint` | Deletes one key and returns the number deleted. |
| `exists(nRedisClientHandle, strRedisKey, Options, Callback)` | `boolean` | Tests one key. |
| `incr(nRedisClientHandle, strRedisKey, Options, Callback)` | `bigint` | Increments one integer string by one and returns the new value. |
| `decr(nRedisClientHandle, strRedisKey, Options, Callback)` | `bigint` | Decrements one integer string by one and returns the new value. |
| `incrby(nRedisClientHandle, strRedisKey, nRedisIncrementAmount, Options, Callback)` | `bigint` | Applies a lossless signed 64-bit increment and returns the new value. |
| `expire(nRedisClientHandle, strRedisKey, nRedisExpirationSeconds, Options, Callback)` | `boolean` | Applies a timeout in signed 32-bit seconds. |
| `ttl(nRedisClientHandle, strRedisKey, Options, Callback)` | `bigint` | Reads TTL seconds, including Redis negative sentinels. |
| `persist(nRedisClientHandle, strRedisKey, Options, Callback)` | `boolean` | Removes a key expiration. |
| `type(nRedisClientHandle, strRedisKey, Options, Callback)` | `string` | Reads the Redis type name. |
| `dbsize(nRedisClientHandle, Options, Callback)` | `bigint` | Reads the current database key count. |
| `keys(nRedisClientHandle, strRedisKeyPattern, Options, Callback)` | `string[]` | Executes `KEYS` on a worker. The command can block the Redis server, so reserve it for controlled diagnostics. |
| `mget(nRedisClientHandle, vecRedisKeys, Options, Callback)` | `(string \| null)[]` | Reads a non-empty key array in order. |
| `mset(nRedisClientHandle, Values, Options, Callback)` | `true` | Writes a non-empty object of string values. |
| `hget(nRedisClientHandle, strRedisKey, strRedisHashField, Options, Callback)` | `string \| null` | Reads one hash field. |
| `hset(nRedisClientHandle, strRedisKey, strRedisHashField, strRedisHashValue, Options, Callback)` | `bigint` | Writes one hash field and returns the number of fields added. |
| `hdel(nRedisClientHandle, strRedisKey, vecRedisHashFields, Options, Callback)` | `bigint` | Accepts a field string or non-empty field array and returns the number deleted. |
| `hexists(nRedisClientHandle, strRedisKey, strRedisHashField, Options, Callback)` | `boolean` | Tests one hash field. |
| `hlen(nRedisClientHandle, strRedisKey, Options, Callback)` | `bigint` | Reads a hash field count. |
| `hgetall(nRedisClientHandle, strRedisKey, Options, Callback)` | Null-prototype object | Reads all hash fields as string properties. |
| `lpush(nRedisClientHandle, strRedisKey, vecRedisListValues, Options, Callback)` | `bigint` | Pushes a string or non-empty string array on the left and returns the new length. |
| `rpush(nRedisClientHandle, strRedisKey, vecRedisListValues, Options, Callback)` | `bigint` | Pushes a string or non-empty string array on the right and returns the new length. |
| `lpop(nRedisClientHandle, strRedisKey, Options, Callback)` | `string \| null` | Pops the leftmost value. |
| `rpop(nRedisClientHandle, strRedisKey, Options, Callback)` | `string \| null` | Pops the rightmost value. |
| `lrange(nRedisClientHandle, strRedisKey, nRedisListRangeStartIndex, nRedisListRangeStopIndex, Options, Callback)` | `string[]` | Reads a range with inclusive signed 64-bit endpoints. |
| `sadd(nRedisClientHandle, strRedisKey, vecRedisSetMembers, Options, Callback)` | `bigint` | Accepts a string or non-empty string array and returns the number added. |
| `srem(nRedisClientHandle, strRedisKey, vecRedisSetMembers, Options, Callback)` | `bigint` | Accepts a string or non-empty string array and returns the number removed. |
| `smembers(nRedisClientHandle, strRedisKey, Options, Callback)` | `string[]` | Reads all set members. |
| `publish(nRedisClientHandle, strRedisChannel, strRedisMessage, Options, Callback)` | `bigint` | Publishes a string and returns the receiving subscriber count. |

Signed 64-bit results use JavaScript `bigint` even for `0n` and `1n`. The
increment in `incrby()` and both endpoints in `lrange()` require `bigint`
within the signed 64-bit range. Client handles are process-local 32-bit
identifiers passed as `number` values.

## Connection And Commands

Use the callback in both execution modes. The Promise wrapper below passes
the required trailing arguments and waits for each request before starting
the next one.

```js
const g_Redis = require("redis");

function AwaitRedisRequest(Options, StartRequest) {
	return new Promise((Resolve, Reject) => {
		StartRequest(Options, (RequestError, Result) => {
			if (RequestError) {
				Reject(RequestError);
				return;
			}

			Resolve(Result);
		});
	});
}

async function InspectRedisConnection(strRedisURI) {
	const nRedisClientHandle = await AwaitRedisRequest({}, (Options, Callback) => g_Redis.connect(strRedisURI, Options, Callback));
	const vecFailures = [];

	try {
		return {
			CommandEcho: await AwaitRedisRequest({}, (Options, Callback) => g_Redis.command(nRedisClientHandle, "ECHO", "sourcejs-command", Options, Callback)),
			Echo: await AwaitRedisRequest({}, (Options, Callback) => g_Redis.ping(nRedisClientHandle, "sourcejs", Options, Callback)),
			Ping: await AwaitRedisRequest({}, (Options, Callback) => g_Redis.ping(nRedisClientHandle, Options, Callback)),
			ServerTime: await AwaitRedisRequest({}, (Options, Callback) => g_Redis.command(nRedisClientHandle, ["TIME"], Options, Callback)),
		};
	} catch (RequestError) {
		vecFailures.push(RequestError);
		throw RequestError;
	} finally {
		const unOperationFailureCount = vecFailures.length;

		try {
			const bClosed = await AwaitRedisRequest({}, (Options, Callback) => g_Redis.close(nRedisClientHandle, Options, Callback));
			if (bClosed !== true) {
				throw new Error("Redis client handle did not close.");
			}
		} catch (CleanupError) {
			vecFailures.push(CleanupError);
		}

		if (vecFailures.length > unOperationFailureCount) {
			throw new AggregateError(vecFailures, "Redis connection workflow cleanup failed.");
		}
	}
}

module.exports = { InspectRedisConnection };
```

The examples preserve the original operation failure, including a thrown
`null` or `undefined`. If cleanup fails, `AggregateError` carries the original
failure, if any, followed by each cleanup failure in order. Use dedicated
caller-owned keys. The examples attempt each deletion and then close the
handle. A failed cleanup can leave keys behind, and concurrent clients can
still modify them.

`command()` converts replies recursively. Nil becomes `null`, and signed
64-bit integers become `bigint`. Supported RESP3 doubles and booleans become
`number` and `boolean`. String, status, big-number, and verbatim replies
become strings. Arrays and supported RESP3 aggregates become arrays.
A RESP3 map becomes a flat array of alternating keys and values. RESP3
reply support depends on the linked hiredis headers and the client/server
protocol configuration.

Redis error replies go to `Callback`. An aggregate with more than `INT_MAX`
elements fails conversion. The bridge validates each index and value and
installs own indexed properties without invoking inherited setters. It
publishes the array after conversion completes.

## Strings Counters And Keys

Use a dedicated caller-owned namespace with no Redis glob metacharacters.
The workflow exercises strings, counters, and key queries and attempts to
delete each key it created.

```js
const g_Redis = require("redis");

function AwaitRedisRequest(Options, StartRequest) {
	return new Promise((Resolve, Reject) => {
		StartRequest(Options, (RequestError, Result) => {
			if (RequestError) {
				Reject(RequestError);
				return;
			}

			Resolve(Result);
		});
	});
}

async function ExerciseRedisStrings(strRedisURI, strNamespace) {
	const strStateKey = `${strNamespace}:State`;
	const strPeerKey = `${strNamespace}:Peer`;
	const strCounterKey = `${strNamespace}:Counter`;
	const vecOwnedKeys = [strStateKey, strPeerKey, strCounterKey];

	const nRedisClientHandle = await AwaitRedisRequest({}, (Options, Callback) => g_Redis.connect(strRedisURI, Options, Callback));
	const vecFailures = [];

	try {
		for (const strKey of vecOwnedKeys) {
			await AwaitRedisRequest({}, (Options, Callback) => g_Redis.del(nRedisClientHandle, strKey, Options, Callback));
		}

		const bValuesSet = await AwaitRedisRequest({}, (Options, Callback) => g_Redis.mset(nRedisClientHandle, { [strPeerKey]: "ready", [strStateKey]: "online" }, Options, Callback));
		const bCounterSet = await AwaitRedisRequest({}, (Options, Callback) => g_Redis.set(nRedisClientHandle, strCounterKey, "0", Options, Callback));
		if ((bValuesSet !== true) || (bCounterSet !== true)) {
			throw new Error("Redis string setup failed.");
		}

		const vecInitialValues = await AwaitRedisRequest({}, (Options, Callback) => g_Redis.mget(nRedisClientHandle, [strStateKey, strPeerKey, `${strNamespace}:Missing`], Options, Callback));
		const vecCounterValues = [
			await AwaitRedisRequest({}, (Options, Callback) => g_Redis.incr(nRedisClientHandle, strCounterKey, Options, Callback)),
			await AwaitRedisRequest({}, (Options, Callback) => g_Redis.incrby(nRedisClientHandle, strCounterKey, 4n, Options, Callback)),
			await AwaitRedisRequest({}, (Options, Callback) => g_Redis.decr(nRedisClientHandle, strCounterKey, Options, Callback)),
		];

		const bExpirationSet = await AwaitRedisRequest({}, (Options, Callback) => g_Redis.expire(nRedisClientHandle, strStateKey, 60, Options, Callback));
		if (bExpirationSet !== true) {
			throw new Error("Redis expiration setup failed.");
		}

		const nExpiringTTLSeconds = await AwaitRedisRequest({}, (Options, Callback) => g_Redis.ttl(nRedisClientHandle, strStateKey, Options, Callback));
		const bPersisted = await AwaitRedisRequest({}, (Options, Callback) => g_Redis.persist(nRedisClientHandle, strStateKey, Options, Callback)) === true;

		return {
			CounterValues: vecCounterValues,
			DatabaseSize: await AwaitRedisRequest({}, (Options, Callback) => g_Redis.dbsize(nRedisClientHandle, Options, Callback)),
			Exists: await AwaitRedisRequest({}, (Options, Callback) => g_Redis.exists(nRedisClientHandle, strStateKey, Options, Callback)),
			ExpiringTTL: nExpiringTTLSeconds,
			InitialValues: vecInitialValues,
			MatchingKeys: await AwaitRedisRequest({}, (Options, Callback) => g_Redis.keys(nRedisClientHandle, `${strNamespace}:*`, Options, Callback)),
			Persisted: bPersisted,
			PersistentTTL: await AwaitRedisRequest({}, (Options, Callback) => g_Redis.ttl(nRedisClientHandle, strStateKey, Options, Callback)),
			State: await AwaitRedisRequest({}, (Options, Callback) => g_Redis.get(nRedisClientHandle, strStateKey, Options, Callback)),
			Type: await AwaitRedisRequest({}, (Options, Callback) => g_Redis.type(nRedisClientHandle, strStateKey, Options, Callback)),
		};
	} catch (RequestError) {
		vecFailures.push(RequestError);
		throw RequestError;
	} finally {
		const unOperationFailureCount = vecFailures.length;

		for (const strKey of vecOwnedKeys) {
			try {
				await AwaitRedisRequest({}, (Options, Callback) => g_Redis.del(nRedisClientHandle, strKey, Options, Callback));
			} catch (CleanupError) {
				vecFailures.push(CleanupError);
			}
		}

		try {
			const bClosed = await AwaitRedisRequest({}, (Options, Callback) => g_Redis.close(nRedisClientHandle, Options, Callback));
			if (bClosed !== true) {
				throw new Error("Redis string workflow handle did not close.");
			}
		} catch (CleanupError) {
			vecFailures.push(CleanupError);
		}

		if (vecFailures.length > unOperationFailureCount) {
			throw new AggregateError(vecFailures, "Redis string workflow cleanup failed.");
		}
	}
}

module.exports = { ExerciseRedisStrings };
```

`keys()` scans the complete keyspace and can stall a production server. Use
`g_Redis.command(nRedisClientHandle, "SCAN", ...strRedisCommandArguments, Options, Callback)`
for incremental iteration.

## Hashes

Pass a caller-owned hash key. The example creates two fields, reads them,
and reports the deletion count.

```js
const g_Redis = require("redis");

function AwaitRedisRequest(Options, StartRequest) {
	return new Promise((Resolve, Reject) => {
		StartRequest(Options, (RequestError, Result) => {
			if (RequestError) {
				Reject(RequestError);
				return;
			}

			Resolve(Result);
		});
	});
}

async function ExerciseRedisHash(strRedisURI, strHashKey) {
	const nRedisClientHandle = await AwaitRedisRequest({}, (Options, Callback) => g_Redis.connect(strRedisURI, Options, Callback));
	const vecFailures = [];

	try {
		await AwaitRedisRequest({}, (Options, Callback) => g_Redis.del(nRedisClientHandle, strHashKey, Options, Callback));

		const vecCreatedFields = [
			await AwaitRedisRequest({}, (Options, Callback) => g_Redis.hset(nRedisClientHandle, strHashKey, "Score", "125", Options, Callback)),
			await AwaitRedisRequest({}, (Options, Callback) => g_Redis.hset(nRedisClientHandle, strHashKey, "Status", "alive", Options, Callback)),
		];

		const Fields = await AwaitRedisRequest({}, (Options, Callback) => g_Redis.hgetall(nRedisClientHandle, strHashKey, Options, Callback));
		const strScore = await AwaitRedisRequest({}, (Options, Callback) => g_Redis.hget(nRedisClientHandle, strHashKey, "Score", Options, Callback));
		const bScoreExists = await AwaitRedisRequest({}, (Options, Callback) => g_Redis.hexists(nRedisClientHandle, strHashKey, "Score", Options, Callback));
		const unLengthBeforeDelete = await AwaitRedisRequest({}, (Options, Callback) => g_Redis.hlen(nRedisClientHandle, strHashKey, Options, Callback));

		const unDeletedFields = await AwaitRedisRequest({}, (Options, Callback) => g_Redis.hdel(nRedisClientHandle, strHashKey, ["Score", "Status"], Options, Callback));

		return {
			CreatedFields: vecCreatedFields,
			DeletedFields: unDeletedFields,
			Fields,
			LengthAfterDelete: await AwaitRedisRequest({}, (Options, Callback) => g_Redis.hlen(nRedisClientHandle, strHashKey, Options, Callback)),
			LengthBeforeDelete: unLengthBeforeDelete,
			Score: strScore,
			ScoreExists: bScoreExists,
		};
	} catch (RequestError) {
		vecFailures.push(RequestError);
		throw RequestError;
	} finally {
		const unOperationFailureCount = vecFailures.length;

		try {
			await AwaitRedisRequest({}, (Options, Callback) => g_Redis.del(nRedisClientHandle, strHashKey, Options, Callback));
		} catch (CleanupError) {
			vecFailures.push(CleanupError);
		}

		try {
			const bClosed = await AwaitRedisRequest({}, (Options, Callback) => g_Redis.close(nRedisClientHandle, Options, Callback));
			if (bClosed !== true) {
				throw new Error("Redis hash workflow handle did not close.");
			}
		} catch (CleanupError) {
			vecFailures.push(CleanupError);
		}

		if (vecFailures.length > unOperationFailureCount) {
			throw new AggregateError(vecFailures, "Redis hash workflow cleanup failed.");
		}
	}
}

module.exports = { ExerciseRedisHash };
```

`hgetall()` returns a null-prototype object. Redis field names such as
`__proto__` are ordinary data properties. Test field ownership with
`Object.hasOwn(Fields, strFieldName)`. Returned names retain stored data,
including an empty field name or an embedded NUL. For example, `Name` and
`Name\0Suffix` are distinct keys. Pass a non-empty field name to `hset()`.

## Lists

The example builds a list at a caller-owned key, reads its contents, and
removes the first and last values.

```js
const g_Redis = require("redis");

function AwaitRedisRequest(Options, StartRequest) {
	return new Promise((Resolve, Reject) => {
		StartRequest(Options, (RequestError, Result) => {
			if (RequestError) {
				Reject(RequestError);
				return;
			}

			Resolve(Result);
		});
	});
}

async function ExerciseRedisList(strRedisURI, strListKey) {
	const nRedisClientHandle = await AwaitRedisRequest({}, (Options, Callback) => g_Redis.connect(strRedisURI, Options, Callback));
	const vecFailures = [];

	try {
		await AwaitRedisRequest({}, (Options, Callback) => g_Redis.del(nRedisClientHandle, strListKey, Options, Callback));

		await AwaitRedisRequest({}, (Options, Callback) => g_Redis.rpush(nRedisClientHandle, strListKey, ["RoundStart", "TankSpawn"], Options, Callback));
		await AwaitRedisRequest({}, (Options, Callback) => g_Redis.lpush(nRedisClientHandle, strListKey, "MapStart", Options, Callback));

		const vecSnapshot = await AwaitRedisRequest({}, (Options, Callback) => g_Redis.lrange(nRedisClientHandle, strListKey, 0n, -1n, Options, Callback));

		const strLeft = await AwaitRedisRequest({}, (Options, Callback) => g_Redis.lpop(nRedisClientHandle, strListKey, Options, Callback));
		const strRight = await AwaitRedisRequest({}, (Options, Callback) => g_Redis.rpop(nRedisClientHandle, strListKey, Options, Callback));

		const vecRemaining = await AwaitRedisRequest({}, (Options, Callback) => g_Redis.lrange(nRedisClientHandle, strListKey, 0n, -1n, Options, Callback));

		return { Left: strLeft, Remaining: vecRemaining, Right: strRight, Snapshot: vecSnapshot };
	} catch (RequestError) {
		vecFailures.push(RequestError);
		throw RequestError;
	} finally {
		const unOperationFailureCount = vecFailures.length;

		try {
			await AwaitRedisRequest({}, (Options, Callback) => g_Redis.del(nRedisClientHandle, strListKey, Options, Callback));
		} catch (CleanupError) {
			vecFailures.push(CleanupError);
		}

		try {
			const bClosed = await AwaitRedisRequest({}, (Options, Callback) => g_Redis.close(nRedisClientHandle, Options, Callback));
			if (bClosed !== true) {
				throw new Error("Redis list workflow handle did not close.");
			}
		} catch (CleanupError) {
			vecFailures.push(CleanupError);
		}

		if (vecFailures.length > unOperationFailureCount) {
			throw new AggregateError(vecFailures, "Redis list workflow cleanup failed.");
		}
	}
}

module.exports = { ExerciseRedisList };
```

`lrange()` takes inclusive signed 64-bit `bigint` indexes. A negative
index counts from the end of the list. The example uses `0n` and `-1n` to
read the entire list.

## Sets And Publish

Use a caller-owned set key and a channel reserved for the example. The
workflow publishes a JSON string after changing the set.

```js
const g_Redis = require("redis");

function AwaitRedisRequest(Options, StartRequest) {
	return new Promise((Resolve, Reject) => {
		StartRequest(Options, (RequestError, Result) => {
			if (RequestError) {
				Reject(RequestError);
				return;
			}

			Resolve(Result);
		});
	});
}

async function ExerciseRedisSetAndPublish(strRedisURI, strSetKey, strRedisChannel) {
	const nRedisClientHandle = await AwaitRedisRequest({}, (Options, Callback) => g_Redis.connect(strRedisURI, Options, Callback));
	const vecFailures = [];

	try {
		await AwaitRedisRequest({}, (Options, Callback) => g_Redis.del(nRedisClientHandle, strSetKey, Options, Callback));

		const unAddedMemberCount = await AwaitRedisRequest({}, (Options, Callback) => g_Redis.sadd(nRedisClientHandle, strSetKey, ["Admin", "Moderator"], Options, Callback));
		const vecMembersBefore = await AwaitRedisRequest({}, (Options, Callback) => g_Redis.smembers(nRedisClientHandle, strSetKey, Options, Callback));
		const unRemovedMemberCount = await AwaitRedisRequest({}, (Options, Callback) => g_Redis.srem(nRedisClientHandle, strSetKey, "Moderator", Options, Callback));

		const strRedisMessage = JSON.stringify({ Event: "PermissionsChanged", SetKey: strSetKey });
		const unSubscriberCount = await AwaitRedisRequest({}, (Options, Callback) => g_Redis.publish(nRedisClientHandle, strRedisChannel, strRedisMessage, Options, Callback));

		return {
			Added: unAddedMemberCount,
			MembersAfter: await AwaitRedisRequest({}, (Options, Callback) => g_Redis.smembers(nRedisClientHandle, strSetKey, Options, Callback)),
			MembersBefore: vecMembersBefore,
			Removed: unRemovedMemberCount,
			Subscribers: unSubscriberCount,
		};
	} catch (RequestError) {
		vecFailures.push(RequestError);
		throw RequestError;
	} finally {
		const unOperationFailureCount = vecFailures.length;

		try {
			await AwaitRedisRequest({}, (Options, Callback) => g_Redis.del(nRedisClientHandle, strSetKey, Options, Callback));
		} catch (CleanupError) {
			vecFailures.push(CleanupError);
		}

		try {
			const bClosed = await AwaitRedisRequest({}, (Options, Callback) => g_Redis.close(nRedisClientHandle, Options, Callback));
			if (bClosed !== true) {
				throw new Error("Redis set workflow handle did not close.");
			}
		} catch (CleanupError) {
			vecFailures.push(CleanupError);
		}

		if (vecFailures.length > unOperationFailureCount) {
			throw new AggregateError(vecFailures, "Redis set workflow cleanup failed.");
		}
	}
}

module.exports = { ExerciseRedisSetAndPublish };
```

`publish()` sends to Redis subscribers. Use the plugin bus for messages
between SourceJS contexts. See [`plugins/bus`](plugins-bus.md).

## Return Values

- Optional Redis strings return `null` when a key, field, or list element
  is absent.
- The bridge decodes strings as UTF-8 using their byte length, preserving
  embedded `\0` characters. An empty string represents a stored value.
  Use the string methods for text values.
- Signed 64-bit results always use `bigint`. Convert them to an explicit
  JSON representation, such as decimal strings, before serialization.
- `mget()` preserves input order and uses `null` for each missing key.
  Native conversion installs own array-element properties without invoking
  inherited setters.
- `hgetall()` returns a null-prototype object with own properties and the
  exact Redis field names. The bridge checks prototype setup, field names,
  values, and property writes. List, set, and key collectors return new
  string arrays.
- `ttl()` preserves Redis sentinel values as `-1n` for no expiration and `-2n` for an absent key.
- `command()` recursively converts RESP arrays and supported RESP3 aggregate replies to JavaScript arrays.

## Errors

- Requests require a registered SourceJS context. Plugin contexts use the
  plugin name as owner. The main runtime uses a dedicated owner scope.
- A client handle argument accepts a positive signed 32-bit `number` or an
  object whose `Handle` property contains that number. A malformed handle
  throws. Client operations require the handle to belong to the current
  owner. With valid options, callback, and queue admission, `close()` reports
  `false` for an unknown or foreign-owner handle.
- Keys, fields, URIs, patterns, channels, and command names must be
  non-empty strings. Values and messages may be empty where documented.
- Collection inputs must use the documented non-empty array or object shape.
  `mset()` rejects empty objects and non-string values. The native parser
  snapshots array lengths or own property names and commits the collection
  after validation. If parsing fails, any getter side effects can persist.
- For `command()`, pass the command name and string arguments individually,
  or pass one array containing the command and its arguments. The array
  form reads only the array for command parts. The command name must be
  non-empty. Later parts can be empty strings.
- `expire()` requires a signed 32-bit `number`. `incrby()` and `lrange()`
  require `bigint` values within the signed 64-bit range.
- Admission failures throw synchronously. An existing V8 exception or
  termination takes precedence over a generic validation error. Redis,
  connection, and conversion failures are delivered through `Callback` as
  new JavaScript `Error` values with the captured message.
- Result conversion checks each element and property write and returns a
  completed value. If an allocation, conversion, or property write fails,
  the callback gets an error. A request can still affect Redis before result
  conversion fails.
- If SourceJS exhausts the process-local handle range during `connect()`,
  the callback receives an error and `undefined` as the result.

## Lifecycle

Each handle belongs to the owner that created it, either a plugin name or
the main-runtime owner scope. Open a separate client in each plugin that
uses Redis.

`connect()` registers a new native client only after successfully constructing its JavaScript handle result.

An executed command can take effect even if conversion or the callback
fails afterward. Once registered, the client remains owned by the runtime
until close or owner cleanup. The runtime logs callback exceptions.

Close clients with `close(nRedisClientHandle, Options, Callback)` in a
`finally` block when the workflow ends. SourceJS also removes plugin-owned
clients on unload and main-runtime clients on shutdown.

An admitted `close()` removes the handle from later command lookup. Its
worker releases the close request's reference. Earlier requests retain their
references and can finish after close. Repeated closes report `false`.
When queue submission fails before the worker starts, SourceJS restores
the original registration.

Each request uses its own worker thread. With `Options.Blocking: true`,
the game thread waits and invokes the required callback before returning.
Keep Redis work bounded in gameplay callbacks, including scans, reply size,
and retry time.

Unloading a context discards its pending callbacks. Requests already running
can continue on their workers. Runtime shutdown joins the workers and drops
pending callbacks before disposing the V8 isolate. Bound connection and
request timeouts because shutdown can wait for remote IO.

If the plugin unloads before callback delivery, its Promise can remain
pending and JavaScript `finally` may never run. Native owner cleanup also
runs when that context unloads.

## Related Modules

- [External libraries](../external-libraries.md) documents the mandatory redis++ build contract.
- [`plugins/bus`](plugins-bus.md) provides serialized communication inside one SourceJS process.
- [`filesystem`](filesystem.md) can persist non-secret local connection configuration.
