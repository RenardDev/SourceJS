# `require("effects")`

> Use the table of contents to review one section at a time.

## Table of contents

- [Location and purpose](#location-and-purpose)
- [Import](#import)
- [Exports](#exports)
- [Native discovery](#native-discovery)
- [Resource precaching](#resource-precaching)
- [Templates](#templates)
- [Creating effects](#creating-effects)
- [Create hooks](#create-hooks)
- [Geometry](#geometry)
- [Errors and lifecycle](#errors-and-lifecycle)
- [Related modules](#related-modules)

## Location and purpose

The `effects` module combines native temporary-entity discovery and precaching with reusable templates, create hooks, and beam geometry. See the [JavaScript entry point](../../packages/sourcejs/effects.js) and [native bindings](../../src/sourcejs/modules/ModuleBindings.cpp).

The sender requests visual effects through `IVEngineServer::PlaybackTempEntity`. Duration depends on the effect and its values. Managed creation adds profile field conversion and callbacks. The direct template method sends native values as provided. A `true` result from the native sender confirms the engine playback call returned.

Run discovery, precaching, creation, hooks, and geometry synchronously on the game thread after server initialization. Use templates while their server metadata and referenced resources remain valid.

Native discovery requires server-class metadata. Builds with both `SOURCEJS_HAS_SENDPROPS` and `SOURCEJS_HAS_RECIPIENT_FILTER` install `ListTempEntities`, `GetTempEntity`, `GetProperty`, and `CreateTempEntity`. The JavaScript wrappers depend on those native functions for discovery and playback.

## Import

```js
const { CreateTemporaryEntity, GetTemporaryEntity, PrecacheModel } = require("effects");
```

## Exports

### Native values and discovery

| Export | Signature | Result |
| --- | --- | --- |
| `BloodColor` | Native value object | `DONT_BLEED`, `RED`, `YELLOW`, `GREEN`, and `MECH`. |
| `ShatterSurface` | Native value object | `GLASS` and `TILE`. |
| [`GetNativeTemporaryEntityProperty`](#getnativetemporaryentitypropertystrtemporaryentityname-strpropertyname) | `GetNativeTemporaryEntityProperty(strTemporaryEntityName, strPropertyName)` | Delegates to native `GetProperty`; returns a property descriptor or `null` for a normal miss. Requires non-empty string names; validation, unavailable server state, and descriptor-construction errors propagate. |
| [`GetTemporaryEntity`](#gettemporaryentitystrtemporaryentityname) | `GetTemporaryEntity(strTemporaryEntityName)` | Delegates to native `GetTempEntity`; returns a descriptor or `null` for an unknown name. Requires a non-empty string; validation, unavailable server state, and descriptor-construction errors propagate. |
| [`PrecacheDecal`](#precachedecalstrdecalname-bpreload--false) | `PrecacheDecal(strDecalName, bPreload = false)` | Forwards the decal name and preload flag to native `PrecacheDecal`; returns its result unchanged. |
| [`PrecacheGeneric`](#precachegenericstrfilename-bpreload--false) | `PrecacheGeneric(strFileName, bPreload = false)` | Forwards the resource name and preload flag to native `PrecacheGeneric`; returns its result unchanged. |
| [`PrecacheModel`](#precachemodelstrmodelname-bpreload--false) | `PrecacheModel(strModelName, bPreload = false)` | Forwards the model/resource name and preload flag to native `PrecacheModel`; returns its signed native index unchanged. |

### Creation and templates

| Export | Signature | Result |
| --- | --- | --- |
| [`TEMP_ENTITY_TEMPLATES`](#temp_entity_templates) | Collection | Default module-instance cache with lookup, cache-populating presence checks, enumeration and iteration; shared with `effects/templates`. |
| [`TemporaryEntity`](#temporaryentity) | `new TemporaryEntity(strTemporaryEntityName, TemporaryEntityValues = {})` | Mutable staged values using a template from the default collection; construction applies field conversion but does not request playback. |
| [`TemporaryEntityTemplate`](#temporaryentitytemplate) | `new TemporaryEntityTemplate(TemporaryEntityNameOrDescriptor)` | Separate resolver built from a name lookup or descriptor; underlying descriptor/profile references can be shared. |
| [`TemporaryEntityTemplateCollection`](#temporaryentitytemplatecollection) | `new TemporaryEntityTemplateCollection()` | Separate initially empty cache map, using the same runtime/profile dependencies; not independent native ownership. |
| [`CreateTemporaryEntity`](#createtemporaryentitystrtemporaryentityname-propertyvalues---recipients--undefined-fleffectdelay--0-breliabledelivery--false) | `CreateTemporaryEntity(strTemporaryEntityName, PropertyValues = {}, Recipients = undefined, flEffectDelay = 0, bReliableDelivery = false)` | Constructs a staged entity and runs managed creation. Returns `false` on pre-hook cancellation or a falsy direct creation result, and `true` after post-hooks complete; exceptions propagate. Not a delivery acknowledgement. |
| [`GetTemporaryEntityTemplate`](#gettemporaryentitytemplatetemporaryentitynameordescriptor) | `GetTemporaryEntityTemplate(TemporaryEntityNameOrDescriptor)` | Default collection lookup by descriptor class-name key. A string still triggers native lookup before cache access; cache hits do not refresh the existing template. |
| [`GetTemporaryEntityTemplates`](#gettemporaryentitytemplates) | `GetTemporaryEntityTemplates()` | Native enumeration mapped to default-collection templates. Can populate earlier cache entries before a later lookup/construction failure. |

### Create hooks

| Export | Signature | Result |
| --- | --- | --- |
| `TemporaryEntityPostCreateHook` | `new TemporaryEntityPostCreateHook(strTemporaryEntityName)` | Resolves a template and creates an initially unregistered post-create handle; call `RegisterTemporaryEntityHook` to attach a callback. |
| `TemporaryEntityPreCreateHook` | `new TemporaryEntityPreCreateHook(strTemporaryEntityName)` | Resolves a template and creates an initially unregistered pre-create handle; call `RegisterTemporaryEntityHook` to attach a callback. |
| [`RegisterTemporaryEntityPostCreateHook`](#registertemporaryentitypostcreatehookstrtemporaryentityname-hookcallback) | `RegisterTemporaryEntityPostCreateHook(strTemporaryEntityName, HookCallback)` | Constructs and registers a post-create handle, then returns it. Retain it for explicit `UnregisterTemporaryEntityHook()` cleanup. |
| [`RegisterTemporaryEntityPreCreateHook`](#registertemporaryentityprecreatehookstrtemporaryentityname-hookcallback) | `RegisterTemporaryEntityPreCreateHook(strTemporaryEntityName, HookCallback)` | Constructs and registers a pre-create handle, then returns it. Retain it for explicit `UnregisterTemporaryEntityHook()` cleanup. |

Managed callbacks receive `(TemporaryEntity, Recipients)` with the original recipients argument. The boolean `false` from a pre-create callback cancels creation. Post-create callbacks run after a truthy result from the template. Exceptions propagate and returned promises are ignored. Retain the hook object for explicit removal on unload.

### Geometry

| Export | Signature | Result |
| --- | --- | --- |
| [`CreateBallEffect`](#createballeffectrecipients-ballcenter-flballradius-unringcount--15-bupperhalf--true-blowerhalf--true-effectoptions--) | `CreateBallEffect(Recipients, BallCenter, flBallRadius, unRingCount = 15, bUpperHalf = true, bLowerHalf = true, EffectOptions = {})` | Attempts horizontal rings through managed creation, reusing one staged entity. Returns `undefined`, ignores individual `false` results, and stops on an exception without undoing earlier playback. Requires a positive finite radius, positive safe-integer ring count, boolean half flags with at least one enabled, and a non-null, non-array options object. |
| [`CreateBeamEffect`](#createbeameffectrecipients-beamstart-beamend-bparenttoentities--false-effectoptions--) | `CreateBeamEffect(Recipients, BeamStart, BeamEnd, bParentToEntities = false, EffectOptions = {})` | Updates endpoints on `EffectOptions.TempEntity` or a new staged entity (default `BeamEntPoint`), then returns its `CreateTemporaryEntity` result. With the standard entity this includes managed hooks, not just native playback. Requires a boolean parent flag and a non-null, non-array options object; exceptions propagate and staged updates are not rolled back. |
| [`CreateBoxEffect`](#createboxeffectrecipients-minimumpoint-maximumpoint-effectoptions--) | `CreateBoxEffect(Recipients, MinimumPoint, MaximumPoint, EffectOptions = {})` | Attempts twelve axis-aligned box edges through managed creation, reusing one staged entity (default `BeamPoints`). Returns `undefined` and ignores individual `false` results; exceptions stop later edges without undoing earlier playback. Requires a non-null, non-array options object. |
| [`CreatePolygonEffect`](#createpolygoneffectrecipients-vecpolygonpoints-bparenttoentities--false-effectoptions--) | `CreatePolygonEffect(Recipients, vecPolygonPoints, bParentToEntities = false, EffectOptions = {})` | Attempts a closed chain of beams, including the last-to-first edge, reusing one staged entity (default `BeamEntPoint`). Requires an array of at least three entries, a boolean parent flag, and a non-null, non-array options object. Returns `undefined`, ignores beam results, and stops on an exception without undoing earlier edges; the array-length check does not validate polygon geometry. |
| [`CreateSquareEffect`](#createsquareeffectrecipients-squarestart-squareend-effectoptions--) | `CreateSquareEffect(Recipients, SquareStart, SquareEnd, EffectOptions = {})` | Attempts four coplanar rectangle edges using the endpoints' XY positions and Z heights; equal side lengths are not enforced. Reuses one staged entity (default `BeamPoints`), returns `undefined`, and ignores individual `false` results. Exceptions stop later edges without undoing earlier playback. Requires a non-null, non-array options object. |

Geometry accepts coordinate arrays with at least three entries, numeric entity indices, objects exposing `Origin`, and values accepted by `Vector.CreateMathStructureFromValue`. Array conversion uses the first three entries. An `Origin` value is resolved recursively, so use acyclic inputs. Entity lookup and vector conversion can throw. For parented beams, a number or an object exposing `Index` selects the entity-reference path. Pass a valid live entity with a non-negative safe-integer index.

When a helper constructs its staged entity, it copies own enumerable string-keyed options into a field record as own data properties. The reserved keys `EntityName`, `TempEntity`, `Recipients`, `Delay`, and `Reliable` are excluded from that copy. The explicit `Recipients` argument controls targeting. Use recognized field names for staged values. Nested values are shared by reference. `CreateBeamEffect` can reuse a supplied non-nullish `EffectOptions.TempEntity`, in which case it updates endpoints on that object and skips copying the other field options.

## Native discovery

Use `GetTemporaryEntity(strTemporaryEntityName)` for one native descriptor and `GetTemporaryEntityTemplates()` for templates based on native enumeration. Query one property with `GetNativeTemporaryEntityProperty(strTemporaryEntityName, strPropertyName)`. The native binding installs its callbacks as own function properties and retains their callback runtime data.

### `BloodColor` and `ShatterSurface`

The binding defines these constants as own numeric data properties. Use them with compatible sendprops. Both value objects are installed as own module properties.

| Object | Member | Value |
| --- | --- | ---: |
| `BloodColor` | `DONT_BLEED` | `-1` |
| `BloodColor` | `RED` | `0` |
| `BloodColor` | `YELLOW` | `1` |
| `BloodColor` | `GREEN` | `2` |
| `BloodColor` | `MECH` | `3` |
| `ShatterSurface` | `GLASS` | `0` |
| `ShatterSurface` | `TILE` | `1` |

```js
const { BloodColor, ShatterSurface } = require("effects");

console.log({ GlassSurface: ShatterSurface.GLASS, RedBlood: BloodColor.RED, TileSurface: ShatterSurface.TILE });
```

### `GetTemporaryEntity(strTemporaryEntityName)`

Inspect the native descriptor for the selected game's `BeamPoints` effect.

```js
const { GetTemporaryEntity } = require("effects");

const BeamPointsDescriptor = GetTemporaryEntity("BeamPoints");
if (BeamPointsDescriptor === null) {
	throw new Error("BeamPoints metadata is unavailable in the current server state.");
}

console.log({ ClassIndex: BeamPointsDescriptor.ClassIndex, ClassName: BeamPointsDescriptor.ClassName, PropertyCount: BeamPointsDescriptor.Properties.length, TableName: BeamPointsDescriptor.TableName });
```

The descriptor reflects the current native class and includes `ServerClass`, the property descriptors, a signed `ClassIndex`, and `Kind` set to `"tempentity"`. The binding checks the computed sender size against the native `int` limit and throws if descriptor construction fails. Use the returned native metadata only while its owning server state remains valid.

### `GetNativeTemporaryEntityProperty(strTemporaryEntityName, strPropertyName)`

Request native property metadata by path, property name, or alias. Matching also considers the parent path segment and normalizes case, separators, and recognized native member prefixes.

Member-prefix removal uses the original `m_` spelling before case and separator normalization. A typed prefix is removed only at an uppercase, digit, or underscore boundary. The plain `m_` scope prefix can precede an untyped name. For example, `m_fLife` and `m_flLife` both produce the lookup alias `life`. The native descriptor keeps its original property names.

The example queries the native `m_vecStartPoint` path directly.

```js
const { GetNativeTemporaryEntityProperty } = require("effects");

const StartPointPropertyDescriptor = GetNativeTemporaryEntityProperty("BeamPoints", "m_vecStartPoint");
if (StartPointPropertyDescriptor === null) {
	throw new Error("BeamPoints m_vecStartPoint metadata is unavailable in the current server state.");
}

console.log({ OffsetBytes: StartPointPropertyDescriptor.Offset, Path: StartPointPropertyDescriptor.Path, Type: StartPointPropertyDescriptor.Type });
```

A missing class or property returns `null`. Invalid names, unavailable native APIs or server state, and descriptor-construction failures throw. Native objects referenced by the returned metadata remain subject to the lifetime of the server metadata.

## Resource precaching

These callbacks expect a non-empty UTF-8 path or name. An embedded NUL truncates the string at the C-string boundary, so pass names without NUL bytes. An omitted or `undefined` preload argument uses `false`. Any other preload value must be boolean.

### `PrecacheDecal(strDecalName, bPreload = false)`

Request decal precaching during the selected game's precaching window. Use a decal name available in that game.

```js
const { PrecacheDecal } = require("effects");

const nScorchDecalIndex = PrecacheDecal("decals/scorch1", true);
console.log(`Scorch decal index: ${nScorchDecalIndex}`);
```

### `PrecacheGeneric(strFileName, bPreload = false)`

Request generic-resource precaching while the engine permits it. Use a resource path valid for the selected game.

```js
const { PrecacheGeneric } = require("effects");

const nManifestIndex = PrecacheGeneric("scripts/game_sounds_manifest.txt", false);
console.log(`Generic file index: ${nManifestIndex}`);
```

### `PrecacheModel(strModelName, bPreload = false)`

Request precaching of a beam asset before using its index in an effect. Use an asset that exists in the selected game's content and call while the engine permits precaching.

```js
const { PrecacheModel } = require("effects");

const nBeamModelIndex = PrecacheModel("materials/sprites/laserbeam.vmt", true);
console.log(`Beam model index: ${nBeamModelIndex}`);
```

All three wrappers propagate argument validation and engine-interface failures. They return the engine's signed index, including any engine-specific failure value. Check the index against the selected engine's contract before using it in an effect.

## Templates

### `GetTemporaryEntityTemplate(TemporaryEntityNameOrDescriptor)`

Get a profile-backed template by temporary-entity name or from a descriptor with a non-empty `ClassName`. A name goes through native lookup before the class cache is consulted. Cache hits return the template already stored for that class.

```js
const { GetTemporaryEntityTemplate } = require("effects");

const BeamTemporaryEntityTemplate = GetTemporaryEntityTemplate("BeamPoints");
const StartPointFieldDescriptor = BeamTemporaryEntityTemplate.ResolveTemporaryEntityField("StartPoint");
if (StartPointFieldDescriptor === null) {
	throw new Error("BeamPoints field metadata is incomplete.");
}

console.log({ Name: StartPointFieldDescriptor.Name, ValueFields: StartPointFieldDescriptor.ValueFields });
```

Resolved mappings can share mutable descriptor data. Native creation checks the field and value separately. Invalid input, failed native lookup, and template-construction errors throw.

### `TemporaryEntityTemplate`

Construct a template with its own initially empty hook arrays. Descriptor and profile data can still be shared. The example lists recorded field names containing the case-sensitive substring `Width`.

```js
const { TemporaryEntityTemplate } = require("effects");

function ContainsWidth(strFieldName) {
	return strFieldName.includes("Width");
}

const BeamTemporaryEntityTemplate = new TemporaryEntityTemplate("BeamPoints");
const vecTemporaryEntityFieldNames = BeamTemporaryEntityTemplate.GetTemporaryEntityFieldNames();
console.log(vecTemporaryEntityFieldNames.filter(ContainsWidth));
```

### `TemporaryEntityTemplateCollection`

Use a separate template collection for a subsystem. It uses the same runtime and profile dependencies. This example checks that lookup and enumeration return the same cached template for the BeamPoints class.

```js
const { TemporaryEntityTemplateCollection } = require("effects");

function IsBeamPointsTemporaryEntityTemplate(TemporaryEntityTemplate) {
	return TemporaryEntityTemplate.ClassName === "CTEBeamPoints";
}

const SubsystemTemplates = new TemporaryEntityTemplateCollection();
const CachedBeamPointsTemplate = SubsystemTemplates.GetTemporaryEntityTemplate("BeamPoints");
const ListedBeamPointsTemplate = SubsystemTemplates.GetTemporaryEntityTemplates().find(IsBeamPointsTemporaryEntityTemplate);
if (ListedBeamPointsTemplate !== CachedBeamPointsTemplate) {
	throw new Error("BeamPoints enumeration did not return the cached template.");
}
```

### `GetTemporaryEntityTemplates()`

List enumerated templates whose names begin with `Beam`, using a case-sensitive prefix check.

```js
const { GetTemporaryEntityTemplates } = require("effects");

function IsBeamTemporaryEntityTemplate(TemporaryEntityTemplate) {
	return TemporaryEntityTemplate.Name.startsWith("Beam");
}

function GetTemporaryEntityTemplateName(TemporaryEntityTemplate) {
	return TemporaryEntityTemplate.Name;
}

const vecBeamTemporaryEntityTemplateNames = GetTemporaryEntityTemplates().filter(IsBeamTemporaryEntityTemplate).map(GetTemporaryEntityTemplateName).sort();
console.log(vecBeamTemporaryEntityTemplateNames);
```

Each call performs native enumeration and resolves those descriptors through the default collection. If a later construction fails, earlier cache entries persist. `map()` creates the name array that this example sorts.

### `TEMP_ENTITY_TEMPLATES`

For the same class key, root lookup and lookup through the default collection return the same cached object.

```js
const { TEMP_ENTITY_TEMPLATES, GetTemporaryEntityTemplate } = require("effects");

const CollectionBeamPointsTemplate = TEMP_ENTITY_TEMPLATES.GetTemporaryEntityTemplate("BeamPoints");
const ResolvedBeamPointsTemplate = GetTemporaryEntityTemplate("BeamPoints");
if (CollectionBeamPointsTemplate !== ResolvedBeamPointsTemplate) {
	throw new Error("The shared temporary-entity cache lost object identity.");
}
```

Detailed template methods are documented in [effects-templates.md](effects-templates.md).

## Creating effects

The examples use the packaged `BeamPoints` profile. `TemporaryEntityTemplate.HasTemporaryEntityField(strFieldName)` checks mapping resolution. Before playback, verify the target class, property layout, resources, and recipients for the running game.

### `TemporaryEntity`

Build reusable beam values and request playback for client index `1`. Use a valid recipient on an initialized server with the profile and model available.

```js
const { TemporaryEntity } = require("effects");
const { Color } = require("colors");
const { Vector } = require("mathlib");

const BeamTemporaryEntity = new TemporaryEntity("BeamPoints", {
	Color: new Color(40, 180, 255, 255),
	EndWidth: 3,
	LifeTime: 1,
	Model: "materials/sprites/laserbeam.vmt",
	StartWidth: 3,
});
BeamTemporaryEntity.SetTemporaryEntityProperty("StartPoint", new Vector(0, 0, 64));
BeamTemporaryEntity.SetTemporaryEntityProperty("EndPoint", new Vector(256, 0, 64));

if (!BeamTemporaryEntity.CreateTemporaryEntity([1])) {
	throw new Error("BeamPoints creation was cancelled or returned a failure result.");
}
```

The object retains `Values` between calls, including changes made by hooks. Earlier updates persist on failure. A post-create exception can occur after playback. See the [staging and playback guide](effects-temp-entity.md).

### `CreateTemporaryEntity(strTemporaryEntityName, PropertyValues = {}, Recipients = undefined, flEffectDelay = 0, bReliableDelivery = false)`

Request `BeamPoints` playback with a 0.1-second engine delay and a reliable native recipient filter. Use a valid recipient and an available profile and model.

```js
const { CreateTemporaryEntity } = require("effects");
const { Vector } = require("mathlib");

const bBeamTemporaryEntityCreated = CreateTemporaryEntity("BeamPoints", {
	EndPoint: new Vector(128, 128, 96),
	EndWidth: 2,
	LifeTime: 0.5,
	Model: "materials/sprites/laserbeam.vmt",
	StartPoint: new Vector(0, 0, 96),
	StartWidth: 2,
}, [1], 0.1, true);
if (!bBeamTemporaryEntityCreated) {
	throw new Error("BeamPoints creation was cancelled or returned a failure result.");
}
```

`Recipients` accepts one player or recipient value, an array of those values, or an object with a `RecipientIndexes` array. Omission, `undefined`, and `null` select the current player collection, including bots. Pass explicit recipients to limit a preview. The helper constructs a staged entity and calls its managed creation method. Callbacks can retain the staged object, and an error leaves earlier side effects in place.

## Create hooks

### `RegisterTemporaryEntityPreCreateHook(strTemporaryEntityName, HookCallback)`

Clamp the start width during one managed request through the default `BeamPoints` template. The callback remains registered until cleanup, and other callbacks can alter or cancel creation. Use a valid recipient with the model and profile available.

```js
const { CreateTemporaryEntity, RegisterTemporaryEntityPreCreateHook } = require("effects");
const { Vector } = require("mathlib");

const flMaximumStartWidth = 16;

function ClampTemporaryEntityStartWidth(TemporaryEntity) {
	const flStartWidth = TemporaryEntity.GetTemporaryEntityPropertyFloat("StartWidth");
	if (flStartWidth > flMaximumStartWidth) {
		TemporaryEntity.SetTemporaryEntityPropertyFloat("StartWidth", flMaximumStartWidth);
	}

	return true;
}

const BeamTemporaryEntityPreCreateHook = RegisterTemporaryEntityPreCreateHook("BeamPoints", ClampTemporaryEntityStartWidth);

try {
	if (!CreateTemporaryEntity("BeamPoints", {
		EndPoint: new Vector(128, 0, 64),
		EndWidth: 2,
		LifeTime: 0.5,
		Model: "materials/sprites/laserbeam.vmt",
		StartPoint: new Vector(0, 0, 64),
		StartWidth: 32,
	}, [1])) {
		throw new Error("BeamPoints creation was cancelled or returned a failure result.");
	}
} finally {
	if (!BeamTemporaryEntityPreCreateHook.UnregisterTemporaryEntityHook()) {
		throw new Error("The BeamPoints pre-create hook could not be removed.");
	}
}
```

The check applies an upper bound. Validate numeric values before creation because `NaN` also passes the comparison. Cleanup is attempted even when creation throws. A cleanup exception can replace the earlier error. Reentrant creation through the same template can run this callback before it is removed.

### `RegisterTemporaryEntityPostCreateHook(strTemporaryEntityName, HookCallback)`

Count post-create invocations during one BeamPoints request. Run without other BeamPoints calls or callbacks that interrupt creation. Use a valid recipient with the model and profile available.

```js
const { CreateTemporaryEntity, RegisterTemporaryEntityPostCreateHook } = require("effects");
const { Vector } = require("mathlib");

let unPostCreateCalls = 0;

function RecordBeamPostCreate(TemporaryEntity, Recipients) {
	unPostCreateCalls += 1;
	console.log({ Name: TemporaryEntity.Name, Recipients });
}

const BeamTemporaryEntityPostCreateHook = RegisterTemporaryEntityPostCreateHook("BeamPoints", RecordBeamPostCreate);

try {
	const bBeamTemporaryEntityCreated = CreateTemporaryEntity("BeamPoints", {
		EndPoint: new Vector(128, 32, 64),
		LifeTime: 0.5,
		Model: "materials/sprites/laserbeam.vmt",
		StartPoint: new Vector(0, 32, 64),
	}, [1]);
	if (!bBeamTemporaryEntityCreated || (unPostCreateCalls !== 1)) {
		throw new Error("BeamPoints creation failed or the expected post-create count changed.");
	}
} finally {
	if (!BeamTemporaryEntityPostCreateHook.UnregisterTemporaryEntityHook()) {
		throw new Error("The BeamPoints post-create hook could not be removed.");
	}
}
```

The callback logs the original recipients argument after incrementing the counter. A logging exception propagates after playback and cleanup still runs.

### `TemporaryEntityPreCreateHook` and `TemporaryEntityPostCreateHook`

Construct both hook objects and clean up each successful registration. Use a valid recipient with the BeamPoints model and profile available. Other callbacks can cancel creation, change values, or throw.

```js
const { CreateTemporaryEntity, TemporaryEntityPostCreateHook, TemporaryEntityPreCreateHook } = require("effects");
const { Vector } = require("mathlib");

let bPreCreateCalled = false;
let bPostCreateCalled = false;

function PrepareBeamTemporaryEntity(TemporaryEntity) {
	bPreCreateCalled = true;
	TemporaryEntity.SetTemporaryEntityPropertyFloat("LifeTime", 0.25);

	return true;
}

function RecordBeamTemporaryEntityCreation(TemporaryEntity) {
	bPostCreateCalled = true;
	console.log(`Post-create observed: ${TemporaryEntity.Name}.`);
}

const BeamTemporaryEntityPreCreateHook = new TemporaryEntityPreCreateHook("BeamPoints");
const BeamTemporaryEntityPostCreateHook = new TemporaryEntityPostCreateHook("BeamPoints");
BeamTemporaryEntityPreCreateHook.RegisterTemporaryEntityHook(PrepareBeamTemporaryEntity);

try {
	BeamTemporaryEntityPostCreateHook.RegisterTemporaryEntityHook(RecordBeamTemporaryEntityCreation);

	try {
		const bBeamTemporaryEntityCreated = CreateTemporaryEntity("BeamPoints", {
			EndPoint: new Vector(96, 64, 64),
			LifeTime: 1,
			Model: "materials/sprites/laserbeam.vmt",
			StartPoint: new Vector(0, 64, 64),
		}, [1]);
		if (!bBeamTemporaryEntityCreated || !bPreCreateCalled || !bPostCreateCalled) {
			throw new Error("One or more BeamPoints hook phases did not run.");
		}
	} finally {
		if (!BeamTemporaryEntityPostCreateHook.UnregisterTemporaryEntityHook()) {
			throw new Error("The BeamPoints post-create hook could not be removed.");
		}
	}
} finally {
	if (!BeamTemporaryEntityPreCreateHook.UnregisterTemporaryEntityHook()) {
		throw new Error("The BeamPoints pre-create hook could not be removed.");
	}
}
```

The outer `finally` attempts to remove the pre-create callback if post-create registration, playback, or cleanup fails. Cleanup errors can mask earlier exceptions. See the [hook lifecycle guide](effects-hooks.md).

## Geometry

Geometry helpers call managed creation synchronously and forward `Delay` to native playback. Points use world coordinates unless `CreateBeamEffect()` or `CreatePolygonEffect()` sets an endpoint from an entity reference with `bParentToEntities = true`.

`CreateBeamEffect()` returns the underlying managed-creation result. Polygon, square, box, and ball helpers return `undefined` and continue after individual `false` results. An exception stops later segments or rings and leaves prior playback in effect.

Run the examples on an initialized server with the required profiles and model asset available and a valid recipient at index `1`.

### `CreateBeamEffect(Recipients, BeamStart, BeamEnd, bParentToEntities = false, EffectOptions = {})`

Request one short blue beam using the default `BeamEntPoint` template. `Recipients` uses the same native selector as `CreateTemporaryEntity()`.

```js
const { CreateBeamEffect } = require("effects");
const { Color } = require("colors");
const { Vector } = require("mathlib");

const bBeamEffectCreated = CreateBeamEffect([1], new Vector(0, 0, 64), new Vector(256, 0, 64), false, {
	Color: new Color(40, 180, 255, 255),
	EndWidth: 3,
	LifeTime: 1,
	Model: "materials/sprites/laserbeam.vmt",
	StartWidth: 3,
});
if (!bBeamEffectCreated) {
	throw new Error("Managed beam creation returned false.");
}
```

### `CreatePolygonEffect(Recipients, vecPolygonPoints, bParentToEntities = false, EffectOptions = {})`

Request a closed triangular outline with the default `BeamEntPoint` template. The helper requires at least three points, closes the last-to-first edge, and reuses one staging entity.

```js
const { CreatePolygonEffect } = require("effects");
const { Vector } = require("mathlib");

CreatePolygonEffect([1], [
	new Vector(0, 0, 64),
	new Vector(192, 0, 64),
	new Vector(96, 160, 64),
], false, {
	LifeTime: 2,
	Model: "materials/sprites/laserbeam.vmt",
	StartWidth: 2,
});
```

### `CreateSquareEffect(Recipients, SquareStart, SquareEnd, EffectOptions = {})`

Request a vertical rectangle with the default `BeamPoints` template. The helper forms the other corners as `(End.X, End.Y, Start.Z)` and `(Start.X, Start.Y, End.Z)`. The points determine the side lengths. Equal endpoint heights collapse the vertical edges to zero length.

```js
const { CreateSquareEffect } = require("effects");
const { Vector } = require("mathlib");

CreateSquareEffect([1], new Vector(-64, -64, 8), new Vector(64, -64, 136), {
	LifeTime: 1.5,
	Model: "materials/sprites/laserbeam.vmt",
	StartWidth: 2,
});
```

### `CreateBoxEffect(Recipients, MinimumPoint, MaximumPoint, EffectOptions = {})`

Draw the twelve edges of an axis-aligned box with the default `BeamPoints` template. The helper reuses one staging entity for the outline.

```js
const { CreateBoxEffect } = require("effects");
const { Vector } = require("mathlib");

CreateBoxEffect([1], new Vector(-32, -32, 0), new Vector(32, 32, 72), {
	LifeTime: 2,
	Model: "materials/sprites/laserbeam.vmt",
	StartWidth: 2,
});
```

### `CreateBallEffect(Recipients, BallCenter, flBallRadius, unRingCount = 15, bUpperHalf = true, bLowerHalf = true, EffectOptions = {})`

Request 23 rings with the default `BeamRingPoint` template, using twelve height samples per half and a shared equator. The loop ends before the poles.

```js
const { CreateBallEffect } = require("effects");
const { Vector } = require("mathlib");

CreateBallEffect([1], new Vector(0, 0, 72), 96, 12, true, true, {
	LifeTime: 1,
	Model: "materials/sprites/laserbeam.vmt",
	StartWidth: 2,
});
```

`flBallRadius` must be positive and finite. `unRingCount` must be a positive safe integer, and both half flags must be booleans with at least one enabled. The current formula sets `StartRadius` to `2 * flBallRadius * Math.sqrt(1 - (unRingIndex / unRingCount) ** 2)` and `EndRadius` to that value minus `0.1`. Small radii can produce a negative `EndRadius`, and large inputs can overflow. Choose values within the engine field ranges and keep the number of attempted rings practical.

## Errors and lifecycle

### Native names and metadata

- Pass primitive non-empty strings without NUL bytes. Native name lookup uses the full UTF-8 length, folds case, and discards non-alphanumeric characters. An ordinary lookup miss returns `null`. Invalid input, unavailable interfaces, and construction failures can throw.
- Enumeration and named lookup check SDK class and send-table ranges and detect repeated class records. The engine must supply live typed records and terminated names. Enumeration preserves the native order.
- Send-table traversal checks property-array ranges and nested offsets. Traversal and nested array-size calculations have depth limits. Temporary-entity metadata uses own data properties, and normalized `Alias` values are lookup candidates for the stored properties.

### Native playback preparation

- Keep property keys free of NUL bytes. The native sender checks the entire key and rejects NUL before reading the property value. Metadata lookup and property preparation preserve existing JavaScript exceptions when translating native failures.
- Property writes are bounded by sender capacity. The native sender truncates arrays to the sendprop's element count. A zero count leaves the buffer unchanged. Strings are converted to UTF-8 and copied with a terminating NUL. Embedded NUL truncates the string, and a byte limit can split a multibyte character. A later property error leaves earlier preparation writes in the temporary buffer.
- Vector inputs use PascalCase components. Lookup preserves native lowercase component names, skips absent native components, and bounds each resolved float write. Omitted input components default to zero. Exceptions from component getters propagate.
- After reading property values and recipients, `CreateTempEntity()` rechecks the class index, send table, numeric ranges, and sender size before playback. A changed class or table, or a size that no longer fits, throws. The underlying SDK records remain borrowed.

### Plugin lifecycle

- Unregister each plugin-owned hook during unload and check the removal result. The default collection shares templates and their callbacks across users of the module instance.
- Recheck native metadata and resources after server-state changes before reusing a template or staged entity. The native sender can reject a request after JavaScript resolves its fields.

## Related modules

- [`effects/templates`](effects-templates.md) owns template discovery, field resolution, direct sends, and shared hook arrays.
- [The `TemporaryEntity` guide](effects-temp-entity.md) documents typed mutable staging and managed creation through `effects`.
- [`effects/fields`](effects-fields.md) supplies selected-SDK readable field profiles.
- [`effects/hooks`](effects-hooks.md) documents explicit registration and removal of pre-create and post-create hooks.
