"use strict";

const Assert = require("node:assert/strict");
const FileSystem = require("node:fs");
const Path = require("node:path");
const VM = require("node:vm");

const g_mapTriggers = new Map();
const g_mapEntities = new Map();
const g_vecTraces = [];
const g_vecHints = [];
const g_vecPhysicsOperations = [];
const g_vecErrors = [];
const g_setListeners = new Set();
const g_setDelays = new Set();
let g_unNextEntityIndex = 2;
let g_bGroundAvailable = true;
let g_bClearanceAvailable = true;
let g_bPhysicsAvailable = true;

class TestVector {
	constructor(X, Y, Z) {
		this.X = X;
		this.Y = Y;
		this.Z = Z;
	}

	AddVector(Vector) {
		return new TestVector(this.X + Vector.X, this.Y + Vector.Y, this.Z + Vector.Z);
	}

	MultiplyScalar(dblScale) {
		return new TestVector(this.X * dblScale, this.Y * dblScale, this.Z * dblScale);
	}
}

function TraceRay(Ray) {
	g_vecTraces.push(Ray);
	if (Ray.Minimums) {
		return { StartSolid: !g_bClearanceAvailable };
	}

	if (Ray.Start.X === Ray.End.X) {
		return { Hit: g_bGroundAvailable, EndPosition: { X: 140, Y: 20, Z: 12 }, Plane: { Normal: { Z: 1 } } };
	}

	return { Hit: true, EndPosition: { X: 152, Y: 20, Z: 30 } };
}

function CreateEntityByClassName(strClassName) {
	Assert.equal(strClassName, "prop_physics");
	const unIndex = g_unNextEntityIndex++;
	const Entity = {
		Index: unIndex,
		HandleValue: unIndex + 4096,
		Valid: true,
		RemoveEntity() {
			g_mapEntities.delete(this.Index);
			this.Valid = false;
		},
	};
	g_mapEntities.set(unIndex, Entity);

	return Entity;
}

function RecordPhysicsOperation(strName, ...vecArguments) {
	g_vecPhysicsOperations.push([strName, ...vecArguments]);

	return true;
}

function RegisterListener(Callback) {
	g_setListeners.add(Callback);

	return { DisposeListener: () => g_setListeners.delete(Callback) };
}

