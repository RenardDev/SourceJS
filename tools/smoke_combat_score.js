"use strict";

const Assert = require("node:assert/strict");
const FileSystem = require("node:fs");
const Path = require("node:path");
const VM = require("node:vm");

const g_strPluginRoot = Path.join(__dirname, "../examples/plugins/disabled/combat-score");
const { BuildDigitLayout } = require(Path.join(g_strPluginRoot, "score"));
const g_mapEvents = new Map();
const g_mapEntities = new Map();
const g_mapSubscriptions = new Map();
const g_setDelays = new Set();
const g_setDownloads = new Set();
const g_vecEffects = [];
const g_vecWarnings = [];
const g_vecArchives = [];
const g_Spine = { X: 10, Y: 20, Z: 64 };
const g_PlayerEntity = {
	GetEntityDataMapPropertyVector(strPath) {
		Assert.equal(strPath, "m_angAbsRotation");
		return { X: 0, Y: 0, Z: 0 };
	},
};
let g_bSpineAttachmentAvailable = true;
let g_Forward = { X: 1, Y: 0, Z: 0 };
let g_unEntityIndex = 100;
let g_strDownloadURL = "";

class TestDelay {
	constructor(flSeconds, Callback, vecArguments, bCancelOnLevelEnd) {
		Assert.equal(bCancelOnLevelEnd, true);
		this.m_flSeconds = flSeconds;
		this.m_Callback = Callback;
		this.m_vecArguments = vecArguments;
		g_setDelays.add(this);
	}

	DisposeDelay() {
		return g_setDelays.delete(this);
	}

	Run() {
		Assert.equal(this.DisposeDelay(), true);
		this.m_Callback(...this.m_vecArguments);
	}
}

class TestTemporaryEntity {
	constructor(strName, Values) {
		Assert.equal(strName, "breakmodel");
		this.m_Values = Values;
		this.Template = { FindTemporaryEntityProperty: (strPath) => ({ Path: strPath }) };
	}

	SetTemporaryEntityProperty(strPath, Value) {
		this.m_Values[strPath] = Value;
	}

	CreateTemporaryEntity() {
		g_vecEffects.push(this.m_Values);
		return true;
	}
}

function RegisterSubscription(strEventName, Callback) {
	g_mapSubscriptions.set(strEventName, Callback);

	return { DisposeListener: () => g_mapSubscriptions.delete(strEventName) };
}

function SpawnTemporaryEntity(strClassName) {
	Assert.equal(strClassName, "prop_dynamic_override");
	const unIndex = g_unEntityIndex++;
	const Entity = {
		Index: unIndex,
		HandleValue: unIndex + 1000,
		Valid: true,
		Keys: {},
		GetEntityDataMapPropertyVector(strPath) {
			if (strPath === "m_vecAbsOrigin") {
				return this.Keys.origin;
			}

			Assert.equal(strPath, "m_angAbsRotation");
			const [flPitch, flYaw, flRoll] = this.Keys.angles.split(" ").map(Number);
			return { X: flPitch, Y: flYaw, Z: flRoll };
		},
		RemoveEntity() {
			this.Valid = false;
			g_mapEntities.delete(this.Index);
		},
	};
	g_mapEntities.set(unIndex, Entity);

	return Entity;
}

function MakeAngleBasis(Angles) {
	const flPitch = ((Angles.Pitch ?? Angles.X) * Math.PI) / 180;
	const flYaw = ((Angles.Yaw ?? Angles.Y) * Math.PI) / 180;
	const flRoll = ((Angles.Roll ?? Angles.Z) * Math.PI) / 180;
	const flPitchSin = Math.sin(flPitch);
	const flPitchCos = Math.cos(flPitch);
	const flYawSin = Math.sin(flYaw);
	const flYawCos = Math.cos(flYaw);
	const flRollSin = Math.sin(flRoll);
	const flRollCos = Math.cos(flRoll);

	return {
		Forward: { X: flPitchCos * flYawCos, Y: flPitchCos * flYawSin, Z: -flPitchSin },
		Right: { X: (flRollCos * flYawSin) - (flRollSin * flPitchSin * flYawCos), Y: -(flRollSin * flPitchSin * flYawSin) - (flRollCos * flYawCos), Z: -(flRollSin * flPitchCos) },
		Up: { X: (flRollCos * flPitchSin * flYawCos) + (flRollSin * flYawSin), Y: (flRollCos * flPitchSin * flYawSin) - (flRollSin * flYawCos), Z: flRollCos * flPitchCos },
	};
}

