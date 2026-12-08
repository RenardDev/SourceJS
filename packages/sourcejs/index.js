"use strict";

const g_ModulePaths = Object.freeze({
	Auth: "auth",
	Autodoc: "autodoc",
	BitBuffers: "bitbuffers",
	Colors: "colors",
	Commands: "commands",
	Config: "config",
	Core: "core",
	CVars: "cvars",
	Effects: "effects",
	Engines: "engines",
	Entities: "entities",
	Events: "events",
	Extensions: "extensions",
	FileSystem: "filesystem",
	Filters: "filters",
	Fleet: "fleet",
	Globals: "globals",
	Ice: "ice",
	Interfaces: "interfaces",
	KeyValues: "keyvalues",
	Listeners: "listeners",
	Loggers: "loggers",
	Maps: "maps",
	MathLibrary: "mathlib",
	Memory: "memory",
	Menus: "menus",
	Messages: "messages",
	NetChannel: "netchannel",
	Paths: "paths",
	Physics: "physics",
	Players: "players",
	Plugins: "plugins",
	Profiler: "profiler",
	Public: "public",
	Settings: "settings",
	Steam: "steam",
	Storage: "storage",
	StringTables: "stringtables",
	Studio: "studio",
	Translations: "translations",
	UI: "ui",
	Weapons: "weapons",
	WebSocket: "websocket",
});

function InitializeSourceJS() {
	const { LogWarning } = require("loggers");

	try {
		const { AnnounceAvailableUpdate } = require("core/update");
		AnnounceAvailableUpdate();
	} catch {
		LogWarning("SourceJS startup update check could not be started.");
	}
}

for (const [strModuleName, strModulePath] of Object.entries(g_ModulePaths)) {
	Object.defineProperty(module.exports, strModuleName, {
		configurable: false,
		enumerable: true,
		get() {
			return require(strModulePath);
		},
	});
}

if (Object.hasOwn(module, "IsSourceJSStartup") && (module.IsSourceJSStartup === true)) {
	InitializeSourceJS();
}
