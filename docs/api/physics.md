# `require("physics")`

> Start with [Module API](#module-api) for inputs and results, then use the example for the operation you need.

`physics` wraps the VPhysics interfaces from the selected Source SDK. Use
it to inspect active environments, adjust gravity or air density, and work
with an entity's `IPhysicsObject`. Keep the native interface, environment,
or object alive while its JavaScript wrapper is in use.

The V8 callbacks bind the SDK's `vphysics_interface.h` directly. The
JavaScript facade adapts the native names and wrapper types. [physics.js](../../packages/sourcejs/physics.js)

The public names map to these native exports.

| Public facade | Native runtime |
| --- | --- |
| `PHYSICS_INTERFACE` | `Interface` |
| `GetServerGravityConVarValue()` | `Gravity()` |
| `CreatePhysicsInterfaceFromAddress()` | `InterfaceFromAddress()` |
| `GetActivePhysicsEnvironmentByIndex()` | `GetActiveEnvironmentByIndex()` |
| `CreatePhysicsEnvironmentFromAddress()` | `EnvironmentFromAddress()` |
| `ResolvePhysicsObject()` | `Object()` |
| `CreatePhysicsObjectFromAddress()` | `ObjectFromAddress()` |
| `GetEntityPhysicsObject()` | `ObjectByEntity()` |
| `GetEntityPhysicsObjects()` | `ObjectsByEntity()` |

The runtime installs the module when the selected SDK provides the VPhysics
header. The exposed methods depend on that SDK's declarations.

## Contents

- [Import](#import)
- [Module API](#module-api)
- [Physics interface](#physics-interface)
- [Physics environment](#physics-environment)
- [Physics object](#physics-object)
- [Environment gravity](#environment-gravity)
- [Air density and simulation](#air-density-and-simulation)
- [Resolving entity objects](#resolving-entity-objects)
- [Object state](#object-state)
- [Mass, inertia, and flags](#mass-inertia-and-flags)
- [Position and velocity](#position-and-velocity)
- [Forces and coordinate transforms](#forces-and-coordinate-transforms)
- [Collision, motion, and contacts](#collision-motion-and-contacts)
- [Address and constructor interop](#address-and-constructor-interop)
- [Errors](#errors)
- [Lifecycle](#lifecycle)
- [Related modules](#related-modules)

## Import

```js
const {
	PHYSICS_INTERFACE,
	PhysicsEnvironment,
	PhysicsInterface,
	PhysicsObject,
	CreatePhysicsEnvironmentFromAddress,
	CreatePhysicsInterfaceFromAddress,
	CreatePhysicsObjectFromAddress,
	GetActivePhysicsEnvironmentByIndex,
	GetEntityPhysicsObject,
	GetEntityPhysicsObjects,
	GetServerGravityConVarValue,
	ResolvePhysicsObject,
} = require("physics");

const g_vecPhysicsClasses = [PhysicsEnvironment, PhysicsInterface, PhysicsObject];
const g_vecPhysicsFunctions = [
	CreatePhysicsEnvironmentFromAddress,
	CreatePhysicsInterfaceFromAddress,
	CreatePhysicsObjectFromAddress,
	GetActivePhysicsEnvironmentByIndex,
	GetEntityPhysicsObject,
	GetEntityPhysicsObjects,
	GetServerGravityConVarValue,
	ResolvePhysicsObject,
];
const g_bHasInvalidPhysicsClass = g_vecPhysicsClasses.some(PhysicsClass => typeof PhysicsClass !== "function");
const g_bHasInvalidPhysicsFunction = g_vecPhysicsFunctions.some(PhysicsFunction => typeof PhysicsFunction !== "function");
if (g_bHasInvalidPhysicsClass || g_bHasInvalidPhysicsFunction) {
	throw new Error("The physics module did not expose its complete public API.");
}

if ((PHYSICS_INTERFACE === null) || (typeof PHYSICS_INTERFACE !== "object")) {
	throw new Error("PHYSICS_INTERFACE did not expose a live IPhysics wrapper.");
}

const g_unPhysicsInterfaceAddress = PHYSICS_INTERFACE.Address;
if ((typeof g_unPhysicsInterfaceAddress !== "bigint") || (g_unPhysicsInterfaceAddress <= 0n)) {
	throw new Error("PHYSICS_INTERFACE did not expose a valid live IPhysics address.");
}
```

Class and function exports are writable and configurable. `PHYSICS_INTERFACE`
is an enumerable, configurable property with a read-only getter. Each
borrowed wrapper has a positive `bigint` `Address`.

Use the wrappers on the game thread within the lifetime of the native object.
For `CreateFromAddress` helpers, pass an aligned address that fits the native
address width and identifies a live object of the requested type.

Vector arguments require finite components in the native `float` range.
Read `X`, `Y`, and `Z` from vector results. The wrapper returns native
values in the selected SDK's units. In the bundled L4D2 SDK, coordinates
are inches, angles are degrees, mass is kilograms, volume is cubic inches,
acceleration is inches/s², linear velocity is inches/s, and density is kg/m³.

## Module API

| Export | Result | Purpose |
| --- | --- | --- |
| `PHYSICS_INTERFACE` | `PhysicsInterface` | Returns a fresh borrowed `IPhysics` wrapper on each read. Throws when the live interface is unavailable. |
| `GetServerGravityConVarValue()` | `number` | Returns the scalar `sv_gravity` float. Throws when the CVar interface or variable is unavailable. |
| `GetActivePhysicsEnvironmentByIndex(unEnvironmentIndex = 0, bRequired = false)` | `PhysicsEnvironment \| null` | Pass a nonnegative index in the signed 32-bit range and a boolean `bRequired`. A missing environment returns `null` when optional and throws when required. |
| `CreatePhysicsInterfaceFromAddress(unAddress)` | `PhysicsInterface` | Wraps a nonzero, aligned `bigint` address of a live `IPhysics`. |
| `CreatePhysicsEnvironmentFromAddress(unAddress, nEnvironmentIndex = -1)` | `PhysicsEnvironment` | Requires the physics interface and a nonzero, aligned `bigint` address of a live `IPhysicsEnvironment`. A signed 32-bit `nEnvironmentIndex` supplies the wrapper's index metadata. |
| `ResolvePhysicsObject(PhysicsObject, bRequired = false)` | `PhysicsObject \| null` | Requires the physics interface and a boolean `bRequired`. A direct `bigint` or a wrapper's `bigint` `Address` is treated as a native `IPhysicsObject` address. Other entity references use the first match from the scan below. A missing object, including a supplied `null` or `undefined`, returns `null` when optional and throws when required. |
| `CreatePhysicsObjectFromAddress(unAddress)` | `PhysicsObject` | Requires the physics interface and a nonzero, aligned `bigint` address of a live `IPhysicsObject`. |
| `GetEntityPhysicsObject(Entity, unPhysicsObjectListIndex = 0)` | `PhysicsObject \| null` | Requires the physics interface, a valid entity, and a nonnegative index in the signed 32-bit range. Returns the zero-based match from the scan below or `null` when that entry is absent. |
| `GetEntityPhysicsObjects(Entity)` | `PhysicsObject[]` | Requires the physics interface and a valid entity. Returns a fresh array of borrowed wrappers from the current scan. Throws if the result exceeds the native JavaScript array limit. |
| `PhysicsInterface` | class | Constructor facade for `PHYSICS_INTERFACE`; also provides `PhysicsInterface.CreatePhysicsInterfaceFromAddress(unAddress)`. |
| `PhysicsEnvironment` | class | Constructor facade for `GetActivePhysicsEnvironmentByIndex()`; also provides `PhysicsEnvironment.CreatePhysicsEnvironmentFromAddress(unAddress)`. |
| `PhysicsObject` | class | Constructor facade for `ResolvePhysicsObject()`; also provides `PhysicsObject.CreatePhysicsObjectFromAddress(unAddress)`. |

All three constructors provide `CreateFromAddress(unAddress)` for the
`memory.MakeObject()` factory protocol. It delegates to the class-specific
address factory with the same checks and lifetime.

Use the entity lookup functions for entity wrappers, which can carry their
own `bigint` `Address`. `ResolvePhysicsObject()` and `new PhysicsObject()`
interpret that field as a physics-object address before considering entity
lookup.

The scan visits active environment indices `0` through `15`. It skips empty
or unavailable lists and collects non-null objects whose `GetGameData()`
matches the native entity address. The SDK lists include sleeping objects.
Returned indices follow the current scan order.

`new PhysicsEnvironment(unEnvironmentIndex)` and `new PhysicsObject(PhysicsObject)`
require a live native result and throw if resolution fails. Getter and setter
calls propagate JavaScript accessor errors. A successful setter status
reports completion of the native call.

## Physics interface

`physics.PHYSICS_INTERFACE`, `new PhysicsInterface()`, and
`PhysicsInterface.CreatePhysicsInterfaceFromAddress(unAddress)` return a
borrowed interface wrapper.

| Member | Type or signature |
| --- | --- |
| `Address` | `bigint` containing the address of the live `IPhysics`. |
| `GetActivePhysicsEnvironmentByIndex(unEnvironmentIndex = 0)` | Uses the runtime's connected `IPhysics` to look up an environment. Pass a nonnegative index in the signed 32-bit range. Returns a `PhysicsEnvironment` or `null` when the index is absent. |

## Physics environment

`GetActivePhysicsEnvironmentByIndex()`, `new PhysicsEnvironment()`, and
`CreatePhysicsEnvironmentFromAddress()` provide borrowed environment
wrappers. The optional lookup can return `null`.

Native environment methods read the receiver's public `Address`. The value
must be a nonzero, aligned `bigint` in the native address range. If an
`Address` getter throws, the call propagates that failure before native access.

| Member | Type or signature |
| --- | --- |
| `Index` | Signed 32-bit index metadata. Address factories default to `-1`. Supply the actual index when consumers rely on it. |
| `Address` | `bigint` containing the borrowed `IPhysicsEnvironment*` address. |
| `Gravity` | Live writable `{ X, Y, Z }` view. Reads fetch the current native gravity; assigning one component requires a finite number in the native `float` range, preserves the other components, and calls `IPhysicsEnvironment::SetGravity()`. |
| `GetGravity()` | Returns a fresh writable view of the same live gravity. Keep the environment alive while using it. |
| `SetGravity(PhysicsEnvironmentGravityVector)` | Requires finite native-`float` `X`, `Y`, and `Z` fields, replaces all native gravity components, and returns `true` after the native call. |
| `GetAirDensity()` | Returns the current native air density as a JavaScript `number`. |
| `SetAirDensity(flPhysicsEnvironmentAirDensity)` | Requires a finite number in the native `float` range, writes the native air density, and returns `true` after the native call. |
| `GetActiveObjectCount()` | Returns the current native active-object count as an integer-valued JavaScript `number`. |
| `ActiveObjects()` | Returns a fresh array of borrowed wrappers for the current active objects. Throws for a negative SDK count or a null SDK entry. |
| `GetActiveObjectByEntity(PhysicsEntityOrIndex)` | Pass a nonnegative entity index in the signed 32-bit range or an entity object. Returns a borrowed wrapper for the active match or `null` when absent. |
| `IsInSimulation()` | Returns whether the native environment is currently simulating. |
| `GetSimulationTime()` | Returns the native accumulated simulation-time value as a JavaScript `number`. |
| `GetSimulationTimestep()` | Returns the native simulation-timestep value as a JavaScript `number`. |
| `GetNextFrameTime()` | When provided by the selected SDK, returns the native next-frame-time value as a JavaScript `number`. |

## Physics object

Each wrapper exposes live fields on a borrowed `IPhysicsObject`. Keep the
native object alive while using the fields or any nested views.

| Member | Type and behavior |
| --- | --- |
| `Address` | Borrowed native `IPhysicsObject*` address encoded as a positive JavaScript `bigint`. |
| `Position.Position` | Live writable `{ X, Y, Z }` world position. |
| `Position.Angles` | Live writable `{ Pitch, Yaw, Roll }` world angles. |
| `Velocity.LinearVelocity` | Live writable `{ X, Y, Z }` linear velocity. |
| `Velocity.AngularVelocity` | Live writable `{ X, Y, Z }` angular velocity. |
| `Inertia` | Live writable `{ X, Y, Z }` inertia. |
| `InverseInertia` | Live read-only `{ X, Y, Z }` inverse inertia. |
| `MassCenterLocalSpace` | Live read-only `{ X, Y, Z }` mass center in object-local coordinates. |

The methods call the selected SDK's `IPhysicsObject` directly. The collision,
gravity, drag, and motion state queries depend on SDK support.

| Method | Result or effect |
| --- | --- |
| `IsStatic()` | Returns whether the object is static. |
| `IsAsleep()` | Returns whether the object is sleeping. |
| `IsTrigger()` | Returns whether the object is a trigger. |
| `IsFluid()` | Returns whether the object is a fluid controller. |
| `IsHinged()` | Returns whether the object is hinged. |
| `IsCollisionEnabled()` | Returns whether collisions are enabled. |
| `IsGravityEnabled()` | Returns whether gravity is enabled. |
| `IsDragEnabled()` | Returns whether drag is enabled. |
| `IsMotionEnabled()` | Returns whether motion is enabled. |
| `IsMoveable()` | Returns whether the object can move. |
| `IsAttachedToConstraint(bPhysicsConstraintExternalOnly = false)` | Returns whether the object is attached to a constraint; `true` restricts the native check to external constraints. The optional argument must be a boolean. |
| `GetName()` | Returns a JavaScript string copied from the native SDK object name. |
| `EnableCollisions(bPhysicsObjectBooleanSetterEnabled = true)` | Enables or disables collisions and returns `true`; the optional argument must be a boolean. |
| `EnableGravity(bPhysicsObjectBooleanSetterEnabled = true)` | Enables or disables gravity and returns `true`; the optional argument must be a boolean. |
| `EnableDrag(bPhysicsObjectBooleanSetterEnabled = true)` | Enables or disables drag and returns `true`; the optional argument must be a boolean. |
| `EnableMotion(bPhysicsObjectBooleanSetterEnabled = true)` | Enables or disables motion and returns `true`; the optional argument must be a boolean. |
| `SetAsleep(bPhysicsObjectBooleanSetterEnabled = true)` | Sleeps the object, or wakes it when `false`, and returns `true`; the optional argument must be a boolean. |
| `GetGameData()` / `SetGameData(unPhysicsObjectGameDataAddress)` | Reads or sets the borrowed game-data address as a `bigint` in the `uintptr_t` range. Use `0n` for null. The setter returns `true`. Keep the referenced storage alive while the SDK uses it. |
| `GetGameFlags()` / `SetGameFlags(unPhysicsObjectGameFlags)` | Reads or sets game flags. The setter requires an unsigned 16-bit integer and returns `true`. |
| `GetGameIndex()` / `SetGameIndex(unPhysicsObjectGameIndex)` | Reads or sets the game index. The setter requires an unsigned 16-bit integer and returns `true`. |
| `GetCallbackFlags()` / `SetCallbackFlags(unPhysicsObjectCallbackFlags)` | Reads or sets callback flags. The setter requires an unsigned 16-bit integer and returns `true`. |
| `GetMass()` / `SetMass(flPhysicsObjectMass)` | Reads or sets mass. The setter requires a finite number in the native `float` range and returns `true`. |
| `GetInverseMass()` | Returns the native inverse mass as a JavaScript `number`. |
| `GetMaterialIndex()` / `SetMaterialIndex(nPhysicsObjectMaterialIndex)` | Reads or sets the material index. The setter requires a signed 32-bit integer and returns `true`. |
| `GetContents()` / `SetContents(unPhysicsObjectContents)` | Reads or sets the contents mask. The setter requires an unsigned 32-bit integer and returns `true`. |
| `SetAngularDamping(flAngularDamping)` | Sets rotational damping. Pass a finite nonnegative value in the native `float` range. Use `0` to disable rotational damping. Returns `true`. |
| `SetAngularDrag(flAngularDrag)` | Sets the rotational coefficient used when drag is enabled. Pass a finite nonnegative value in the native `float` range. Use `0` to disable rotational drag. Returns `true`. |
| `GetSphereRadius()` | Returns the collision sphere radius. |
| `SetSphereRadius(flPhysicsObjectSphereRadius)` | When provided by the selected SDK, requires one finite number in the native `float` range, sets the sphere radius, and returns `true`. |
| `GetEnergy()` | Returns the current native kinetic-energy value as a JavaScript `number`. |
| `GetInertia()` / `SetInertia(InertiaVector)` | The getter returns a fresh live view. The setter replaces all three components from finite native-`float` `X`, `Y`, and `Z` values and returns `true`. |
| `GetInverseInertia()` | Returns a live read-only inverse-inertia vector. |
| `GetMassCenterLocalSpace()` | Returns a live read-only local mass center. |
| `GetPosition()` | Returns a fresh `{ Position, Angles }` view with live components. |
| `SetPosition(PhysicsObjectPositionVector, PhysicsObjectAngleValue?, bPhysicsObjectTeleport = false)` | Sets position with optional angles and teleport. The accepted argument forms are described below. Returns `true`. |
| `GetVelocity()` | Returns a fresh `{ LinearVelocity, AngularVelocity }` view with live components. |
| `SetVelocity(PhysicsLinearVelocityValue?, PhysicsAngularVelocityValue?)` | Sets one or both velocities. The accepted argument forms are described below. Returns `true`. |
| `SetVelocityInstantaneous(PhysicsLinearVelocityValue?, PhysicsAngularVelocityValue?)` | Immediately sets one or both velocities with the same arguments as `SetVelocity()`. Returns `true`. |
| `AddVelocity(PhysicsLinearVelocityValue?, PhysicsAngularVelocityValue?)` | Adds one or both velocities with the same arguments as `SetVelocity()`. Returns `true`. |
| `ApplyForceCenter(PhysicsForceVector)` | Requires finite native-`float` `X`, `Y`, and `Z` fields, applies the world-space linear impulse at the center of mass, and returns `true` after the native call. |
| `ApplyForceOffset(PhysicsForceVector, PhysicsWorldPositionVector)` | Requires two vectors with finite native-`float` `X`, `Y`, and `Z` fields, applies the linear impulse at the supplied world-space point, and returns `true` after the native call. |
| `ApplyTorqueCenter(PhysicsTorqueImpulse)` | Requires finite native-`float` `X`, `Y`, and `Z` fields, applies the angular impulse at the center, and returns `true` after the native call. |
| `LocalToWorld(PhysicsObjectVectorTransformInput)` | Requires finite native-`float` `X`, `Y`, and `Z` fields and returns a fresh detached world-space point. |
| `WorldToLocal(PhysicsObjectVectorTransformInput)` | Requires finite native-`float` `X`, `Y`, and `Z` fields and returns a fresh detached local-space point. |
| `LocalToWorldVector(PhysicsObjectVectorTransformInput)` | Requires finite native-`float` `X`, `Y`, and `Z` fields and returns a fresh detached world-space direction without translation. |
| `WorldToLocalVector(PhysicsObjectVectorTransformInput)` | Requires finite native-`float` `X`, `Y`, and `Z` fields and returns a fresh detached local-space direction without translation. |
| `RecheckCollisionFilter()` | Re-evaluates the native collision filter and returns `true` after the native call. |
| `RecheckContactPoints()` | Rechecks the native contact points and returns `true` after the native call. |
| `GetContactPoint()` | Returns a fresh `{ Hit, Point, Object }`. `Point` is detached. `Object` is a borrowed wrapper if the SDK supplies a contacted object on a hit, and `null` otherwise. |
| `GetCollide()` | Returns the borrowed `CPhysCollide*` address as a nonnegative `bigint` or `0n` for null. Its lifetime follows the native collide object. |
| `SetTrigger(bPhysicsObjectTriggerEnabled = true)` | Requires a boolean when supplied, adds or removes native trigger behavior, and returns `true` after the native call. |
| `SetHinged(PhysicsObjectHingedAxisOrEnabledArgument = 0)` | Accepts a signed 32-bit axis or a boolean. `false` removes the hinge. `true` or omission hinges on axis `0`. Returns `true`. |
| `OutputDebugInfo()` | Writes native SDK physics diagnostics to the engine console and returns `true` after the native call. |

For `SetPosition()`, pass `X`, `Y`, and `Z` position components and optional
`Pitch`, `Yaw`, and `Roll` angle components as finite native-`float` values.
You can pass a record with `Position`, `Angles`, and `Teleport` as the first
argument. The method reads and validates the named fields before applying
positional overrides. A non-nullish second argument overrides named angles.
A supplied third argument must be boolean and overrides named teleport.
Omitting angles preserves the current angles. Teleport defaults to `false`.

For `SetVelocity()` and its variants, pass at least one non-nullish vector
with finite native-`float` `X`, `Y`, and `Z` components. You can pass a
record with `LinearVelocity` and `AngularVelocity`. The method reads and
validates both named fields before applying a non-nullish positional angular
override.

## Environment gravity

`GetServerGravityConVarValue()` reads the scalar `sv_gravity` setting.
`PhysicsEnvironment.GetGravity()` reads the live VPhysics vector, and
`SetGravity()` changes that vector. The example returns a snapshot of both
values for inspection.

```js
const { GetActivePhysicsEnvironmentByIndex, GetServerGravityConVarValue } = require("physics");

function ReadPhysicsGravityState() {
	const Environment = GetActivePhysicsEnvironmentByIndex(0, true);
	const WorldGravityVector = Environment.GetGravity();
	const GravityState = {
		ServerGravityConVarValue: GetServerGravityConVarValue(),
		VPhysicsGravityVector: {
			X: WorldGravityVector.X,
			Y: WorldGravityVector.Y,
			Z: WorldGravityVector.Z,
		},
	};
	const vecPhysicsGravityValues = [
		GravityState.ServerGravityConVarValue,
		GravityState.VPhysicsGravityVector.X,
		GravityState.VPhysicsGravityVector.Y,
		GravityState.VPhysicsGravityVector.Z,
	];
	const bHasInvalidPhysicsGravityValue = vecPhysicsGravityValues.some(flPhysicsGravityValue => !Number.isFinite(flPhysicsGravityValue));
	if (bHasInvalidPhysicsGravityValue) {
		throw new Error("The engine returned an invalid gravity value.");
	}

	return GravityState;
}

ReadPhysicsGravityState();

module.exports = { ReadPhysicsGravityState };
```

Run the mutation examples with a live environment under your exclusive
control. This plugin lowers gravity while loaded. Its `Unload` callback
restores the saved vector. If initialization fails, the plugin attempts
restoration and preserves both failures if restoration also fails.

```js
const { GetActivePhysicsEnvironmentByIndex } = require("physics");

const g_Environment = GetActivePhysicsEnvironmentByIndex(0, true);
const g_Gravity = g_Environment.Gravity;
const g_PreviousGravity = {
	X: g_Gravity.X,
	Y: g_Gravity.Y,
	Z: g_Gravity.Z,
};
if (Object.values(g_PreviousGravity).some(flComponent => !Number.isFinite(flComponent))) {
	throw new Error("The original gravity vector must be finite before changing gravity.");
}

function SetAndVerifyGravity(GravityVector, strFailureMessage) {
	if ((g_Environment.SetGravity(GravityVector) !== true) || (g_Gravity.X !== GravityVector.X) || (g_Gravity.Y !== GravityVector.Y) || (g_Gravity.Z !== GravityVector.Z)) {
		throw new Error(strFailureMessage);
	}
}

function UnloadPlugin() {
	SetAndVerifyGravity(g_PreviousGravity, "The original gravity vector could not be restored.");
}

try {
	SetAndVerifyGravity({ X: 0, Y: 0, Z: -300 }, "The low-gravity setting was not applied.");
} catch (InitializationError) {
	try {
		SetAndVerifyGravity(g_PreviousGravity, "The original gravity vector could not be restored after initialization failed.");
	} catch (RestorationError) {
		throw new AggregateError([InitializationError, RestorationError], "Gravity initialization and restoration both failed.");
	}

	throw InitializationError;
}

module.exports = { Unload: UnloadPlugin };
```

Assigning a gravity component writes to the native environment. The example
reads back the new value and restores the saved `Z` component in `finally`.

```js
const { PhysicsEnvironment } = require("physics");

const g_Environment = new PhysicsEnvironment(0);
const g_Gravity = g_Environment.Gravity;
const g_flPreviousGravityZ = g_Gravity.Z;
const g_flTemporaryGravityZ = -200;
const g_vecErrors = [];
if (!Number.isFinite(g_flPreviousGravityZ)) {
	throw new Error("The original gravity component must be finite before changing it.");
}

try {
	g_Gravity.Z = g_flTemporaryGravityZ;

	if (g_Environment.GetGravity().Z !== g_flTemporaryGravityZ) {
		throw new Error("The live gravity property did not write through to VPhysics.");
	}
} catch (OperationError) {
	g_vecErrors.push(OperationError);
} finally {
	try {
		g_Gravity.Z = g_flPreviousGravityZ;

		if (g_Environment.GetGravity().Z !== g_flPreviousGravityZ) {
			throw new Error("The original gravity component could not be restored.");
		}
	} catch (RestorationError) {
		g_vecErrors.push(RestorationError);
	}
}

if (g_vecErrors.length === 1) {
	throw g_vecErrors[0];
}

if (g_vecErrors.length > 1) {
	throw new AggregateError(g_vecErrors, "Gravity operation and restoration both failed.");
}
```

## Air density and simulation

Air density is stored as a native `float`. Use `Math.fround()` to compute
the expected readback, including when a subnormal value rounds to zero.
The example inspects the active objects and simulation clock before
restoring the saved density.

```js
const { GetActivePhysicsEnvironmentByIndex } = require("physics");

const g_Environment = GetActivePhysicsEnvironmentByIndex(0, true);
const g_flPreviousAirDensity = g_Environment.GetAirDensity();
if (!Number.isFinite(g_flPreviousAirDensity)) {
	throw new Error("The original air density must be finite before changing it.");
}

const g_flTemporaryAirDensity = Math.fround(g_flPreviousAirDensity * 0.5);
const g_vecErrors = [];

try {
	if ((g_Environment.SetAirDensity(g_flTemporaryAirDensity) !== true) || (g_Environment.GetAirDensity() !== g_flTemporaryAirDensity)) {
		throw new Error("The temporary air density was not applied.");
	}

	const vecActiveObjects = g_Environment.ActiveObjects();
	const vecSimulationTimes = [g_Environment.GetSimulationTime(), g_Environment.GetSimulationTimestep()];
	const bHasMatchingActiveObjectCount = vecActiveObjects.length === g_Environment.GetActiveObjectCount();
	const bHasInvalidSimulationTime = vecSimulationTimes.some(flSimulationTime => !Number.isFinite(flSimulationTime));
	if (!bHasMatchingActiveObjectCount || bHasInvalidSimulationTime) {
		throw new Error("The active physics environment returned inconsistent simulation state.");
	}

	if (typeof g_Environment.GetNextFrameTime === "function") {
		const flNextFrameTime = g_Environment.GetNextFrameTime();
		if (!Number.isFinite(flNextFrameTime)) {
			throw new Error("The selected SDK returned an invalid next-frame time.");
		}
	}
} catch (OperationError) {
	g_vecErrors.push(OperationError);
} finally {
	try {
		if ((g_Environment.SetAirDensity(g_flPreviousAirDensity) !== true) || (g_Environment.GetAirDensity() !== g_flPreviousAirDensity)) {
			throw new Error("The original air density could not be restored.");
		}
	} catch (RestorationError) {
		g_vecErrors.push(RestorationError);
	}
}

if (g_vecErrors.length === 1) {
	throw g_vecErrors[0];
}

if (g_vecErrors.length > 1) {
	throw new AggregateError(g_vecErrors, "Air-density operation and restoration both failed.");
}
```

Use a test environment whose first active object is a disposable test
object. The example exports the method availability it found and sets the
object's angular damping to zero. It also sets angular drag to zero when its
setter is available. These settings persist until changed or until the
object is destroyed.

```js
const { GetActivePhysicsEnvironmentByIndex } = require("physics");

const g_Environment = GetActivePhysicsEnvironmentByIndex(0, true);
const g_vecActiveObjects = g_Environment.ActiveObjects();
if (g_vecActiveObjects.length === 0) {
	throw new Error("The active physics environment has no physics objects.");
}

const g_TestObject = g_vecActiveObjects[0];
const g_MethodAvailability = {
	IsCollisionEnabled: typeof g_TestObject.IsCollisionEnabled === "function",
	IsGravityEnabled: typeof g_TestObject.IsGravityEnabled === "function",
	IsDragEnabled: typeof g_TestObject.IsDragEnabled === "function",
	IsMotionEnabled: typeof g_TestObject.IsMotionEnabled === "function",
	IsInSimulation: typeof g_Environment.IsInSimulation === "function",
	EnableCollisions: typeof g_TestObject.EnableCollisions === "function",
	EnableGravity: typeof g_TestObject.EnableGravity === "function",
	EnableDrag: typeof g_TestObject.EnableDrag === "function",
	EnableMotion: typeof g_TestObject.EnableMotion === "function",
	SetAngularDamping: typeof g_TestObject.SetAngularDamping === "function",
	SetAngularDrag: typeof g_TestObject.SetAngularDrag === "function",
};
if (!g_MethodAvailability.SetAngularDamping) {
	throw new Error("The selected SDK did not expose SetAngularDamping().");
}

if ((g_TestObject.SetAngularDamping(0) !== true) || (g_MethodAvailability.SetAngularDrag && (g_TestObject.SetAngularDrag(0) !== true))) {
	throw new Error("The rotational damping values could not be applied.");
}

module.exports = { MethodAvailability: g_MethodAvailability };
```

## Resolving entity objects

Use `GetEntityPhysicsObject(Entity, unPhysicsObjectListIndex)` to select a
zero-based match from the current scan. `GetEntityPhysicsObjects(Entity)`
returns all matches from that scan. The example uses a live entity at index
`1` and compares its first match with the active object in environment `0`.

```js
const { GetActivePhysicsEnvironmentByIndex, GetEntityPhysicsObject, GetEntityPhysicsObjects } = require("physics");
const { Entity } = require("entities/entity");

function ReadEntityPhysicsState(EntityReference) {
	const vecPhysicsObjects = GetEntityPhysicsObjects(EntityReference);
	const PrimaryObject = GetEntityPhysicsObject(EntityReference, 0);
	if (vecPhysicsObjects.length === 0) {
		if (PrimaryObject !== null) {
			throw new Error("GetEntityPhysicsObject() disagrees with GetEntityPhysicsObjects().");
		}

		return null;
	}

	if ((PrimaryObject === null) || (PrimaryObject.Address !== vecPhysicsObjects[0].Address)) {
		throw new Error("The primary physics object does not match list index zero.");
	}

	const Environment = GetActivePhysicsEnvironmentByIndex(0);
	const ActiveObject = (Environment === null) ? null : Environment.GetActiveObjectByEntity(EntityReference);
	const EntityPhysicsState = {
		PhysicsObjectAddress: PrimaryObject.Address,
		PhysicsObjectName: PrimaryObject.GetName(),
		PhysicsObjectCount: vecPhysicsObjects.length,
		IsPrimaryPhysicsEnvironmentObject: ActiveObject?.Address === PrimaryObject.Address,
	};
	const bHasValidPhysicsObjectAddress = (typeof EntityPhysicsState.PhysicsObjectAddress === "bigint") && (EntityPhysicsState.PhysicsObjectAddress > 0n);
	const bHasValidPhysicsObjectName = typeof EntityPhysicsState.PhysicsObjectName === "string";
	if (!bHasValidPhysicsObjectAddress || !bHasValidPhysicsObjectName) {
		throw new Error("The entity returned an invalid physics-object descriptor.");
	}

	return EntityPhysicsState;
}

ReadEntityPhysicsState(Entity(1));

module.exports = { ReadEntityPhysicsState };
```

## Object state

The helper reads scalar state and address values from the live object. It
queries SDK-specific flags when their methods are available. Each field is
queried separately. Call the helper again to get a new reading.

```js
const { Entity } = require("entities/entity");
const { GetEntityPhysicsObject } = require("physics");

function ReadObjectState(EntityReference) {
	const PhysicsObject = GetEntityPhysicsObject(EntityReference);
	if (PhysicsObject === null) {
		return null;
	}

	const OptionalState = {};
	for (const strMethodName of ["IsCollisionEnabled", "IsGravityEnabled", "IsDragEnabled", "IsMotionEnabled"]) {
		if (typeof PhysicsObject[strMethodName] === "function") {
			OptionalState[strMethodName] = PhysicsObject[strMethodName]();
		}
	}

	const State = {
		Name: PhysicsObject.GetName(),
		Static: PhysicsObject.IsStatic(),
		Asleep: PhysicsObject.IsAsleep(),
		Trigger: PhysicsObject.IsTrigger(),
		Fluid: PhysicsObject.IsFluid(),
		Hinged: PhysicsObject.IsHinged(),
		Moveable: PhysicsObject.IsMoveable(),
		Constrained: PhysicsObject.IsAttachedToConstraint(false),
		ExternallyConstrained: PhysicsObject.IsAttachedToConstraint(true),
		Mass: PhysicsObject.GetMass(),
		InverseMass: PhysicsObject.GetInverseMass(),
		Energy: PhysicsObject.GetEnergy(),
		MaterialIndex: PhysicsObject.GetMaterialIndex(),
		Contents: PhysicsObject.GetContents(),
		SphereRadius: PhysicsObject.GetSphereRadius(),
		GameFlags: PhysicsObject.GetGameFlags(),
		GameIndex: PhysicsObject.GetGameIndex(),
		CallbackFlags: PhysicsObject.GetCallbackFlags(),
		GameDataAddress: PhysicsObject.GetGameData(),
		CollideAddress: PhysicsObject.GetCollide(),
		...OptionalState,
	};
	const vecBooleanValues = [
		State.Static,
		State.Asleep,
		State.Trigger,
		State.Fluid,
		State.Hinged,
		State.Moveable,
		State.Constrained,
		State.ExternallyConstrained,
		...Object.values(OptionalState),
	];
	const vecNumericValues = [
		State.Mass,
		State.InverseMass,
		State.Energy,
		State.MaterialIndex,
		State.Contents,
		State.SphereRadius,
		State.GameFlags,
		State.GameIndex,
		State.CallbackFlags,
	];
	const bHasValidStateName = typeof State.Name === "string";
	const bHasValidBooleanValues = vecBooleanValues.every(bStateValue => typeof bStateValue === "boolean");
	const bHasValidNumericValues = vecNumericValues.every(Number.isFinite);
	const bHasNonnegativeBigIntAddresses = (typeof State.GameDataAddress === "bigint") && (State.GameDataAddress >= 0n) && (typeof State.CollideAddress === "bigint") && (State.CollideAddress >= 0n);
	if (!bHasValidStateName || !bHasValidBooleanValues || !bHasValidNumericValues || !bHasNonnegativeBigIntAddresses) {
		throw new Error("The physics object returned invalid state.");
	}

	return State;
}

ReadObjectState(Entity(1));

module.exports = { ReadObjectState };
```

## Mass, inertia, and flags

Use a live test object under exclusive control. The example attempts to
restore each saved field independently. Simulation side effects can persist.
If the operation and restoration fail, the operation error comes first in
the combined result.

```js
const { Entity } = require("entities/entity");
const { GetEntityPhysicsObject } = require("physics");

const g_PhysicsObject = GetEntityPhysicsObject(Entity(1));
if (g_PhysicsObject === null) {
	throw new Error("Entity 1 has no active physics object.");
}

const g_flPreviousMass = g_PhysicsObject.GetMass();
const g_nPreviousMaterialIndex = g_PhysicsObject.GetMaterialIndex();
const g_unPreviousContents = g_PhysicsObject.GetContents();
const g_unPreviousGameFlags = g_PhysicsObject.GetGameFlags();
const g_unPreviousGameIndex = g_PhysicsObject.GetGameIndex();
const g_unPreviousCallbackFlags = g_PhysicsObject.GetCallbackFlags();
const g_unPreviousGameDataAddress = g_PhysicsObject.GetGameData();
const g_PhysicsInertia = g_PhysicsObject.GetInertia();
const g_PreviousInertia = { X: g_PhysicsInertia.X, Y: g_PhysicsInertia.Y, Z: g_PhysicsInertia.Z };
const g_ChangedInertia = {
	X: Math.fround(g_PreviousInertia.X * 1.25),
	Y: Math.fround(g_PreviousInertia.Y * 1.25),
	Z: Math.fround(g_PreviousInertia.Z * 1.25),
};

const g_flChangedMass = Math.fround(g_flPreviousMass * 1.5);
const g_dblFloatComparisonTolerance = 0.0001;
const g_IsClose = (flLeft, flRight) => Math.abs(flLeft - flRight) <= g_dblFloatComparisonTolerance;
const g_vecOperationErrors = [];

if (!Number.isFinite(g_flChangedMass) || !Object.values(g_ChangedInertia).every(Number.isFinite)) {
	throw new Error("The requested mass and inertia must fit the native float range.");
}

const g_vecPropertyUpdates = [
	{ Name: "Mass", Apply: () => g_PhysicsObject.SetMass(g_flChangedMass), Restore: () => g_PhysicsObject.SetMass(g_flPreviousMass) },
	{ Name: "MaterialIndex", Apply: () => g_PhysicsObject.SetMaterialIndex(g_nPreviousMaterialIndex), Restore: () => g_PhysicsObject.SetMaterialIndex(g_nPreviousMaterialIndex) },
	{ Name: "Contents", Apply: () => g_PhysicsObject.SetContents(g_unPreviousContents), Restore: () => g_PhysicsObject.SetContents(g_unPreviousContents) },
	{ Name: "GameFlags", Apply: () => g_PhysicsObject.SetGameFlags(g_unPreviousGameFlags), Restore: () => g_PhysicsObject.SetGameFlags(g_unPreviousGameFlags) },
	{ Name: "GameIndex", Apply: () => g_PhysicsObject.SetGameIndex(g_unPreviousGameIndex), Restore: () => g_PhysicsObject.SetGameIndex(g_unPreviousGameIndex) },
	{ Name: "CallbackFlags", Apply: () => g_PhysicsObject.SetCallbackFlags(g_unPreviousCallbackFlags), Restore: () => g_PhysicsObject.SetCallbackFlags(g_unPreviousCallbackFlags) },
	{ Name: "GameData", Apply: () => g_PhysicsObject.SetGameData(g_unPreviousGameDataAddress), Restore: () => g_PhysicsObject.SetGameData(g_unPreviousGameDataAddress) },
	{ Name: "Inertia", Apply: () => g_PhysicsObject.SetInertia(g_ChangedInertia), Restore: () => g_PhysicsObject.SetInertia(g_PreviousInertia) },
];

try {
	for (const PropertyUpdate of g_vecPropertyUpdates) {
		if (PropertyUpdate.Apply() !== true) {
			throw new Error(`The ${PropertyUpdate.Name} property could not be updated.`);
		}
	}

	const CurrentInertia = g_PhysicsObject.GetInertia();
	const bMassMatches = g_IsClose(g_PhysicsObject.GetMass(), g_flChangedMass);
	const bInertiaXMatches = g_IsClose(CurrentInertia.X, g_ChangedInertia.X);
	const bInertiaYMatches = g_IsClose(CurrentInertia.Y, g_ChangedInertia.Y);
	const bInertiaZMatches = g_IsClose(CurrentInertia.Z, g_ChangedInertia.Z);
	if (!bMassMatches || !bInertiaXMatches || !bInertiaYMatches || !bInertiaZMatches) {
		throw new Error("Mass or inertia did not change as requested.");
	}

	if (typeof g_PhysicsObject.SetSphereRadius === "function") {
		const flPreviousRadius = g_PhysicsObject.GetSphereRadius();
		if (g_PhysicsObject.SetSphereRadius(flPreviousRadius) !== true) {
			throw new Error("The selected SDK rejected the existing sphere radius.");
		}
	}

	for (const DerivedVector of [g_PhysicsObject.GetInverseInertia(), g_PhysicsObject.GetMassCenterLocalSpace()]) {
		if (![DerivedVector.X, DerivedVector.Y, DerivedVector.Z].every(Number.isFinite)) {
			throw new Error("The physics object returned an invalid derived vector.");
		}
	}
} catch (OperationError) {
	g_vecOperationErrors.push(OperationError);
	throw OperationError;
} finally {
	const vecRestorationErrors = [];
	for (const Restoration of g_vecPropertyUpdates) {
		try {
			if (Restoration.Restore() !== true) {
				throw new Error(`The original ${Restoration.Name} property could not be restored.`);
			}
		} catch (RestorationError) {
			vecRestorationErrors.push(RestorationError);
		}
	}

	if (vecRestorationErrors.length > 0) {
		throw new AggregateError([...g_vecOperationErrors, ...vecRestorationErrors], "Physics-object operation or restoration failed.");
	}
}
```

## Position and velocity

The nested position and velocity objects are live. A component write applies
that value with the other components from the live object. The example uses
native-`float` rounding for readback and restores each saved component
independently.

```js
const { Entity } = require("entities/entity");
const { GetEntityPhysicsObject } = require("physics");

const g_PhysicsObject = GetEntityPhysicsObject(Entity(1));
if (g_PhysicsObject === null) {
	throw new Error("Entity 1 has no active physics object.");
}

const g_Position = g_PhysicsObject.Position.Position;
const g_LinearVelocity = g_PhysicsObject.Velocity.LinearVelocity;
const g_flPreviousPositionZ = g_Position.Z;
const g_flPreviousLinearVelocityZ = g_LinearVelocity.Z;
const g_flChangedPositionZ = Math.fround(g_flPreviousPositionZ + 16);
const g_flChangedLinearVelocityZ = 250;
const g_vecOperationErrors = [];

if (!Number.isFinite(g_flChangedPositionZ) || !Number.isFinite(g_flPreviousLinearVelocityZ)) {
	throw new Error("The position and velocity components must be finite before changing them.");
}

try {
	g_Position.Z = g_flChangedPositionZ;
	g_LinearVelocity.Z = g_flChangedLinearVelocityZ;

	const bPositionZMatches = g_PhysicsObject.GetPosition().Position.Z === g_flChangedPositionZ;
	const bLinearVelocityZMatches = g_PhysicsObject.GetVelocity().LinearVelocity.Z === g_flChangedLinearVelocityZ;
	if (!bPositionZMatches || !bLinearVelocityZMatches) {
		throw new Error("The live transform properties did not write through.");
	}
} catch (OperationError) {
	g_vecOperationErrors.push(OperationError);
	throw OperationError;
} finally {
	const vecRestorationErrors = [];
	try {
		g_Position.Z = g_flPreviousPositionZ;

		if (g_PhysicsObject.GetPosition().Position.Z !== g_flPreviousPositionZ) {
			throw new Error("The original position component could not be restored.");
		}
	} catch (RestorationError) {
		vecRestorationErrors.push(RestorationError);
	}

	try {
		g_LinearVelocity.Z = g_flPreviousLinearVelocityZ;

		if (g_PhysicsObject.GetVelocity().LinearVelocity.Z !== g_flPreviousLinearVelocityZ) {
			throw new Error("The original linear velocity component could not be restored.");
		}
	} catch (RestorationError) {
		vecRestorationErrors.push(RestorationError);
	}

	if (vecRestorationErrors.length > 0) {
		throw new AggregateError([...g_vecOperationErrors, ...vecRestorationErrors], "Transform operation or component restoration failed.");
	}
}
```

Use a vector setter to update multiple components in one native call. The
example applies position and velocity in separate calls, then attempts both
restorations independently.

```js
const { Entity } = require("entities/entity");
const { GetEntityPhysicsObject } = require("physics");

const g_PhysicsObject = GetEntityPhysicsObject(Entity(1));
if (g_PhysicsObject === null) {
	throw new Error("Entity 1 has no active physics object.");
}

const g_CurrentTransform = g_PhysicsObject.GetPosition();
const g_CurrentVelocity = g_PhysicsObject.GetVelocity();
const g_PreviousPosition = { X: g_CurrentTransform.Position.X, Y: g_CurrentTransform.Position.Y, Z: g_CurrentTransform.Position.Z };
const g_PreviousAngles = { Pitch: g_CurrentTransform.Angles.Pitch, Yaw: g_CurrentTransform.Angles.Yaw, Roll: g_CurrentTransform.Angles.Roll };
const g_PreviousLinearVelocity = { X: g_CurrentVelocity.LinearVelocity.X, Y: g_CurrentVelocity.LinearVelocity.Y, Z: g_CurrentVelocity.LinearVelocity.Z };
const g_PreviousAngularVelocity = { X: g_CurrentVelocity.AngularVelocity.X, Y: g_CurrentVelocity.AngularVelocity.Y, Z: g_CurrentVelocity.AngularVelocity.Z };
const g_ChangedPosition = { ...g_PreviousPosition, Z: Math.fround(g_PreviousPosition.Z + 32) };
const g_vecOperationErrors = [];

if (!Number.isFinite(g_ChangedPosition.Z)) {
	throw new Error("The requested position must fit the native float range.");
}

try {
	if (g_PhysicsObject.SetPosition(g_ChangedPosition, g_PreviousAngles, true) !== true) {
		throw new Error("The physics-object position could not be changed.");
	}

	if ((g_PhysicsObject.SetVelocity({ X: 0, Y: 0, Z: 300 }, { X: 0, Y: 90, Z: 0 }) !== true) || (g_PhysicsObject.AddVelocity({ X: 25, Y: 0, Z: 0 }) !== true)) {
		throw new Error("The physics-object velocity could not be changed.");
	}

	const ChangedVelocity = g_PhysicsObject.GetVelocity();
	if ((ChangedVelocity.LinearVelocity.X !== 25) || (ChangedVelocity.LinearVelocity.Z !== 300) || (ChangedVelocity.AngularVelocity.Y !== 90)) {
		throw new Error("The physics-object velocity did not match the requested values.");
	}

	if (g_PhysicsObject.SetVelocityInstantaneous({ X: 0, Y: 0, Z: 0 }, { X: 0, Y: 0, Z: 0 }) !== true) {
		throw new Error("The instantaneous velocity update failed.");
	}
} catch (OperationError) {
	g_vecOperationErrors.push(OperationError);
	throw OperationError;
} finally {
	const vecRestorationErrors = [];
	try {
		if (g_PhysicsObject.SetVelocityInstantaneous(g_PreviousLinearVelocity, g_PreviousAngularVelocity) !== true) {
			throw new Error("The original physics-object velocity could not be restored.");
		}
	} catch (RestorationError) {
		vecRestorationErrors.push(RestorationError);
	}

	try {
		if (g_PhysicsObject.SetPosition(g_PreviousPosition, g_PreviousAngles, true) !== true) {
			throw new Error("The original physics-object position could not be restored.");
		}
	} catch (RestorationError) {
		vecRestorationErrors.push(RestorationError);
	}

	if (vecRestorationErrors.length > 0) {
		throw new AggregateError([...g_vecOperationErrors, ...vecRestorationErrors], "Transform operation or restoration failed.");
	}
}
```

## Forces and coordinate transforms

Use a disposable test object. The calls apply impulses that can change the
simulation. The SDK measures linear impulse in kg·in/s and angular impulse
in kg·degrees/s along its native axes. Check each result before applying the
next impulse. An applied impulse persists if a later call fails.

```js
const { GetEntityPhysicsObject } = require("physics");

function ApplyForcesToTestPhysicsObject(EntityReference) {
	const PhysicsObject = GetEntityPhysicsObject(EntityReference);
	if (PhysicsObject === null) {
		throw new Error("The supplied entity has no active physics object.");
	}

	const Transform = PhysicsObject.GetPosition();
	const WorldOrigin = { X: Transform.Position.X, Y: Transform.Position.Y, Z: Transform.Position.Z };
	const LocalPoint = PhysicsObject.WorldToLocal(WorldOrigin);
	const WorldPoint = PhysicsObject.LocalToWorld(LocalPoint);
	const LocalUp = PhysicsObject.WorldToLocalVector({ X: 0, Y: 0, Z: 1 });
	const WorldUp = PhysicsObject.LocalToWorldVector(LocalUp);
	const dblTransformComparisonTolerance = 0.0001;
	const IsClose = (flLeft, flRight) => Math.abs(flLeft - flRight) <= dblTransformComparisonTolerance;
	const bWorldPointMatches = ["X", "Y", "Z"].every(strComponentName => IsClose(WorldPoint[strComponentName], WorldOrigin[strComponentName]));
	const bWorldUpMatches = ["X", "Y", "Z"].every(strComponentName => IsClose(WorldUp[strComponentName], (strComponentName === "Z") ? 1 : 0));
	if (!bWorldPointMatches || !bWorldUpMatches) {
		throw new Error("The local/world coordinate transforms did not round-trip.");
	}

	const vecImpulseActions = [
		{ Name: "ApplyForceCenter", Apply: () => PhysicsObject.ApplyForceCenter({ X: 0, Y: 0, Z: 5000 }) },
		{ Name: "ApplyForceOffset", Apply: () => PhysicsObject.ApplyForceOffset({ X: 1000, Y: 0, Z: 0 }, { X: WorldOrigin.X, Y: WorldOrigin.Y, Z: WorldOrigin.Z + 16 }) },
		{ Name: "ApplyTorqueCenter", Apply: () => PhysicsObject.ApplyTorqueCenter({ X: 0, Y: 0, Z: 200 }) },
	];
	for (const ImpulseAction of vecImpulseActions) {
		if (ImpulseAction.Apply() !== true) {
			throw new Error(`${ImpulseAction.Name}() failed. An earlier impulse may already have been applied.`);
		}
	}
}
```

## Collision, motion, and contacts

The four `Enable*()` setters can be available on SDKs that omit their
matching state queries. The example changes a flag only when it can read
the previous value. Use a live test object under exclusive control. The
example attempts each restoration independently, and simulation and contact
side effects can persist after the flags are restored.

```js
const { Entity } = require("entities/entity");
const { GetEntityPhysicsObject } = require("physics");

const g_PhysicsObject = GetEntityPhysicsObject(Entity(1));
if (g_PhysicsObject === null) {
	throw new Error("Entity 1 has no active physics object.");
}

const g_bPreviousAsleep = g_PhysicsObject.IsAsleep();
if (typeof g_bPreviousAsleep !== "boolean") {
	throw new Error("The previous sleep state is not a boolean.");
}

const g_vecOptionalStates = [];
for (const [strGetterName, strSetterName] of [
	["IsCollisionEnabled", "EnableCollisions"],
	["IsGravityEnabled", "EnableGravity"],
	["IsDragEnabled", "EnableDrag"],
	["IsMotionEnabled", "EnableMotion"],
]) {
	const bHasGetter = typeof g_PhysicsObject[strGetterName] === "function";
	const bHasSetter = typeof g_PhysicsObject[strSetterName] === "function";
	if (!bHasSetter) {
		throw new Error(`The selected SDK does not expose the required ${strSetterName}() operation.`);
	}

	if (!bHasGetter) {
		continue;
	}

	const bStateValue = g_PhysicsObject[strGetterName]();
	if (typeof bStateValue !== "boolean") {
		throw new Error(`The previous ${strGetterName}() state is not a boolean.`);
	}

	g_vecOptionalStates.push({ GetterName: strGetterName, SetterName: strSetterName, StateValue: bStateValue });
}

const g_vecOperationErrors = [];

try {
	for (const OptionalState of g_vecOptionalStates) {
		const strGetterName = OptionalState.GetterName;
		const strSetterName = OptionalState.SetterName;
		if ((g_PhysicsObject[strSetterName](true) !== true) || (g_PhysicsObject[strGetterName]() !== true)) {
			throw new Error(`${strSetterName}(true) failed.`);
		}
	}

	if ((g_PhysicsObject.SetAsleep(false) !== true) || (g_PhysicsObject.IsAsleep() !== false)) {
		throw new Error("The physics object could not be awakened.");
	}

	if ((g_PhysicsObject.RecheckCollisionFilter() !== true) || (g_PhysicsObject.RecheckContactPoints() !== true)) {
		throw new Error("The physics object could not refresh its collision state.");
	}

	const Contact = g_PhysicsObject.GetContactPoint();
	if ((Contact === null) || (typeof Contact !== "object") || (typeof Contact.Hit !== "boolean")) {
		throw new Error("GetContactPoint() returned an invalid result.");
	}

	if (Contact.Hit) {
		if (!Contact.Point || ![Contact.Point.X, Contact.Point.Y, Contact.Point.Z].every(Number.isFinite)) {
			throw new Error("The contact point is not a finite vector.");
		}

		if ((Contact.Object !== null) && ((typeof Contact.Object !== "object") || (typeof Contact.Object.Address !== "bigint") || (Contact.Object.Address <= 0n))) {
			throw new Error("The contact object has an invalid address.");
		}

	} else if (Contact.Object !== null) {
		throw new Error("GetContactPoint() returned a contact object without a hit.");
	}
} catch (OperationError) {
	g_vecOperationErrors.push(OperationError);
	throw OperationError;
} finally {
	const vecRestorationErrors = [];
	for (const OptionalState of g_vecOptionalStates) {
		const strGetterName = OptionalState.GetterName;
		const strSetterName = OptionalState.SetterName;
		const bStateValue = OptionalState.StateValue;
		try {
			if ((g_PhysicsObject[strSetterName](bStateValue) !== true) || (g_PhysicsObject[strGetterName]() !== bStateValue)) {
				throw new Error(`The original ${strSetterName}() state could not be restored.`);
			}
		} catch (RestorationError) {
			vecRestorationErrors.push(RestorationError);
		}
	}

	try {
		if ((g_PhysicsObject.SetAsleep(g_bPreviousAsleep) !== true) || (g_PhysicsObject.IsAsleep() !== g_bPreviousAsleep)) {
			throw new Error("The original sleep state could not be restored.");
		}
	} catch (RestorationError) {
		vecRestorationErrors.push(RestorationError);
	}

	if (vecRestorationErrors.length > 0) {
		throw new AggregateError([...g_vecOperationErrors, ...vecRestorationErrors], "Collision operation or state restoration failed.");
	}
}
```

Use a controlled test object for trigger and hinge changes. The example
creates a hinge on local axis `2` only if the object starts unhinged. On exit
it attempts trigger restoration and removal of the new hinge independently.
Native side effects may persist after restoration.

```js
const { Entity } = require("entities/entity");
const { GetEntityPhysicsObject } = require("physics");

const g_PhysicsObject = GetEntityPhysicsObject(Entity(1));
if (g_PhysicsObject === null) {
	throw new Error("Entity 1 has no active physics object.");
}

const g_bWasTrigger = g_PhysicsObject.IsTrigger();
const g_bWasHinged = g_PhysicsObject.IsHinged();
if ((typeof g_bWasTrigger !== "boolean") || (typeof g_bWasHinged !== "boolean")) {
	throw new Error("The previous trigger and hinge states must be booleans.");
}

const g_vecOperationErrors = [];

try {
	const bTemporaryTrigger = !g_bWasTrigger;
	if ((g_PhysicsObject.SetTrigger(bTemporaryTrigger) !== true) || (g_PhysicsObject.IsTrigger() !== bTemporaryTrigger)) {
		throw new Error("The temporary trigger state was not applied.");
	}

	if (!g_bWasHinged && ((g_PhysicsObject.SetHinged(2) !== true) || (g_PhysicsObject.IsHinged() !== true))) {
		throw new Error("The temporary hinge could not be applied.");
	}

	if (g_PhysicsObject.OutputDebugInfo() !== true) {
		throw new Error("The SDK physics diagnostics could not be emitted.");
	}
} catch (OperationError) {
	g_vecOperationErrors.push(OperationError);
	throw OperationError;
} finally {
	const vecRestorationErrors = [];
	try {
		if ((g_PhysicsObject.SetTrigger(g_bWasTrigger) !== true) || (g_PhysicsObject.IsTrigger() !== g_bWasTrigger)) {
			throw new Error("The original trigger state could not be restored.");
		}
	} catch (RestorationError) {
		vecRestorationErrors.push(RestorationError);
	}

	if (!g_bWasHinged) {
		try {
			if ((g_PhysicsObject.SetHinged(false) !== true) || (g_PhysicsObject.IsHinged() !== false)) {
				throw new Error("The temporary hinge could not be removed.");
			}
		} catch (RestorationError) {
			vecRestorationErrors.push(RestorationError);
		}
	}

	if (vecRestorationErrors.length > 0) {
		throw new AggregateError([...g_vecOperationErrors, ...vecRestorationErrors], "Trigger/hinge operation or restoration failed.");
	}
}
```

## Address and constructor interop

Address factories borrow existing engine objects. Pass the address of a live
object of the requested native type, within the native width and aligned for
that type. Use the wrapper's address for comparisons within that lifetime.
Constructors return decorated native wrappers, so multiple JavaScript values
can refer to the same address.

Keep the original `Address` and environment `Index` metadata. Environment
and object methods can read the current `Address`, while existing component
views retain the native object captured at creation. Interface environment
lookups use the connected `IPhysics` from the runtime. Use
`GetEntityPhysicsObject()` to obtain a physics address before resolving it
through `ResolvePhysicsObject()` or `new PhysicsObject()`.

```js
const {
	CreatePhysicsEnvironmentFromAddress,
	CreatePhysicsInterfaceFromAddress,
	CreatePhysicsObjectFromAddress,
	GetEntityPhysicsObject,
	PhysicsEnvironment,
	PhysicsInterface,
	PhysicsObject,
	PHYSICS_INTERFACE,
	ResolvePhysicsObject,
} = require("physics");
const { Entity } = require("entities/entity");

const g_unInterfaceAddress = PHYSICS_INTERFACE.Address;
const g_Interface = new PhysicsInterface();
const g_InterfaceFromFactory = CreatePhysicsInterfaceFromAddress(g_unInterfaceAddress);
const g_InterfaceFromClass = PhysicsInterface.CreatePhysicsInterfaceFromAddress(g_Interface.Address);

const g_Environment = new PhysicsEnvironment(0);
const g_unEnvironmentAddress = g_Environment.Address;
const g_EnvironmentFromFactory = CreatePhysicsEnvironmentFromAddress(g_unEnvironmentAddress, g_Environment.Index);
const g_EnvironmentFromClass = PhysicsEnvironment.CreatePhysicsEnvironmentFromAddress(g_unEnvironmentAddress);

const g_EntityPhysicsObject = GetEntityPhysicsObject(Entity(1));
if (g_EntityPhysicsObject === null) {
	throw new Error("Entity 1 has no active physics object.");
}

const g_unObjectAddress = g_EntityPhysicsObject.Address;
const g_ObjectFromWrapper = ResolvePhysicsObject(g_EntityPhysicsObject, true);
const g_ObjectFromAddress = ResolvePhysicsObject(g_unObjectAddress, true);
const g_ObjectFromFactory = CreatePhysicsObjectFromAddress(g_unObjectAddress);
const g_ObjectFromClass = PhysicsObject.CreatePhysicsObjectFromAddress(g_unObjectAddress);
const g_ConstructedObject = new PhysicsObject(g_unObjectAddress);
const g_vecInterfaces = [g_Interface, g_InterfaceFromFactory, g_InterfaceFromClass];
const g_vecEnvironments = [g_Environment, g_EnvironmentFromFactory, g_EnvironmentFromClass];
const g_vecPhysicsObjects = [
	g_EntityPhysicsObject,
	g_ObjectFromWrapper,
	g_ObjectFromAddress,
	g_ObjectFromFactory,
	g_ObjectFromClass,
	g_ConstructedObject,
];

if (!g_vecInterfaces.every(Interface => Interface.Address === g_unInterfaceAddress)) {
	throw new Error("The IPhysics address factories did not preserve address identity.");
}

if (!g_vecEnvironments.every(Environment => Environment.Address === g_unEnvironmentAddress)) {
	throw new Error("The IPhysicsEnvironment address factories did not preserve address identity.");
}

if (!g_vecPhysicsObjects.every(ObjectWrapper => ObjectWrapper.Address === g_unObjectAddress)) {
	throw new Error("The IPhysicsObject factories did not preserve address identity.");
}
```

## Errors

- Loading `physics` requires the native module for the selected SDK. Reading
  `PHYSICS_INTERFACE` throws if the live VPhysics interface is disconnected.
- Address factories require a positive, aligned `bigint` that fits the native
  address width. The caller must supply a live object of the requested type.
  For game data, `0n` is the null user-data value of a physics object.
- An `Address` getter failure stops resolution before any entity lookup.
  Optional lookups return `null` for a missing object or environment. The
  module-level environment and object lookups accept `bRequired = true` to
  throw on absence. Their constructors also require a result.
  `GetEntityPhysicsObjects()` returns an empty array when the scan has no
  matches.
- Native boundaries preserve pending V8 exceptions and termination and
  translate C++ exceptions. Mutators check receivers and argument types and
  ranges before the SDK write. Conversion helpers publish values only after
  all required components or scalar checks succeed. The caller is responsible
  for using values appropriate to the SDK, including the hinge axis.
- Live reads publish the SDK result after successful native access. Live
  writes require finite values in the native `float` range. Position and
  angle component writes preserve the other transform components and use
  `Teleport: false`. Velocity component writes preserve the other components.
  Inverse inertia and mass center are read-only. A later error can leave an
  SDK mutation in effect.
- Record construction verifies allocation, accessor installation, and
  property publication before returning a wrapper. Snapshot components and
  nested records use own data properties.
- `SetPosition()` may read the current pose to preserve omitted components.
  It reads named `Position`, `Angles`, and `Teleport` in that order and
  stops if a getter fails. It validates named values before positional
  overrides, as described in the [object API](#physics-object).
- Velocity argument parsing stops at a failing getter or conversion. Both
  converted vectors are staged before output is committed. Nullish positional
  vectors are omitted. Named vectors are validated before an angular override.
  Ordinary invalid or missing vectors produce the caller's argument error.
- Mutating calls report success only after the SDK call completes. Parser
  exceptions retain their original value. Optional SDK capabilities should be
  checked with `typeof` before invocation.
- `GetContactPoint()` publishes own `Hit`, `Point`, and `Object` properties
  after constructing the complete record. `Point` is a detached snapshot.
  `Object` is `null` when there is no hit or the SDK supplies no contact object.
- Physics interface, environment, and object wrappers are returned after their
  nested views and methods have been installed. Fields such as `Address`,
  `Index`, and `Gravity` are own data properties. A gravity-component update
  checks the float and updates the live vector through the SDK.
- `ActiveObjects()` requires the SDK count and list to stay stable while it
  reads them. Zero active objects produce an empty array. A negative count or
  null entry aborts construction. The active entity query skips null entries.
- The entity scan skips null entries and unavailable lists. The array builder
  checks the collected count before narrowing and installs own indexed
  properties. Reported conversion, SDK, and wrapper errors propagate through
  both lookup paths.
- Native module installation checks each function property and the read-only
  `Interface` accessor before publication. Environment lookup through an
  interface wrapper uses the connected SDK interface.

## Lifecycle

Physics wrappers borrow SDK objects and require no disposal. After level
shutdown, entity deletion, or destruction of an extension-owned native object,
resolve the current environment or physics object again before using it. Retain
a wrapper across maps only if the SDK guarantees that its owner survives.

Use the wrappers on the game thread through the JavaScript runtime. They call
live engine interfaces and provide no worker-thread synchronization.

Entity-object enumeration builds the result before publishing it. A reported
query or allocation failure leaves the output unchanged. The snapshot contains
borrowed objects whose lifetimes are set by their SDK owners.

Mutations take effect immediately. Restore saved state while the native owner
is still valid, including during plugin unload. Attempt each independent
restoration and preserve cleanup errors alongside the original error. The
examples restore the state they save. The impulse examples apply immediate
changes whose effects can outlast the call.

## Related modules

- [`entities/entity`](entities-entity.md) resolves entities for physics-object
  lookup.
- [`mathlib`](mathlib.md) provides vector and angle classes for calculations
  before passing component records to VPhysics.
- [`memory`](memory.md) provides `MakeObject()` for address-backed interop
  with the three registered physics constructors.
- [`cvars`](cvars.md) reads or changes the engine's `sv_gravity` ConVar.
