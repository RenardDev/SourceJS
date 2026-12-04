"use strict";

const { ExecuteServerCommand } = require("engines/server");
const { AddTransmitHook } = require("entities/transmit");
const {
	RegisterCombinerPreCacheListener,
	RegisterDataLoadedListener,
	RegisterDataUnloadedListener,
	RegisterServerActivateListener,
} = require("listeners");
const { LogInfo } = require("loggers");

const g_setReported = new Set();

function ReportTransmitHook(Player, Entity) {
	const strEvent = "EntityTransmitHook";
	if (g_setReported.has(strEvent)) {
		return true;
	}

	if (!Object.isFrozen(Player) || !Object.isFrozen(Entity) || !Number.isInteger(Player.Handle) || !Number.isInteger(Entity.Handle) || (Player.Index === Entity.Index)) {
		throw new Error(`Invalid entity pair: ${strEvent}.`);
	}

	g_setReported.add(strEvent);
	LogInfo("SOURCEJS_NATIVE_LISTENER_PASS %s PlayerIndex=%d EntityIndex=%d", strEvent, Player.Index, Entity.Index);

	return true;
}

function ReportCacheEvent(strEvent, strType, unHandle) {
	if (g_setReported.has(strEvent)) {
		return;
	}

	if ((typeof strType !== "string") || !Number.isInteger(unHandle) || (unHandle < 0)) {
		throw new Error(`Invalid model-cache event: ${strEvent}.`);
	}

	g_setReported.add(strEvent);
	LogInfo("SOURCEJS_NATIVE_LISTENER_PASS %s Type=%s Handle=%d", strEvent, strType, unHandle);
}

RegisterCombinerPreCacheListener((strType, unHandle) => ReportCacheEvent("CombinerPreCache", strType, unHandle));
RegisterDataLoadedListener((strType, unHandle) => ReportCacheEvent("DataLoaded", strType, unHandle));
RegisterDataUnloadedListener((strType, unHandle) => ReportCacheEvent("DataUnloaded", strType, unHandle));
const g_TransmitHook = AddTransmitHook(ReportTransmitHook);
RegisterServerActivateListener(() => {
	ExecuteServerCommand("sjs_cvar sv_hibernate_when_empty 0");
	LogInfo("SOURCEJS_NATIVE_LISTENERS_READY");
});

function Unload() {
	if (!g_TransmitHook.Remove()) {
		throw new Error("Native listener fixture transmit hook cleanup failed.");
	}
}

module.exports = { Unload };