function ReadAnglesFromBasis(Forward, Up) {
	const flHorizontal = Math.hypot(Forward.X, Forward.Y);
	const flPitch = Math.round((-Math.atan2(Forward.Z, flHorizontal) * 180) / Math.PI);
	const flYawRadians = (flHorizontal < 1e-8) ? Math.atan2(Up.Y, Up.X) : Math.atan2(Forward.Y, Forward.X);
	const flYaw = Math.round((flYawRadians * 180) / Math.PI);
	const flRoll = (flHorizontal < 1e-8) ? 0 : Math.round((Math.atan2((Up.X * Forward.Y) - (Up.Y * Forward.X), Up.Z) * 180) / Math.PI);

	return { X: flPitch, Y: (flYaw + 360) % 360, Z: flRoll };
}

const g_Modules = {
	"core/logger": { LogWarning: (strMessage) => g_vecWarnings.push(strMessage) },
	cvars: {
		GetConVar(strName) {
			Assert.equal(strName, "sv_downloadurl");
			return g_strDownloadURL;
		},
	},
	effects: { TemporaryEntity: TestTemporaryEntity },
	"engines/precache": { PrecacheModel: (strPath) => Number(strPath.match(/digit_(\d)\.mdl$/)[1]) + 1 },
	"entities/animation": {
		GetAttachment(Player, strName) {
			Assert.equal(strName, "spine");
			const Transform = { ConvertMatrixToArray: () => [[1, 0, 0, g_Spine.X], [0, 1, 0, g_Spine.Y], [0, 0, 1, g_Spine.Z]] };
			return g_bSpineAttachmentAvailable ? { Position: g_Spine, Transform } : null;
		},
	},
	"entities/datamaps": {
		CallEntityInputFunction(Entity, strInput, Value, Activator) {
			if (strInput === "SetParent") {
				Assert.deepEqual([Value, Activator.UserID], ["!activator", 5]);
				Entity.Keys.Parent = Activator.UserID;
				return true;
			}

			if (strInput === "SetParentAttachment") {
				Assert.equal(Entity.Keys.Parent, 5);
				Assert.equal(Value, "spine");
				Entity.Keys.Attachment = Value;
				Entity.Keys.origin = g_Spine;
				Entity.Keys.angles = "55 65 75";
				return true;
			}

			Assert.equal(strInput, "ClearParent");
			Assert.equal(Entity.Keys.Attachment, "spine");
			Entity.Keys.Parent = null;
			Entity.Keys.Attachment = null;
			return true;
		},
	},
	"entities/entity": { GetNativeEntityByIndex: (unIndex) => (unIndex === 5) ? g_PlayerEntity : g_mapEntities.get(unIndex) },
	"entities/factories": {
		CreateEntityByClassName: SpawnTemporaryEntity,
		DispatchEntitySpawn: (Entity) => Entity.Valid,
		SetEntityKeyValue(Entity, strKey, Value) {
			Entity.Keys[strKey] = Value;
			return true;
		},
	},
	"events/listener": {
		RegisterEventListener: (strName, Callback) => !!g_mapEvents.set(strName, Callback),
		UnregisterEventListener: (strName) => g_mapEvents.delete(strName),
	},
	filesystem: {
		DoesFileExist: () => g_vecArchives.length === 1,
		MountVPK(strPath) {
			g_vecArchives.push(strPath);
			return true;
		},
		UnmountVPK(strPath) {
			const nArchiveIndex = g_vecArchives.indexOf(strPath);
			if (nArchiveIndex < 0) {
				return false;
			}

			g_vecArchives.splice(nArchiveIndex, 1);
			return true;
		},
	},
	listeners: {
		RegisterLevelShutdownListener: (Callback) => RegisterSubscription("LevelShutdown", Callback),
		RegisterServerActivateListener: (Callback) => RegisterSubscription("ServerActivate", Callback),
		RegisterTickListener: (Callback) => RegisterSubscription("Tick", Callback),
	},
	"listeners/tick": { Delay: TestDelay },
	mathlib: { ConvertQAngleToVectors: MakeAngleBasis, ConvertVectorToQAngle: ReadAnglesFromBasis },
	players: {
		FromUserID: (nUserID) => ({ Index: nUserID, UserID: nUserID, Connected: true, Dead: false }),
		GetViewVector: () => g_Forward,
	},
	stringtables: {
		AddDownloadable: (strPath) => g_setDownloads.add(strPath).size - 1,
		UntrackDownloadable: (strPath) => g_setDownloads.delete(strPath),
	},
	"./score": require(Path.join(g_strPluginRoot, "score")),
};

