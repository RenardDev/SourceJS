# `require("keyvalues")`

> AI navigation: the contents link to SDK behavior, handle ownership, typed values, and runnable workflows.

`keyvalues` wraps the selected Source SDK branch's native `KeyValues` implementation. Its handles are scoped to the current plugin context. Use the module for Valve configuration trees, event schemas, and other engine APIs that accept `KeyValues*`.

## Contents

- [Import](#import)
- [SDK behavior](#sdk-behavior)
- [Exports](#exports)
- [Types](#types)
- [Ownership](#ownership)
- [KeyValues](#keyvalues)
- [KeyValuesIterator](#keyvaluesiterator)
- [Workflows](#workflows)
- [Related modules](#related-modules)

## Import

`require("keyvalues")` loads CommonJS exports from the JavaScript wrapper. [Package entry point](../../packages/sourcejs/keyvalues.js)

```js
const {
	KeyValuesType,
	KeyValues,
	KeyValuesIterator,
	CreateKeyValues,
} = require("keyvalues");
const { LogInfo } = require("loggers");

const ReportKeyValuesExports = () => {
	if (!Object.isFrozen(KeyValuesType)) {
		throw new Error("KeyValuesType must be immutable.");
	}

	LogInfo(`KeyValues types available: ${Object.keys(KeyValuesType).join(", ")}`);
	LogInfo(`Constructors available: ${typeof KeyValues}, ${typeof KeyValuesIterator}; factory available: ${typeof CreateKeyValues}.`);
};

ReportKeyValuesExports();
```

## SDK behavior

The `KeyValues` class from the selected HL2SDK branch handles parsing, serialization, symbol lookup, and typed storage. File and escape-sequence behavior can differ between branches such as SDK2013 and L4D2.

The wrapper installs each direct boolean method independently. `GetKeyValuesBoolean` requires the native `GetBool` method. `SetKeyValuesBoolean` requires `SetBool`. Check the method you intend to call when a plugin targets several branches.

Generic boolean writes, including booleans in constructor or object inputs, also require native `SetBool`. Use an explicit integer `0` or `1` for schemas that represent flags as integers on branches without direct boolean setters.

Calls run synchronously in the plugin's game-thread context. File loads and saves use the Source filesystem and can block the game thread.

Key names and file text follow the supplied Valve, engine, or application schema. Preserve external names and use PascalCase for project-owned schema keys.

## Exports

| Export | Kind | Purpose |
| --- | --- | --- |
| [`KeyValuesType`](#keyvaluestype) | Frozen namespace | Selected-SDK `KeyValues::types_t` values. |
| [`KeyValues`](#keyvalues) | Class | Creates owning roots and wraps borrowed native keys. |
| [`KeyValuesIterator`](#keyvaluesiterator) | Class | Live name iterator over direct children. |
| `CreateKeyValues(strKeyValuesName, KeyValuesObject = {})` | Function | Creates an owning root and fills it from a plain object. |

## Types

### `KeyValuesType`

| Member | Stored value |
| --- | --- |
| `None` | A section node, which can contain subkeys. |
| `String` | A narrow string. |
| `Int` | A signed 32-bit integer. Booleans also use this storage type. |
| `Float` | A single-precision number. |
| `Address` | A native address represented by a non-negative JavaScript `bigint`. |
| `WideString` | An SDK wide-string value. The generic reader returns its string form. |
| `Color` | Four byte components. |
| `UInt64` | An unsigned 64-bit value returned as `bigint`. |
| `CompiledIntByte` | Optional compiled-KeyValues byte integer. |
| `CompiledInt0` | Optional compiled-KeyValues constant zero. |
| `CompiledInt1` | Optional compiled-KeyValues constant one. |
| `NumberOfTypes` | The selected SDK's terminal type-count sentinel. |

The three `CompiledInt*` members depend on the selected SDK. Check `Object.hasOwn(KeyValuesType, strTypeName)` before using an optional member.

## Ownership

Each `KeyValues` wrapper has an opaque `Handle` that identifies a plugin-local native record. An SDK object's `Address` is a borrowed `bigint` value. Exceptions from a `Handle` getter propagate unchanged during handle resolution, transfer, or destruction.

### Native validation and errors

The native callbacks translate unexpected C++ exceptions into JavaScript errors identifying the operation. Boolean callbacks depend on the selected SDK.

| Responsibility | Native callbacks |
| --- | --- |
| Types and root lifecycle | `Types`, `Create`, `Destroy`, `Address`, `Name`, `SetName`, `NameSymbol`, `DataType` |
| Tree operations | `FindKey`, `FindKeyBySymbol`, `CreateNewKey`, `AddSubKey`, `RemoveSubKey`, `CopySubKeys`, `MakeCopy`, `SetNextKey` |
| Traversal | `FirstSubKey`, `NextKey`, `FirstTrueSubKey`, `NextTrueSubKey`, `FirstValue`, `NextValue` |
| Reads and clears | `GetInt`, `GetUInt64`, `GetFloat`, `GetString`, `GetColor`, `GetBool`, `GetAddress`, `IsEmpty`, `Clear` |
| Writes | `SetString`, `SetInt`, `SetUInt64`, `SetFloat`, `SetColor`, `SetBool`, `SetAddress` |
| Conversion and files | `Keys`, `Value`, `ToObject`, `ToString`, `LoadFromBuffer`, `LoadFromFile`, `SaveToFile` |

Native handle records expose `Handle` and color records expose `Red`, `Green`, `Blue`, and `Alpha` as own data properties. Native type records and KeyValues-to-object conversion also use own data properties and preserve the supplied keys. `Keys` returns own indexed string data properties and rejects an unsupported count before indexing. These results are defined directly, bypassing inherited setters.

SourceJS converts root and key names, string values and defaults, parser buffers, and file paths to UTF-8 before passing NUL-terminated strings to the SDK. It checks the complete byte sequence and throws `TypeError` for embedded NUL. Where a key name is optional, a nullish value selects the current node.

Native `AddSubKey`, `RemoveSubKey`, `CopySubKeys`, and `SetNextKey` resolve each handle once and revalidate the first record after resolving the second. If the second getter invalidates the first record, the operation throws before SDK access or mutation.

`AddSubKey` and `SetNextKey` reject an owned input hierarchy containing the destination node. An owned ancestor cannot be attached beneath its descendant or used as that descendant's next-key tree; rejection leaves the links and ownership records unchanged.

Native `GetColor` and `SetColor` also revalidate their resolved records after reading color object or array components; a component getter that invalidates that record is rejected before the SDK color read or write.

Native `GetFloat` defaults and `SetFloat` inputs use JavaScript numeric coercion and preserve exceptions from conversion. They validate the original handle after conversion and throw before SDK access if it became invalid.

Direct native `CopySubKeys(Source, Target)` is a no-op when both handles identify the same node. For distinct nodes, an occupied target throws before mutation because the SDK would overwrite its child list without freeing it. `CopyKeyValuesRecursively()` clears its target before calling the native operation. Its source must remain valid through that clear.

### Handle lifetime and transfer

Native root creation registers a complete record before returning its handle. If construction of the result fails, cleanup removes the registration and releases the fresh root. Borrowed inputs retain their original ownership.

- `new KeyValues`, `CreateKeyValues`, `KeyValues.CreateKeyValuesFromObject`, `KeyValues.CreateKeyValuesFromBuffer`, `KeyValues.CreateKeyValuesFromFile`, and `CreateKeyValuesCopy` return owning roots.
- `FindKeyValuesKey`, traversal properties, `CreateKeyValuesKey`, and typed setters with a non-null key name return non-owning wrapper handles. Call `DestroyKeyValues()` when each wrapper is no longer needed.
- Destroying a borrowed wrapper releases only its handle record. The key stays in the parent tree.
- Destroying an owning root deletes its native tree and invalidates every wrapper into that tree.
- `AddKeyValuesSubKey(SubKeyValues)` transfers the owned child tree to its new parent. Its root must have no next peer, as required by the SDK's `AddSubKey`; a root with a peer chain throws before links or ownership change. Detach that chain first with `NextKeyValues = null` if only the root should be attached. `RemoveKeyValuesSubKey(SubKeyValues)` detaches it and transfers ownership back to the supplied child wrapper; other wrappers for that root remain non-owning and must not outlive its owner.
- Assigning `NextKeyValues` takes ownership of a distinct owned tree. A detached previous peer becomes owned through an existing wrapper, or is deleted immediately if there is no such wrapper. Any temporary node list needed for disposal is prepared before changing the link. The new peer's handles become borrowed after linking and before old-peer disposal. If the SDK release throws, the new link can remain in place and the previous peer's release is uncertain. Check the tree before retrying.
- `ClearKeyValues()`, copying from a different native node with `CopyKeyValuesRecursively()`, and engine ownership transfer invalidate wrappers into replaced descendants. Copying a node to itself, including through distinct handles for the same address, is a no-op.
- An in-place file/buffer load invalidates descendant handles after native argument/filesystem validation, before calling the SDK loader. A loader failure does not restore them; never retain descendant wrappers across a load attempt.
- Handles are isolated by plugin context. A different plugin cannot use one, and plugin unload deletes every still-owned tree.

Release each retained wrapper with `DestroyKeyValues()`. It returns `true` when a record was released and `false` if that record was already destroyed or invalidated. After a non-throwing native destroy, the wrapper's `Handle` becomes `null`. A thrown error leaves the field unchanged. Discard the wrapper and its descendants after an engine function takes ownership. The native object controls the lifetime of the borrowed `Address`.

## `KeyValues`

### Construction

| API | Result |
| --- | --- |
| [`new KeyValues(strKeyValuesName = "", FirstKeyNameOrObject = undefined, FirstKeyValue = undefined, strSecondKeyName = undefined, SecondKeyValue = undefined)`](#keyvalues) | Creates an owning root. A plain-object second argument fills the tree when `FirstKeyValue` is `undefined`. Otherwise the optional key/value pairs write one or two values. |
| `KeyValues.CreateKeyValuesFromObject(strKeyValuesName, SourceObject)` | Creates an owning root from a plain nested object. |
| `KeyValues.CreateKeyValuesFromBuffer(strKeyValuesBuffer, bUsesEscapeSequences = false)` | Parses text into a new owning root. Throws if parsing fails. |
| `KeyValues.CreateKeyValuesFromFile(strFileName, LoadOptions = {})` | Loads a new owning root. Throws if loading fails. |

`CreateKeyValuesFromFile` takes a plain `LoadOptions` object with one optional property, the boolean `UseEscapeSequences`. Unknown own keys throw.

If initialization fails after allocating a root, the constructor and the three creation factories attempt `DestroyKeyValues()` once. When cleanup returns normally, the original initialization failure is rethrown unchanged, including a falsy thrown value. If cleanup throws, an `AggregateError` contains both failures in attempt order. A destroy result of `false` still means the handle was invalidated. When destroy throws, the caller cannot infer that the native root was released.

### Live properties

| Property | Access | Meaning |
| --- | --- | --- |
| `Handle` | Read/write field | Wrapper-managed, opaque plugin-local handle. A non-throwing `DestroyKeyValues()` sets it to `null`. |
| `Address` | Read | Borrowed native address of the current SDK object as `bigint`. |
| `Name` | Read/write | Current key name. |
| `KeyNameSymbol` | Read | Engine symbol for the current name. |
| [`KeyValuesType`](#keyvaluestype) | Read | Current `KeyValuesType` value. |
| `KeyValuesValue` | Read | Current typed value. Section nodes convert to plain objects. |
| `DirectChildValues` | Read | Plain-object snapshot of direct children produced by `ConvertKeyValuesToObject()`. |
| `UseEscapeSequences` | Read/write field | Current file and buffer load mode. Use `SetKeyValuesEscapeSequencesEnabled()` to validate the boolean. |
| `FirstSubKeyValues` | Read | First direct child wrapper or `null`. |
| `NextKeyValues` | Read/write | Reads the next peer wrapper or `null`. Assign an owned replacement tree or `null` to change the link. |
| `FirstTrueSubKeyValues` | Read | First direct section child, or `null`. |
| `NextTrueSubKeyValues` | Read | Next section peer, or `null`. |
| `FirstValueKeyValues` | Read | First direct value child, or `null`. |
| `NextValueKeyValues` | Read | Next value peer, or `null`. |

Each non-null traversal result creates a borrowed wrapper. Release its handle with `DestroyKeyValues()` when finished. For `KeyValuesIterator.NextKeyValues`, the iterator owns the wrapper and releases its handle through `next()` or `return()`. [Iterator contract](#keyvaluesiterator)

### Tree methods

| Method | Behavior |
| --- | --- |
| `AddKeyValuesObject(SourceObject)` | Writes every own enumerable entry of a plain object and returns `this`. |
| `FindKeyValuesKey(strKeyName, bCreateKey = false)` | Returns a child wrapper, optionally creating the child, or `null`. |
| `FindKeyValuesKeyBySymbol(nKeySymbol)` | Returns the child with a signed 32-bit engine name symbol, or `null`. |
| `CreateKeyValuesKey()` | Appends a numeric-name child and returns a borrowed wrapper, or `null` if the SDK returns no node. |
| `AddKeyValuesSubKey(SubKeyValues)` | Attaches a distinct owned tree and returns the supplied child. |
| `RemoveKeyValuesSubKey(SubKeyValues)` | Returns a boolean. Successful removal detaches a direct child and transfers ownership to the supplied wrapper. |
| `CreateKeyValuesCopy()` | Returns an independent owning deep copy, or `null` if the SDK returns no node. |
| `CopyKeyValuesRecursively(SourceKeyValues)` | For different native nodes, clears `this` and copies the source subkeys. The same node is a no-op, even through distinct handles. Returns `this`. |
| `GetKeyValuesKeyOrDefault(strKeyName, DefaultValue = null)` | Returns `this` for nullish names, a child wrapper, or the supplied default. |
| `GetKeyValuesValue(strKeyName)` | Reads a named child's typed value and releases its temporary wrapper. A nullish name reads the current node. A missing named child throws. |
| `SetKeyValuesValue(strKeyName, KeyValue)` | Replaces one child from a supported JavaScript value and returns its wrapper. Assigning a `KeyValues` view of that same native child leaves its contents and descendant handles unchanged. |
| `DeleteKeyValuesKey(strKeyName)` | Detaches and destroys an existing child and returns the removal result as a boolean. Missing keys throw. |
| `HasKeyValuesKey(strKeyName)` | Tests child existence without retaining a wrapper. |
| `IsKeyValuesEmpty(strKeyName = null)` | Tests a key or the current node for no value/subkeys. |
| `ClearKeyValues()` | Deletes all descendants and resets the current node. |
| `GetKeyValuesKeyNames()` | Returns a point-in-time array of direct child names. |
| `GetKeyValuesValueList()` | Returns point-in-time typed values in child order. |
| `GetKeyValuesEntries()` | Returns point-in-time `[strKeyName, KeyValue]` pairs. |
| `ConvertKeyValuesToObject(bPreserveDuplicateKeys = false)` | Recursively returns a plain-object snapshot keyed by child names. When `true`, repeated sibling names become arrays of typed values in occurrence order. A non-boolean option throws `TypeError`. |
| `DestroyKeyValues()` | Releases this wrapper and deletes the native tree if it owns the root. Returns `true` on release or `false` if already destroyed or invalidated. Native errors throw. |

`SetKeyValuesValue` accepts strings, booleans when supported, finite numbers, unsigned `bigint` values, colors, plain nested objects, and other `KeyValues` trees. Release the child wrapper returned by a named setter after use.

If child initialization fails, `SetKeyValuesValue` attempts to release the child wrapper once. It preserves a single failure unchanged. An `AggregateError` reports both initialization and cleanup failures in attempt order. Earlier tree mutations can persist, and a thrown destroy leaves the release result uncertain.

Generic integer `number` inputs must fit signed 32-bit storage; larger integers throw before creating or replacing a child. Use `bigint` for unsigned 64-bit values, or the explicit `SetKeyValuesFloat` when floating-point storage is intended. Non-integer finite numbers infer `Float`. Unsigned `bigint` inputs must be between `0n` and `0xFFFFFFFFFFFFFFFFn` inclusive.

Color inputs accept `colors.Color` instances, three- or four-element RGB or RGBA byte arrays, and records with `Red`, `Green`, `Blue`, and optional `Alpha`. An omitted alpha is `255`. Color getters return a `colors.Color` instance.

By default, plain-object conversion keeps the last value of each duplicate sibling name. Pass `true` to group repeated values by name recursively. Single occurrences keep their ordinary scalar or object shape. Conversion preserves literal keys such as `__proto__` as own data properties and leaves the native tree unchanged. Use direct traversal when you need interleaving between different names or native-node identity.

### Typed accessors

| Getter | Setter | Native value |
| --- | --- | --- |
| `GetKeyValuesString(strKeyName = null, strDefaultValue = "")` | `SetKeyValuesString(strKeyName, strValue)` | String. |
| `GetKeyValuesInteger(strKeyName = null, nDefaultValue = 0)` | `SetKeyValuesInteger(strKeyName, nValue)` | Signed 32-bit integer. |
| `GetKeyValuesUInt64(strKeyName = null, unDefaultValue = 0n)` | `SetKeyValuesUInt64(strKeyName, unValue)` | Inputs and defaults must be `bigint` values between `0n` and `0xFFFFFFFFFFFFFFFFn`. The getter returns a `bigint`. |
| `GetKeyValuesFloat(strKeyName = null, flDefaultValue = 0)` | `SetKeyValuesFloat(strKeyName, flValue)` | The getter returns a `number`. Inputs and defaults are numerically coerced to finite values in the native `float` range. Conversion rounds to single precision and may underflow to zero. |
| `GetKeyValuesColor(strKeyName = null, DefaultValue = { Red: 0, Green: 0, Blue: 0, Alpha: 255 })` | `SetKeyValuesColor(strKeyName, ColorValue)` | The getter returns a `Color` with byte components. |
| `GetKeyValuesAddress(strKeyName = null, unDefaultValue = 0n)` | `SetKeyValuesAddress(strKeyName, unAddressValue)` | A non-negative `bigint` fitting the selected platform's address width. Inputs and defaults must also be `bigint`. |
| `GetKeyValuesBoolean(strKeyName = null, bDefaultValue = false)` | `SetKeyValuesBoolean(strKeyName, bValue)` | The getter returns a `boolean`. Each method requires its corresponding direct SDK operation. |

`GetKeyValuesType(strKeyName = null)` returns the selected SDK's exact `KeyValuesType` for the named key or the current node. Pass `null` or `undefined` as the key name to a typed accessor to select the current node. In that case the setter returns `this`. A named setter returns a new child wrapper, which you must release after use. The generic `SetKeyValuesValue` requires a string key name.

### Serialization and files

| Method | Behavior |
| --- | --- |
| `SetKeyValuesEscapeSequencesEnabled(bEscapeSequencesEnabled = true)` | Sets the wrapper's strict boolean parse mode and returns the resulting boolean mode. |
| `LoadKeyValuesFromBufferInPlace(strKeyValuesBuffer)` | Loads text synchronously and returns the SDK's boolean success result. |
| `LoadKeyValuesFromFileInPlace(strFileName, LoadOptions = {})` | Loads a Source filesystem path synchronously and returns the SDK's boolean success result. |
| `SaveKeyValuesToFile(strFileName)` | Saves the tree through the Source filesystem and returns the SDK's boolean success result. |
| `ConvertKeyValuesToString()` | Returns the SDK serialization, with `""` for a valid empty result. Throws on an SDK buffer error or invalid byte range. |

Release descendant wrappers before an in-place load attempt. Invoking the native loader invalidates descendant handles even if it returns `false`. A failed load can leave modified tree contents and invalid handles.

### Iteration

`KeyValuesInstance[Symbol.iterator]()` creates a `KeyValuesIterator` that yields direct child names in native peer order. Construction retains the first child wrapper. Each `next()` reads the current child, acquires its next peer, then releases the current wrapper. Changes to links after the pending child can affect the remaining results. Finish iteration before deleting, clearing, loading, or transferring the tree because `next()` can throw for an invalidated handle.

## `KeyValuesIterator`

| Member | Behavior |
| --- | --- |
| `new KeyValuesIterator(KeyValuesValue)` | Takes a `KeyValues` instance and starts at its `FirstSubKeyValues`. |
| `NextKeyValues` | Pending borrowed child wrapper or `null`. The iterator releases the wrapper through `next()` or `return()`. |
| `next()` | Releases the current wrapper and returns the standard iterator result `{ done: false, value: strKeyName }`. Returns `{ done: true, value: undefined }` when exhausted. |
| `return()` | Releases the pending wrapper and returns `{ done: true, value: undefined }`. |
| `[Symbol.iterator]()` | Returns the same iterator. |

`for...of` and spread use the JavaScript iterator protocol with the standard spellings `done`, `value`, `next`, and `return`. Breaking out of a `for...of` loop calls `return()`. For direct iteration, call `return()` in `finally` to release any pending wrapper when stopping early.

## Workflows

In the first four workflows, each retained wrapper gets a cleanup attempt even if another cleanup throws. A single failure is rethrown unchanged. Multiple failures become an `AggregateError` containing the operation failure, if any, followed by cleanup failures in attempt order. A thrown destroy leaves the native release result uncertain.

### Create a plugin configuration tree

Create an owning root from a plain object. A named typed setter returns a borrowed child wrapper, so release its handle before releasing the root.

```js
const { CreateKeyValues } = require("keyvalues");

const ValidatePluginConfiguration = () => {
	const PluginConfiguration = CreateKeyValues("SourceJSPlugin", {
		Enabled: 1,
		Limits: { MaximumPlayers: 8 },
		Mode: "COOP",
	});
	const vecFailures = [];
	try {
		const RetryCountKeyValues = PluginConfiguration.SetKeyValuesInteger("RetryCount", 3);
		RetryCountKeyValues.DestroyKeyValues();

		if (PluginConfiguration.GetKeyValuesString("Mode") !== "COOP") {
			throw new Error("Unexpected plugin mode.");
		}
	} catch (Failure) {
		vecFailures.push(Failure);
	}

	try {
		PluginConfiguration.DestroyKeyValues();
	} catch (CleanupFailure) {
		vecFailures.push(CleanupFailure);
	}

	if (vecFailures.length === 1) {
		throw vecFailures[0];
	}

	if (vecFailures.length > 1) {
		throw new AggregateError(vecFailures, "Plugin configuration validation or cleanup failed.");
	}
};

ValidatePluginConfiguration();
```

### Use every typed value family

Write a runtime state tree with one value from each typed setter family. The address is borrowed from the current engine state. The boolean round trip runs when the selected SDK exposes both direct boolean methods.

```js
const { KeyValues } = require("keyvalues");
const { Color } = require("colors");
const { GetGlobalVariables } = require("globals");

const ValidateTypedKeyValues = () => {
	const GlobalVariables = GetGlobalVariables();
	if (GlobalVariables.MapName.length === 0) {
		throw new Error("Typed KeyValues example requires a loaded map.");
	}

	const RuntimeStateKeyValues = new KeyValues("RuntimeState");
	const vecFailures = [];

	function ReleaseChildKeyValues(ChildKeyValues) {
		if (ChildKeyValues !== RuntimeStateKeyValues) {
			ChildKeyValues.DestroyKeyValues();
		}
	}

	try {
		ReleaseChildKeyValues(RuntimeStateKeyValues.SetKeyValuesString("MapName", GlobalVariables.MapName));
		ReleaseChildKeyValues(RuntimeStateKeyValues.SetKeyValuesInteger("Round", 2));
		ReleaseChildKeyValues(RuntimeStateKeyValues.SetKeyValuesUInt64("WorkshopID", 4_294_967_296n));
		ReleaseChildKeyValues(RuntimeStateKeyValues.SetKeyValuesFloat("Scale", 1.25));
		ReleaseChildKeyValues(RuntimeStateKeyValues.SetKeyValuesColor("Accent", new Color(64, 192, 255, 255)));
		ReleaseChildKeyValues(RuntimeStateKeyValues.SetKeyValuesAddress("GlobalVariablesAddress", GlobalVariables.Address));

		if ((typeof RuntimeStateKeyValues.SetKeyValuesBoolean === "function") && (typeof RuntimeStateKeyValues.GetKeyValuesBoolean === "function")) {
			ReleaseChildKeyValues(RuntimeStateKeyValues.SetKeyValuesBoolean("Ready", true));

			if (!RuntimeStateKeyValues.GetKeyValuesBoolean("Ready")) {
				throw new Error("Boolean state was not stored.");
			}
		}

		if (RuntimeStateKeyValues.GetKeyValuesType("Accent") === RuntimeStateKeyValues.GetKeyValuesType("MapName")) {
			throw new Error("Typed fields must retain distinct SDK types.");
		}
	} catch (Failure) {
		vecFailures.push(Failure);
	}

	try {
		RuntimeStateKeyValues.DestroyKeyValues();
	} catch (CleanupFailure) {
		vecFailures.push(CleanupFailure);
	}

	if (vecFailures.length === 1) {
		throw vecFailures[0];
	}

	if (vecFailures.length > 1) {
		throw new AggregateError(vecFailures, "Typed KeyValues validation or cleanup failed.");
	}
};

ValidateTypedKeyValues();
```

### Inspect live key wrappers and symbols

Look up a child by its name and again by its engine symbol. Each lookup returns a separate borrowed wrapper. Release both child handles before destroying the owning root.

```js
const { KeyValues } = require("keyvalues");

const ValidateLiveKeyWrappers = () => {
	const MetadataKeyValues = KeyValues.CreateKeyValuesFromObject("Metadata", { Version: 1, Author: "SourceJS" });
	const vecFailures = [];
	let AuthorKeyValues = null;
	let AuthorKeyValuesBySymbol = null;

	try {
		AuthorKeyValues = MetadataKeyValues.FindKeyValuesKey("Author");
		if (AuthorKeyValues === null) {
			throw new Error("Author key was not created.");
		}

		AuthorKeyValuesBySymbol = MetadataKeyValues.FindKeyValuesKeyBySymbol(AuthorKeyValues.KeyNameSymbol);
		if (AuthorKeyValuesBySymbol === null) {
			throw new Error("Author symbol could not be resolved.");
		}

		if ((AuthorKeyValuesBySymbol.Name !== AuthorKeyValues.Name) || (AuthorKeyValuesBySymbol.KeyValuesValue !== "SourceJS")) {
			throw new Error("Key symbol lookup returned the wrong value.");
		}

		if (MetadataKeyValues.GetKeyValuesKeyOrDefault("Missing", null) !== null) {
			throw new Error("GetKeyValuesKeyOrDefault() default-result behavior changed.");
		}
	} catch (Failure) {
		vecFailures.push(Failure);
	}

	for (const KeyValuesWrapper of [AuthorKeyValuesBySymbol, AuthorKeyValues, MetadataKeyValues]) {
		if (KeyValuesWrapper !== null) {
			try {
				KeyValuesWrapper.DestroyKeyValues();
			} catch (CleanupFailure) {
				vecFailures.push(CleanupFailure);
			}
		}
	}

	if (vecFailures.length === 1) {
		throw vecFailures[0];
	}

	if (vecFailures.length > 1) {
		throw new AggregateError(vecFailures, "Key wrapper validation or cleanup failed.");
	}
};

ValidateLiveKeyWrappers();
```

### Traverse values and nested sections

Read the first child, first section, and first scalar independently. The value-peer accessor skips sections. Ordinary iteration yields all direct child names in peer order.

```js
const { KeyValues } = require("keyvalues");

const ValidateKeyValuesTraversal = () => {
	const TreeKeyValues = KeyValues.CreateKeyValuesFromObject("Tree", {
		Visible: 1,
		Server: { Name: "SourceJS Test" },
		Mode: "COOP",
	});
	const vecFailures = [];
	let FirstChildKeyValues = null;
	let FirstSectionKeyValues = null;
	let FirstScalarKeyValues = null;
	let NextScalarKeyValues = null;

	try {
		FirstChildKeyValues = TreeKeyValues.FirstSubKeyValues;
		FirstSectionKeyValues = TreeKeyValues.FirstTrueSubKeyValues;
		FirstScalarKeyValues = TreeKeyValues.FirstValueKeyValues;

		if ((FirstChildKeyValues === null) || (FirstSectionKeyValues === null) || (FirstScalarKeyValues === null)) {
			throw new Error("Native traversal did not return the expected first keys.");
		}

		NextScalarKeyValues = FirstScalarKeyValues.NextValueKeyValues;
		if (NextScalarKeyValues === null) {
			throw new Error("Native traversal did not return the next scalar.");
		}

		if ((FirstChildKeyValues.Name !== "Visible") || (FirstSectionKeyValues.Name !== "Server") || (NextScalarKeyValues.Name !== "Mode")) {
			throw new Error("Native traversal order changed.");
		}

		const vecKeyNames = [...TreeKeyValues];
		if (vecKeyNames.join(",") !== TreeKeyValues.GetKeyValuesKeyNames().join(",")) {
			throw new Error("Iterator and native key order disagree.");
		}
	} catch (Failure) {
		vecFailures.push(Failure);
	}

	for (const KeyValuesWrapper of [NextScalarKeyValues, FirstScalarKeyValues, FirstSectionKeyValues, FirstChildKeyValues, TreeKeyValues]) {
		if (KeyValuesWrapper !== null) {
			try {
				KeyValuesWrapper.DestroyKeyValues();
			} catch (CleanupFailure) {
				vecFailures.push(CleanupFailure);
			}
		}
	}

	if (vecFailures.length === 1) {
		throw vecFailures[0];
	}

	if (vecFailures.length > 1) {
		throw new AggregateError(vecFailures, "KeyValues traversal or cleanup failed.");
	}
};

ValidateKeyValuesTraversal();
```

### Attach and detach an owned subtree

After attachment, the parent owns the native subtree. Release the original child wrapper, then look up the attached child again. Detaching transfers ownership to the wrapper supplied to `RemoveKeyValuesSubKey()`.

```js
const { KeyValues } = require("keyvalues");

const ValidateOwnedSubtreeTransfer = () => {
	const RootKeyValues = new KeyValues("Root");
	const vecFailures = [];
	let CacheKeyValues = null;
	let AttachedCacheKeyValues = null;
	let bCacheKeyValuesCleanupAttempted = false;

	try {
		CacheKeyValues = KeyValues.CreateKeyValuesFromObject("Cache", { Generation: 4 });
		const AddedCacheKeyValues = RootKeyValues.AddKeyValuesSubKey(CacheKeyValues);
		if (AddedCacheKeyValues !== CacheKeyValues) {
			throw new Error("Cache subtree attachment failed.");
		}

		bCacheKeyValuesCleanupAttempted = true;
		CacheKeyValues.DestroyKeyValues();

		AttachedCacheKeyValues = RootKeyValues.FindKeyValuesKey("Cache");
		if (AttachedCacheKeyValues === null) {
			throw new Error("Attached cache subtree could not be resolved.");
		}

		if (!RootKeyValues.RemoveKeyValuesSubKey(AttachedCacheKeyValues)) {
			throw new Error("Could not detach the cache subtree.");
		}

		if (AttachedCacheKeyValues.GetKeyValuesInteger("Generation") !== 4) {
			throw new Error("Detached subtree lost its value.");
		}
	} catch (Failure) {
		vecFailures.push(Failure);
	}

	// Do not retry the early wrapper-release attempt if it throws before its outcome is known.
	for (const KeyValuesWrapper of [AttachedCacheKeyValues, bCacheKeyValuesCleanupAttempted ? null : CacheKeyValues, RootKeyValues]) {
		if (KeyValuesWrapper !== null) {
			try {
				KeyValuesWrapper.DestroyKeyValues();
			} catch (CleanupFailure) {
				vecFailures.push(CleanupFailure);
			}
		}
	}

	if (vecFailures.length === 1) {
		throw vecFailures[0];
	}

	if (vecFailures.length > 1) {
		throw new AggregateError(vecFailures, "Subtree transfer or cleanup failed.");
	}
};

ValidateOwnedSubtreeTransfer();
```

### Replace a peer with `NextKeyValues`

Retain the old peer's wrapper before replacing the link. After a successful replacement, that wrapper owns the detached peer and the parent tree owns the replacement. Cleanup releases both wrappers before the parent.

```js
const { KeyValues } = require("keyvalues");

const ValidatePeerReplacement = () => {
	const PeerTreeKeyValues = KeyValues.CreateKeyValuesFromObject("Peers", { First: 1, Second: 2 });
	const vecFailures = [];
	let FirstPeerKeyValues = null;
	let DetachedSecondPeerKeyValues = null;
	let ReplacementPeerKeyValues = null;

	try {
		FirstPeerKeyValues = PeerTreeKeyValues.FirstSubKeyValues;
		if (FirstPeerKeyValues === null) {
			throw new Error("First peer could not be resolved.");
		}

		DetachedSecondPeerKeyValues = FirstPeerKeyValues.NextKeyValues;
		if (DetachedSecondPeerKeyValues === null) {
			throw new Error("Second peer could not be resolved.");
		}

		ReplacementPeerKeyValues = KeyValues.CreateKeyValuesFromObject("Replacement", { Active: 1 });
		FirstPeerKeyValues.NextKeyValues = ReplacementPeerKeyValues;

		if (PeerTreeKeyValues.GetKeyValuesKeyNames().join(",") !== "First,Replacement") {
			throw new Error("Peer replacement did not update the native tree.");
		}
	} catch (Failure) {
		vecFailures.push(Failure);
	}

	for (const KeyValuesWrapper of [ReplacementPeerKeyValues, DetachedSecondPeerKeyValues, FirstPeerKeyValues, PeerTreeKeyValues]) {
		if (KeyValuesWrapper !== null) {
			try {
				KeyValuesWrapper.DestroyKeyValues();
			} catch (CleanupFailure) {
				vecFailures.push(CleanupFailure);
			}
		}
	}

	if (vecFailures.length === 1) {
		throw vecFailures[0];
	}

	if (vecFailures.length > 1) {
		throw new AggregateError(vecFailures, "Peer replacement or cleanup failed.");
	}
};

ValidatePeerReplacement();
```

### Create numeric keys and independent copies

Create an owning copy before changing the source. A numeric key is a borrowed child of the source tree. Copying subkeys into another tree replaces that target's original children.

```js
const { KeyValues } = require("keyvalues");

const ValidateIndependentKeyValuesCopies = () => {
	const SourceKeyValues = KeyValues.CreateKeyValuesFromObject("Source", { Mode: "COOP" });
	const vecFailures = [];
	let KeyValuesCopy = null;
	let TargetKeyValues = null;
	let NumberedKeyValues = null;
	let CopiedModeKeyValues = null;

	try {
		KeyValuesCopy = SourceKeyValues.CreateKeyValuesCopy();
		if (KeyValuesCopy === null) {
			throw new Error("Could not copy the source tree.");
		}

		TargetKeyValues = KeyValues.CreateKeyValuesFromObject("Target", { Stale: 1 });

		NumberedKeyValues = SourceKeyValues.CreateKeyValuesKey();
		if (NumberedKeyValues === null) {
			throw new Error("Could not create the numeric key.");
		}

		if (NumberedKeyValues.SetKeyValuesString(null, "generated") !== NumberedKeyValues) {
			throw new Error("Current-node string write did not return its wrapper.");
		}

		if (TargetKeyValues.CopyKeyValuesRecursively(SourceKeyValues) !== TargetKeyValues) {
			throw new Error("CopyKeyValuesRecursively() did not return the target tree.");
		}

		CopiedModeKeyValues = KeyValuesCopy.SetKeyValuesString("Mode", "VERSUS");

		if ((SourceKeyValues.GetKeyValuesString("Mode") !== "COOP") || (KeyValuesCopy.GetKeyValuesString("Mode") !== "VERSUS") || TargetKeyValues.HasKeyValuesKey("Stale")) {
			throw new Error("Copy isolation failed.");
		}
	} catch (Failure) {
		vecFailures.push(Failure);
	}

	for (const KeyValuesWrapper of [CopiedModeKeyValues, NumberedKeyValues, TargetKeyValues, KeyValuesCopy, SourceKeyValues]) {
		if (KeyValuesWrapper !== null) {
			try {
				KeyValuesWrapper.DestroyKeyValues();
			} catch (CleanupFailure) {
				vecFailures.push(CleanupFailure);
			}
		}
	}

	if (vecFailures.length === 1) {
		throw vecFailures[0];
	}

	if (vecFailures.length > 1) {
		throw new AggregateError(vecFailures, "Independent copy validation or cleanup failed.");
	}
};

ValidateIndependentKeyValuesCopies();
```

### Delete and clear transient state

Delete an individual child by name, then clear the root to discard its remaining children and current value. The root wrapper remains valid for reuse after the clear.

```js
const { KeyValues } = require("keyvalues");

const ValidateTransientKeyValuesCleanup = () => {
	const TransientKeyValues = KeyValues.CreateKeyValuesFromObject("Transient", { Finished: 0, Phase: "WARMUP" });
	const vecFailures = [];

	try {
		if (!TransientKeyValues.HasKeyValuesKey("Phase") || !TransientKeyValues.DeleteKeyValuesKey("Phase")) {
			throw new Error("Could not delete the phase key.");
		}

		TransientKeyValues.ClearKeyValues();

		if (!TransientKeyValues.IsKeyValuesEmpty() || (TransientKeyValues.GetKeyValuesKeyNames().length !== 0)) {
			throw new Error("ClearKeyValues() did not reset the tree.");
		}
	} catch (Failure) {
		vecFailures.push(Failure);
	}

	try {
		TransientKeyValues.DestroyKeyValues();
	} catch (CleanupFailure) {
		vecFailures.push(CleanupFailure);
	}

	if (vecFailures.length === 1) {
		throw vecFailures[0];
	}

	if (vecFailures.length > 1) {
		throw new AggregateError(vecFailures, "Transient state validation or cleanup failed.");
	}
};

ValidateTransientKeyValuesCleanup();
```

### Build point-in-time JavaScript collections

Read child values and entries in native order, or convert the tree to a plain object. The example changes one field on the converted object and verifies that the native key keeps its original value.

```js
const { KeyValues } = require("keyvalues");
const { GetGlobalVariables } = require("globals");

const ValidatePointInTimeCollections = () => {
	const GlobalVariables = GetGlobalVariables();
	if (GlobalVariables.MapName.length === 0) {
		throw new Error("Collection conversion example requires a loaded map.");
	}

	const RotationKeyValues = KeyValues.CreateKeyValuesFromObject("Rotation", { First: GlobalVariables.MapName, Second: GlobalVariables.StartSpot });
	const vecFailures = [];

	try {
		const vecChildValues = RotationKeyValues.GetKeyValuesValueList();
		const vecChildEntries = RotationKeyValues.GetKeyValuesEntries();
		const TreeSnapshot = RotationKeyValues.ConvertKeyValuesToObject();
		const ChildValuesSnapshot = RotationKeyValues.DirectChildValues;

		TreeSnapshot.First = "local-only";

		if ((vecChildValues[1] !== GlobalVariables.StartSpot) || (vecChildEntries[0][0] !== "First") || (ChildValuesSnapshot.Second !== GlobalVariables.StartSpot)) {
			throw new Error("Unexpected collection conversion.");
		}

		if (RotationKeyValues.GetKeyValuesString("First") !== GlobalVariables.MapName) {
			throw new Error("Mutating the plain-object copy changed native storage.");
		}
	} catch (Failure) {
		vecFailures.push(Failure);
	}

	try {
		RotationKeyValues.DestroyKeyValues();
	} catch (CleanupFailure) {
		vecFailures.push(CleanupFailure);
	}

	if (vecFailures.length === 1) {
		throw vecFailures[0];
	}

	if (vecFailures.length > 1) {
		throw new AggregateError(vecFailures, "Collection conversion or cleanup failed.");
	}
};

ValidatePointInTimeCollections();
```

### Serialize and parse through the selected SDK

Serialize a tree and parse the text into both a new root and a reusable root. Set the escape-sequence mode before parsing, then verify the same value in both results.

```js
const { KeyValues } = require("keyvalues");

const ValidateKeyValuesTextRoundTrip = () => {
	const OriginalKeyValues = KeyValues.CreateKeyValuesFromObject("Vote", { Yes: 0, Question: "Restart the chapter?" });
	const vecFailures = [];
	let ParsedKeyValues = null;
	let ReusableKeyValues = null;

	try {
		const strSerializedKeyValues = OriginalKeyValues.ConvertKeyValuesToString();
		ParsedKeyValues = KeyValues.CreateKeyValuesFromBuffer(strSerializedKeyValues, true);
		ReusableKeyValues = new KeyValues("Reusable");
		if (ReusableKeyValues.SetKeyValuesEscapeSequencesEnabled(true) !== true) {
			throw new Error("KeyValues parse mode was not enabled.");
		}

		if (!ReusableKeyValues.LoadKeyValuesFromBufferInPlace(strSerializedKeyValues) || (ParsedKeyValues.GetKeyValuesString("Question") !== "Restart the chapter?") || (ReusableKeyValues.GetKeyValuesString("Question") !== "Restart the chapter?")) {
			throw new Error("KeyValues text round trip failed.");
		}
	} catch (Failure) {
		vecFailures.push(Failure);
	}

	for (const KeyValuesWrapper of [ReusableKeyValues, ParsedKeyValues, OriginalKeyValues]) {
		if (KeyValuesWrapper !== null) {
			try {
				KeyValuesWrapper.DestroyKeyValues();
			} catch (CleanupFailure) {
				vecFailures.push(CleanupFailure);
			}
		}
	}

	if (vecFailures.length === 1) {
		throw vecFailures[0];
	}

	if (vecFailures.length > 1) {
		throw new AggregateError(vecFailures, "Text round trip or cleanup failed.");
	}
};

ValidateKeyValuesTextRoundTrip();
```

### Save and reload a Source filesystem file

Use an existing, writable `addons/sourcejs/configs` directory and reserve the example path for this run. The existence check, save, and removal are separate operations, so another writer can race them. Choose a disposable path under your exclusive control.

```js
const { DoesFileExist, RemoveFile } = require("filesystem");
const { KeyValues } = require("keyvalues");

const ValidateKeyValuesFileRoundTrip = () => {
	const strKeyValuesFilePath = "addons/sourcejs/configs/keyvalues-example-runtime.kv";
	if (DoesFileExist(strKeyValuesFilePath)) {
		throw new Error(`Refusing to overwrite existing file: ${strKeyValuesFilePath}.`);
	}

	const strExpectedLanguage = "en";
	const SettingsKeyValues = KeyValues.CreateKeyValuesFromObject("RuntimeSettings", { Language: strExpectedLanguage });
	const vecFailures = [];
	let LoadedKeyValues = null;

	try {
		if (!SettingsKeyValues.SaveKeyValuesToFile(strKeyValuesFilePath)) {
			throw new Error(`Could not save ${strKeyValuesFilePath}.`);
		}

		LoadedKeyValues = KeyValues.CreateKeyValuesFromFile(strKeyValuesFilePath, { UseEscapeSequences: true });
		if (LoadedKeyValues.GetKeyValuesString("Language") !== strExpectedLanguage) {
			throw new Error("Initial file load did not return the saved language.");
		}

		if (!LoadedKeyValues.LoadKeyValuesFromFileInPlace(strKeyValuesFilePath, { UseEscapeSequences: false })) {
			throw new Error(`Could not reload ${strKeyValuesFilePath}.`);
		}

		if (LoadedKeyValues.GetKeyValuesString("Language") !== strExpectedLanguage) {
			throw new Error("Saved language did not round trip.");
		}
	} catch (Failure) {
		vecFailures.push(Failure);
	}

	for (const KeyValuesWrapper of [LoadedKeyValues, SettingsKeyValues]) {
		if (KeyValuesWrapper !== null) {
			try {
				KeyValuesWrapper.DestroyKeyValues();
			} catch (CleanupFailure) {
				vecFailures.push(CleanupFailure);
			}
		}
	}

	try {
		if (DoesFileExist(strKeyValuesFilePath) && !RemoveFile(strKeyValuesFilePath)) {
			throw new Error(`Could not remove ${strKeyValuesFilePath}.`);
		}
	} catch (CleanupFailure) {
		vecFailures.push(CleanupFailure);
	}

	if (vecFailures.length === 1) {
		throw vecFailures[0];
	}

	if (vecFailures.length > 1) {
		throw new AggregateError(vecFailures, "File round trip or cleanup failed.");
	}
};

ValidateKeyValuesFileRoundTrip();
```

### Store colors, addresses, and 64-bit IDs

Use a typed setter for each payload value. The color getter returns a `Color` with named byte components. The address and unsigned ID round trip as `bigint` values. Keep the borrowed address scoped to the current native object lifetime.

```js
const { KeyValues } = require("keyvalues");
const { Color } = require("colors");
const { GetGlobalVariables } = require("globals");

const ValidateTypedPayloadValues = () => {
	const unWorkshopID = 0xFEDCBA9876543210n;
	const GlobalVariables = GetGlobalVariables();
	const PayloadKeyValues = new KeyValues("Payload");
	const vecFailures = [];

	try {
		PayloadKeyValues.SetKeyValuesColor("TeamColor", [80, 160, 255, 220]).DestroyKeyValues();
		PayloadKeyValues.SetKeyValuesAddress("GlobalsAddress", GlobalVariables.Address).DestroyKeyValues();
		PayloadKeyValues.SetKeyValuesUInt64("WorkshopID", unWorkshopID).DestroyKeyValues();

		const TeamColor = PayloadKeyValues.GetKeyValuesColor("TeamColor", new Color(255, 255, 255, 255));
		if ((TeamColor.Alpha !== 220) || (PayloadKeyValues.GetKeyValuesAddress("GlobalsAddress") !== GlobalVariables.Address) || (PayloadKeyValues.GetKeyValuesUInt64("WorkshopID") !== unWorkshopID)) {
			throw new Error("Typed payload values did not round trip.");
		}
	} catch (Failure) {
		vecFailures.push(Failure);
	}

	try {
		PayloadKeyValues.DestroyKeyValues();
	} catch (CleanupFailure) {
		vecFailures.push(CleanupFailure);
	}

	if (vecFailures.length === 1) {
		throw vecFailures[0];
	}

	if (vecFailures.length > 1) {
		throw new AggregateError(vecFailures, "Typed payload validation or cleanup failed.");
	}
};

ValidateTypedPayloadValues();
```

### Handle SDK-conditioned boolean methods

```js
const { KeyValues } = require("keyvalues");
const { LogInfo } = require("loggers");

const ValidateSDKBooleanCapability = () => {
	const FlagKeyValues = new KeyValues("Flags");
	const vecFailures = [];

	try {
		if ((typeof FlagKeyValues.SetKeyValuesBoolean === "function") && (typeof FlagKeyValues.GetKeyValuesBoolean === "function")) {
			const EnabledKeyValues = FlagKeyValues.SetKeyValuesBoolean("Enabled", true);
			EnabledKeyValues.DestroyKeyValues();

			if (!FlagKeyValues.GetKeyValuesBoolean("Enabled", false)) {
				throw new Error("Direct SDK boolean access failed.");
			}
		} else {
			LogInfo("KeyValues boolean round trip is unavailable for this SDK.");
		}
	} catch (Failure) {
		vecFailures.push(Failure);
	}

	try {
		FlagKeyValues.DestroyKeyValues();
	} catch (CleanupFailure) {
		vecFailures.push(CleanupFailure);
	}

	if (vecFailures.length === 1) {
		throw vecFailures[0];
	}

	if (vecFailures.length > 1) {
		throw new AggregateError(vecFailures, "Boolean capability validation or cleanup failed.");
	}
};

ValidateSDKBooleanCapability();
```

### Stop a direct iterator early

Release the pending child with `return()` before destroying the root. The example records the close attempt so cleanup tries it only once and can still release the root if closing throws.

```js
const { KeyValues, KeyValuesIterator } = require("keyvalues");

const ValidateEarlyIteratorReturn = () => {
	const SessionKeyValues = new KeyValues("Session", "Mode", "COOP", "Slots", 4);
	const vecFailures = [];
	let itKeyValues = null;
	let bIteratorReturnAttempted = false;

	try {
		itKeyValues = new KeyValuesIterator(SessionKeyValues);
		const FirstIteratorResult = itKeyValues.next();
		if (FirstIteratorResult.done || (FirstIteratorResult.value !== "Mode")) {
			throw new Error("Iterator did not return the first key.");
		}

		bIteratorReturnAttempted = true;
		const CompletedIteratorResult = itKeyValues.return();
		if (!CompletedIteratorResult.done || (CompletedIteratorResult.value !== undefined) || (itKeyValues.NextKeyValues !== null)) {
			throw new Error("Iterator return did not release the pending wrapper.");
		}
	} catch (Failure) {
		vecFailures.push(Failure);
	}

	try {
		if ((itKeyValues !== null) && !bIteratorReturnAttempted) {
			itKeyValues.return();
		}
	} catch (CleanupFailure) {
		vecFailures.push(CleanupFailure);
	}

	try {
		SessionKeyValues.DestroyKeyValues();
	} catch (CleanupFailure) {
		vecFailures.push(CleanupFailure);
	}

	if (vecFailures.length === 1) {
		throw vecFailures[0];
	}

	if (vecFailures.length > 1) {
		throw new AggregateError(vecFailures, "Iterator validation or cleanup failed.");
	}
};

ValidateEarlyIteratorReturn();
```

## Related modules

- Color accessors use the `Color` class and its named byte components. [Colors API](colors.md)
- The filesystem reference describes Source paths, file operations, and handle lifetime. [Filesystem API](filesystem.md)
- Some selected-SDK server calls take ownership of a `KeyValues` tree. Check the contract before passing an owning root. [Engine server API](engines-server.md)
