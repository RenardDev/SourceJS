# `require("maps")`

Use `maps` on the game thread to choose the next installed map and find spawn entities by class name.

| Function | Result |
| --- | --- |
| `FindNextMap(vecRotation = null, strCurrentMap = GetMapName())` | Next eligible map name, wrapping at the end. A `null` rotation uses the installed-map order. A supplied rotation keeps the first occurrence of each installed name. If the current map is outside the rotation, returns its first eligible entry. An empty eligible set returns `null`. |
| `GetSpawnPoints(vecClassNames)` | Array of valid live Entity wrappers for the exact engine class names supplied by the plugin. Each distinct class is scanned once. An empty list returns `[]`. |

Pass arrays of non-empty strings for the rotation and class names. Invalid values throw `TypeError`. Map names are matched exactly, and `strCurrentMap` must be a string when supplied.

```js
const { FindNextMap, GetSpawnPoints } = require("maps");

function PlanRotation(vecMapNames, vecSpawnClassNames) {
	const strNextMap = FindNextMap(vecMapNames);
	const unSpawnCount = GetSpawnPoints(vecSpawnClassNames).length;

	return { NextMap: strNextMap, SpawnCount: unSpawnCount };
}

module.exports = { PlanRotation };
```

Re-query spawn entities before acting on them. Their indexes can be reused after removal. To apply a chosen map, call `ChangeLevel()`. [Engine server API](engines-server.md)

For geometry queries and volumes, see the related APIs. [Engine trace](engines-trace.md) | [World zones](world-zones.md)