function Fire(strEventName, Values) {
	g_mapEvents.get(strEventName)({
		GetEventInteger: (strField, nDefaultValue) => Values[strField] ?? nDefaultValue,
	});
}

function RunDelay(flSeconds) {
	const Delay = [...g_setDelays].find((Task) => Task.m_flSeconds === flSeconds);
	Assert.ok(Delay, `Missing timer for ${flSeconds} s`);
	Delay.Run();
}

function GetVisibleScore() {
	return [...g_mapEntities.values()].map((Entity) => Entity.Keys.model.match(/digit_(\d)\.mdl$/)[1]).join("");
}

const vecLayout = BuildDigitLayout(1234n, g_Spine, 0);
Assert.deepEqual(vecLayout.map((Digit) => Digit.Digit), [1, 2, 3, 4]);
Assert.deepEqual(vecLayout.map((Digit) => Digit.Offset), [-8.25, -2.75, 2.75, 8.25]);
Assert.deepEqual(vecLayout.map((Digit) => Digit.Yaw), [180, 180, 180, 180]);
Assert.deepEqual(vecLayout.map((Digit) => Digit.Position.Y), [28.25, 22.75, 17.25, 11.75]);
Assert.ok(vecLayout.every((Digit) => (Math.abs(Digit.Position.X - g_Spine.X) < 1e-9) && (Digit.Position.Z === 99)));

const vecTurnedLayout = BuildDigitLayout(25n, g_Spine, 90);
Assert.deepEqual(vecTurnedLayout.map((Digit) => Digit.Digit), [2, 5]);
Assert.ok(vecTurnedLayout.every((Digit) => (Math.abs(Digit.Position.Y - g_Spine.Y) < 1e-9) && (Digit.Yaw === 270)));
Assert.deepEqual(vecTurnedLayout.map((Digit) => Digit.Position.X), [7.25, 12.75]);
Assert.deepEqual(BuildDigitLayout(0n, g_Spine, 90)[0].Position, { X: 10, Y: 20, Z: 99 });

const Module = { exports: {} };
const strModulePath = Path.join(g_strPluginRoot, "index.js");
VM.runInNewContext(FileSystem.readFileSync(strModulePath, "utf8"), {
	module: Module,
	require: (strName) => g_Modules[strName],
}, { filename: strModulePath });

Module.exports.Load();
Assert.deepEqual(g_vecArchives, ["data/sourcejs_combat_score.vpk"]);
Fire("player_hurt", { attacker: 5, userid: 5, dmg_health: 10, health: 90 });
Fire("player_hurt", { attacker: 0, userid: 5, dmg_health: 10, health: 80 });
Fire("player_hurt", { attacker: 5, userid: 9, dmg_health: 0, dmg_armor: 20 });
Fire("infected_hurt", { attacker: 5, entityid: 33, amount: -1 });
Fire("infected_hurt", { attacker: 5, amount: 10 });
Fire("player_death", { attacker: 5, userid: 9 });
Assert.equal(g_setDelays.size, 0, "Invalid hits and death-only reports must not queue damage.");
Assert.equal(g_mapEvents.has("infected_death"), false);
Assert.equal(g_mapEvents.has("witch_killed"), false);

Fire("player_hurt", { attacker: 5, userid: 9, dmg_health: 30, health: 70 });
RunDelay(0.10);
Assert.equal(GetVisibleScore(), "30");
Assert.equal(g_setDownloads.size, 0, "A mounted VPK is not advertised for direct game-server downloads.");

Fire("player_hurt", { attacker: 5, userid: 9, dmg_health: 70, health: 0 });
Fire("player_death", { attacker: 5, userid: 9 });
RunDelay(0.10);
Assert.equal(GetVisibleScore(), "100");
Assert.equal(g_setDelays.size, 1, "Replacing the score must cancel the preceding drop.");

