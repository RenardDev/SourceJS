"use strict";

const { GetInstalledMaps, GetMapName } = require("engines/server");
const { GetEntitiesByClassName } = require("entities");

function FindNextMap(vecRotation = null, strCurrentMap = GetMapName()) {
	if (((vecRotation !== null) && !Array.isArray(vecRotation)) || (typeof strCurrentMap !== "string")) {
		throw new TypeError("FindNextMap expects a rotation array and a current map name.");
	}

	const setInstalledMaps = new Set(GetInstalledMaps());
	const setEligibleMaps = new Set();

	for (const strMapName of vecRotation ?? setInstalledMaps) {
		if ((typeof strMapName !== "string") || (strMapName.length === 0)) {
			throw new TypeError("Map rotation entries must be nonempty strings.");
		}

		if (setInstalledMaps.has(strMapName)) {
			setEligibleMaps.add(strMapName);
		}
	}

	const vecEligibleMaps = [...setEligibleMaps];
	const nCurrentMapIndex = vecEligibleMaps.indexOf(strCurrentMap);

	return (vecEligibleMaps.length === 0) ? null : vecEligibleMaps[(nCurrentMapIndex + 1) % vecEligibleMaps.length];
}

function GetSpawnPoints(vecClassNames) {
	if (!Array.isArray(vecClassNames)) {
		throw new TypeError("GetSpawnPoints expects an array of exact spawn entity class names.");
	}

	for (const strClassName of vecClassNames) {
		if ((typeof strClassName !== "string") || (strClassName.length === 0)) {
			throw new TypeError("Spawn entity class names must be nonempty strings.");
		}
	}

	const vecSpawnPoints = [];
	for (const strClassName of new Set(vecClassNames)) {
		for (const Spawn of GetEntitiesByClassName(strClassName)) {
			if (Spawn.Valid) {
				vecSpawnPoints.push(Spawn);
			}
		}
	}

	return vecSpawnPoints;
}

module.exports = { FindNextMap, GetSpawnPoints };
