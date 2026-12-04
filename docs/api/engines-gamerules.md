# `require("engines/gamerules")`

> Read [Safety and lifetime](#safety-and-lifetime) before using this API. Use the table of contents to review one section at a time.

`engines/gamerules` looks up the current `CGameRules` instance through the selected Source 1 SDK's game-rules proxy. It exposes proxy and send-table metadata and typed access at send-property offsets. The engine owns the instance.

Property names and layouts vary across SDK branches and game updates. Discover the current send table and verify the layout of each field the plugin writes for the selected SDK.

## Table of contents

- [Location and purpose](#location-and-purpose)
- [Import and availability](#import-and-availability)
- [Instance API](#instance-api)
- [Property descriptors](#property-descriptors)
- [Scalar properties](#scalar-properties)
- [String, address, and edict properties](#string-address-and-edict-properties)
- [Live structured views](#live-structured-views)
- [Practical workflows](#practical-workflows)
- [Safety and lifetime](#safety-and-lifetime)
- [Related modules](#related-modules)

## Location and purpose

The JavaScript module exposes native proxy discovery, send-table traversal, typed memory access, and live structured views. See the [JavaScript entry point](../../packages/sourcejs/engines/gamerules.js) and [native implementation](../../src/sourcejs/modules/ModuleBindings.cpp).

Use the module with reviewed game-rules layouts after the map creates an instance. Repeat discovery and offset checks after map transitions. Discovery passes null property, base, and data arguments to the send-table proxy and requires a game and SDK with a compatible proxy.

Run all calls synchronously on the game thread after server initialization.

## Import and availability

```js
const { IsAvailable, GetProxyName, GetSendTableName } = require("engines/gamerules");

if (!IsAvailable()) {
	console.log("The game-rules lookup returned no instance in the current server state.");
} else {
	console.log(`${GetProxyName()} uses ${GetSendTableName()}.`);
}
```

Builds with `SOURCEJS_HAS_GAMERULES` install the native module. `IsAvailable()` checks whether native lookup currently returns an instance. Proxy and send-table name lookup can still throw after a positive availability check.

Check availability again after a map change. Each call depends on the selected SDK proxy and current server state.

## Instance API

| Function | Return | Behavior |
| --- | --- | --- |
| `IsAvailable()` | `boolean` | Reports whether the proxy currently resolves a game-rules instance. |
| `GetAddress()` | `bigint` | Returns the current instance's borrowed address. Throws if lookup returns null. |
| `GetProxyName()` | `string` | Reads `classname` from `GameRulesCreation` and appends `Proxy`. Throws when the required name data is missing, empty, or has a non-positive SDK byte length. Looks up metadata independently of the current instance. |
| `GetSendTableName()` | `string` | Returns the proxy's send-table name. Throws if the table or its native name is unavailable. |
| `FindPropertyOffset(strGameRulesPropertyName)` | `number` | Resolves a name or dotted path to the descriptor's signed native byte offset. Invalid names and failed lookup throw. The offset describes metadata and must be validated against the instance layout before use. |
| `Find()` | receiver object | Requires a non-null instance lookup and returns the call's `this` object. Call as `GameRulesModule.Find()` to receive that module object. |
| `ListProperties()` | `Array<object>` | Traverses the current send table and returns a new descriptor array. Throws if the root table is missing. Traversal stops after 32 nested data-table levels and skips offsets outside signed `int` range. |

Proxy-name lookup reads only the positive byte range reported by the SDK and removes at most one final NUL byte. The engine owns the buffer and must keep the reported range valid for the duration of the call.

Native callbacks preserve existing JavaScript exceptions and translate native exceptions with operation context. Failed V8 conversions or descriptor collection abort the call. A missing instance yields the ordinary result `IsAvailable() === false`. The binding installs the native functions as own data properties.

Call `Find()` as a module method to preserve its receiver. The example checks availability, then calls `Find()` and `GetAddress()`. Each call performs its own lookup and can throw if the instance has disappeared.

```js
const GameRulesModule = require("engines/gamerules");

if (GameRulesModule.IsAvailable()) {
	const CurrentGameRulesModule = GameRulesModule.Find();
	console.log(CurrentGameRulesModule === GameRulesModule);
	console.log(CurrentGameRulesModule.GetAddress());
}
```

## Property descriptors

Each descriptor exposes the following fields.

| Field | Type | Meaning |
| --- | --- | --- |
| `Name` | `string` | Send-property name, or an empty string when the native name is null. Data-table entries are included too. |
| `Path` | `string` | Dotted path assembled during nested send-table traversal. |
| `Offset` | `number` | Signed native `int` byte offset accumulated through the send tables. Validate the field's complete range against the selected layout before access. |
| `Type` | `string` | Send type `int`, `float`, `vector`, `string`, `array`, `datatable`, or `unknown`. Builds with `SOURCEJS_HAS_DPT_VECTORXY` also recognize `vectorxy`. |
| `TypeID` | `number` | Raw selected-SDK `SendPropType` value. |
| `Flags` | `number` | Raw send-property flags. |
| `BitCount` | `number` | Network bit count. Determine the C++ field width separately. |
| `ElementCount` | `number` | Signed native element count reported by the SDK. |
| `ElementStride` | `number` | Signed native element stride in bytes. Validate count and stride against the selected array layout. |

Traversal starts at depth zero and skips branches beyond depth 32, null properties, and accumulated offsets outside the native `int` range. Check that the result contains each field you need. Descriptor construction and array insertion failures abort enumeration and propagate as errors.

Report metadata from the current proxy send table. `ListProperties()` can run before the game-rules instance exists if the send table is available.

```js
const { ListProperties } = require("engines/gamerules");

function CreateGameRulesPropertyReport(GameRulesPropertyDescriptor) {
	return {
		PropertyPath: GameRulesPropertyDescriptor.Path,
		PropertyType: GameRulesPropertyDescriptor.Type,
		BitCount: GameRulesPropertyDescriptor.BitCount,
		ElementCount: GameRulesPropertyDescriptor.ElementCount,
		OffsetBytes: GameRulesPropertyDescriptor.Offset,
	};
}

const vecGameRulesPropertyReport = ListProperties().map(CreateGameRulesPropertyReport);
console.log(JSON.stringify(vecGameRulesPropertyReport, null, 2));
```

Prefer the dotted `Path` when nested tables contain the same leaf name. Native lookup is case-sensitive and returns the first matching name or path.

Compute a diagnostic address with exact `BigInt` arithmetic after checking the reported offset. Separate lookups can observe a change in server state. Use the result only for logging.

```js
const { IsAvailable, GetAddress, FindPropertyOffset, ListProperties } = require("engines/gamerules");

function ComputeGameRulesPropertyAddress(strPropertyPath) {
	function IsRequestedProperty(GameRulesPropertyDescriptor) {
		return GameRulesPropertyDescriptor.Path === strPropertyPath;
	}

	const GameRulesPropertyDescriptor = ListProperties().find(IsRequestedProperty);
	if (!GameRulesPropertyDescriptor) {
		throw new Error(`Unknown game-rules property Path="${strPropertyPath}"`);
	}

	const nPropertyOffsetBytes = FindPropertyOffset(GameRulesPropertyDescriptor.Path);
	if (!Number.isSafeInteger(nPropertyOffsetBytes) || (nPropertyOffsetBytes < 0)) {
		throw new RangeError(`Invalid game-rules property offset Path="${strPropertyPath}" OffsetBytes=${nPropertyOffsetBytes}`);
	}

	if (nPropertyOffsetBytes !== GameRulesPropertyDescriptor.Offset) {
		throw new Error(`Game-rules property offset changed Path="${strPropertyPath}"`);
	}

	const unGameRulesAddress = GetAddress();
	if ((typeof unGameRulesAddress !== "bigint") || (unGameRulesAddress <= 0n)) {
		throw new RangeError("The game-rules address is invalid.");
	}

	return unGameRulesAddress + BigInt(nPropertyOffsetBytes);
}

if (IsAvailable()) {
	const FirstGameRulesPropertyDescriptor = ListProperties()[0];
	if (FirstGameRulesPropertyDescriptor) {
		console.log(ComputeGameRulesPropertyAddress(FirstGameRulesPropertyDescriptor.Path));
	}
}
```

## Scalar properties

Pass a non-empty UTF-8-encodable name or dotted path without NUL bytes. Setters return `true` after a write. Invalid arguments, missing properties or instances, and rejected address calculations throw. Scalar accessors check the non-negative byte offset and verify that the complete native scalar range fits in the address type before copying bytes.

Verify mapping, access rights, lifetime, actual field width, and native representation for the selected layout. A successful write reports a memory update. Check game-specific behavior and replication separately.

### Boolean, character, and floating-point properties

For a live, independently reviewed native float property, import `SetPropertyFloat` from `engines/gamerules`. Supply its path as `strPropertyPath` and a finite application value as `flSeconds`.

| Use | Example |
| --- | --- |
| Set a reviewed duration without converting text to a native float. | `const bDurationUpdated = SetPropertyFloat(strPropertyPath, flSeconds);` |

| Getter | Setter | JavaScript value |
| --- | --- | --- |
| `GetPropertyBoolean(strGameRulesPropertyName)` | `SetPropertyBoolean(strGameRulesPropertyName, bGameRulesPropertyValue)` | Reads and writes `sizeof(bool)` bytes of native `bool` storage. Both directions use a JavaScript boolean. Verify the field's native representation and extent before use. |
| `GetPropertyCharacter(strGameRulesPropertyName)` | `SetPropertyCharacter(strGameRulesPropertyName, GameRulesPropertyValue)` | Reads one native `char` as a NUL-terminated UTF-8 string. A zero byte returns `""`. The setter accepts a string whose complete UTF-8 encoding is one byte, including one NUL, or an integral `number` or losslessly converted `bigint` in the native `char` range. Signedness depends on the platform. |
| `GetPropertyFloat(strGameRulesPropertyName)` | `SetPropertyFloat(strGameRulesPropertyName, flGameRulesPropertyValue)` | Reads native `float` storage as a JavaScript number, including non-finite values. The setter accepts a finite JavaScript `number` in float range. The conversion can round or underflow. |
| `GetPropertyDouble(strGameRulesPropertyName)` | `SetPropertyDouble(strGameRulesPropertyName, dblGameRulesPropertyValue)` | Reads native `double` storage as a JavaScript number, including non-finite values. The setter accepts a finite JavaScript `number`. Verify native `double` width separately from the reported send type. |

Use the reviewed SDK layout to distinguish native `bool` storage from integer or packed bitfield storage. This example uses `CTeamplayRoundBasedRules`-style names from the smoke fixture. Before running it on a server, verify those fields and their storage types for the game and confirm the instance is live. The example rejects duplicate leaf names.

```js
const { IsAvailable, ListProperties, GetPropertyBoolean, GetPropertyFloat } = require("engines/gamerules");

function FindGameRulesPropertyDescriptor(vecPropertyDescriptors, strPropertyLeafName) {
	function IsRequestedProperty(GameRulesPropertyDescriptor) {
		return GameRulesPropertyDescriptor.Name === strPropertyLeafName;
	}

	const vecMatchingProperties = vecPropertyDescriptors.filter(IsRequestedProperty);
	if (vecMatchingProperties.length > 1) {
		throw new Error(`Ambiguous game-rules property Name="${strPropertyLeafName}"`);
	}

	return vecMatchingProperties[0] ?? null;
}

if (IsAvailable()) {
	const vecPropertyDescriptors = ListProperties();
	const WaitingProperty = FindGameRulesPropertyDescriptor(vecPropertyDescriptors, "m_bInWaitingForPlayers");
	const RestartTimeProperty = FindGameRulesPropertyDescriptor(vecPropertyDescriptors, "m_flRestartRoundTime");

	if (WaitingProperty) {
		console.log(`Waiting=${GetPropertyBoolean(WaitingProperty.Path)}`);
	}

	if (RestartTimeProperty) {
		console.log(`RestartTimeSeconds=${GetPropertyFloat(RestartTimeProperty.Path)}`);
	}
}
```

For a reviewed native boolean field, use `finally` to attempt restoration after a synchronous callback. Restoration begins only after the first setter succeeds. Keep the instance and layout valid during the callback. Nested code can observe or overwrite the temporary value, and a restoration exception can mask an earlier error.

```js
const { IsAvailable, ListProperties, GetPropertyBoolean, SetPropertyBoolean } = require("engines/gamerules");

function RunSynchronouslyWithTemporaryGameRulesBoolean(strPropertyPath, bTemporaryValue, Callback) {
	const bPreviousValue = GetPropertyBoolean(strPropertyPath);

	if (!SetPropertyBoolean(strPropertyPath, bTemporaryValue)) {
		throw new Error(`Could not set temporary game-rules boolean Path="${strPropertyPath}"`);
	}

	try {
		return Callback();
	} finally {
		if (!SetPropertyBoolean(strPropertyPath, bPreviousValue)) {
			throw new Error(`Could not restore game-rules boolean Path="${strPropertyPath}"`);
		}
	}
}

if (IsAvailable()) {
	function IsWaitingGameRulesProperty(GameRulesPropertyDescriptor) {
		return GameRulesPropertyDescriptor.Name === "m_bInWaitingForPlayers";
	}

	const vecWaitingGameRulesProperties = ListProperties().filter(IsWaitingGameRulesProperty);
	if (vecWaitingGameRulesProperties.length > 1) {
		throw new Error("Ambiguous waiting-for-players property. Select a reviewed full path.");
	}

	const WaitingGameRulesPropertyDescriptor = vecWaitingGameRulesProperties[0];
	if (WaitingGameRulesPropertyDescriptor) {
		function LogGameRulesWaitingStatus() {
			console.log(GetPropertyBoolean(WaitingGameRulesPropertyDescriptor.Path));
		}

		RunSynchronouslyWithTemporaryGameRulesBoolean(WaitingGameRulesPropertyDescriptor.Path, false, LogGameRulesWaitingStatus);
	}
}
```

For a reviewed one-byte character field, the helper restores an original NUL or ASCII byte. It rejects other decoded values before writing. The getter returns `""` for NUL, so restoration uses numeric `0`. Keep the instance live and the callback synchronous throughout.

```js
const { GetPropertyCharacter, SetPropertyCharacter } = require("engines/gamerules");

function RunSynchronouslyWithTemporaryGameRulesCharacter(strPropertyPath, GameRulesPropertyValue, Callback) {
	const strPreviousCharacter = GetPropertyCharacter(strPropertyPath);
	if ((strPreviousCharacter.length > 1) || ((strPreviousCharacter.length === 1) && (strPreviousCharacter.charCodeAt(0) > 0x7F))) {
		throw new Error(`Cannot restore the original byte through the character API Path="${strPropertyPath}"`);
	}

	const PreviousCharacterValue = (strPreviousCharacter === "") ? 0 : strPreviousCharacter;

	if (!SetPropertyCharacter(strPropertyPath, GameRulesPropertyValue)) {
		throw new Error(`Could not set temporary game-rules character Path="${strPropertyPath}"`);
	}

	try {
		return Callback(GetPropertyCharacter(strPropertyPath));
	} finally {
		if (!SetPropertyCharacter(strPropertyPath, PreviousCharacterValue)) {
			throw new Error(`Could not restore game-rules character Path="${strPropertyPath}"`);
		}
	}
}
```

For a reviewed native `double` field, check the original value before writing because the setter accepts only finite values. Keep the instance and layout valid while running the synchronous callback and attempting restoration.

```js
const { GetPropertyDouble, SetPropertyDouble } = require("engines/gamerules");

function RunSynchronouslyWithTemporaryGameRulesDouble(strPropertyPath, dblTemporaryValue, Callback) {
	const dblPreviousValue = GetPropertyDouble(strPropertyPath);
	if (!Number.isFinite(dblPreviousValue)) {
		throw new RangeError(`Cannot restore a non-finite game-rules double Path="${strPropertyPath}"`);
	}

	if (!SetPropertyDouble(strPropertyPath, dblTemporaryValue)) {
		throw new Error(`Could not set temporary game-rules double Path="${strPropertyPath}"`);
	}

	try {
		return Callback(GetPropertyDouble(strPropertyPath));
	} finally {
		if (!SetPropertyDouble(strPropertyPath, dblPreviousValue)) {
			throw new Error(`Could not restore game-rules double Path="${strPropertyPath}"`);
		}
	}
}
```

### Signed and unsigned integers

| Getter | Setter | Getter result | Valid range |
| --- | --- | --- | --- |
| `GetPropertyInt8(strGameRulesPropertyName)` | `SetPropertyInt8(strGameRulesPropertyName, nGameRulesPropertyValue)` | `number` | `-128` through `127` |
| `GetPropertyUInt8(strGameRulesPropertyName)` | `SetPropertyUInt8(strGameRulesPropertyName, unGameRulesPropertyValue)` | `number` | `0` through `255` |
| `GetPropertyInt16(strGameRulesPropertyName)` | `SetPropertyInt16(strGameRulesPropertyName, nGameRulesPropertyValue)` | `number` | `-32768` through `32767` |
| `GetPropertyUInt16(strGameRulesPropertyName)` | `SetPropertyUInt16(strGameRulesPropertyName, unGameRulesPropertyValue)` | `number` | `0` through `65535` |
| `GetPropertyInt32(strGameRulesPropertyName)` | `SetPropertyInt32(strGameRulesPropertyName, nGameRulesPropertyValue)` | `number` | signed 32-bit integer |
| `GetPropertyUInt32(strGameRulesPropertyName)` | `SetPropertyUInt32(strGameRulesPropertyName, unGameRulesPropertyValue)` | `number` | unsigned 32-bit integer |
| `GetPropertyInt64(strGameRulesPropertyName)` | `SetPropertyInt64(strGameRulesPropertyName, nGameRulesPropertyValue)` | `bigint` | signed 64-bit integer |
| `GetPropertyUInt64(strGameRulesPropertyName)` | `SetPropertyUInt64(strGameRulesPropertyName, unGameRulesPropertyValue)` | `bigint` | unsigned 64-bit integer |

The 8-, 16-, and 32-bit setters accept in-range safe-integer `number` values or in-range `bigint` values. The 64-bit setters require in-range `bigint` values. For values outside the safe-integer range, start with a `bigint` to preserve precision.

Choose the getter and setter width from the verified native storage type and extent. The accessor copies that number of bytes, independent of the network bit count.

Keep the reviewed storage type with each SDK-specific path. The example uses that type to select a getter and setter. The callback must run synchronously while the instance and layout remain valid. The selected setter checks its argument, and cleanup attempts restoration only after the initial write succeeds. A restoration error can mask an earlier error.

```js
const {
	GetPropertyInt8,
	GetPropertyUInt8,
	GetPropertyInt16,
	GetPropertyUInt16,
	GetPropertyInt32,
	GetPropertyUInt32,
	GetPropertyInt64,
	GetPropertyUInt64,
	SetPropertyInt8,
	SetPropertyUInt8,
	SetPropertyInt16,
	SetPropertyUInt16,
	SetPropertyInt32,
	SetPropertyUInt32,
	SetPropertyInt64,
	SetPropertyUInt64,
} = require("engines/gamerules");

const g_IntegerAccessors = Object.freeze({
	"int8": [GetPropertyInt8, SetPropertyInt8],
	"uint8": [GetPropertyUInt8, SetPropertyUInt8],
	"int16": [GetPropertyInt16, SetPropertyInt16],
	"uint16": [GetPropertyUInt16, SetPropertyUInt16],
	"int32": [GetPropertyInt32, SetPropertyInt32],
	"uint32": [GetPropertyUInt32, SetPropertyUInt32],
	"int64": [GetPropertyInt64, SetPropertyInt64],
	"uint64": [GetPropertyUInt64, SetPropertyUInt64],
});

function RunSynchronouslyWithTemporaryGameRulesInteger(strPropertyPath, strStorageType, nTemporaryValue, Callback) {
	if (!Object.hasOwn(g_IntegerAccessors, strStorageType)) {
		throw new Error(`Unsupported game-rules integer storage Type="${strStorageType}"`);
	}

	const [GetIntegerValue, SetIntegerValue] = g_IntegerAccessors[strStorageType];
	const nPreviousValue = GetIntegerValue(strPropertyPath);

	if (!SetIntegerValue(strPropertyPath, nTemporaryValue)) {
		throw new Error(`Could not set temporary game-rules integer Path="${strPropertyPath}"`);
	}

	try {
		return Callback(GetIntegerValue(strPropertyPath));
	} finally {
		if (!SetIntegerValue(strPropertyPath, nPreviousValue)) {
			throw new Error(`Could not restore game-rules integer Path="${strPropertyPath}"`);
		}
	}
}
```

The bundled TF2 SDK declares `m_iRoundState` as `CNetworkVar(gamerules_roundstate_t, m_iRoundState)` and sends five network bits. The header leaves the enum's underlying type to the compiler. Verify the selected build's enum storage width, representation, and field extent before using the 32-bit accessor.

```js
const { IsAvailable, ListProperties, GetPropertyInt32 } = require("engines/gamerules");

function IsRoundStateProperty(GameRulesPropertyDescriptor) {
	return GameRulesPropertyDescriptor.Name === "m_iRoundState";
}

if (IsAvailable()) {
	const vecRoundStateGameRulesProperties = ListProperties().filter(IsRoundStateProperty);
	if (vecRoundStateGameRulesProperties.length > 1) {
		throw new Error("Ambiguous round-state property. Select a reviewed full path.");
	}

	const RoundStateGameRulesPropertyDescriptor = vecRoundStateGameRulesProperties[0];
	if (RoundStateGameRulesPropertyDescriptor) {
		console.log(GetPropertyInt32(RoundStateGameRulesPropertyDescriptor.Path));
	}
}
```

Choose the accessor using verified C++ storage width even when `BitCount` is eight or less.

## String, address, and edict properties

| Getter | Setter | Contract |
| --- | --- | --- |
| `GetPropertyStringAddress(strGameRulesPropertyName)` | `SetPropertyStringAddress(strGameRulesPropertyName, strGameRulesPropertyValue)` | Reads a NUL-terminated UTF-8 string through a stored `char const*`. A null address returns `""`. The setter writes an address for SourceJS-owned text. |
| `GetPropertyStringBuffer(strGameRulesPropertyName, nMaximumGameRulesStringBufferLength)` | `SetPropertyStringBuffer(strGameRulesPropertyName, strGameRulesPropertyValue, nGameRulesStringBufferCapacity)` | Reads and writes inline UTF-8. Both lengths are positive signed 32-bit JavaScript integers measured in bytes, including the terminator. |
| `GetPropertyAddress(strGameRulesPropertyName)` | `SetPropertyAddress(strGameRulesPropertyName, unGameRulesAddress)` | Reads the stored native `void*` exactly as a `bigint`. The setter accepts a non-negative `bigint` in the target's `uintptr_t` range. `0n` writes null. |
| `GetPropertyEdict(strGameRulesPropertyName)` | `SetPropertyEdict(strGameRulesPropertyName, EntityValue)` | Reads a stored `edict_t*` as an Entity wrapper or `null`. The setter accepts `null`, a non-negative integer number fitting native `int`, or an object with such an `Index`. |

An inline buffer requires a verified readable and writable extent. Both calls check that the supplied byte range fits in the native address type. The getter scans within its maximum and throws if it finds no terminator. The setter rejects embedded NUL and text whose UTF-8 byte length reaches or exceeds capacity. It writes the text plus a terminator. Bytes after the terminator are untouched.

Keep the verified byte capacity with the property path. The example restores decoded text through the setter. Bytes after the terminator fall outside that restoration contract, and invalid UTF-8 can lose information during decoding. Run the callback synchronously and keep the instance and layout valid.

```js
const { GetPropertyStringBuffer, SetPropertyStringBuffer } = require("engines/gamerules");

function RunSynchronouslyWithTemporaryGameRulesStringBuffer(strPropertyPath, nBufferCapacity, strTemporaryText, Callback) {
	const strPreviousText = GetPropertyStringBuffer(strPropertyPath, nBufferCapacity);

	if (!SetPropertyStringBuffer(strPropertyPath, strTemporaryText, nBufferCapacity)) {
		throw new Error(`Could not set temporary game-rules string buffer Path="${strPropertyPath}"`);
	}

	try {
		return Callback(GetPropertyStringBuffer(strPropertyPath, nBufferCapacity));
	} finally {
		if (!SetPropertyStringBuffer(strPropertyPath, strPreviousText, nBufferCapacity)) {
			throw new Error(`Could not restore game-rules string buffer Path="${strPropertyPath}"`);
		}
	}
}
```

The string-address getter requires readable text through its terminator. The setter rejects embedded NUL and validates the full address-field range before writing. SourceJS stores the text in a static map keyed by field address. Replacement or native module unload can invalidate retained addresses into that map. The original owner remains responsible for any previously stored external text.

The example restores decoded text and can change the stored address and ownership. An original null address becomes a non-null empty string. Use it only where that behavior is acceptable. Keep the instance and field valid during the synchronous callback and restoration.

```js
const { GetPropertyStringAddress, SetPropertyStringAddress } = require("engines/gamerules");

function RunSynchronouslyWithTemporaryGameRulesStringAddressText(strPropertyPath, strTemporaryText, Callback) {
	const strPreviousText = GetPropertyStringAddress(strPropertyPath);

	if (!SetPropertyStringAddress(strPropertyPath, strTemporaryText)) {
		throw new Error(`Could not set temporary game-rules string-address text Path="${strPropertyPath}"`);
	}

	try {
		return Callback(GetPropertyStringAddress(strPropertyPath));
	} finally {
		if (!SetPropertyStringAddress(strPropertyPath, strPreviousText)) {
			throw new Error(`Could not restore game-rules string-address text Path="${strPropertyPath}"`);
		}
	}
}
```

Use reviewed native address fields with stable owners. Accessors check the complete representable field range before copying bytes. Verify allocation, field width, and pointee validity separately. The edict getter calls `IsFree()` on a non-null stored address. The setter writes the engine lookup result, so it can store null and return `true` when no edict resolves. An object's `Index` is used directly for lookup, regardless of class.

The edict example re-resolves the previous wrapper's index during restoration. Keep that edict and index valid throughout the synchronous callback. A null result can mean a failed lookup, so exact restoration requires a known valid original edict or a known null field. Both examples enter `finally` only after a successful initial write. Restoration can fail and mask an earlier error.

```js
const { GetPropertyAddress, GetPropertyEdict, SetPropertyAddress, SetPropertyEdict } = require("engines/gamerules");

function RunSynchronouslyWithTemporaryGameRulesAddress(strPropertyPath, unTemporaryAddress, Callback) {
	const unPreviousAddress = GetPropertyAddress(strPropertyPath);
	if ((typeof unPreviousAddress !== "bigint") || (unPreviousAddress < 0n)) {
		throw new RangeError(`Could not preserve game-rules address exactly Path="${strPropertyPath}"`);
	}

	if (!SetPropertyAddress(strPropertyPath, unTemporaryAddress)) {
		throw new Error(`Could not set temporary game-rules address Path="${strPropertyPath}"`);
	}

	try {
		return Callback(GetPropertyAddress(strPropertyPath));
	} finally {
		if (!SetPropertyAddress(strPropertyPath, unPreviousAddress)) {
			throw new Error(`Could not restore game-rules address Path="${strPropertyPath}"`);
		}
	}
}

function RunSynchronouslyWithTemporaryGameRulesEdict(strPropertyPath, TemporaryEdict, Callback) {
	const PreviousEdict = GetPropertyEdict(strPropertyPath);

	if (!SetPropertyEdict(strPropertyPath, TemporaryEdict)) {
		throw new Error(`Could not set temporary game-rules edict Path="${strPropertyPath}"`);
	}

	try {
		return Callback(GetPropertyEdict(strPropertyPath));
	} finally {
		if (!SetPropertyEdict(strPropertyPath, PreviousEdict)) {
			throw new Error(`Could not restore game-rules edict Path="${strPropertyPath}"`);
		}
	}
}
```

## Live structured views

The structured getters return live views of captured native storage. Each successful component assignment writes through immediately. Assigning several components performs several writes. Discard views before their owning storage becomes invalid because component access uses the captured storage without looking up the current instance.

| Getter | Returned fields | Whole-value setter |
| --- | --- | --- |
| `GetPropertyVector(strGameRulesPropertyName)` | Live float properties `X`, `Y`, `Z`. | `SetPropertyVector(strGameRulesPropertyName, VectorValue)` accepts `{ X: flX, Y: flY, Z: flZ }` and the forms described below. |
| `GetPropertyColor(strGameRulesPropertyName)` | Live byte properties `Red`, `Green`, `Blue`, `Alpha` at offsets `0x0` through `0x3`. | `SetPropertyColor(strGameRulesPropertyName, ColorValue)` requires all four integer channels in `0` through `255`. |
| `GetPropertyInterval(strGameRulesPropertyName)` | Live float properties `Start`, `Range`. | `SetPropertyInterval(strGameRulesPropertyName, IntervalValue)` requires two finite numbers in float range. The application controls the accepted sign and meaning of `Range`. |
| `GetPropertyQuaternion(strGameRulesPropertyName)` | Live float properties `X`, `Y`, `Z`, `W`. | `SetPropertyQuaternion(strGameRulesPropertyName, QuaternionValue)` requires four finite numbers in float range and stores the supplied components. Normalize or check unit length in the caller if required. |

Each view also reports an informational `bigint` in its own `Address` property. Component access keeps using the original captured storage after edits to `Address`. A computed address may fall outside `uintptr_t` or fail to designate live storage.

The builders check the complete representable structure range and required alignment before installing a view. Failed address or component installation throws without returning a partial view. Component access copies native scalar bytes and preserves existing JavaScript errors. Direct float writes require a finite Number in float range. Direct byte writes require an integer Number in `0` through `255`.

Whole-value setters stage conversions before writing and return `true` after the write. Vector, interval, and quaternion writes check native alignment and the complete representable destination range. Color uses the SDK's byte-wise construction and `SetColor()` path, so its storage requires only byte alignment. Verify actual allocation extent and lifetime for all of these fields. Input getters and conversion hooks can run JavaScript before the write.

`SetPropertyVector()` accepts an array and reads indices 0 through 2. For object input it reads `X`, `Y`, and `Z`, falling back to `Pitch`, `Yaw`, and `Roll` respectively when a primary value is nullish. At least one component must be non-nullish. Remaining missing components become zero in the replacement vector. Each supplied component undergoes V8 numeric conversion and finite float-range checks. An invalid non-nullish primary component throws.

Copy component values into a plain object before editing a view. Check saved components before writing because the setter can only restore finite values. Keep the instance and layout valid during the synchronous callback and restoration. Cleanup begins after a successful initial write and can mask an earlier error.

```js
const { GetPropertyVector, SetPropertyVector } = require("engines/gamerules");

function RunSynchronouslyWithTemporaryGameRulesVector(strPropertyPath, TemporaryVector, Callback) {
	const GameRulesVector = GetPropertyVector(strPropertyPath);
	const PreviousGameRulesVector = { X: GameRulesVector.X, Y: GameRulesVector.Y, Z: GameRulesVector.Z };
	if (!Number.isFinite(PreviousGameRulesVector.X) || !Number.isFinite(PreviousGameRulesVector.Y) || !Number.isFinite(PreviousGameRulesVector.Z)) {
		throw new Error(`Cannot restore non-finite game-rules vector Path="${strPropertyPath}"`);
	}

	if (!SetPropertyVector(strPropertyPath, TemporaryVector)) {
		throw new Error(`Could not set temporary game-rules vector Path="${strPropertyPath}"`);
	}

	try {
		return Callback(GameRulesVector);
	} finally {
		if (!SetPropertyVector(strPropertyPath, PreviousGameRulesVector)) {
			throw new Error(`Could not restore game-rules vector Path="${strPropertyPath}"`);
		}
	}
}
```

Validate the saved component and delta before editing `X`. The native setter also checks the sum against finite float range. Keep the captured storage valid through the synchronous callback and restoration.

```js
const { GetPropertyVector } = require("engines/gamerules");

function RunSynchronouslyWithOffsetGameRulesVectorX(strPropertyPath, flDelta, Callback) {
	const GameRulesVector = GetPropertyVector(strPropertyPath);
	const flPreviousX = GameRulesVector.X;
	if (!Number.isFinite(flPreviousX) || !Number.isFinite(flDelta)) {
		throw new Error(`Cannot offset game-rules vector with a non-finite component or delta Path="${strPropertyPath}"`);
	}

	GameRulesVector.X = flPreviousX + flDelta;

	try {
		return Callback(GameRulesVector);
	} finally {
		GameRulesVector.X = flPreviousX;
	}
}
```

Save all four color channels before writing. Run the callback synchronously and keep the captured storage valid until restoration finishes.

```js
const { GetPropertyColor, SetPropertyColor } = require("engines/gamerules");

function RunSynchronouslyWithTemporaryGameRulesColor(strPropertyPath, TemporaryColor, Callback) {
	const GameRulesColor = GetPropertyColor(strPropertyPath);
	const PreviousGameRulesColor = { Red: GameRulesColor.Red, Green: GameRulesColor.Green, Blue: GameRulesColor.Blue, Alpha: GameRulesColor.Alpha };

	if (!SetPropertyColor(strPropertyPath, TemporaryColor)) {
		throw new Error(`Could not set temporary game-rules color Path="${strPropertyPath}"`);
	}

	try {
		return Callback(GameRulesColor);
	} finally {
		if (!SetPropertyColor(strPropertyPath, PreviousGameRulesColor)) {
			throw new Error(`Could not restore game-rules color Path="${strPropertyPath}"`);
		}
	}
}
```

Check that saved interval and quaternion components can be restored before writing. Run callbacks synchronously and keep captured storage valid until restoration. A failed initial setter skips cleanup. An exception while restoring can mask an earlier error.

```js
const { GetPropertyInterval, GetPropertyQuaternion, SetPropertyInterval, SetPropertyQuaternion } = require("engines/gamerules");

function RunSynchronouslyWithTemporaryGameRulesInterval(strPropertyPath, TemporaryInterval, Callback) {
	const GameRulesInterval = GetPropertyInterval(strPropertyPath);
	const PreviousGameRulesInterval = { Start: GameRulesInterval.Start, Range: GameRulesInterval.Range };
	if (!Number.isFinite(PreviousGameRulesInterval.Start) || !Number.isFinite(PreviousGameRulesInterval.Range)) {
		throw new Error(`Cannot restore non-finite game-rules interval Path="${strPropertyPath}"`);
	}

	if (!SetPropertyInterval(strPropertyPath, TemporaryInterval)) {
		throw new Error(`Could not set temporary game-rules interval Path="${strPropertyPath}"`);
	}

	try {
		return Callback(GameRulesInterval);
	} finally {
		if (!SetPropertyInterval(strPropertyPath, PreviousGameRulesInterval)) {
			throw new Error(`Could not restore game-rules interval Path="${strPropertyPath}"`);
		}
	}
}

function RunSynchronouslyWithTemporaryGameRulesQuaternion(strPropertyPath, TemporaryQuaternion, Callback) {
	const GameRulesQuaternion = GetPropertyQuaternion(strPropertyPath);
	const PreviousGameRulesQuaternion = { X: GameRulesQuaternion.X, Y: GameRulesQuaternion.Y, Z: GameRulesQuaternion.Z, W: GameRulesQuaternion.W };
	if (!Number.isFinite(PreviousGameRulesQuaternion.X) || !Number.isFinite(PreviousGameRulesQuaternion.Y) || !Number.isFinite(PreviousGameRulesQuaternion.Z) || !Number.isFinite(PreviousGameRulesQuaternion.W)) {
		throw new Error(`Cannot restore non-finite game-rules quaternion Path="${strPropertyPath}"`);
	}

	if (!SetPropertyQuaternion(strPropertyPath, TemporaryQuaternion)) {
		throw new Error(`Could not set temporary game-rules quaternion Path="${strPropertyPath}"`);
	}

	try {
		return Callback(GameRulesQuaternion);
	} finally {
		if (!SetPropertyQuaternion(strPropertyPath, PreviousGameRulesQuaternion)) {
			throw new Error(`Could not restore game-rules quaternion Path="${strPropertyPath}"`);
		}
	}
}
```

## Practical workflows

### Build a branch layout report

Run the report after a map starts and compare its output when updating an SDK branch. It reads the compiled branch and proxy send-table metadata. Each metadata lookup can fail independently.

```js
const { GetProxyName, GetSendTableName, ListProperties } = require("engines/gamerules");
const { GetGlobalVariables } = require("globals");

const GlobalVariables = GetGlobalVariables();
const GameRulesLayoutReport = {
	Properties: ListProperties(),
	ProxyName: GetProxyName(),
	SDKBranch: GlobalVariables.SDKBranch,
	SendTableName: GetSendTableName(),
};
console.log(JSON.stringify(GameRulesLayoutReport, null, 2));
```

### Validate a reviewed layout before writing

```js
const { ListProperties } = require("engines/gamerules");

function ValidateGameRulesPropertyOffsets(ReviewedLayout) {
	const mapPropertiesByPath = new Map();
	for (const GameRulesPropertyDescriptor of ListProperties()) {
		if (mapPropertiesByPath.has(GameRulesPropertyDescriptor.Path)) {
			throw new Error(`Ambiguous game-rules property Path="${GameRulesPropertyDescriptor.Path}"`);
		}

		mapPropertiesByPath.set(GameRulesPropertyDescriptor.Path, GameRulesPropertyDescriptor);
	}

	for (const [strFieldName, ReviewedField] of Object.entries(ReviewedLayout)) {
		const GameRulesPropertyDescriptor = mapPropertiesByPath.get(ReviewedField.Path);
		if (!GameRulesPropertyDescriptor) {
			throw new Error(`Game-rules field is missing Field="${strFieldName}" Path="${ReviewedField.Path}"`);
		}

		if (GameRulesPropertyDescriptor.Offset !== ReviewedField.Offset) {
			throw new Error(`Game-rules field moved Field="${strFieldName}" ExpectedOffsetBytes=${ReviewedField.Offset} OffsetBytes=${GameRulesPropertyDescriptor.Offset}`);
		}
	}
}
```

Pass a trusted layout whose entries contain the exact `Path` and numeric `Offset`. The helper checks for duplicate paths and compares each expected offset. Verify field types, native widths, capacities, alignment, ownership, and current instance lifetime separately before a write.

## Safety and lifetime

- Match each accessor to the verified native storage type and extent. A wrong accessor can corrupt or crash the server. Check layouts independently for each supported SDK branch.
- Keep exact native send-property names and dotted paths, including SDK-owned `m_` spellings. Invalid UTF-8 conversion and embedded NUL in a property name fail before lookup.
- Discard live views before map shutdown, map change, or plugin reload. Callbacks and property getters must leave the captured storage valid throughout the operation.
- Copy live components before temporary writes and verify that the setter accepts the saved values. Use synchronous callbacks and `try`/`finally`. A restoration exception can mask an earlier error.
- Supply the actual inline buffer capacity, including room for the terminator. A guessed capacity can overwrite adjacent fields.
- Use `SetPropertyStringAddress()` only for a reviewed `char const*` field whose consumers and lifetime permit replacement. Native consumers can retain addresses into the managed text storage, which may be invalidated by a later replacement.

Metadata objects and array entries use checked own data properties. Array-index exhaustion or a failed descriptor or entry build throws before a result is published.

The accessors stage and validate inputs before writing. Conversion, range, or text-allocation failures occur before the native field write. Existing JavaScript exceptions propagate and native exceptions are translated. These checks cover representable ranges. The caller must verify mapping, access rights, lifetime, actual field width, and native representation.

## Related modules

- [`engines`](engines.md) provides ordinary engine commands, tracing, sounds, and resource precaching.
- [`engines/server`](engines-server.md) exposes server interfaces and live global state.
- [`entities/props`](entities-props.md) accesses entity send properties rather than the singleton game-rules object.
- [`memory/manager`](memory-manager.md) defines reviewed native layouts for addresses that are not represented by a send table.
- [`globals`](globals.md) identifies the compiled SDK branch and exposes live engine timing/state.
