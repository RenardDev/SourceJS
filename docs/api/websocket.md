# `require("websocket")`

Open an outgoing WebSocket connection from a SourceJS plugin using a `ws://` or `wss://` URL. For `wss://`, the
transport verifies the peer certificate and hostname. Plugins manage reconnection explicitly. The module does not
listen for incoming connections or support compression extensions. For TCP streams, use [`socket`](socket.md).

## Import and Requests

```js
const { OpenWebSocket } = require("websocket");
```

| Operation | Successful result | Default `Timeout` (ms) |
| --- | --- | ---: |
| `OpenWebSocket(strURL, Options, Callback)` | A connection object. | 5,000 |
| [`Connection.Send(Data, Options, Callback)`](#send) | `true` after sending the text or binary message. | 2,000 |
| [`Connection.Receive(Options, Callback)`](#receive) | `{ Type, Data }` for `TEXT` or `BINARY`. `TIMEOUT` and `CLOSED` omit `Data`. | 100 |
| [`Connection.Close(Options, Callback)`](#close) | A boolean indicating whether the close frame was sent. The transport is released even if sending fails. | 100 |
| [`Connection.AddListener(strEventName, Callback)`](#addlistener) | A subscription with `Remove()`. Starts asynchronous polling when needed. | |

Pass an `Options` object and `Callback(RequestError, Result)` to each request. Use `{}` for the defaults. Invalid
argument shapes can throw before queuing. Request failures go to `RequestError`, and successful requests pass `null`
as the first callback argument. `Timeout`, when provided, is an integer from 1 to 30,000 milliseconds.

Requests default to asynchronous execution and callbacks run on the game thread. `{ Blocking: true }` waits for that
operation and still invokes its callback. The connection reports an immediate error through the callback if a blocking
request would have to wait behind active or queued work. Asynchronous operations are serialized, with up to 16
pending requests per connection. Binary input is copied before queuing. The transport limits messages to 1 MiB.
Plugin unload releases its native connections and suppresses callbacks from its former context.

### `Send`

`Connection.Send(Data, Options, Callback)` sends a string as UTF-8 text or a `Uint8Array` as binary. The 1 MiB limit
applies to the encoded bytes. The callback receives `true` after the transport finishes the send. Any acknowledgment
from the peer must come from the application protocol.

### `Receive`

`Connection.Receive(Options, Callback)` reads one complete message. A `TEXT` result has string `Data`; a `BINARY`
result has `Uint8Array` data. A timeout returns `{ Type: "TIMEOUT" }` and leaves the connection open. A peer close
returns `{ Type: "CLOSED" }` and ends the connection.

When a `Message` listener is registered, an explicit receive dispatches that event before invoking its request
callback with the same result object. Polling can also consume messages on its own. Use one style if the plugin
needs to handle each incoming message once.

### `Close`

After `Connection.Close(Options, Callback)` is accepted into the queue, the connection rejects new requests. A native
close attempt releases the transport even when the close frame cannot be sent. A completed attempt passes `true` if
the frame was sent or `false` otherwise. Preparation or transport exceptions go to `RequestError`.

### `AddListener`

`Connection.AddListener(strEventName, Callback)` registers `Callback(Event)` on the game thread. The event names are
case-sensitive:

| `strEventName` | `Event` |
| --- | --- |
| `Message` | The `TEXT` or `BINARY` message record returned by a successful receive. |
| `Error` | The request error passed to the receive, send or close completion handler. |
| `Closed` | `{ Clean }` with `true` after a peer close or a successful local close-frame send. |

Registering any listener enables asynchronous polling when the connection is otherwise idle. A polling failure emits
`Error` and requests a close. `AddListener()` throws for an unsupported event name, an invalid callback, a closing or
closed connection, or a full listener set. Each event accepts up to 32 callbacks. `Subscription.Remove()` returns `true`
if it removed a registered callback. It stops future dispatches to that callback, but a dispatch that already copied the
listener set can still invoke it.

## Echo Example

Run this in a SourceJS plugin with a WebSocket echo service listening at `127.0.0.1:8080`. It sends one text message,
checks the echo and closes the transport. The final callback reports the echo and whether the close frame was sent.
Each asynchronous request has a 1,000 ms timeout.

```js
const { OpenWebSocket } = require("websocket");

function RunWebSocketProbe(Callback) {
	const Options = { Timeout: 1_000 };
	const strProbeMessage = "hello";
	OpenWebSocket("ws://127.0.0.1:8080", Options, (OpenError, Connection) => {
		if (OpenError) {
			Callback(OpenError);
			return;
		}

		const CloseConnection = (RequestError, Message) => {
			Connection.Close(Options, (CloseError, bCloseFrameSent) => {
				if (RequestError || CloseError) {
					Callback(RequestError || CloseError);
					return;
				}

				Callback(null, { Message, CloseFrameSent: bCloseFrameSent });
			});
		};

		Connection.Send(strProbeMessage, Options, (SendError) => {
			if (SendError) {
				CloseConnection(SendError);
				return;
			}

			Connection.Receive(Options, (ReceiveError, Message) => {
				if (ReceiveError) {
					CloseConnection(ReceiveError);
					return;
				}

				if (Message.Type === "CLOSED") {
					Callback(new Error("The peer closed before returning the echo."));
					return;
				}

				if ((Message.Type !== "TEXT") || (Message.Data !== strProbeMessage)) {
					CloseConnection(new Error(`Unexpected WebSocket echo result: ${Message.Type}.`));
					return;
				}

				CloseConnection(null, Message);
			});
		});
	});
}

RunWebSocketProbe((RequestError, Result) => {
	if (RequestError) {
		console.error("WebSocket echo failed.", RequestError);
		return;
	}

	console.log(Result.Message.Data, Result.CloseFrameSent);
});
```