class TestDelay {
	constructor(flDelaySeconds, Callback, vecArguments, bCancelOnLevelEnd) {
		Assert.ok(flDelaySeconds > 0);
		Assert.equal(bCancelOnLevelEnd, true);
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

const g_Modules = {
	commands: { BLOCK: 1, CONTINUE: 0, Command: class { constructor(Payload) { Object.assign(this, Payload); } } },
	"commands/say": {
		RegisterCommand: (strTrigger, Callback) => !!g_mapTriggers.set(strTrigger, Callback),
		UnregisterCommand: (strTrigger) => g_mapTriggers.delete(strTrigger),
	},
	"core/logger": { LogError: (strMessage) => g_vecErrors.push(strMessage) },
	"engines/precache": { PrecacheModel: () => 12 },
	"engines/trace": { ContentMasks: { Solid: 1 }, TraceRay },
	"entities/entity": { GetNativeEntityByIndex: (unIndex) => g_mapEntities.get(unIndex) },
	"entities/factories": {
		CreateEntityByClassName,
		DispatchEntitySpawn: RecordPhysicsOperation.bind(null, "Spawn"),
		SetEntityKeyValue: (Entity, strKeyName, Value) => RecordPhysicsOperation(strKeyName, Value),
	},
	filesystem: { DoesFileExist: (strName) => strName === "models/props_junk/gnome.mdl" },
	listeners: { RegisterClientDisconnectListener: RegisterListener, RegisterLevelShutdownListener: RegisterListener },
	"listeners/tick": { Delay: TestDelay },
	messages: { HintText: class { constructor(strText) { g_vecHints.push(strText); } SendUserMessage() { return true; } } },
	players: {
		Player: (unIndex) => ({ Index: unIndex, Connected: true, Dead: false }),
		GetEyeLocation: () => new TestVector(0, 20, 70),
		GetViewVector: () => new TestVector(1, 0, -0.25),
	},
	physics: {
		GetEntityPhysicsObject: () => g_bPhysicsAvailable ? {
			EnableGravity: RecordPhysicsOperation.bind(null, "Gravity"),
			SetAngularDamping: RecordPhysicsOperation.bind(null, "AngularDamping"),
			SetAngularDrag: RecordPhysicsOperation.bind(null, "AngularDrag"),
			SetAsleep: RecordPhysicsOperation.bind(null, "Sleep"),
			ApplyTorqueCenter: RecordPhysicsOperation.bind(null, "Torque"),
		} : null,
	},
};

const Module = { exports: {} };
const strSourcePath = Path.join(__dirname, "../examples/plugins/disabled/hover-gnome/index.js");
VM.runInNewContext(FileSystem.readFileSync(strSourcePath, "utf8"), {
	module: Module,
	require(strName) {
		Assert.ok(Object.hasOwn(g_Modules, strName), `Unexpected dependency: ${strName}`);

		return g_Modules[strName];
	},
}, { filename: strSourcePath });

Module.exports.Load();
Assert.deepStrictEqual([...g_mapTriggers.keys()], ["!gnome", "/gnome"]);
Assert.equal(g_mapTriggers.get("!gnome")({ Index: 1, Name: "!gnome" }), 0);
Assert.equal(g_vecTraces.length, 3);
Assert.equal(g_mapEntities.size, 1);
Assert.equal(JSON.stringify(g_vecPhysicsOperations.find(([strName]) => strName === "origin")[1]), '{"X":140,"Y":20,"Z":60}');
Assert.equal(JSON.stringify(g_vecPhysicsOperations.slice(-5)), '[["Gravity",false],["AngularDamping",0],["AngularDrag",0],["Sleep",false],["Torque",{"X":0,"Y":0,"Z":12}]]');
Assert.equal(g_setDelays.size, 0, "An initialized prop must not have its motion corrected on a later tick.");

g_bGroundAvailable = false;
Assert.equal(g_mapTriggers.get("/gnome")({ Index: 1, Name: "/gnome" }), 1);
Assert.equal(g_mapEntities.size, 1);
Assert.match(g_vecHints.at(-1), /open ground/);
g_bGroundAvailable = true;
g_bClearanceAvailable = false;
g_mapTriggers.get("/gnome")({ Index: 1, Name: "/gnome" });
Assert.equal(g_mapEntities.size, 1);
g_bClearanceAvailable = true;
g_bPhysicsAvailable = false;
Assert.equal(g_mapTriggers.get("/gnome")({ Index: 1, Name: "/gnome" }), 1);
Assert.equal(g_mapEntities.size, 1);
Assert.equal(g_mapEntities.has(2), false);
Assert.equal(g_setDelays.size, 1);
g_setDelays.values().next().value.Run();
Assert.equal(g_setDelays.size, 1, "A prop without physics should continue the bounded initialization retry.");
g_bPhysicsAvailable = true;
g_setDelays.values().next().value.Run();
Assert.equal(g_setDelays.size, 0);
Assert.equal(g_vecPhysicsOperations.filter(([strName]) => strName === "Torque").length, 2);
Assert.deepStrictEqual(g_vecErrors, []);

g_bPhysicsAvailable = false;
g_mapTriggers.get("!gnome")({ Index: 1, Name: "!gnome" });
let unRetries = 0;
while (g_setDelays.size > 0) {
	Assert.ok(++unRetries <= 8);
	g_setDelays.values().next().value.Run();
}

Assert.equal(unRetries, 8);
Assert.equal(g_mapEntities.size, 0);
Assert.match(g_vecErrors.at(-1), /did not expose a VPhysics object/);
g_mapTriggers.get("!gnome")({ Index: 1, Name: "!gnome" });
Assert.equal(g_setDelays.size, 1);
Module.exports.Unload();
Assert.equal(g_setDelays.size, 0);
Assert.equal(g_mapEntities.size, 0);
Assert.equal(g_mapTriggers.size, 0);
Assert.equal(g_setListeners.size, 0);

console.log("Hover gnome trace, one-shot torque, delayed initialization and cleanup passed with game IO doubles.");
