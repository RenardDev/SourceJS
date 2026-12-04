"use strict";

const { GetRawModule } = require("internal/runtime");

const g_WebSocket = GetRawModule("websocket");

const g_unMaximumPendingOperations = 16;
const g_unMaximumListenersPerEvent = 32;
const g_unMaximumMessageLength = 1_048_576;
const g_PollOptions = Object.freeze({ Timeout: 25, Blocking: false });

function RequireOptions(Options, Callback) {
	const unMaximumTimeoutMilliseconds = 30_000;

	if ((Options === null) || (typeof Options !== "object") || Array.isArray(Options) || (typeof Callback !== "function")) {
		throw new TypeError("WebSocket requests require Options and Callback.");
	}

	const Snapshot = { ...Options };
	if ((Snapshot.Blocking !== undefined) && (typeof Snapshot.Blocking !== "boolean")) {
		throw new TypeError("WebSocket Options.Blocking must be boolean.");
	}

	if ((Snapshot.Timeout !== undefined) && (!Number.isInteger(Snapshot.Timeout) || (Snapshot.Timeout < 1) || (Snapshot.Timeout > unMaximumTimeoutMilliseconds))) {
		throw new RangeError("WebSocket Options.Timeout must be between 1 and 30000 milliseconds.");
	}

	return Snapshot;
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

function CreateConnection(hConnection) {
	const vecOperations = [];
	const mapListeners = new Map([
		["Message", new Set()],
		["Error", new Set()],
		["Closed", new Set()],
	]);

	let bRunning = false;
	let bClosing = false;
	let bClosed = false;

	function Notify(strEventName, Event) {
		for (const ListenerCallback of [...mapListeners.get(strEventName)]) {
			try {
				ListenerCallback(Event);
			} catch {
				console.error("WebSocket event listener failed.");
			}
		}
	}

	function FinishConnection(bClean) {
		if (bClosed) {
			return;
		}

		bClosed = true;
		bClosing = true;

		Notify("Closed", { Clean: bClean });

		for (const setListeners of mapListeners.values()) {
			setListeners.clear();
		}

		for (const Operation of vecOperations.splice(0)) {
			try {
				Operation.Callback(new Error("WebSocket is closed."));
			} catch {
				console.error("WebSocket request callback failed.");
			}
		}
	}

	function ProcessResult(strOperation, RequestError, Result) {
		if (strOperation === "Close") {
			if (RequestError) {
				Notify("Error", RequestError);
			}

			FinishConnection(!RequestError && (Result === true));
			return;
		}

		if (RequestError) {
			Notify("Error", RequestError);
			return;
		}

		if (strOperation === "Receive") {
			if (Result.Type === "CLOSED") {
				FinishConnection(true);
			} else if (Result.Type !== "TIMEOUT") {
				Notify("Message", Result);
			}
		}
	}

	function Pump() {
		if (bRunning || bClosed) {
			return;
		}

		const Operation = vecOperations.shift();
		if (Operation) {
			bRunning = true;
			CallNative(Operation.Invoke, (RequestError, Result) => {
				bRunning = false;
				try {
					ProcessResult(Operation.Name, RequestError, Result);
					Operation.Callback(RequestError, Result);
				} finally {
					Pump();
				}
			});
			return;
		}

		if (bClosing || !Array.from(mapListeners.values()).some((setListeners) => setListeners.size > 0)) {
			return;
		}

		bRunning = true;
		CallNative((Complete) => g_WebSocket.Receive(hConnection, g_PollOptions, Complete), (RequestError, Message) => {
			try {
				ProcessResult("Receive", RequestError, Message);
				if (RequestError && !bClosing) {
					bClosing = true;
					vecOperations.push({
						Name: "Close",
						Invoke: (Complete) => g_WebSocket.Close(hConnection, {}, Complete),
						Callback: () => {},
					});
				}
			} finally {
				bRunning = false;
				Pump();
			}
		});
	}

	function Queue(strOperation, Options, Callback, InvokeNative) {
		if (bClosed || bClosing) {
			Callback(new Error("WebSocket is closing or closed."));
			return;
		}

		if (Options.Blocking && (bRunning || (vecOperations.length > 0))) {
			Callback(new Error("A blocking WebSocket request cannot wait for an active game-thread callback."));
			return;
		}

		if (vecOperations.length >= g_unMaximumPendingOperations) {
			Callback(new Error("WebSocket request queue is full."));
			return;
		}

		if (strOperation === "Close") {
			bClosing = true;
		}

		vecOperations.push({ Name: strOperation, Invoke: InvokeNative, Callback });
		Pump();
	}

	return Object.freeze({
		Send(Data, Options, Callback) {
			const RequestOptions = RequireOptions(Options, Callback);
			if (((typeof Data !== "string") && !(Data instanceof Uint8Array)) || (Data.length > g_unMaximumMessageLength)) {
				throw new TypeError("WebSocket.Send(Data, Options, Callback) expects a bounded string or Uint8Array.");
			}

			const MessageSnapshot = (typeof Data === "string") ? Data : new Uint8Array(Data);
			Queue("Send", RequestOptions, Callback, (Complete) => g_WebSocket.Send(hConnection, MessageSnapshot, RequestOptions, Complete));
		},
		Receive(Options, Callback) {
			const RequestOptions = RequireOptions(Options, Callback);
			Queue("Receive", RequestOptions, Callback, (Complete) => g_WebSocket.Receive(hConnection, RequestOptions, Complete));
		},
		Close(Options, Callback) {
			const RequestOptions = RequireOptions(Options, Callback);
			Queue("Close", RequestOptions, Callback, (Complete) => g_WebSocket.Close(hConnection, RequestOptions, Complete));
		},
		AddListener(strEventName, Callback) {
			const setListeners = mapListeners.get(strEventName);
			if (!setListeners || (typeof Callback !== "function") || bClosing || bClosed || (setListeners.size >= g_unMaximumListenersPerEvent)) {
				throw new TypeError("Invalid WebSocket listener or connection state.");
			}

			setListeners.add(Callback);
			Pump();

			return Object.freeze({ Remove: () => setListeners.delete(Callback) });
		},
	});
}

function OpenWebSocket(strURL, Options, Callback) {
	const RequestOptions = RequireOptions(Options, Callback);
	CallNative((Complete) => g_WebSocket.OpenWebSocket(strURL, RequestOptions, Complete), (RequestError, hConnection) => {
		if (RequestError) {
			Callback(RequestError);
			return;
		}

		Callback(null, CreateConnection(hConnection));
	});
}

module.exports = { OpenWebSocket };
