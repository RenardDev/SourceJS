"use strict";

const g_Assert = require("node:assert/strict");
const g_FileSystem = require("node:fs");
const g_Path = require("node:path");
const g_VM = require("node:vm");

const g_strSourcePath = g_Path.join(__dirname, "../examples/plugins/disabled/view-angle-ray/index.js");

function TestViewAngleRay() {
	const mapListeners = new Map();
	const mapPlayers = new Map();
	const mapCommands = new Map();
	const vecMessages = [];
	const vecTraces = [];
	const vecBeams = [];
	const Eye = { X: 30, Y: 40, Z: 60 };
	const EndPosition = { X: 30, Y: 240, Z: 60 };
	const CurrentPlayer = { Index: 2, UserID: 80, Connected: true, FakeClient: false, Dead: false };
	const unSolidMask = 0x200400B;
	let Draw = null;
	let unPrecaches = 0;
	let bStartSolid = false;
	let bRejectBeam = false;

	function Subscribe(strEvent, Callback) {
		g_Assert.strictEqual(mapListeners.has(strEvent), false);
		mapListeners.set(strEvent, Callback);

		return { DisposeListener: () => mapListeners.delete(strEvent) };
	}

	class Repeat {
		constructor(Callback) {
			this.m_Callback = Callback;
		}

		StartRepeat(flInterval) {
			g_Assert.strictEqual(flInterval, 0.10);
			Draw = this.m_Callback;
			return true;
		}

		DisposeRepeat() {
			Draw = null;
		}
	}

	const Dependencies = {
		"commands/server": {
			RegisterCommand(strCommandName, Callback) {
				g_Assert.strictEqual(mapCommands.has(strCommandName), false);
				mapCommands.set(strCommandName, Callback);

				return true;
			},
			UnregisterCommand(strCommandName, Callback) {
				g_Assert.strictEqual(mapCommands.get(strCommandName), Callback);

				return mapCommands.delete(strCommandName);
			},
		},
		"core/logger": {
			LogInfo: (strMessage) => vecMessages.push(strMessage),
			LogWarning: (strMessage) => { throw new Error(strMessage); },
		},
		effects: {
			CreateTemporaryEntity(strName, Properties, vecRecipients) {
				vecBeams.push(structuredClone({ Name: strName, Properties, Recipients: vecRecipients }));

				return !bRejectBeam;
			},
		},
		"engines/precache": {
			PrecacheModel(strMaterial, bPreload) {
				g_Assert.strictEqual(strMaterial, "materials/sprites/laserbeam.vmt");
				g_Assert.strictEqual(bPreload, true);
				++unPrecaches;

				return 17;
			},
		},
		"engines/trace": {
			ContentMasks: { Solid: unSolidMask },
			TraceRay(Ray, unMask, vecIgnoredIndices) {
				vecTraces.push(structuredClone({ Ray, Mask: unMask, IgnoredIndices: vecIgnoredIndices }));

				return { EndPosition, StartSolid: bStartSolid, AllSolid: false, Fraction: 200 / 4096 };
			},
		},
		listeners: {
			RegisterPlayerRunCommandListener: (Callback) => Subscribe("PrePlayerRunCommand", Callback),
			RegisterClientDisconnectListener: (Callback) => Subscribe("ClientDisconnect", Callback),
			RegisterLevelShutdownListener: (Callback) => Subscribe("LevelShutdown", Callback),
		},
		"listeners/tick": { Repeat },
		mathlib: {
			ConvertQAngleToVectors(Angles) {
				g_Assert.deepStrictEqual(structuredClone(Angles), { Pitch: 0, Yaw: 90, Roll: 0 });

				return { Forward: { X: 0, Y: 1, Z: 0 }, Up: { X: 0, Y: 0, Z: 1 } };
			},
		},
		players: {
			GetEyeLocation(Player) {
				g_Assert.strictEqual(Player, CurrentPlayer);

				return Eye;
			},
			Player: (unClientIndex) => mapPlayers.get(unClientIndex) ?? null,
		},
	};
	const Module = { exports: {} };
	g_VM.runInNewContext(g_FileSystem.readFileSync(g_strSourcePath, "utf8"), { module: Module, require: (strName) => Dependencies[strName] }, { filename: g_strSourcePath });
	Module.exports.Load();

	const ShowStatus = mapCommands.get("sjs_view_angle_ray_status");
	ShowStatus();
	g_Assert.strictEqual(vecMessages.at(-1), "View Angle Ray: Callbacks=0 HumanCallbacks=0 Samples=0 BeamsAccepted=0 BeamsRejected=0");

	mapPlayers.set(CurrentPlayer.Index, CurrentPlayer);
	const PrePlayerRunCommand = mapListeners.get("PrePlayerRunCommand");
	const UserCommand = { ViewAngles: { Pitch: 0, Yaw: 0, Roll: 0 } };
	PrePlayerRunCommand(CurrentPlayer, UserCommand);
	UserCommand.ViewAngles.Yaw = 90;
	PrePlayerRunCommand(CurrentPlayer, UserCommand);
	UserCommand.ViewAngles.Yaw = -90;
	g_Assert.strictEqual(vecTraces.length, 0, "do not trace inside the command hook");
	Draw();
	Draw();

	g_Assert.deepStrictEqual(vecTraces, [{ Ray: { Start: Eye, End: { X: 30, Y: 4136, Z: 60 } }, Mask: unSolidMask, IgnoredIndices: [2] }]);
	g_Assert.strictEqual(vecBeams.length, 1);
	g_Assert.strictEqual(vecBeams[0].Name, "BeamPoints");
	g_Assert.deepStrictEqual(vecBeams[0].Recipients, [2]);
	g_Assert.deepStrictEqual(vecBeams[0].Properties.StartPoint, { X: 30, Y: 52, Z: 54 });
	g_Assert.deepStrictEqual(vecBeams[0].Properties.EndPoint, EndPosition);
	g_Assert.strictEqual(vecBeams[0].Properties.Model, 17);
	g_Assert.strictEqual(unPrecaches, 1);

	UserCommand.ViewAngles.Yaw = 90;
	PrePlayerRunCommand({ ...CurrentPlayer, FakeClient: true }, UserCommand);
	PrePlayerRunCommand({ ...CurrentPlayer, Dead: true }, UserCommand);
	PrePlayerRunCommand(CurrentPlayer, { ViewAngles: { Pitch: NaN, Yaw: 90, Roll: 0 } });
	Draw();
	g_Assert.strictEqual(vecTraces.length, 1);
	ShowStatus();
	g_Assert.strictEqual(vecMessages.at(-1), "View Angle Ray: Callbacks=5 HumanCallbacks=4 Samples=2 BeamsAccepted=1 BeamsRejected=0");

	PrePlayerRunCommand(CurrentPlayer, UserCommand);
	mapPlayers.set(2, { ...CurrentPlayer, UserID: 81 });
	Draw();
	g_Assert.strictEqual(vecTraces.length, 1, "the old sample must not be used for a reused player index");

	mapPlayers.set(2, CurrentPlayer);
	PrePlayerRunCommand(CurrentPlayer, UserCommand);
	mapListeners.get("ClientDisconnect")(2);
	Draw();
	g_Assert.strictEqual(vecTraces.length, 1);

	bStartSolid = true;
	PrePlayerRunCommand(CurrentPlayer, UserCommand);
	Draw();
	g_Assert.strictEqual(vecTraces.length, 2);
	g_Assert.strictEqual(vecBeams.length, 1, "do not draw a beam through the solid containing the eye");

	bStartSolid = false;
	PrePlayerRunCommand(CurrentPlayer, UserCommand);
	Draw();
	g_Assert.strictEqual(unPrecaches, 1);
	PrePlayerRunCommand(CurrentPlayer, UserCommand);
	mapListeners.get("LevelShutdown")();
	Draw();
	g_Assert.strictEqual(vecBeams.length, 2);
	bRejectBeam = true;
	PrePlayerRunCommand(CurrentPlayer, UserCommand);
	Draw();
	g_Assert.strictEqual(unPrecaches, 2);
	ShowStatus();
	g_Assert.strictEqual(vecMessages.at(-1), "View Angle Ray: Callbacks=1 HumanCallbacks=1 Samples=1 BeamsAccepted=0 BeamsRejected=1");

	Module.exports.Unload();
	g_Assert.strictEqual(Draw, null);
	g_Assert.strictEqual(mapListeners.size, 0);
	g_Assert.strictEqual(mapCommands.size, 0);
}

TestViewAngleRay();
console.log("View Angle Ray smoke passed.");
