"use strict";

const g_Assert = require("node:assert/strict");
const g_FileSystem = require("node:fs");
const g_Path = require("node:path");
const g_VM = require("node:vm");

function LoadPackage(strName, Dependencies) {
	const Module = { exports: {} };
	const strPath = g_Path.join(__dirname, "../packages/sourcejs", `${strName}.js`);
	g_VM.runInNewContext(g_FileSystem.readFileSync(strPath, "utf8"), {
		module: Module,
		require(strDependency) {
			g_Assert.ok(Object.hasOwn(Dependencies, strDependency));
			return Dependencies[strDependency];
		},
	}, { filename: strPath });

	return Module.exports;
}

function CheckMaps() {
	const Spawn = { Valid: true, Index: 42 };
	const { FindNextMap, GetSpawnPoints } = LoadPackage("maps", {
		"engines/server": { GetInstalledMaps: () => ["one", "two", "three"], GetMapName: () => "two" },
		entities: { GetEntitiesByClassName: (strClassName) => (strClassName === "Start") ? [Spawn, { Valid: false }] : [] },
	});
	g_Assert.equal(FindNextMap(), "three");
	g_Assert.equal(FindNextMap(["one", "missing", "two", "one"]), "one");
	g_Assert.equal(FindNextMap(["one", "two"], "unknown"), "one");
	g_Assert.equal(FindNextMap(["missing"]), null);
	g_Assert.throws(() => FindNextMap([null]), /nonempty strings/);
	g_Assert.deepStrictEqual([...GetSpawnPoints(["Start", "Other", "Start"])], [Spawn]);
	g_Assert.throws(() => GetSpawnPoints(Array(1)), /nonempty strings/);
}

function CheckZones() {
	const { CreateBoxZone, CreateSphereZone, CreateZoneTracker } = LoadPackage("world/zones", {});
	const FirstCorner = { X: 2, Y: 2, Z: 2 };
	const Box = CreateBoxZone(FirstCorner, { X: -2, Y: -2, Z: -2 });
	FirstCorner.X = 4;
	g_Assert.equal(Box.Contains({ X: 2, Y: -2, Z: 0 }), true);
	g_Assert.equal(Box.Contains({ X: 3, Y: 0, Z: 0 }), false);

	const Sphere = CreateSphereZone({ X: 1, Y: 2, Z: 3 }, 5);
	g_Assert.equal(Sphere.Contains({ X: 4, Y: 6, Z: 3 }), true);
	g_Assert.equal(Sphere.Contains({ X: 4, Y: 6, Z: 4 }), false);
	g_Assert.throws(() => Sphere.Contains({ X: 0, Y: NaN, Z: 0 }), /finite/);

	const Center = { X: 0, Y: 0, Z: 0 };
	const Tracker = CreateZoneTracker(CreateSphereZone(Center, 5));
	const Inside = { ID: "PlayerOne", Position: { X: 3, Y: 4, Z: 0 } };
	const Outside = { ID: "PlayerTwo", Position: { X: 5, Y: 5, Z: 0 } };
	g_Assert.deepStrictEqual([...Tracker.Update([Inside, Outside]).Entered], ["PlayerOne"]);
	g_Assert.throws(() => Tracker.Update([Inside, Inside]), /unique/);
	g_Assert.deepStrictEqual([...Tracker.Update([Inside]).Inside], ["PlayerOne"]);
	g_Assert.deepStrictEqual([...Tracker.Update([]).Exited], ["PlayerOne"]);
}

CheckMaps();
CheckZones();
console.log("Map rotation and zone occupancy passed.");
