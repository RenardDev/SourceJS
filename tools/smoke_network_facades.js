"use strict";

const g_Assert = require("node:assert/strict");
const g_FileSystem = require("node:fs");
const g_Path = require("node:path");
const g_VM = require("node:vm");

function LoadPackage(strName, Modules) {
	const Exports = {};
	const Module = { exports: Exports };
	const strPath = g_Path.join(__dirname, "..", "packages", "sourcejs", `${strName}.js`);
	g_VM.runInNewContext(g_FileSystem.readFileSync(strPath, "utf8"), {
		console,
		exports: Exports,
		module: Module,
		require(strDependency) {
			g_Assert.ok(Object.hasOwn(Modules, strDependency));
			return Modules[strDependency];
		},
		Uint8Array,
	}, { filename: strPath });
	return Module.exports;
}

async function TestWebSocket() {
	const vecCalls = [];
	const vecCallbacks = [];
	const Native = {
		OpenWebSocket(strURL, Options, Callback) {
			vecCalls.push({ URL: strURL, Blocking: Options.Blocking });
			if (Options.Blocking) {
				Callback(null, 17);
				return;
			}

			setImmediate(Callback, null, 17);
		},
		Send(hHandle, Data, Options, Callback) {
			vecCalls.push({ Handle: hHandle, Data, Blocking: Options.Blocking });
			if (Options.Blocking) {
				Callback(null, true);
				return;
			}

			vecCallbacks.push(Callback);
		},
		Receive(hHandle, Options, Callback) {
			vecCallbacks.push(Callback);
		},
		Close(hHandle, Options, Callback) {
			Callback(null, true);
		},
	};
	const WebSocket = LoadPackage("websocket", { "internal/runtime": { GetRawModule: () => Native } });
	g_Assert.equal(Object.hasOwn(WebSocket, "IsAvailable"), false);
	const { OpenWebSocket } = WebSocket;
	g_Assert.throws(() => OpenWebSocket("ws://127.0.0.1", {}), /Options and Callback/);
	let BlockingConnection;
	OpenWebSocket("ws://127.0.0.1", { Blocking: true }, (RequestError, Connection) => {
		g_Assert.equal(RequestError, null);
		BlockingConnection = Connection;
	});
	g_Assert.ok(BlockingConnection);
	let bBlockingCallback = false;
	BlockingConnection.Send("hello", { Blocking: true }, (RequestError, bSent) => {
		g_Assert.equal(RequestError, null);
		g_Assert.equal(bSent, true);
		bBlockingCallback = true;
	});
	g_Assert.equal(bBlockingCallback, true);

	let AsyncConnection;
	const Connected = new Promise((Resolve, Reject) => {
		OpenWebSocket("ws://127.0.0.1", {}, (RequestError, Connection) => {
			if (RequestError) {
				Reject(RequestError);
				return;
			}
			AsyncConnection = Connection;
			Resolve();
		});
	});
	g_Assert.equal(AsyncConnection, undefined);
	await Connected;

	const arrBytes = new Uint8Array([1, 255]);
	AsyncConnection.Send("first", {}, () => {});
	AsyncConnection.Send(arrBytes, {}, () => {});
	arrBytes.fill(0);
	AsyncConnection.Send("blocked", { Blocking: true }, (RequestError) => {
		g_Assert.match(RequestError.message, /blocking WebSocket/);
	});
	vecCallbacks.shift()(null, true);
	g_Assert.deepStrictEqual([...vecCalls.at(-1).Data], [1, 255]);
	vecCallbacks.shift()(null, true);

	let strReceived = null;
	const Subscription = AsyncConnection.AddListener("Message", ({ Data }) => {
		strReceived = Data;
		Subscription.Remove();
	});
	vecCallbacks.shift()(null, { Type: "TEXT", Data: "echo" });
	g_Assert.equal(strReceived, "echo");
	g_Assert.equal(vecCallbacks.length, 0);
	AsyncConnection.Close({ Blocking: true }, (RequestError, bClosed) => {
		g_Assert.equal(RequestError, null);
		g_Assert.equal(bClosed, true);
	});
}

