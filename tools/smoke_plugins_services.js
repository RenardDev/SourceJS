"use strict";

const g_Assert = require("node:assert/strict");
const g_FileSystem = require("node:fs");
const g_Path = require("node:path");
const g_VM = require("node:vm");

function LoadPackage(strModule, Modules) {
	const Module = { exports: {} };
	const strSourcePath = g_Path.join(__dirname, "../packages/sourcejs", `${strModule}.js`);
	g_VM.runInNewContext(g_FileSystem.readFileSync(strSourcePath, "utf8"), {
		module: Module,
		require(strDependency) {
			g_Assert.ok(Object.hasOwn(Modules, strDependency));
			return Modules[strDependency];
		},
	});

	return Module.exports;
}

function CheckPluginServices() {
	const mapListeners = new Map();
	const ListenerRuntime = {
		AddListener(strEventName, Callback) {
			const setListeners = mapListeners.get(strEventName) ?? new Set();
			setListeners.add(Callback);
			mapListeners.set(strEventName, setListeners);
			return true;
		},
		RemoveListener(strEventName, Callback) {
			return mapListeners.get(strEventName)?.delete(Callback) ?? false;
		},
		GetListenerCount(strEventName) {
			return mapListeners.get(strEventName)?.size ?? 0;
		},
		Emit(strEventName, strEnvelope) {
			const vecListeners = [...(mapListeners.get(strEventName) ?? [])];
			for (const Callback of vecListeners) {
				Callback(strEventName, strEnvelope);
			}
			return vecListeners.length;
		},
	};
	const NewContext = () => LoadPackage("plugins/services", { "plugins/bus": LoadPackage("plugins/bus", { "internal/runtime": { GetModule: () => ListenerRuntime } }) });
	const Provider = NewContext();
	const Caller = NewContext();
	const Score = Provider.RegisterService("Match.Score", 1, (Payload) => ({ Score: Payload.Score + 1 }));
	g_Assert.equal(Caller.HasService("Match.Score", 1), true);
	g_Assert.equal(Caller.HasService("Match.Score", 2), false);
	g_Assert.equal(Caller.CallService("Match.Score", 1, { Score: 3 }).Score, 4);
	g_Assert.throws(() => Caller.RegisterService("Match.Score", 1, () => null), /already registered/);
	const Cycle = Caller.RegisterService("Match.Cycle", 1, () => Provider.CallService("Match.Cycle", 1, null));
	g_Assert.throws(() => Provider.CallService("Match.Cycle", 1, null), /Cyclic service call/);
	g_Assert.equal(Cycle.Remove(), true);
	g_Assert.equal(Score.Remove(), true);
	g_Assert.equal(Caller.HasService("Match.Score", 1), false);
	g_Assert.throws(() => Caller.CallService("Match.Score", 1, { Score: 3 }), /requires|provider/);
}

function CheckReplyCleanupFailures() {
	const CleanupFailure = new Error("Injected reply listener removal failure.");
	for (const DispatchFailure of [new Error("Injected dispatch failure."), undefined]) {
		let ReceiveReply;
		const vecOperations = [];
		const Caller = LoadPackage("plugins/services", {
			"plugins/bus": {
				GetListenerCount(strChannelName) {
					return strChannelName === "Services.Request.Health.Check.1" ? 1 : 0;
				},
				On(strChannelName, Callback) {
					vecOperations.push("register");
					g_Assert.equal(strChannelName, "Services.Reply.0");
					ReceiveReply = Callback;
					return true;
				},
				Emit() {
					vecOperations.push("dispatch");
					throw DispatchFailure;
				},
				Off(strChannelName, Callback) {
					vecOperations.push("remove");
					g_Assert.equal(strChannelName, "Services.Reply.0");
					g_Assert.equal(Callback, ReceiveReply);
					throw CleanupFailure;
				},
			},
		});

		g_Assert.throws(() => Caller.CallService("Health.Check", 1, null), (Failure) => {
			g_Assert.equal(Failure.name, "AggregateError");
			g_Assert.deepEqual(Array.from(Failure.errors), [DispatchFailure, CleanupFailure]);
			return true;
		});
		g_Assert.deepEqual(vecOperations, ["register", "dispatch", "remove"]);
	}
}

CheckPluginServices();
CheckReplyCleanupFailures();
console.log("Plugin services contracts passed.");
