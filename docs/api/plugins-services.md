# `require("plugins/services")`

Use this module to expose a versioned service to other trusted plugins. The
caller and provider exchange JSON copies over the plugin bus, so the handler
stays in the provider's context. Expose only operations that any plugin on
the bus may call. See [`plugins/bus`](plugins-bus.md).

| Export | Contract |
| --- | --- |
| `RegisterService(strServiceName, unVersion, Handler)` | Registers one provider for that name and version. `Handler(Payload)` receives the decoded request and returns a JSON-serializable result synchronously. Returns a subscription whose `Remove()` returns a boolean. Unloading the provider removes its native bus listener. |
| `HasService(strServiceName, unVersion)` | Returns `true` when exactly one listener is registered for the requested name and version, and `false` otherwise. |
| `CallService(strServiceName, unVersion, Payload)` | Serializes the request and returns one decoded JSON result synchronously. Throws if the provider or reply count differs from one, the handler fails, or the call is cyclic. |

If request dispatch and reply listener removal both throw, `CallService()`
throws an `AggregateError` with the dispatch failure followed by the removal
failure.

Use PascalCase components separated by dots, such as `Match.Score`. Service
names are limited to 64 characters, and versions must be positive safe
integers. The encoded JSON body for each request and reply is capped at
65,536 UTF-16 code units. Use JSON-compatible payloads and return values.

Handlers run synchronously on the game thread. Return a result directly and
keep the work short. Check availability at the point of use when provider
load order can vary.

```js
const { CallService, HasService, RegisterService } = require("plugins/services");

const g_strScoreServiceName = "Match.Score";
const g_unScoreServiceVersion = 1;

function ProvideScore() {
	return RegisterService(g_strScoreServiceName, g_unScoreServiceVersion, () => ({ Score: 0 }));
}

function ReadScore() {
	return HasService(g_strScoreServiceName, g_unScoreServiceVersion) ? CallService(g_strScoreServiceName, g_unScoreServiceVersion, null) : null;
}

module.exports = { ProvideScore, ReadScore };
```

Run `ProvideScore()` in the provider and keep its subscription if you need
to stop serving before unload. `ReadScore()` sends `null` as the request
body and returns a record with `Score`, or `null` when the requested provider
is unavailable. Errors from a provider still propagate to the caller.
