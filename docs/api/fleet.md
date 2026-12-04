# `require("fleet")`

`CreateFleet(hRedisClient, strNamespace)` returns a Fleet object for a namespaced JSON record store and Redis Streams. It borrows the Redis client handle. Complete pending requests before closing that handle through `redis.close(hRedisClient, Options, Callback)`. [Redis client lifecycle](redis.md)

Every Fleet method requires an `Options` object and an error-first `Callback(RequestError, Result)`. Use `{}` for the default asynchronous execution. Callbacks run on the game thread. With `{ Blocking: true }`, the callback runs before the method returns. Invalid arguments can throw synchronously. Redis or reply-conversion errors are reported through `RequestError`. [Redis request execution](redis.md)

Namespaces, stream names, group names, consumer names, event types, collection names, and record names accept 1–128 characters from `[A-Za-z0-9_.:-]`. Event payloads and record values must serialize to JSON of at most 262,144 UTF-16 code units. For record keys, use collection and record names without colons to keep the two key components unambiguous.

| Method | Successful callback result |
| --- | --- |
| `Fleet.CreateGroup(strStreamName, strGroupName, Options, Callback)` | `true`. Creates the stream if needed and starts a new group at `"0-0"`. An existing group is left at its current position. |
| `Fleet.PublishEvent(strStreamName, strType, Payload, Options, Callback)` | Redis stream ID as a string. |
| `Fleet.ReadEvents(strStreamName, strGroupName, strConsumerName, Options, Callback)` | Array of `{ ID, Type, Payload }` for entries new to the group, or `[]` when none were read. `Count` accepts integers from 1 to 100 and defaults to 10. `WaitMilliseconds` accepts integers from 0 to 30,000 and defaults to 0. A positive wait requires asynchronous execution. |
| `Fleet.ClaimEvents(strStreamName, strGroupName, strConsumerName, unIdleMilliseconds, strStartID, Options, Callback)` | `{ NextID, Entries }` for pending entries idle for at least `unIdleMilliseconds`, a positive safe integer. Start at `"0-0"` and continue with `NextID` until it is `"0-0"`. Requires Redis 6.2 or newer. |
| `Fleet.AcknowledgeEvent(strStreamName, strGroupName, strID, Options, Callback)` | Number of acknowledged entries as `bigint`. |
| `Fleet.SetRecord(strCollection, strRecordName, Value, Options, Callback)` | `true` after writing the JSON record. |
| `Fleet.GetRecord(strCollection, strRecordName, Options, Callback)` | Decode record JSON, or return `null` for a missing key. |

Create the consumer group before reading. To handle at-least-once delivery, make processing idempotent, recover idle pending entries with `ClaimEvents()`, and acknowledge each entry only after saving its result. Set stream retention to cover the time needed for recovery.

The plugin defines which records are authoritative for its policy. Use a restricted Redis account and a bounded socket timeout. Keep Steam tickets and other credentials out of streams and shared records.

```js
const { CreateFleet } = require("fleet");

function PublishMatchResult(hRedisClient, Result, Callback) {
	const Fleet = CreateFleet(hRedisClient, "Community");
	Fleet.PublishEvent("Matches", "MatchFinished", Result, {}, Callback);
}

exports.PublishMatchResult = PublishMatchResult;
```