function TestStorage() {
	const vecTrace = [];
	let unOpenCount = 0;
	const Native = {
		Begin(hSession, Options, Complete) { vecTrace.push(["Begin", hSession]); Complete(null, true); },
		Close(hSession, Options, Complete) { vecTrace.push(["Close", hSession]); Complete(null, true); },
		Commit(hSession, Options, Complete) { vecTrace.push(["Commit", hSession]); Complete(null, true); },
		Connect(strConnection, strBackend, Options, Complete) { Complete(null, ++unOpenCount); },
		Execute(hSession, strSQL, Parameters, Options, Complete) { vecTrace.push([strSQL, hSession]); Complete((strSQL === "FAIL") ? new Error("statement failed") : null, 1n); },
		Query(hSession, strSQL, Parameters, Options, Complete) { Complete(null, []); },
		Rollback(hSession, Options, Complete) { vecTrace.push(["Rollback", hSession]); Complete(null, true); },
	};
	const { CreateStorage } = LoadPackage("storage", { soci: Native });
	const Storage = CreateStorage("dbname=fixture");
	Storage.Transaction([{ SQL: "FIRST" }, { SQL: "SECOND" }], { Blocking: true }, (RequestError, vecResults) => {
		g_Assert.equal(RequestError, null);
		g_Assert.deepStrictEqual(Array.from(vecResults), [1n, 1n]);
	});
	g_Assert.deepStrictEqual(vecTrace, [["Begin", 1], ["FIRST", 1], ["SECOND", 1], ["Commit", 1]]);
	vecTrace.length = 0;
	Storage.Transaction([{ SQL: "FAIL" }, { SQL: "MUST NOT RUN" }], { Blocking: true }, (RequestError) => {
		g_Assert.match(RequestError.message, /statement failed/);
	});
	g_Assert.deepStrictEqual(vecTrace, [["Begin", 1], ["FAIL", 1], ["Rollback", 1], ["Close", 1]]);
	Storage.Migrate([{ Version: 1, Statements: [{ SQL: "CREATE" }] }], {}, (RequestError, vecVersions) => {
		g_Assert.equal(RequestError, null);
		g_Assert.deepStrictEqual(Array.from(vecVersions), [1n]);
	});
	Storage.Close({}, (RequestError, bClosed) => {
		g_Assert.equal(RequestError, null);
		g_Assert.equal(bClosed, true);
	});
}

function TestFleet() {
	const vecCommands = [];
	const vecEntry = ["41-0", ["Type", "MatchFinished", "Payload", '{"Score":5}']];
	const { CreateFleet } = LoadPackage("fleet", { redis: {
		command(hClient, vecCommand, Options, Callback) {
			vecCommands.push(Array.from(vecCommand));
			if (vecCommand[0] === "XREADGROUP") {
				Callback(null, [[vecCommand.at(-2), [vecEntry]]]);
			} else if (vecCommand[0] === "XADD") {
				Callback(null, "41-0");
			} else {
				Callback(null, 1n);
			}
		},
		get() {},
		set() {},
	} });
	const Fleet = CreateFleet(1, "Community");
	Fleet.PublishEvent("Matches", "MatchFinished", { Score: 5 }, {}, (RequestError, strID) => {
		g_Assert.equal(RequestError, null);
		g_Assert.equal(strID, "41-0");
	});
	Fleet.ReadEvents("Matches", "Leaderboard", "Server", {}, (RequestError, vecEvents) => {
		g_Assert.equal(RequestError, null);
		g_Assert.equal(vecEvents[0].Payload.Score, 5);
	});
	Fleet.AcknowledgeEvent("Matches", "Leaderboard", "41-0", {}, (RequestError, unAcknowledged) => {
		g_Assert.equal(RequestError, null);
		g_Assert.equal(unAcknowledged, 1n);
	});
	g_Assert.deepStrictEqual(vecCommands.map(vecCommand => vecCommand[0]), ["XADD", "XREADGROUP", "XACK"]);
	g_Assert.throws(() => Fleet.ReadEvents("Matches", "Leaderboard", "Server", { Blocking: true, WaitMilliseconds: 100 }, () => {}), /blocking mode/);
}

async function Main() {
	await TestWebSocket();
	TestStorage();
	TestFleet();
	console.log("WebSocket, Storage, and Fleet facade contracts passed with native doubles.");
}

Main().catch((Failure) => {
	console.error(Failure);
	process.exitCode = 1;
});