Assert.deepEqual([...g_mapEntities.values()].map((Entity) => Entity.Keys.origin.Y), [25.5, 20, 14.5]);
Assert.ok([...g_mapEntities.values()].every((Entity) => (Entity.Keys.Attachment === "spine") && (Entity.Keys.angles === "0 90 0") && (Entity.Keys.origin.Z === 99)));

const vecDisplayIndices = [...g_mapEntities.keys()];
g_Forward = { X: 0, Y: 1, Z: 0 };
g_mapSubscriptions.get("Tick")();
Assert.deepEqual([...g_mapEntities.keys()], vecDisplayIndices);
Assert.equal(GetVisibleScore(), "100");
Assert.deepEqual([...g_mapEntities.values()].map((Entity) => Entity.Keys.origin.X), [4.5, 10, 15.5]);
Assert.ok([...g_mapEntities.values()].every((Entity) => (Entity.Keys.Attachment === "spine") && (Entity.Keys.angles === "0 180 0") && (Entity.Keys.origin.Z === 99)));
Assert.equal(g_setDelays.size, 1, "Turning the display must not restart its drop timer.");

Fire("infected_hurt", { attacker: 5, entityid: 33, amount: 3 });
Fire("infected_hurt", { attacker: 5, entityid: 33, amount: 5 });
Fire("player_death", { attacker: 5, entityid: 33 });
RunDelay(0.10);
Assert.equal(GetVisibleScore(), "108");
RunDelay(3);
Assert.equal(g_mapEntities.size, 0);
Assert.deepEqual(g_vecEffects.map((Effect) => [Effect.ModelIndex, Effect.Count, Effect.LifeTime]), [[2, 1, 4], [1, 1, 4], [9, 1, 4]]);
Assert.ok(g_vecEffects.every((Effect) => (Effect["m_angRotation[0]"] === 0) && (Effect["m_angRotation[1]"] === 180) && (Effect["m_angRotation[2]"] === 0)));

Fire("player_disconnect", { userid: 5 });
g_bSpineAttachmentAvailable = false;
for (const nVictim of [9, 10, 11, 12, 13]) {
	Fire("player_hurt", { attacker: 5, userid: nVictim, dmg_health: 1, health: 30 });
}

RunDelay(0.10);
Assert.equal(g_mapEntities.size, 0, "A model without a spine attachment must not spawn root-parented digits.");
Assert.match(g_vecWarnings.shift(), /could not resolve the spine attachment/);
g_bSpineAttachmentAvailable = true;
Fire("player_hurt", { attacker: 5, userid: 14, dmg_health: 1, health: 30 });
RunDelay(0.10);
Assert.equal(GetVisibleScore(), "6", "Damage still accumulates when its display is unavailable.");
g_Spine.Z += 3;
g_mapSubscriptions.get("Tick")();
Assert.ok([...g_mapEntities.values()].every((Entity) => Entity.Keys.origin.Z === 102));

const HandleLevelShutdown = g_mapSubscriptions.get("LevelShutdown");
const HandleServerActivate = g_mapSubscriptions.get("ServerActivate");
Fire("player_hurt", { attacker: 5, userid: 9, dmg_health: 4 });
HandleLevelShutdown();
HandleServerActivate();
Fire("player_hurt", { attacker: 5, userid: 9, dmg_health: 7 });
RunDelay(0.10);
Assert.equal(GetVisibleScore(), "17", "Damage recorded before a map change survives cancellation of its display timer.");

for (const strDownloadURL of [null, " ", "ftp://example.test/l4d2", "http://", "https://example.test/l4d2/"]) {
	HandleLevelShutdown();
	g_strDownloadURL = strDownloadURL;
	HandleServerActivate();
	Assert.equal(g_setDownloads.size, (strDownloadURL === "https://example.test/l4d2/") ? 42 : 0);
}

Assert.ok(g_setDownloads.has("models/sourcejs/combat_score/digit_0.mdl"));
HandleLevelShutdown();
g_strDownloadURL = "";
HandleServerActivate();
Assert.equal(g_setDownloads.size, 0, "A map change must not restore FastDL entries after FastDL is disabled.");
Module.exports.Unload();
Assert.deepEqual([g_mapEntities.size, g_mapEvents.size, g_setDelays.size, g_setDownloads.size, g_mapSubscriptions.size, g_vecArchives.length], [0, 0, 0, 0, 0, 0]);
Assert.deepEqual(g_vecWarnings, []);

console.log("Combat Score damage totals, centered digit placement, client debris and cleanup passed with game IO doubles.");
