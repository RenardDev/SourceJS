# `require("effects")`

> Use the table of contents to review one section at a time.

`effects` provides `TemporaryEntity` for staging the values of an effect. It resolves profile aliases to sendprop paths and converts typed values. When you request creation, it runs managed hooks around native playback through the selected SDK.

Each native request validates the sender size, allocates fresh zeroed storage, applies the staged properties, validates recipients and options, and calls `IVEngineServer::PlaybackTempEntity`. The native call returns `true` to JavaScript after the engine's void playback method returns. Client delivery and visibility depend on the recipients. Post-create callbacks run after this point and their exceptions can propagate to the caller.

## Table of contents

- [Location and purpose](#location-and-purpose)
- [Import](#import)
- [Exports](#exports)
- [`TemporaryEntity`](#temporaryentity)
- [Examples](#examples)
- [Errors and lifecycle](#errors-and-lifecycle)
- [Related modules](#related-modules)

## Location and purpose

`TemporaryEntity` owns JavaScript staging state and delegates to a shared template for field resolution and playback. See the [staging implementation](../../packages/sourcejs/effects/index.js), [template implementation](../../packages/sourcejs/effects/templates.js), and [native sender](../../src/sourcejs/modules/ModuleBindings.cpp).

## Import

```js
const { TemporaryEntity, CreateTemporaryEntity } = require("effects");
```

## Exports

| Export | Signature | Result |
| --- | --- | --- |
| [`TemporaryEntity`](#temporaryentity) | `new TemporaryEntity(strTemporaryEntityName, TemporaryEntityValues = {})` | Resolves a template and stages supplied own enumerable string-keyed properties through setters. Template lookup and value conversion can throw. |
| `CreateTemporaryEntity` | `CreateTemporaryEntity(strTemporaryEntityName, PropertyValues = {}, Recipients?, flEffectDelay = 0, bReliableDelivery = false)` | Constructs a new staging object and delegates to its managed creation method. Returns `false` on pre-hook cancellation or a falsy template result, `true` after post-hooks complete; failures can throw, including after playback. |

## `TemporaryEntity`

### Fields

| Field | Meaning |
| --- | --- |
| `Template` | Shared template resolved during construction, subsequently used for field resolution, hooks and creation. |
| `Name` | Temporary-entity name copied from the resolved template during construction. |
| `ClassName` | Server class name copied from the resolved template during construction. |
| `Values` | Mutable staging object initialized during construction. Creation passes its then-current contents to the template after pre-hooks; cancellation or failure can prevent playback. |

These are writable JavaScript properties. Playback and field resolution use `Template`. Use the constructor to select a different template and the setters to update `Values` with descriptor validation.

### General methods

| Method | Signature | Result |
| --- | --- | --- |
| [`HasTemporaryEntityProperty`](#hastemporaryentitypropertystrpropertyname) | `HasTemporaryEntityProperty(strPropertyName)` | Returns `true` if the template recognizes the name or `Values` has that exact own key. A recognized field can be unset. |
| `GetTemporaryEntityProperty` | `GetTemporaryEntityProperty(strPropertyName)` | Reads through the resolved descriptor. For unresolved names, looks up the key in `Values`, including inherited properties, and returns `undefined` if absent. |
| [`SetTemporaryEntityProperty`](#settemporaryentitypropertystrpropertyname-propertyvalue-and-gettemporaryentitypropertystrpropertyname) | `SetTemporaryEntityProperty(strPropertyName, PropertyValue)` | Stages a converted value for recognized fields or directly assigns an unresolved name. Returns this object. Resolution and conversion can throw. |
| `CreateTemporaryEntity` | `CreateTemporaryEntity(Recipients?, flEffectDelay = 0, TemporaryEntityValues?, bReliableDelivery = false)` | Applies supplied updates before pre-create hooks. Returns `false` on cancellation or a falsy template result and `true` after post-create hooks finish. Exceptions propagate. Staged updates persist on cancellation or failure. |

### Typed accessors

| Getter | Setter | Conversion |
| --- | --- | --- |
| `GetTemporaryEntityPropertyBoolean(strPropertyName)` | `SetTemporaryEntityPropertyBoolean(strPropertyName, PropertyValue)` | Applies `Boolean` on read/write; nonempty strings such as `"false"` are truthy. |
| `GetTemporaryEntityPropertyFloat(strPropertyName)` | `SetTemporaryEntityPropertyFloat(strPropertyName, PropertyValue)` | Getter applies `Number` after replacing nullish values with `0`; setter applies `Number` directly. Neither wrapper checks finiteness or native float range. |
| `GetTemporaryEntityPropertyInteger(strPropertyName)` | `SetTemporaryEntityPropertyInteger(strPropertyName, PropertyValue)` | Applies `Number.parseInt(..., 10)`; getter replaces nullish values with `0` first. Accepts numeric prefixes, can yield `NaN`, and does not enforce a native integer range. |
| `GetTemporaryEntityPropertyString(strPropertyName)` | `SetTemporaryEntityPropertyString(strPropertyName, PropertyValue)` | Getter maps nullish values to `""`, otherwise uses `String`; setter always uses `String`, including for `null` and `undefined`. |
| `GetTemporaryEntityPropertyVector(strPropertyName)` | `SetTemporaryEntityPropertyVector(strPropertyName, PropertyValue)` | Delegates unchanged to general read/write; vector conversion depends on the resolved descriptor, not the accessor name. |
| `GetTemporaryEntityPropertyArray(strPropertyName)` | `SetTemporaryEntityPropertyArray(strPropertyName, PropertyValue)` | Getter requires an actual array and returns that array without copying. Setter requires a truthy iterable, passes arrays unchanged, otherwise uses `Array.from`, then delegates to general write. |

Coercions can throw or run user-defined conversion or iteration code. Each typed setter delegates to the general descriptor-driven write after its preliminary coercion and returns the instance. Use `SetTemporaryEntityProperty()` to pass the original value to that descriptor. Native playback applies its own checks.

Profile `ValueType` discriminators use compact lowercase codes `"color"`, `"decal"`, `"entity"`, `"model"`, `"player"`, `"qangle"`, and `"vector"`. Ordinary property descriptors whose sendprop type contains `vector` also use vector conversion. Entity and player reads resolve stored indices through their factories.

String model and decal inputs are precached and the setters stage the resulting indices. A model index returned by `PrecacheModel()` must be positive. `PrecacheDecal()` can return zero. Reads resolve the stored index through `modelprecache` or `decalprecache` and construct a `ModelPrecacheResource` or `DecalPrecacheResource`. Call `Unload()` when you no longer need the returned wrapper.

## Examples

### Constructing `TemporaryEntity`

Build a `BeamPoints` staging object with the current SDK's profiles. Run the example on an initialized server with the model available because staging its path precaches the model. Reuse the object while its template and referenced resources remain valid.

```js
const { TemporaryEntity } = require("effects");
const { Color } = require("colors");

const BeamTemporaryEntity = new TemporaryEntity("BeamPoints", {
	Color: new Color(50, 190, 255, 255),
	EndWidth: 3,
	LifeTime: 1,
	Model: "materials/sprites/laserbeam.vmt",
	StartWidth: 3,
});
console.log({ TemporaryEntityClassName: BeamTemporaryEntity.ClassName, TemporaryEntityName: BeamTemporaryEntity.Name, StagedPropertyNames: Object.keys(BeamTemporaryEntity.Values) });
```

Construction requires a non-empty string name and a non-null, non-array values object. Template lookup, profile loading, enumeration and getters, and descriptor conversion can throw. Unresolved names are staged directly for later validation by the native sender.

### `HasTemporaryEntityProperty(strPropertyName)`

Check whether a fresh staging object's template recognizes both endpoint aliases before assigning them.

```js
const { TemporaryEntity } = require("effects");

const BeamTemporaryEntity = new TemporaryEntity("BeamPoints");
if (!BeamTemporaryEntity.HasTemporaryEntityProperty("StartPoint") || !BeamTemporaryEntity.HasTemporaryEntityProperty("EndPoint")) {
	throw new Error("The BeamPoints template does not recognize both endpoint aliases.");
}
```

Calling `SetTemporaryEntityProperty()` with an unresolved name can add an own key that also makes `HasTemporaryEntityProperty()` return `true`. If that key reaches the native sender and no sendprop matches it, the sender throws before playback.

### `SetTemporaryEntityProperty(strPropertyName, PropertyValue)` and `GetTemporaryEntityProperty(strPropertyName)`

Write through profile aliases and read the staged values as vector and color objects. The example uses the running SDK's BeamPoints descriptors.

```js
const { TemporaryEntity } = require("effects");
const { Color } = require("colors");
const { Vector } = require("mathlib");

const BeamTemporaryEntity = new TemporaryEntity("BeamPoints");
BeamTemporaryEntity.SetTemporaryEntityProperty("StartPoint", new Vector(0, 0, 64));
BeamTemporaryEntity.SetTemporaryEntityProperty("EndPoint", new Vector(256, 0, 64));
BeamTemporaryEntity.SetTemporaryEntityProperty("Color", new Color(255, 80, 40, 255));

const BeamStartPoint = BeamTemporaryEntity.GetTemporaryEntityProperty("StartPoint");
const BeamColor = BeamTemporaryEntity.GetTemporaryEntityProperty("Color");
console.log({ BeamColorChannels: BeamColor.ConvertColorToArray(), BeamStartPointCoordinates: BeamStartPoint.ConvertMathStructureToArray() });
```

`SetTemporaryEntityProperty()` returns the same instance for chaining. If a later setter fails, earlier staged updates remain. For an own-key check on this staging object, use `Object.hasOwn(BeamTemporaryEntity.Values, strPropertyName)` with the key you need.

### Boolean, float, and integer accessors

Observe how the BeamPoints accessors coerce boolean, float, and integer values. This example stops at staging. Use the actual flag mask when preparing an effect for playback.

```js
const { TemporaryEntity } = require("effects");

const BeamTemporaryEntity = new TemporaryEntity("BeamPoints");
BeamTemporaryEntity.SetTemporaryEntityPropertyBoolean("Flags", true);
BeamTemporaryEntity.SetTemporaryEntityPropertyFloat("LifeTime", "1.25");
BeamTemporaryEntity.SetTemporaryEntityPropertyInteger("StartFrame", "4");

console.log({ BeamFlagsTruthy: BeamTemporaryEntity.GetTemporaryEntityPropertyBoolean("Flags"), BeamLifetime: BeamTemporaryEntity.GetTemporaryEntityPropertyFloat("LifeTime"), BeamStartFrame: BeamTemporaryEntity.GetTemporaryEntityPropertyInteger("StartFrame") });
```

Before requesting playback, validate the input and converted value against the target sendprop's type, range, and flag semantics. The integer accessor accepts numeric prefixes and can produce `NaN`.

### String accessors

Use this helper on an existing `TemporaryEntity` to stage a value for a direct string sendprop. It checks the descriptor type and returns the staged string. Check string capacity and encoding for the target property before requesting playback.

```js
function SetTemporaryEntityStringProperty(TemporaryEntity, strPropertyName, PropertyValue) {
	const FieldDescriptor = TemporaryEntity.Template.ResolveTemporaryEntityField(strPropertyName);
	if (FieldDescriptor?.ValueType !== "property") {
		throw new TypeError(`Temporary entity requires a direct string sendprop Field="${strPropertyName}"`);
	}

	const PropertyDescriptor = TemporaryEntity.Template.FindTemporaryEntityProperty(strPropertyName);
	if (!PropertyDescriptor || (PropertyDescriptor.Type !== "string")) {
		throw new TypeError(`Temporary entity sendprop requires type string Field="${strPropertyName}"`);
	}

	TemporaryEntity.SetTemporaryEntityPropertyString(strPropertyName, PropertyValue);

	return TemporaryEntity.GetTemporaryEntityPropertyString(strPropertyName);
}
```

`GetTemporaryEntityPropertyString()` returns an empty string for `null` or `undefined`; `SetTemporaryEntityPropertyString()` uses JavaScript string conversion.

### Vector accessors

Stage endpoint coordinates and read them back as `Vector` objects. For `StartPoint` and `EndPoint`, the BeamPoints profile aliases resolve to native vector sendprops.

```js
const { TemporaryEntity } = require("effects");
const { Vector } = require("mathlib");

const BeamTemporaryEntity = new TemporaryEntity("BeamPoints");
BeamTemporaryEntity.SetTemporaryEntityPropertyVector("StartPoint", new Vector(16, 32, 64));
BeamTemporaryEntity.SetTemporaryEntityPropertyVector("EndPoint", { X: 256, Y: 32, Z: 64 });

const BeamStartPoint = BeamTemporaryEntity.GetTemporaryEntityPropertyVector("StartPoint");
const BeamEndPoint = BeamTemporaryEntity.GetTemporaryEntityPropertyVector("EndPoint");
console.log(`${BeamStartPoint.X},${BeamStartPoint.Y},${BeamStartPoint.Z} -> ${BeamEndPoint.X},${BeamEndPoint.Y},${BeamEndPoint.Z}`);
```

For these descriptors, setters stage coordinate arrays and reads construct vectors from those arrays. Call `SetTemporaryEntityPropertyVector()` again to stage new coordinates. For unresolved names, reads return the stored value directly.

### Array accessors

Use this helper to stage an iterable for a direct array sendprop. Check capacity and element types against that sendprop before requesting playback.

```js
function SetTemporaryEntityArrayProperty(TemporaryEntity, strPropertyName, PropertyValue) {
	const FieldDescriptor = TemporaryEntity.Template.ResolveTemporaryEntityField(strPropertyName);
	if (FieldDescriptor?.ValueType !== "property") {
		throw new TypeError(`Temporary entity requires a direct array sendprop Field="${strPropertyName}"`);
	}

	const PropertyDescriptor = TemporaryEntity.Template.FindTemporaryEntityProperty(strPropertyName);
	if (!PropertyDescriptor || (PropertyDescriptor.Type !== "array")) {
		throw new TypeError(`Temporary entity sendprop requires type array Field="${strPropertyName}"`);
	}

	TemporaryEntity.SetTemporaryEntityPropertyArray(strPropertyName, PropertyValue);

	return TemporaryEntity.GetTemporaryEntityPropertyArray(strPropertyName);
}
```

The setter requires a truthy iterable, so an empty string throws. It passes arrays directly to the general setter and materializes other iterables with `Array.from`. Iteration and descriptor conversion can throw. The getter returns the same array by reference. A getter error after setting leaves the staged write in place.

### `CreateTemporaryEntity(Recipients?, flEffectDelay = 0, TemporaryEntityValues?, bReliableDelivery = false)`

Keep a staging object and update endpoint values for one creation request. Run the example on an initialized server with the BeamPoints profile, the model, and a connected recipient at index `1`. The final `true` argument requests a reliable native recipient filter.

```js
const { TemporaryEntity } = require("effects");
const { Vector } = require("mathlib");

const BeamTemporaryEntity = new TemporaryEntity("BeamPoints", { LifeTime: 0.75, Model: "materials/sprites/laserbeam.vmt", StartWidth: 2 });
const bBeamTemporaryEntityCreated = BeamTemporaryEntity.CreateTemporaryEntity(
	[1], 0,
	{
		EndPoint: new Vector(192, 0, 72),
		StartPoint: new Vector(0, 0, 72),
	},
	true);
if (!bBeamTemporaryEntityCreated) {
	throw new Error("BeamPoints creation was cancelled or failed to dispatch.");
}
```

The method accepts `undefined` or a non-null, non-array object for `TemporaryEntityValues`. It applies the object's own enumerable string-keyed properties through setters before calling pre-create hooks. Successful earlier writes persist after a later setter error or cancellation.

Omitted, `undefined`, or `null` recipients use the runtime's player collection. The native sender coerces an explicit non-nullish delay to a number and requires it to be finite and within float range. It requires a boolean for non-nullish reliability.

### `CreateTemporaryEntity(strTemporaryEntityName, PropertyValues = {}, Recipients?, flEffectDelay = 0, bReliableDelivery = false)`

Use the convenience function to stage and request an effect in one call. Run the example on an initialized server with the BeamPoints profile, the model, and a connected recipient at index `1`. Pass the name and initial values before recipients. The example uses the default delay and reliability.

```js
const { CreateTemporaryEntity } = require("effects");
const { Vector } = require("mathlib");

const bBeamTemporaryEntityCreated = CreateTemporaryEntity(
	"BeamPoints",
	{
		EndPoint: new Vector(0, 192, 72),
		LifeTime: 0.5,
		Model: "materials/sprites/laserbeam.vmt",
		StartPoint: new Vector(0, 0, 72),
		StartWidth: 2,
	},
	[1]);
if (!bBeamTemporaryEntityCreated) {
	throw new Error("BeamPoints creation was cancelled or failed to dispatch.");
}
```

The helper constructs a new `TemporaryEntity` and delegates to its creation method. Hooks receive that staging object and can retain it.

## Errors and lifecycle

- Use these APIs on the game thread after server initialization. Setters and hooks run synchronously. Callback promises are ignored.
- Construct the staging object with a temporary-entity name such as `BeamPoints`. The field loader uses server class names such as `CTEBeamPoints`.
- Stage recognized profile aliases or native sendprop paths. Check the target descriptor and converted value before playback.
- Pass valid explicit recipients when targeting specific players. Pre-create hooks receive the original argument before native recipient validation.
- Call `TemporaryEntity.CreateTemporaryEntity()` or the root helper to invoke managed hooks. Direct `TemporaryEntityTemplate.CreateTemporaryEntity()` calls bypass them.
- Recheck template and resource validity after an engine lifecycle change before reusing a retained staging object.

## Related modules

- [`effects`](effects.md) documents the complete root export surface and geometry helpers.
- [`effects/fields`](effects-fields.md) loads the selected SDK field profiles used by `TemporaryEntity`.
- [`effects/hooks`](effects-hooks.md) documents managed pre/post create callbacks.
- [`effects/templates`](effects-templates.md) resolves fields and performs direct native template creation.
