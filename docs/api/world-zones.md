# `require("world/zones")`

Use these geometry helpers to define volumes in a plugin on any supported game SDK. Pass finite numeric `X`, `Y`
and `Z` components in one coordinate space, usually world coordinates. Box and sphere constructors copy coordinates
into read-only records. Their `Contains(Position)` methods include the boundary and throw for invalid coordinates.

| Export | Contract |
| --- | --- |
| `CreateBoxZone(FirstCorner, SecondCorner)` | Returns an axis-aligned zone with `Minimum`, `Maximum` and `Contains(Position)`. Either corner can contain the smaller value on any axis. |
| `CreateSphereZone(Center, dblRadius)` | Returns a sphere with `Center`, `Radius` and `Contains(Position)`. A negative or nonfinite radius throws. |
| `CreateZoneTracker(Zone)` | Starts with no occupants. Returns a tracker whose `Update(vecSubjects)` compares occupancy with the last successful update. `Zone` must supply `Contains(Position)`. |

`Update(vecSubjects)` takes an array of `{ ID, Position }` records and returns `{ Entered, Exited, Inside }`.
`Entered` lists new occupants and `Inside` lists all current occupants, both in input order. `Exited` lists former
occupants who moved out or were omitted, in their previous input order. IDs must be unique within an update and be
nonempty strings or nonnegative safe integers. Invalid input or a thrown `Contains()` call leaves prior occupancy
intact. A tracker rejects a reentrant update.

Read live entity positions on the game thread before calling `Update()`. Use IDs that remain stable for the lifetime
of each subject and create a fresh tracker at map change. These helpers evaluate coordinates only, so engine triggers,
collision and visibility are outside their scope.

## Example

The example exposes a point-in-zone check and tracks occupancy of the objective volume. Call
`UpdateObjectiveOccupancy([])` when no subjects remain to report any current occupants as having exited.

```js
const { CreateBoxZone, CreateSphereZone, CreateZoneTracker } = require("world/zones");

const g_SpawnZone = CreateBoxZone({ X: -64, Y: -64, Z: 0 }, { X: 64, Y: 64, Z: 128 });
const g_ObjectiveZone = CreateSphereZone({ X: 512, Y: 256, Z: 0 }, 128);
const g_ObjectiveTracker = CreateZoneTracker(g_ObjectiveZone);

function IsProtectedPosition(Position) {
	return g_SpawnZone.Contains(Position) || g_ObjectiveZone.Contains(Position);
}

function UpdateObjectiveOccupancy(vecSubjects) {
	return g_ObjectiveTracker.Update(vecSubjects);
}

module.exports = { IsProtectedPosition, UpdateObjectiveOccupancy };
```
