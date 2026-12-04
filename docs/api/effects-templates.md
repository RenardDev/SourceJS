# `require("effects/templates")`

> Use the table of contents to review one section at a time.

`effects/templates` combines temporary-entity descriptors with field profiles from `effects/fields`. Each module instance exports a default template collection. Templates resolve fields, hold pre-create and post-create callback lists, and expose direct native creation. Managed `TemporaryEntity` creation invokes the callbacks.

Look up a template by name on an initialized server or supply a descriptor directly. Missing lookups and invalid descriptors throw. The constructor checks that `Name` and `ClassName` are non-empty strings and that `Properties` is an array. Use templates while their server metadata and referenced resources remain valid.

## Table of contents

- [Location and purpose](#location-and-purpose)
- [Import](#import)
- [Exports](#exports)
- [Shared collection](#shared-collection)
- [`TemporaryEntityTemplate`](#temporaryentitytemplate)
- [Examples](#examples)
- [Errors and lifecycle](#errors-and-lifecycle)
- [Related modules](#related-modules)

## Location and purpose

The collection caches templates by server class name. The template combines the descriptor's properties with aliases and typed fields from the active SDK profile. See the [template implementation](../../packages/sourcejs/effects/templates.js), [field loader](../../packages/sourcejs/effects/fields.js), and [native metadata and playback](../../src/sourcejs/modules/ModuleBindings.cpp).

## Import

```js
const {
	TEMP_ENTITY_TEMPLATES,
	TemporaryEntityTemplate,
	TemporaryEntityTemplateCollection,
	GetTemporaryEntityTemplate,
	GetTemporaryEntityTemplates,
} = require("effects/templates");
```

## Exports

| Export | Signature | Result |
| --- | --- | --- |
| `TEMP_ENTITY_TEMPLATES` | Shared collection | Default collection shared by callers of this module instance. |
| [`TemporaryEntityTemplate`](#new-temporaryentitytemplatetemporaryentitynameordescriptor) | `new TemporaryEntityTemplate(TemporaryEntityNameOrDescriptor)` | New template built from a name lookup or supplied descriptor. Construction is independent of collection caching. Descriptor and profile data can be shared by reference. |
| `TemporaryEntityTemplateCollection` | `new TemporaryEntityTemplateCollection()` | New collection with an initially empty map; still uses the same runtime and field-profile module dependencies. |
| [`GetTemporaryEntityTemplate`](#gettemporaryentitytemplatetemporaryentitynameordescriptor) | `GetTemporaryEntityTemplate(TemporaryEntityNameOrDescriptor)` | Resolves a descriptor by name or accepts it directly. The default collection returns the existing template on an exact class-name cache hit and otherwise constructs and caches a template. |
| [`GetTemporaryEntityTemplates`](#gettemporaryentitytemplates) | `GetTemporaryEntityTemplates()` | Enumerates descriptors through the native runtime and replaces them with templates from the default collection. If construction throws partway through, earlier cache entries persist. |

## Shared collection

`TEMP_ENTITY_TEMPLATES` provides the following members.

| Member | Result |
| --- | --- |
| `TemplateCache` | Mutable `Map` keyed by the descriptor's exact `ClassName`; direct mutation can invalidate identity and value assumptions. |
| [`GetTemporaryEntityTemplate(TemporaryEntityNameOrDescriptor)`](#gettemporaryentitytemplatetemporaryentitynameordescriptor) | The exported function delegates to this method on the default collection. |
| `HasTemporaryEntityTemplate(TemporaryEntityNameOrDescriptor)` | Resolves and caches a template, then returns `true`. Returns `false` when name lookup returns exactly `null`. Invalid input, other invalid lookup results, and runtime or construction failures throw. Descriptor input goes directly through `GetTemporaryEntityTemplate()`. |
| [`GetTemporaryEntityTemplates()`](#gettemporaryentitytemplates) | Same result as the exported `GetTemporaryEntityTemplates()`. |
| `[Symbol.iterator]()` | Calls `GetTemporaryEntityTemplates()` and returns the resulting array's iterator. Enumeration populates the cache and can throw. |

Resolving `BeamPoints` by name and later enumerating its `CTEBeamPoints` descriptor reuse the object cached for that class. A separate collection creates its own template. The two templates can still share references to descriptor or profile data.

```js
const { TEMP_ENTITY_TEMPLATES, TemporaryEntityTemplateCollection } = require("effects/templates");

function IsBeamPointsTemporaryEntityTemplate(TemporaryEntityTemplate) {
	return TemporaryEntityTemplate.ClassName === "CTEBeamPoints";
}

if (!TEMP_ENTITY_TEMPLATES.HasTemporaryEntityTemplate("BeamPoints")) {
	throw new Error("The selected SDK does not expose BeamPoints.");
}

const CachedBeamPointsTemplate = TEMP_ENTITY_TEMPLATES.GetTemporaryEntityTemplate("BeamPoints");
const ListedBeamPointsTemplate = [...TEMP_ENTITY_TEMPLATES].find(IsBeamPointsTemporaryEntityTemplate);
if (ListedBeamPointsTemplate !== CachedBeamPointsTemplate) {
	throw new Error("BeamPoints did not preserve canonical template identity.");
}

const SeparateTemplates = new TemporaryEntityTemplateCollection();
const SeparateBeamPointsTemplate = SeparateTemplates.GetTemporaryEntityTemplate(CachedBeamPointsTemplate.TemplateInfo);
if ((SeparateBeamPointsTemplate === CachedBeamPointsTemplate) || (SeparateBeamPointsTemplate.ClassName !== CachedBeamPointsTemplate.ClassName)) {
	throw new Error("The separate collection did not produce a distinct template for the same class.");
}
```

## `TemporaryEntityTemplate`

### Fields

| Field | Meaning |
| --- | --- |
| `TemplateInfo` | Original descriptor reference from native lookup or supplied directly by the caller. |
| `Name` | Name copied from the descriptor at construction, such as `BeamPoints`. |
| `ClassName` | Class-name string copied at construction, such as `CTEBeamPoints`. |
| `ClassIndex` | Descriptor's class index copied at construction. |
| `TableName` | Descriptor's root send-table name at construction. |
| `Size` | Descriptor's sender storage size in bytes at construction. |
| `Properties` | Descriptor's property array, retained by reference. |
| `PreCreateHooks` | Initially empty, live managed pre-create callback array. |
| `PostCreateHooks` | Initially empty, live managed post-create callback array. |
| `Fields` | New field map populated by `BuildTemporaryEntityFields()` during construction. |
| `FieldNames` | Live ordered field-name array that `GetTemporaryEntityFieldNames()` returns by reference. |

These are writable JavaScript properties. Copied values and field mappings reflect construction-time data. Changing the original descriptor or mutating the exposed array or map can make the template inconsistent. Retain the template only while its native resources remain valid.

### Field methods

| Method | Signature | Result |
| --- | --- | --- |
| [`BuildTemporaryEntityFields`](#buildtemporaryentityfields) | `BuildTemporaryEntityFields()` | Adds or replaces mappings from the stored property array, then profile properties, then profile types. Untouched keys stay in the map. Earlier writes persist if a later step throws. Returns `undefined`. |
| [`AddTemporaryEntityFieldName`](#addtemporaryentityfieldnamestrfieldname-fielddescriptor) | `AddTemporaryEntityFieldName(strFieldName, FieldDescriptor)` | Stores a non-null, non-array descriptor object by reference under the lowercase key. Only a new key appends a name. Replacement keeps the first spelling and position. Returns `undefined`. |
| [`FindTemporaryEntityProperty`](#findtemporaryentitypropertystrfieldname) | `FindTemporaryEntityProperty(strFieldName)` | Looks up the mapped path or value-field reference, using the first entry for an array. With no mapping it looks up the input name. Returns the first matching stored property descriptor or `null`. |
| [`ResolveTemporaryEntityField`](#resolvetemporaryentityfieldstrfieldname) | `ResolveTemporaryEntityField(strFieldName)` | Returns a truthy stored mapping by reference. Otherwise returns a fresh descriptor for the first matching property or `null`. |
| [`ResolveTemporaryEntityPropertyName`](#resolvetemporaryentitypropertynamestrfieldname) | `ResolveTemporaryEntityPropertyName(strFieldName)` | Selects the resolved descriptor's path or value-field reference, using the first entry for an array. Returns the input when unresolved. Throws if the resolved name is invalid. |
| [`HasTemporaryEntityField`](#hastemporaryentityfieldstrfieldname) | `HasTemporaryEntityField(strFieldName)` | Returns `true` when resolution yields a descriptor. Playback applies its own checks. |
| [`GetTemporaryEntityFieldNames`](#gettemporaryentityfieldnames) | `GetTemporaryEntityFieldNames()` | Live ordered name array. |

Name lookup requires a non-empty string and lowercases it without trimming. Property fallback compares the raw path, property name, alias, and the final two path segments. It also compares the engine-normalized property name and path segments. When several stored properties match, the first wins. Invalid names or malformed descriptors can throw, including during `HasTemporaryEntityField()`. Building the field map can also fail while loading profiles.

### Hook methods

| Method | Signature | Result |
| --- | --- | --- |
| `RegisterTemporaryEntityPreCreateHook` | `RegisterTemporaryEntityPreCreateHook(HookCallback)` | Appends and returns the supplied function; throws for a non-function or the same function already present in the pre-create array. |
| `UnregisterTemporaryEntityPreCreateHook` | `UnregisterTemporaryEntityPreCreateHook(HookCallback)` | Removes the first matching function reference and returns `true`; throws if absent. |
| `InvokeTemporaryEntityPreCreateHooks` | `InvokeTemporaryEntityPreCreateHooks(TemporaryEntity, Recipients)` | Calls handlers synchronously with the supplied arguments; stops and returns `false` at the first exact-false result, otherwise returns `true`. |
| `RegisterTemporaryEntityPostCreateHook` | `RegisterTemporaryEntityPostCreateHook(HookCallback)` | Appends and returns the supplied function; throws for a non-function or the same function already present in the post-create array. |
| `UnregisterTemporaryEntityPostCreateHook` | `UnregisterTemporaryEntityPostCreateHook(HookCallback)` | Removes the first matching function reference and returns `true`; throws if absent. |
| `InvokeTemporaryEntityPostCreateHooks` | `InvokeTemporaryEntityPostCreateHooks(TemporaryEntity, Recipients)` | Calls handlers synchronously in array order, ignores their return values, and returns `undefined` on normal completion. |

Both invocation methods traverse live arrays and forward the original arguments. Registration changes during dispatch can affect which callbacks run. A thrown exception stops traversal and propagates. The methods ignore returned promises. Calling either invocation method directly runs only the callbacks. The same function can be registered once per phase. Retain the function reference for removal.

### Native creation

| Method | Signature | Result |
| --- | --- | --- |
| [`CreateTemporaryEntity`](#createtemporaryentitypropertyvalues-recipients-fleffectdelay-breliabledelivery) | `CreateTemporaryEntity(PropertyValues = {}, Recipients = undefined, flEffectDelay = 0, bReliableDelivery = false)` | Returns `CreateTempEntity(this.Name, PropertyValues, Recipients, flEffectDelay, bReliableDelivery)` from the native runtime; exceptions propagate. |

`TemporaryEntityTemplate.CreateTemporaryEntity()` forwards the supplied property paths, values, and recipients to the native API. Defaults apply to omitted or `undefined` arguments. The native sender checks the resulting request.

Use `TemporaryEntity.CreateTemporaryEntity()` or `effects.CreateTemporaryEntity()` for profile alias resolution, typed field conversion, and managed hooks. The direct template call returns `true` after the engine playback call returns. Clients determine whether the effect is visible.

## Examples

### `new TemporaryEntityTemplate(TemporaryEntityNameOrDescriptor)`

Build a separate field resolver on a server that exposes `BeamPoints` and has its field profile installed.

```js
const { TemporaryEntityTemplate } = require("effects/templates");

const BeamTemporaryEntityTemplate = new TemporaryEntityTemplate("BeamPoints");
console.log({
	TemporaryEntityClassIndex: BeamTemporaryEntityTemplate.ClassIndex,
	TemporaryEntityClassName: BeamTemporaryEntityTemplate.ClassName,
	TemporaryEntityName: BeamTemporaryEntityTemplate.Name,
	TemporaryEntityPropertyCount: BeamTemporaryEntityTemplate.Properties.length,
	TemporaryEntitySizeBytes: BeamTemporaryEntityTemplate.Size,
	TemporaryEntityTableName: BeamTemporaryEntityTemplate.TableName,
});
```

For descriptor input, supply entries in `Properties` that support field-map construction. The template retains the descriptor and property array by reference and can share cached profile data.

### `GetTemporaryEntityTemplate(TemporaryEntityNameOrDescriptor)`

Resolve the same class twice and check that both lookups return the object from the default collection.

```js
const { GetTemporaryEntityTemplate } = require("effects/templates");

const FirstBeamPointsTemplate = GetTemporaryEntityTemplate("BeamPoints");
const SecondBeamPointsTemplate = GetTemporaryEntityTemplate("BeamPoints");
if (FirstBeamPointsTemplate !== SecondBeamPointsTemplate) {
	throw new Error("BeamPoints template cache identity changed.");
}
```

Each name lookup calls the native runtime before consulting the cache and can fail even with a cached template. When the returned descriptor matches a cached class, the template keeps the metadata, fields, and hooks already stored for that class.

### `GetTemporaryEntityTemplates()`

Find templates with a non-empty field type label other than `property`. The example reports configured mappings, including unrecognized labels that meet that condition.

```js
const { GetTemporaryEntityTemplates } = require("effects/templates");

function HasTypedTemporaryEntityProfileField(TemporaryEntityTemplate) {
	function IsTypedTemporaryEntityField(strFieldName) {
		const strValueType = TemporaryEntityTemplate.ResolveTemporaryEntityField(strFieldName)?.ValueType;

		return (typeof strValueType === "string") && (strValueType.length > 0) && (strValueType !== "property");
	}

	return TemporaryEntityTemplate.GetTemporaryEntityFieldNames().some(IsTypedTemporaryEntityField);
}

function GetTemporaryEntityTemplateSummary(TemporaryEntityTemplate) {
	return { ClassName: TemporaryEntityTemplate.ClassName, Name: TemporaryEntityTemplate.Name, TableName: TemporaryEntityTemplate.TableName };
}

const vecTypedTemporaryEntityTemplateSummaries = GetTemporaryEntityTemplates().filter(HasTypedTemporaryEntityProfileField).map(GetTemporaryEntityTemplateSummary);
console.log(vecTypedTemporaryEntityTemplateSummaries);
```

Enumeration uses the current native descriptor list. The default collection can reuse a previously cached template for any class in that list. A resolver exception stops enumeration and preserves earlier cache entries.

### `AddTemporaryEntityFieldName(strFieldName, FieldDescriptor)`

Add an alias to a separate template so it is available only through that template's field map.

```js
const { TemporaryEntityTemplate } = require("effects/templates");

const BeamTemporaryEntityTemplate = new TemporaryEntityTemplate("BeamPoints");
const LifetimeFieldDescriptor = BeamTemporaryEntityTemplate.ResolveTemporaryEntityField("LifeTime");
if (!LifetimeFieldDescriptor) {
	throw new Error("BeamPoints has no LifeTime mapping.");
}

BeamTemporaryEntityTemplate.AddTemporaryEntityFieldName("DurationSeconds", LifetimeFieldDescriptor);

if (BeamTemporaryEntityTemplate.ResolveTemporaryEntityField("DurationSeconds") !== LifetimeFieldDescriptor) {
	throw new Error("The extension field alias did not retain its descriptor.");
}
```

The alias stores the original descriptor by reference. Choose an unused key. A case-insensitive collision replaces the mapping and keeps the first recorded spelling and position. A later rebuild can replace the alias if an input supplies the same normalized key.

### `BuildTemporaryEntityFields()`

Check that rebuilding from the same property and profile inputs preserves the number of field names. The check compares the count before and after the rebuild.

```js
const { TemporaryEntityTemplate } = require("effects/templates");

const BeamTemporaryEntityTemplate = new TemporaryEntityTemplate("BeamPoints");
const unBeamTemporaryEntityFieldCount = BeamTemporaryEntityTemplate.GetTemporaryEntityFieldNames().length;
BeamTemporaryEntityTemplate.BuildTemporaryEntityFields();

if (BeamTemporaryEntityTemplate.GetTemporaryEntityFieldNames().length !== unBeamTemporaryEntityFieldCount) {
	throw new Error("Rebuilding BeamPoints changed the field-name count.");
}
```

`BuildTemporaryEntityFields()` uses the stored property array and the current profile lookup. Removed input mappings can remain in the map. A rebuild can replace descriptors even when the count stays the same.

### `FindTemporaryEntityProperty(strFieldName)`

Inspect the stored sendprop descriptor for `LifeTime` on a server with the expected BeamPoints layout.

```js
const { GetTemporaryEntityTemplate } = require("effects/templates");

const BeamTemporaryEntityTemplate = GetTemporaryEntityTemplate("BeamPoints");
const LifetimeProperty = BeamTemporaryEntityTemplate.FindTemporaryEntityProperty("LifeTime");
if (!LifetimeProperty || (LifetimeProperty.Path !== "m_fLife")) {
	throw new Error("BeamPoints LifeTime did not resolve to m_fLife.");
}

console.log({ OffsetBytes: LifetimeProperty.Offset, PropertyPath: LifetimeProperty.Path, PropertyType: LifetimeProperty.Type });
```

The result is a reference to the template's stored descriptor. Construct a new template by name to query the current native metadata.

### `ResolveTemporaryEntityField(strFieldName)`

Check the `Color` and `Model` mappings and the `StartPoint` path in the BeamPoints profile.

```js
const { GetTemporaryEntityTemplate } = require("effects/templates");

const BeamTemporaryEntityTemplate = GetTemporaryEntityTemplate("BeamPoints");
const ColorField = BeamTemporaryEntityTemplate.ResolveTemporaryEntityField("Color");
if ((ColorField?.ValueType !== "color") || !Array.isArray(ColorField.ValueFields)) {
	throw new Error("BeamPoints Color descriptor is invalid.");
}

const ModelField = BeamTemporaryEntityTemplate.ResolveTemporaryEntityField("Model");
if ((ModelField?.ValueType !== "model") || (ModelField.ValueFields !== "ModelIndex")) {
	throw new TypeError("BeamPoints Model profile is not a single Model field.");
}

const StartPointField = BeamTemporaryEntityTemplate.ResolveTemporaryEntityField("StartPoint");
if (StartPointField?.Path !== "m_vecStartPoint") {
	throw new Error("BeamPoints StartPoint descriptor is invalid.");
}
```

The example checks shapes in the stored field map. Use the live engine to confirm that the referenced native fields accept the converted values. Returned mappings can share data with the template and profile cache.

### `ResolveTemporaryEntityPropertyName(strFieldName)`

Resolve a direct alias to its sendprop path and a multi-field alias to its first component name.

```js
const { GetTemporaryEntityTemplate } = require("effects/templates");

const BeamTemporaryEntityTemplate = GetTemporaryEntityTemplate("BeamPoints");
if (BeamTemporaryEntityTemplate.ResolveTemporaryEntityPropertyName("LifeTime") !== "m_fLife") {
	throw new Error("LifeTime did not resolve to its native path.");
}

if (BeamTemporaryEntityTemplate.ResolveTemporaryEntityPropertyName("Color") !== "Red") {
	throw new Error("A multi-field descriptor must resolve to its first component name.");
}
```

For `Color` the method returns `Red`, which is still a profile alias. Use field resolution again when you need the native path behind that component. Because an unresolved name is returned unchanged, use `HasTemporaryEntityField()` when checking for a mapping.

### `HasTemporaryEntityField(strFieldName)`

Check the required template mappings before staging an effect.

```js
const { GetTemporaryEntityTemplate } = require("effects/templates");

const BeamTemporaryEntityTemplate = GetTemporaryEntityTemplate("BeamPoints");
for (const strFieldName of ["Color", "EndPoint", "Model", "StartPoint"]) {
	if (!BeamTemporaryEntityTemplate.HasTemporaryEntityField(strFieldName)) {
		throw new Error(`BeamPoints is missing a required field Field="${strFieldName}"`);
	}
}
```

### `GetTemporaryEntityFieldNames()`

List field names that start with an uppercase ASCII letter and contain only ASCII letters and digits.

```js
const { GetTemporaryEntityTemplate } = require("effects/templates");

function IsUppercaseLeadingASCIIFieldName(strFieldName) {
	return /^[A-Z][A-Za-z0-9]*$/.test(strFieldName);
}

const BeamTemporaryEntityTemplate = GetTemporaryEntityTemplate("BeamPoints");
const vecUppercaseLeadingFieldNames = BeamTemporaryEntityTemplate.GetTemporaryEntityFieldNames().filter(IsUppercaseLeadingASCIIFieldName);
console.log(`BeamPoints uppercase-leading fields:\n${vecUppercaseLeadingFieldNames.join("\n")}`);
```

The getter returns the live name array. Treat it as read-only so it stays synchronized with `Fields`. `filter()` returns a separate array. Copy the names before sorting or otherwise editing them.

### Pre-create hook methods

Install, invoke, and remove a callback on a separate template. The example invokes the callback directly with a test object and uses only that template's hook list.

```js
const { TemporaryEntityTemplate } = require("effects/templates");

const flMaximumBeamLifetimeSeconds = 2;

function IsBeamLifetimeAllowed(TemporaryEntity) {
	return TemporaryEntity.GetTemporaryEntityPropertyFloat("LifeTime") <= flMaximumBeamLifetimeSeconds;
}

const BeamTemporaryEntityTemplate = new TemporaryEntityTemplate("BeamPoints");
BeamTemporaryEntityTemplate.RegisterTemporaryEntityPreCreateHook(IsBeamLifetimeAllowed);

try {
	const bBeamCreationAllowed = BeamTemporaryEntityTemplate.InvokeTemporaryEntityPreCreateHooks({
		GetTemporaryEntityPropertyFloat() {
			return 1.5;
		},
	}, undefined);
	if (!bBeamCreationAllowed) {
		throw new Error("The valid beam was unexpectedly cancelled.");
	}
} finally {
	if (!BeamTemporaryEntityTemplate.UnregisterTemporaryEntityPreCreateHook(IsBeamLifetimeAllowed)) {
		throw new Error("The BeamPoints pre-create callback could not be removed.");
	}
}
```

Template and profile lookup must succeed before registration. The `finally` block attempts cleanup after dispatch, including when a callback throws. A cleanup exception can replace the earlier exception.

### Post-create hook methods

Invoke a post-create callback with a test object and remove it using the same function reference.

```js
const { TemporaryEntityTemplate } = require("effects/templates");

let strObservedTemporaryEntityName = null;

function RecordTemporaryEntityName(TemporaryEntity) {
	strObservedTemporaryEntityName = TemporaryEntity.Name;
}

const BeamTemporaryEntityTemplate = new TemporaryEntityTemplate("BeamPoints");
BeamTemporaryEntityTemplate.RegisterTemporaryEntityPostCreateHook(RecordTemporaryEntityName);

try {
	BeamTemporaryEntityTemplate.InvokeTemporaryEntityPostCreateHooks({ Name: "BeamPoints" }, undefined);

	if (strObservedTemporaryEntityName !== "BeamPoints") {
		throw new Error("The BeamPoints post-create callback did not run.");
	}
} finally {
	if (!BeamTemporaryEntityTemplate.UnregisterTemporaryEntityPostCreateHook(RecordTemporaryEntityName)) {
		throw new Error("The BeamPoints post-create callback could not be removed.");
	}
}
```

### `CreateTemporaryEntity(PropertyValues, Recipients, flEffectDelay, bReliableDelivery)`

Request playback with native `BeamPoints` sendprop names and values. Run the example on an initialized server with a compatible property layout and an available model asset. It uses the native sender's default recipient collection and requests a reliable recipient filter.

```js
const { PrecacheModel } = require("effects");
const { GetTemporaryEntityTemplate } = require("effects/templates");

const BeamTemporaryEntityTemplate = GetTemporaryEntityTemplate("BeamPoints");
const strBeamModelPath = "materials/sprites/laserbeam.vmt";
const nBeamModelIndex = PrecacheModel(strBeamModelPath, true);
if (!Number.isSafeInteger(nBeamModelIndex) || (nBeamModelIndex <= 0)) {
	throw new Error(`Could not precache beam model Path="${strBeamModelPath}"`);
}

const bBeamCreationResult = BeamTemporaryEntityTemplate.CreateTemporaryEntity({
	a: 255,
	b: 255,
	g: 180,
	m_fEndWidth: 2,
	m_fLife: 0.4,
	m_fWidth: 2,
	m_nModelIndex: nBeamModelIndex,
	m_vecEndPoint: [256, 0, 64],
	m_vecStartPoint: [0, 0, 64],
	r: 80,
}, undefined, 0, true);
if (!bBeamCreationResult) {
	throw new Error("The native BeamPoints sender returned an unexpected false result.");
}
```

The coordinate arrays use the native vector input format. The sender validates the native properties and throws if they are invalid. An exception leaves any earlier model precache in effect.

## Errors and lifecycle

- Use these synchronous APIs on the game thread after server initialization.
- Look up templates by temporary-entity name, such as `BeamPoints`. Use `CTEBeamPoints` when an API asks for the server class name.
- Unregister your plugin's callbacks during unload. The default collection and its callbacks are shared by callers of the module instance. Field rebuilds and cache hits keep the existing callback lists.
- Treat `FieldNames`, `Properties`, and the hook arrays as shared live containers. Use the field and hook methods for changes to keep each template consistent.

## Related modules

- [`effects`](effects.md) exposes temporary-entity discovery, precaching, and managed root helpers.
- [TemporaryEntity guide](effects-temp-entity.md) documents typed mutable staging and managed creation exported through `effects`.
- [`effects/fields`](effects-fields.md) owns the packaged readable field profiles.
- [`effects/hooks`](effects-hooks.md) wraps template callback registration in handles with explicit removal methods.
