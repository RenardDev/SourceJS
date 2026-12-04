# `require("memory")`

> AI navigation: see Address and ownership model for lifetime rules, Public
> surface for the export inventory, and the class sections for executable
> examples.

The root `memory` module adds JavaScript allocation adapters, typed address
views, native call wrappers, registered structure classes and GameData
helpers to its native module object. It exports that object through
`require("memory")`. Address-backed fields refer to live storage and follow
the selected SDK's layout.

Implementation [`memory.js`](../../packages/sourcejs/memory.js) and
[`ModuleBindings.cpp`](../../src/sourcejs/modules/ModuleBindings.cpp).

Related modules [`memory/helpers`](memory-helpers.md),
[`memory/manager`](memory-manager.md), [`memory/gamedata`](memory-gamedata.md),
[`memory/hooks`](memory-hooks.md) and [`mathlib`](mathlib.md).

## Contents

- [Import](#import)
- [Address and ownership model](#address-and-ownership-model)
- [Public surface](#public-surface)
- [Constants and namespaces](#constants-and-namespaces)
- [Allocation and object conversion](#allocation-and-object-conversion)
- [Registered object types](#registered-object-types)
- [Class metadata and virtual functions](#class-metadata-and-virtual-functions)
- [GameData and submodules](#gamedata-and-submodules)
- [BinaryFile](#binaryfile)
- [Function](#function)
- [FunctionInfo](#functioninfo)
- [Address](#address)
- [Errors and lifecycle](#errors-and-lifecycle)
- [Address-backed QAngle examples](#address-backed-qangle-examples)

## Import

Import the names the plugin uses with `require("memory")`.

```js
const { Address, Allocate, DataType, Deallocate } = require("memory");
```

## Address and ownership model

Pass non-negative JavaScript `bigint` values to raw address parameters.
`GetObjectAddress()` extracts the address from an address-backed object.

| Kind | Creation | Ownership |
| --- | --- | --- |
| Raw address | Native modules, scans, symbols, or `Allocate()` | The producing API defines the lifetime and cleanup. |
| Owned `Address` | `new Address(unAddress, true)` | Wrap an allocation you own. A successful `Deallocate()` releases it and clears the wrapper. |
| Borrowing view | `new Address(unAddress)` or `MakeObject(ObjectTypeValue, AddressLike)` | The original owner keeps the storage live. Built-in and custom registered factories follow the live-view contract. |

`NULL` is `0n`. The caller verifies the accessible range and owner lifetime
before using an address. Entity, interface, model and stack addresses
expire with the storage they refer to.

Use `finally` to release an owned allocation when an operation can throw.
The examples attempt each independent release and report failures in order,
including thrown primitive values. If a release fails, its allocation may
still need cleanup.

```js
const { Address, Allocate, Deallocate } = require("memory");

const unAllocationByteCount = 16;
const nCounterOffset = 0n;
const nScaleOffset = 4n;
const nCounterValue = 125;
const flScaleValue = 0.75;
const vecErrors = [];
const unAllocationAddress = Allocate(unAllocationByteCount);
if ((typeof unAllocationAddress !== "bigint") || (unAllocationAddress <= 0n)) {
	throw new Error("Allocate() returned an invalid address.");
}

try {
	const AddressValue = new Address(unAllocationAddress);
	if ((AddressValue.SetInt(nCounterValue, nCounterOffset) !== AddressValue) || (AddressValue.SetFloat(flScaleValue, nScaleOffset) !== AddressValue)) {
		throw new Error("Address.SetInt() or Address.SetFloat() did not return the receiver.");
	}

	if ((AddressValue.GetInt(nCounterOffset) !== nCounterValue) || (AddressValue.GetFloat(nScaleOffset) !== flScaleValue)) {
		throw new Error("Address.GetInt() or Address.GetFloat() disagrees with the written values.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Deallocate(unAllocationAddress) !== true) {
			throw new Error("Deallocate() cleanup failed.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Memory example and cleanup failed.");
}
```

## Public surface

`GameData`, `Helpers` and `Manager` return the same per-context module
objects as their direct `require()` paths. `GameData` and `Helpers` load
with the root module. The first read of the lazy `Manager` getter can
initialize `memory/manager`.

### Classes and constants

| Export | Meaning |
| --- | --- |
| [`BinaryFile`](#binaryfile) | Loaded binary metadata plus symbol/signature address resolution. |
| [`Function`](#function) | Native callable wrapper with a `bigint` function address, calling convention, argument and return types, and optional `this` binding. Exposes `Call` and managed hooks. |
| [`FunctionInfo`](#functioninfo) | Calling convention, argument, return, and virtual-function metadata. |
| [`Address`](#address) | Wrapper for typed storage access, arithmetic, copying, moving, protection, scans and calls. |
| [`Convention`](#convention) | Supported native calling conventions. |
| [`DataType`](#datatype) | Native argument, return, and storage data types. |
| [`Protection`](#protection) | Native page-protection modes. |
| [`Register`](#register) | Canonical x86/x86_64 register names accepted by hook contexts. |
| `NULL` | Null-address sentinel `0n`. |
| `TYPE_SIZES` | Selected architecture's native byte widths. |

### Allocation and registered objects

| Export | Meaning |
| --- | --- |
| `Allocate(unByteCount)` | Returns the `bigint` address of a native allocation of `unByteCount` bytes. |
| `Reallocate(unAddress, unByteCount)` | Resizes an allocation and returns its current `bigint` address, which can differ from `unAddress`. |
| `Deallocate(unAddress)` | Releases the allocation and returns `true` on success. Invalid inputs throw. |
| `AllocateObject(ObjectTypeValue)` | Allocates the registered size and returns the `bigint` address. |
| [`MakeObject(ObjectTypeValue, AddressLike, nAddressOffset = 0n)`](#makeobject) | Construct a non-owning registered object view. |
| `GetObjectAddress(ObjectValue)` | Returns a `bigint` input or the stored address of an address-backed object. `null` and `undefined` return `0n`. |
| `CopyObjectToAddress(SourceValue, DestinationAddressLike, ObjectTypeValue = null, nAddressOffset = 0n)` | Copies the object's native representation and returns the offset-adjusted destination address. |
| `CopyAddressToObject(SourceAddressLike, TargetOrObjectTypeOut, nAddressOffset = 0n)` | Returns a borrowing view for a type argument. For an existing target, copies the native data into it and returns that target. |
| `RegisterObjectType(strObjectTypeName, ObjectTypeConstructor, TypeOptions = {})` | Registers the type and metadata and returns `true`. |
| `ObjectType(strObjectTypeName)` | Returns the registered constructor or `null` for an unknown name. |
| `ObjectTypeInfo(ObjectTypeValue)` | Returns stored metadata, synthesized constructor metadata or `null` when the type cannot be resolved. |
| `ObjectTypeSize(ObjectTypeValue)` | Resolve the registered native byte size. |
| `GetDataTypeSize(strDataType)` | Resolve a `DataType` byte width. |

### Metadata, functions, and submodules

| Export | Meaning |
| --- | --- |
| `GetClass(strObjectTypeName)` | Resolve a registered JavaScript class or throw when the name is unknown. |
| `GetClassName(ObjectTypeValue)` | Resolve its canonical registration name. |
| `GetClassInfo(ObjectTypeValue)` | Return class metadata from the resolved type record. |
| `GetFunctionInfo(ObjectTypeValue, strFunctionName, unFunctionIndex = 0)` | Resolve declared member-function metadata. |
| `GetVirtualFunction(ObjectValue, strFunctionName, unFunctionIndex = 0)` | Bind a declared virtual function to an object address. |
| `GameData` | Exact `require("memory/gamedata")` module object. |
| `Helpers` | Exact `require("memory/helpers")` module object. |
| `Manager` | Exact `require("memory/manager")` module object. |

Each native module exposes the operations supported by the selected SDK.
Check the availability of optional operations before calling them.

## Constants and namespaces

### `DataType`

`DataType` values are canonical type strings. Each storage, call or hook
operation accepts its own set of types.

| Members | Native representation |
| --- | --- |
| `Void` | No value. |
| `Bool` | C++ `bool`. |
| `Char`, `UChar` | C++ `char` and `unsigned char`. |
| `Short`, `UShort` | Signed and unsigned short integers. |
| `Int`, `UInt` | C++ `int` and `unsigned int`. |
| `Long`, `ULong` | C++ `long` and `unsigned long` at the selected ABI's widths. |
| `LongLong`, `ULongLong` | Signed and unsigned 64-bit integers represented by JavaScript `bigint`. |
| `Float`, `Double` | C++ `float` and `double`. |
| `Address` | Native address represented by a JavaScript `bigint`. |
| `String` | Inline null-terminated native text; `Read()` returns a JavaScript string. Native calls marshal text into temporary UTF-8 storage. |
| `StringAddress` | A stored native text address. `Read()` returns the referenced JavaScript string or `null`. |
| `StringArray` | Temporary string argument marshaling. Direct `Read()` and `Write()` reject this type. |

Call arguments of type `String`, `StringAddress` or `StringArray` marshal
one string into temporary UTF-8 storage. Use `Address` to pass an existing
text address as a `bigint`. Use `String` where a return or hook signature
expects text. In callable signatures, `StringAddress` and `StringArray`
are restricted to ordinary call arguments. Direct `Write()` rejects all three text
types. Use byte storage or an owning string API to write text.

### `Convention`

| Member | Use |
| --- | --- |
| `Cdecl` | x86 caller-cleanup free function. |
| `Thiscall` | x86 member function with an implicit object address. |
| `Stdcall` | x86 callee-cleanup function. |
| `Fastcall` | x86 register-argument function. |

On x64, the native call implementation selects the platform ABI.
Use `Cdecl` for free functions and verify the convention for object-bound
calls against the selected binary. Windows x86 member calls normally
use `Thiscall`. Linux x86 member calls normally use `Cdecl` with the object
address as the first native argument. Incorrect conventions can corrupt
registers or the stack.

### `Protection`

`Address.SetProtection()` accepts `Protection.None`, `Protection.Read`,
`Protection.ReadWrite`, `Protection.Execute`, `Protection.ExecuteRead`
and `Protection.ExecuteReadWrite`. It returns a boolean. Restoring a
temporary change requires the original mode from the caller.

### `Register`

`Register` member names have the same uppercase string values. For example,
`Register.EAX === "EAX"`.

| Group | Members |
| --- | --- |
| 8-bit | `AL`, `CL`, `DL`, `BL`, `AH`, `CH`, `DH`, `BH` |
| 16-bit | `AX`, `CX`, `DX`, `BX`, `SP`, `BP`, `SI`, `DI` |
| 32-bit | `EAX`, `ECX`, `EDX`, `EBX`, `ESP`, `EBP`, `ESI`, `EDI` |
| 64-bit | `RAX`, `RCX`, `RDX`, `RBX`, `RSP`, `RBP`, `RSI`, `RDI`, `R8` through `R15` |
| MMX | `MM0` through `MM7` |
| SIMD | `XMM0` through `XMM15` |
| Segments | `CS`, `SS`, `DS`, `ES`, `FS`, `GS` |
| x87 | `ST0` |

The hook context exposes registers for its architecture and call path.
[`memory/hooks`](memory-hooks.md)

Given a captured x86 `Registers` snapshot and `Register` from `memory`, check
for the accumulator with `const bHasAccumulator = Object.hasOwn(Registers, Register.EAX);`.

### `NULL` and `TYPE_SIZES`

`TYPE_SIZES` is a frozen dictionary keyed by canonical type names,
including `DataType.Address`. Its values are native byte widths for the
running build.

```js
const { DataType, GetDataTypeSize, NULL, Register, TYPE_SIZES } = require("memory");

if (Register.EAX !== "EAX") {
	throw new Error("Register.EAX did not expose the canonical register name.");
}

const unAddressByteCount = TYPE_SIZES[DataType.Address];
if ((NULL !== 0n) || (unAddressByteCount !== GetDataTypeSize(DataType.Address))) {
	throw new Error("SourceJS memory type metadata is inconsistent.");
}

if (!Object.isFrozen(TYPE_SIZES) || ![4, 8].includes(unAddressByteCount)) {
	throw new Error("TYPE_SIZES is mutable or has an unsupported address width.");
}
```

## Allocation and object conversion

### Raw allocation lifecycle

`Allocate(unByteCount)` returns a `bigint` address for plugin-owned
storage. `Reallocate(unAddress, unByteCount)` returns the current address
after resizing. It can move the allocation, so retain the returned
address. `Deallocate(unAddress)` releases the allocation and returns
`true` on success. Pass only live allocations you own to the resize and
release operations.

Native readers preserve thrown JavaScript conversion errors, translate
C++ failures and commit outputs after successful validation. Address
and 64-bit integer arguments require lossless `bigint` conversions.
Allocation sizes follow the numeric size contract. The native owner
holds new storage until the address is published. A recoverable
`realloc` failure leaves the original allocation live. V8's
`BigInt::NewFromUnsigned()` constructs the result, and VM heap
exhaustion terminates the runtime.

Byte patterns, numeric protection modes and integer scalar writes
validate converted numbers before narrowing. A finite integer in range
is valid. Fractions, NaN, infinities and out-of-range values throw.
A throwing numeric conversion preserves the exception it raised.

```js
const { Address, Allocate, Deallocate, Reallocate } = require("memory");

const unInitialByteCount = 8;
const unResizedByteCount = 16;
const nCounterOffset = 0n;
const nFirstScaleOffset = 4n;
const nSecondScaleOffset = 8n;
const nCounterValue = 125;
const flFirstScaleValue = 0.5;
const dblSecondScaleValue = 12.25;
const vecErrors = [];
let unAllocationAddress = Allocate(unInitialByteCount);
if ((typeof unAllocationAddress !== "bigint") || (unAllocationAddress <= 0n)) {
	throw new Error("Allocate() returned an invalid address.");
}

try {
	const InitialView = new Address(unAllocationAddress);
	if ((InitialView.SetInt(nCounterValue, nCounterOffset) !== InitialView) || (InitialView.SetFloat(flFirstScaleValue, nFirstScaleOffset) !== InitialView)) {
		throw new Error("Address.SetInt() or Address.SetFloat() did not return the receiver.");
	}

	const unResizedAddress = Reallocate(unAllocationAddress, unResizedByteCount);
	if ((typeof unResizedAddress !== "bigint") || (unResizedAddress <= 0n)) {
		throw new Error("Reallocate() returned an invalid address.");
	}

	unAllocationAddress = unResizedAddress;

	const ResizedView = new Address(unAllocationAddress);
	if (ResizedView.SetDouble(dblSecondScaleValue, nSecondScaleOffset) !== ResizedView) {
		throw new Error("Address.SetDouble() did not return the receiver.");
	}

	if (
		(ResizedView.GetInt(nCounterOffset) !== nCounterValue)
		|| (ResizedView.GetFloat(nFirstScaleOffset) !== flFirstScaleValue)
		|| (ResizedView.GetDouble(nSecondScaleOffset) !== dblSecondScaleValue)
	) {
		throw new Error("Reallocate() did not preserve and extend the allocation correctly.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Deallocate(unAllocationAddress) !== true) {
			throw new Error("Deallocate() cleanup failed.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Memory example and cleanup failed.");
}
```

With the free functions, the caller tracks the current allocation.
`new Address(unAddress, true)` provides an owning wrapper with checked
resize and release methods. [`Address`](#address)

### Registered-size allocations and live views

`AllocateObject(ObjectTypeValue)` allocates
`ObjectTypeSize(ObjectTypeValue)` bytes of raw storage and returns a
`bigint` address. The caller initializes and releases the storage.

#### `MakeObject`

`MakeObject(ObjectTypeValue, AddressLike, nAddressOffset = 0n)` calls the
type's static `CreateFromAddress()` factory with the base address plus
the signed `bigint` byte offset. Built-in factories create borrowing
views. Custom factories must honor the same ownership contract, and the
caller must verify the complete backing range. The factory can have
side effects and throw. `GetObjectAddress(ObjectValue)` extracts a
`bigint` address and returns `0n` for `null` or `undefined`.

`CopyObjectToAddress(SourceValue, DestinationAddressLike, ObjectTypeValue = null, nAddressOffset = 0n)`
writes the representation and returns the offset-adjusted destination
address. `CopyAddressToObject(SourceAddressLike, TargetOrObjectTypeOut, nAddressOffset = 0n)`
returns the existing target after copying into it. If given a type, it
returns a borrowing view of the source.

```js
const { Vector } = require("mathlib");
const {
	AllocateObject,
	CopyObjectToAddress,
	CopyAddressToObject,
	Deallocate,
	GetObjectAddress,
	MakeObject,
} = require("memory");

const vecErrors = [];
const SourceComponents = { X: 128, Y: -64, Z: 32 };
let unTargetAddress = 0n;
const unSourceAddress = AllocateObject(Vector);
if ((typeof unSourceAddress !== "bigint") || (unSourceAddress <= 0n)) {
	throw new Error("AllocateObject() returned an invalid source address.");
}

try {
	unTargetAddress = AllocateObject(Vector);
	if ((typeof unTargetAddress !== "bigint") || (unTargetAddress <= 0n)) {
		throw new Error("AllocateObject() returned an invalid target address.");
	}

	if (CopyObjectToAddress(SourceComponents, unSourceAddress, Vector) !== unSourceAddress) {
		throw new Error("CopyObjectToAddress() returned the wrong destination.");
	}

	const SourceView = MakeObject(Vector, unSourceAddress);
	const ExistingTarget = MakeObject(Vector, unTargetAddress);
	if (CopyAddressToObject(unSourceAddress, ExistingTarget) !== ExistingTarget) {
		throw new Error("CopyAddressToObject() did not preserve target identity.");
	}

	const TargetView = CopyAddressToObject(unTargetAddress, Vector);
	if ((GetObjectAddress(SourceView) !== unSourceAddress) || (GetObjectAddress(TargetView) !== unTargetAddress)) {
		throw new Error("GetObjectAddress() did not preserve the Vector view addresses.");
	}

	if (!TargetView.IsMathStructureEqual([SourceComponents.X, SourceComponents.Y, SourceComponents.Z])) {
		throw new Error("The registered object copy changed the Vector components.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if ((typeof unTargetAddress === "bigint") && (unTargetAddress > 0n) && (Deallocate(unTargetAddress) !== true)) {
			throw new Error("The target Vector allocation was not released.");
		}
	} catch (TargetCleanupError) {
		vecErrors.push(TargetCleanupError);
	}

	try {
		if (Deallocate(unSourceAddress) !== true) {
			throw new Error("The source Vector allocation was not released.");
		}
	} catch (SourceCleanupError) {
		vecErrors.push(SourceCleanupError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Memory example and cleanup failed.");
}
```

All views of an allocation expire when it is released.

### Native type sizes

`GetDataTypeSize(strDataType)` normalizes a type string and returns the
running build's native width in bytes. Use it to size storage for
contiguous values. Structure offsets also depend on the SDK layout
and alignment.

```js
const { DataType, GetDataTypeSize, TYPE_SIZES } = require("memory");

const Layout = {
	AddressByteCount: GetDataTypeSize(DataType.Address),
	DoubleByteCount: GetDataTypeSize(DataType.Double),
	IntegerByteCount: GetDataTypeSize(DataType.Int),
	LongByteCount: GetDataTypeSize(DataType.Long),
};
if (Layout.AddressByteCount !== TYPE_SIZES[DataType.Address]) {
	throw new Error("GetDataTypeSize() does not match TYPE_SIZES[DataType.Address].");
}

if (
	(Layout.DoubleByteCount !== 8)
	|| (Layout.IntegerByteCount !== 4)
	|| ![4, 8].includes(Layout.LongByteCount)
	|| ![4, 8].includes(Layout.AddressByteCount)
) {
	throw new Error("The native scalar layout is not valid for a supported SourceJS architecture.");
}
```

## Registered object types

`RegisterObjectType(strObjectTypeName, ObjectTypeConstructor, TypeOptions = {})`
stores the callable constructor and metadata under a non-empty name in
the current plugin context. A successful registration returns `true`.
Reusing a name replaces that context's record. View creation requires
the constructor's static `CreateFromAddress(unAddress)` factory.

`TypeOptions.Size` defaults to `ObjectTypeConstructor.TypeSize`.
Allocation and copying require a positive safe-integer size in bytes.
An explicit `null` registers the type with size `0`.
`TypeOptions.ClassInfo` defaults to `ObjectTypeConstructor.ClassInfo` and
can describe member functions.

`ObjectType(strObjectTypeName)` returns the constructor or `null` for an
unknown name. `ObjectTypeInfo(ObjectTypeValue)` returns the stored record
for a registered name, constructor or instance. It can synthesize metadata
for an unregistered constructor or instance when the constructor exposes a
callable factory. Unresolved types return `null`, and malformed metadata
can throw.
`ObjectTypeSize(ObjectTypeValue)` throws unless it can resolve a type with
a callable factory and a positive size.

```js
const {
	Address,
	DataType,
	AllocateObject,
	Deallocate,
	GetDataTypeSize,
	MakeObject,
	ObjectType,
	ObjectTypeInfo,
	ObjectTypeSize,
	RegisterObjectType,
} = require("memory");

class SourceJSExampleCounter {
	constructor(unAddress) {
		this.Address = unAddress;
	}

	static CreateFromAddress(unAddress) {
		return new SourceJSExampleCounter(unAddress);
	}

	GetCounterValue() {
		return new Address(this.Address).GetInt();
	}

	SetCounterValue(nCounterValue) {
		const AddressValue = new Address(this.Address);
		if (AddressValue.SetInt(nCounterValue) !== AddressValue) {
			throw new Error("Address.SetInt() did not return the counter's view.");
		}
	}
}

const strTypeName = "SourceJSExampleCounter";
const unCounterByteCount = GetDataTypeSize(DataType.Int);
const bRegistered = RegisterObjectType(strTypeName, SourceJSExampleCounter, { Size: unCounterByteCount });
if (bRegistered !== true) {
	throw new Error("RegisterObjectType() failed to register the counter type.");
}

const nExpectedValue = 42;
const vecErrors = [];
const unCounterAddress = AllocateObject(SourceJSExampleCounter);
if ((typeof unCounterAddress !== "bigint") || (unCounterAddress <= 0n)) {
	throw new Error("AllocateObject() returned an invalid counter address.");
}

try {
	const Counter = MakeObject(SourceJSExampleCounter, unCounterAddress);
	Counter.SetCounterValue(nExpectedValue);

	const TypeInformation = ObjectTypeInfo(SourceJSExampleCounter);
	if ((TypeInformation === null) || (TypeInformation === undefined)) {
		throw new Error("ObjectTypeInfo() did not return the counter record.");
	}

	if (
		(Counter.GetCounterValue() !== nExpectedValue)
		|| (ObjectType(strTypeName) !== SourceJSExampleCounter)
		|| (TypeInformation.Constructor !== SourceJSExampleCounter)
		|| (TypeInformation.Name !== strTypeName)
		|| (TypeInformation.Size !== unCounterByteCount)
		|| (ObjectTypeSize(SourceJSExampleCounter) !== unCounterByteCount)
	) {
		throw new Error("Registered counter metadata is inconsistent.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Deallocate(unCounterAddress) !== true) {
			throw new Error("Deallocate() failed to release the counter allocation.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Memory example and cleanup failed.");
}
```

## Class metadata and virtual functions

`GetClass(strObjectTypeName)` returns a registered constructor and throws
`ReferenceError` on a miss. `GetClassName(ObjectTypeValue)` and
`GetClassInfo(ObjectTypeValue)` accept a registered name, constructor or
instance with the required `CreateFromAddress` factory. Class metadata maps
each function name to an array of overload records.
`GetFunctionInfo(ObjectTypeValue, strFunctionName, unFunctionIndex = 0)`
returns the indexed overload. Unknown names throw `ReferenceError`.
Invalid or out-of-range overload indices throw `RangeError`.

`GetVirtualFunction(ObjectValue, strFunctionName, unFunctionIndex = 0)`
resolves the registered slot from the live object and returns a
`Function` bound to the object's `this` address. Use the shipped or
versioned profile for the selected SDK and verify the object's lifetime
before calling. [`Function`](#function)

The example uses `CBaseClient.ini` when the selected branch provides it
and slot `0` contains a connected client. It binds `CBaseClient::SetName`
and passes the client's existing name.

```js
const { GetServer } = require("engines/server");
const {
	CreateBaseClientFromAddress,
	GetBaseClientType,
	HasBaseClientGameData,
} = require("players/baseclient");
const {
	Function,
	GetClass,
	GetClassInfo,
	GetClassName,
	GetFunctionInfo,
	GetVirtualFunction,
} = require("memory");

const SourceServer = GetServer();
const LiveClient = (HasBaseClientGameData() && (SourceServer.GetAllocatedClientCount() > 0)) ? SourceServer.GetClient(0) : null;
if ((LiveClient !== null) && LiveClient.Connected) {
	const BaseClientType = GetBaseClientType();
	const ClassInformation = GetClassInfo(BaseClientType);
	const SetNameFunctionInformation = GetFunctionInfo(BaseClientType, "SetName");
	const BaseClient = CreateBaseClientFromAddress(LiveClient.Address);
	const SetNameFunction = GetVirtualFunction(BaseClient, "SetName");
	if (
		(GetClass("BaseClient") !== BaseClientType)
		|| (GetClassName(BaseClient) !== "BaseClient")
		|| (ClassInformation.SetName[0] !== SetNameFunctionInformation)
		|| !(SetNameFunction instanceof Function)
		|| (SetNameFunction.ThisObject !== LiveClient.Address)
	) {
		throw new Error("CBaseClient metadata is inconsistent.");
	}

	SetNameFunction.Call(LiveClient.Name);
}
```

## GameData and submodules

The example checks the root submodules' identity and uses `GameData`
to look up an optional client profile for the selected SDK.

```js
const { GameData, Helpers, Manager } = require("memory");
const DirectGameDataModule = require("memory/gamedata");
const DirectHelpersModule = require("memory/helpers");
const DirectManagerModule = require("memory/manager");
const { GetGameDataPaths, HasGameData, LoadGameData } = GameData;

function IsNonEmptyProfilePath(strFilePath) {
	return (typeof strFilePath === "string") && (strFilePath.length > 0);
}

if ((GameData !== DirectGameDataModule) || (Helpers !== DirectHelpersModule) || (Manager !== DirectManagerModule)) {
	throw new Error("Root memory submodules lost their per-context identity.");
}

const strGameDataKind = "client";
const strGameDataFileName = "CBaseClient.ini";
const vecProfilePaths = GetGameDataPaths(strGameDataKind, strGameDataFileName);
if (!Array.isArray(vecProfilePaths) || (vecProfilePaths.length === 0) || !vecProfilePaths.every(IsNonEmptyProfilePath)) {
	throw new Error("CBaseClient GameData paths must be non-empty strings.");
}

if (HasGameData(strGameDataKind, strGameDataFileName)) {
	const Profile = LoadGameData(strGameDataKind, strGameDataFileName);
	if ((Profile === null) || (typeof Profile !== "object") || Array.isArray(Profile)) {
		throw new Error("CBaseClient GameData did not load as an object.");
	}
}
```

Submodule references [`memory/gamedata`](memory-gamedata.md),
[`memory/helpers`](memory-helpers.md) and [`memory/manager`](memory-manager.md).

## BinaryFile

`BinaryFile` selects a loaded module by name and exposes live metadata
and address resolution. Keep the module loaded while using its addresses.
`memory/manager` also provides GameData signature and callable metadata.

| Member | Contract |
| --- | --- |
| `new BinaryFile(strBinaryName)` | Requires a non-empty binary name; metadata is resolved on access and reflects current runtime state. |
| `Name` | Editable module name used by every live metadata lookup. |
| `Information` | Fresh `{ Name, Path, Address, ByteCount }` snapshot or `null`. `Name` is the native file name, such as `server.dll` for the selector `server`. |
| `Address` | `bigint` module base address, or `0n` when the binary is unknown. |
| `ByteCount` | Loaded module size in bytes, or `0` when the binary is unknown. |
| `ResolveBinaryAddress(BinaryIdentifier)` | Returns a `bigint` address, or `null` on a miss. An identifier object's optional `Module` overrides the selected module. |
| `DereferenceBinaryAddress(BinaryIdentifier, nAddressOffset = 0n, unDereferenceCount = 0)` | Applies the signed `bigint` byte offset and follows the requested number of address indirections. A missing or null address returns `0n`. |

### Symbol and signature lookup

`GetBinarySymbol(strBinaryName, strSymbolName)` looks up exports on
Windows. On Linux it uses the dynamic loader and can fall back to the
named module's ELF symbol table. `ScanBinary(strBinaryName, strBytePattern)`
searches one loaded module. Both return a `bigint` address or `null`.
`GetGameDataSignature(strFilePath, strSignatureName)` returns the selected
signature metadata from the file.

The example resolves the `CreateInterface` export, checks an optional Linux
symbol and confirms that a signature made from the loaded `server` header
matches inside the module's reported range.

```js
const { Address } = require("memory");
const { PLATFORM, GetBinary, GetBinarySymbol, ScanBinary } = require("memory/manager");

const unSignatureByteCount = 16;

const ServerBinary = GetBinary("server");
const unCreateInterfaceAddress = GetBinarySymbol("server", "CreateInterface");
if (
	(ServerBinary === null)
	|| (typeof ServerBinary.Address !== "bigint")
	|| (ServerBinary.Address <= 0n)
	|| !Number.isSafeInteger(ServerBinary.ByteCount)
	|| (ServerBinary.ByteCount < unSignatureByteCount)
	|| (typeof unCreateInterfaceAddress !== "bigint")
	|| (unCreateInterfaceAddress <= 0n)
) {
	throw new Error("GetBinary() or GetBinarySymbol() could not inspect the loaded server binary.");
}

const ServerBytes = new Address(ServerBinary.Address);
const vecSignatureByteTokens = [];
for (let unByteOffset = 0; unByteOffset < unSignatureByteCount; unByteOffset += 1) {
	const unByte = ServerBytes.GetUChar(BigInt(unByteOffset));
	vecSignatureByteTokens.push(unByte.toString(16).toUpperCase().padStart(2, "0"));
}

const strSignature = vecSignatureByteTokens.join(" ");
const unSignatureAddress = ScanBinary("server", strSignature);
const unLastMatchAddress = ServerBinary.Address + BigInt(ServerBinary.ByteCount - unSignatureByteCount);
if (
	(typeof unSignatureAddress !== "bigint")
	|| (unSignatureAddress < ServerBinary.Address)
	|| (unSignatureAddress > unLastMatchAddress)
) {
	throw new Error("ScanBinary() returned an address outside the loaded server range.");
}

const unCoreSurfaceAddress = (PLATFORM === "linux") ? GetBinarySymbol("server", "_ZN16CCoreDispSurface4InitEv") : null;
if ((unCoreSurfaceAddress !== null) && ((typeof unCoreSurfaceAddress !== "bigint") || (unCoreSurfaceAddress <= 0n))) {
	throw new Error("GetBinarySymbol() returned an invalid Linux CCoreDispSurface address.");
}
```

Patterns accept hexadecimal bytes separated by spaces or commas, `0xNN`,
literal `\xNN` and `?` or `*` wildcards. Write `"\\x55"` to pass four
characters from JavaScript. JavaScript decodes `"\x55"` to one character.

### `BinaryFile.DereferenceBinaryAddress`

`DereferenceBinaryAddress(BinaryIdentifier, nAddressOffset = 0n, unDereferenceCount = 0)`
accepts a `bigint` address, symbol, supported pattern or selector object.
It validates the `bigint` byte offset and non-negative safe-integer count
before resolving the identifier. A missing or null starting address
returns `0n` before offset arithmetic or memory reads. Invalid identifiers
and malformed patterns can throw. [Selector rules](memory-manager.md#resolvebinaryidentifier)

A nonzero offset is applied once with native signed-range and overflow
checks. The method then follows the stored addresses until it completes
the requested count or reaches `0n`. The caller verifies the range and
lifetime of each slot. This example builds a chain in plugin-owned storage.

```js
const { Address, Allocate, BinaryFile, DataType, Deallocate, GetDataTypeSize } = require("memory");

const ServerBinary = new BinaryFile("server");
const IsNonNullAddress = (unAddress) => (typeof unAddress === "bigint") && (unAddress > 0n);
const unAddressByteCount = GetDataTypeSize(DataType.Address);
const vecErrors = [];
let unFirstAddress = 0n;
let unSecondAddress = 0n;
let unTargetAddress = 0n;

try {
	unFirstAddress = Allocate(unAddressByteCount);
	if (!IsNonNullAddress(unFirstAddress)) {
		throw new Error("Allocate() failed to create address-chain storage.");
	}

	unSecondAddress = Allocate(unAddressByteCount);
	if (!IsNonNullAddress(unSecondAddress)) {
		throw new Error("Allocate() failed to create address-chain storage.");
	}

	unTargetAddress = Allocate(GetDataTypeSize(DataType.Int));
	if (!IsNonNullAddress(unTargetAddress)) {
		throw new Error("Allocate() failed to create address-chain storage.");
	}

	const FirstSlot = new Address(unFirstAddress);
	const SecondSlot = new Address(unSecondAddress);
	if ((FirstSlot.SetAddress(unSecondAddress) !== FirstSlot) || (SecondSlot.SetAddress(unTargetAddress) !== SecondSlot)) {
		throw new Error("Address.SetAddress() did not return the receiver.");
	}

	const unResolvedAddress = ServerBinary.DereferenceBinaryAddress(unFirstAddress, 0n, 2);
	if (unResolvedAddress !== unTargetAddress) {
		throw new Error("The address chain did not resolve to the target allocation.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (IsNonNullAddress(unTargetAddress) && (Deallocate(unTargetAddress) !== true)) {
			throw new Error("The target address-chain allocation was not released.");
		}
	} catch (TargetCleanupError) {
		vecErrors.push(TargetCleanupError);
	}

	try {
		if (IsNonNullAddress(unSecondAddress) && (Deallocate(unSecondAddress) !== true)) {
			throw new Error("The second address-chain allocation was not released.");
		}
	} catch (SecondCleanupError) {
		vecErrors.push(SecondCleanupError);
	}

	try {
		if (IsNonNullAddress(unFirstAddress) && (Deallocate(unFirstAddress) !== true)) {
			throw new Error("The first address-chain allocation was not released.");
		}
	} catch (FirstCleanupError) {
		vecErrors.push(FirstCleanupError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Memory example and cleanup failed.");
}
```

### `BinaryFile.ResolveBinaryAddress`

`ResolveBinaryAddress(BinaryIdentifier)` uses this instance's binary name
when calling `memory/manager.ResolveBinaryIdentifier`. A selector can
override it with `Module`. Missing or unresolved identifiers return
`null`. Number addresses and malformed selector objects throw.
Pass selected GameData records that match the selector shape.
[`ResolveBinaryIdentifier`](memory-manager.md#resolvebinaryidentifier)

```js
const { BinaryFile } = require("memory");

const ServerBinary = new BinaryFile("server");
const BinaryInformation = ServerBinary.Information;
const unCreateInterfaceAddress = ServerBinary.ResolveBinaryAddress("CreateInterface");
if ((BinaryInformation === null) || (unCreateInterfaceAddress === null)) {
	throw new Error("The loaded server binary does not expose CreateInterface.");
}

if (
	(typeof BinaryInformation.Name !== "string")
	|| (BinaryInformation.Name.length === 0)
	|| (typeof BinaryInformation.Path !== "string")
	|| (BinaryInformation.Path.length === 0)
	|| (typeof BinaryInformation.Address !== "bigint")
	|| (BinaryInformation.Address <= 0n)
	|| (ServerBinary.Address !== BinaryInformation.Address)
	|| !Number.isSafeInteger(BinaryInformation.ByteCount)
	|| (BinaryInformation.ByteCount <= 0)
	|| (ServerBinary.ByteCount !== BinaryInformation.ByteCount)
	|| (typeof unCreateInterfaceAddress !== "bigint")
	|| (unCreateInterfaceAddress <= 0n)
) {
	throw new Error("BinaryFile metadata or symbol resolution is inconsistent.");
}
```

## Function

`Function` extends `Address` with native call configuration and managed
hook registration.

`new Function(unFunctionAddress = 0n, strCallingConvention = Convention.Cdecl, vecArgumentTypes = [], strReturnType = DataType.Void, ReturnConverter = null, ThisObject = null, vecSignatureArgumentTypes = null)`
constructs the wrapper. Supply a live function address with the target
ABI before calling or registering a hook.

| Member | Contract |
| --- | --- |
| `ArgumentTypes` | Normalized values used to encode JavaScript call arguments. |
| `SignatureArgumentTypes` | Normalized native signature exposed to `memory/hooks`; defaults to `ArgumentTypes`. |
| `ReturnType` | Normalized native return data type. |
| `ReturnConverter` | Optional function applied to the native result. |
| [`Convention`](#convention) | Exact calling convention. |
| `ThisObject` | Bound `bigint` context address, or `null` for an unbound function. |
| `Call(...vecArgumentValues)` | Encodes the arguments and returns the native result or `ReturnConverter`'s result. |
| `Hook` | Current native hook handle or `null`. Failed native rollback can leave a handle to remove. |
| `Options` | Fresh shallow snapshot `{ Address, Arguments, Convention, ReturnType, ThisObject }`. `Arguments` references `SignatureArgumentTypes`. `ThisObject` can be `null`. |

```js
const { Address, Convention, DataType, Function, NULL } = require("memory");
const { GetAllInterfaceNames, GetInterfaceRecord } = require("interfaces");
const { GetBinarySymbol } = require("memory/manager");

const IsServerGameDLLInterfaceName = (strInterfaceName) => strInterfaceName.startsWith("ServerGameDLL");
const CreateInterfaceView = (unInterfaceAddress) => new Address(unInterfaceAddress);
const unCreateInterfaceAddress = GetBinarySymbol("server", "CreateInterface");
const vecInterfaceNames = GetAllInterfaceNames();
const strInterfaceName = vecInterfaceNames.find(IsServerGameDLLInterfaceName);
if ((typeof unCreateInterfaceAddress !== "bigint") || (unCreateInterfaceAddress <= 0n) || (strInterfaceName === undefined)) {
	throw new Error("GetBinarySymbol() or GetAllInterfaceNames() could not resolve ServerGameDLL.");
}

const InterfaceRecord = GetInterfaceRecord(strInterfaceName);
if (
	(InterfaceRecord === null)
	|| (InterfaceRecord === undefined)
	|| (typeof InterfaceRecord.Address !== "bigint")
	|| (InterfaceRecord.Address <= 0n)
) {
	throw new Error("GetInterfaceRecord() did not return ServerGameDLL.");
}

const CreateInterface = new Function(unCreateInterfaceAddress, Convention.Cdecl, [DataType.String, DataType.Address], DataType.Address, CreateInterfaceView);
if (
	(CreateInterface.ArgumentTypes.length !== 2)
	|| (CreateInterface.SignatureArgumentTypes.length !== 2)
	|| (CreateInterface.ReturnType !== DataType.Address)
	|| (CreateInterface.Convention !== Convention.Cdecl)
	|| (CreateInterface.ThisObject !== null)
	|| (CreateInterface.Hook !== null)
) {
	throw new Error("Function configuration is inconsistent.");
}

const Options = CreateInterface.Options;
if (
	(Options.Address !== unCreateInterfaceAddress)
	|| (Options.Arguments !== CreateInterface.SignatureArgumentTypes)
	|| (Options.Convention !== Convention.Cdecl)
	|| (Options.ReturnType !== DataType.Address)
	|| (Options.ThisObject !== null)
) {
	throw new Error("Function hook options are inconsistent.");
}

const InterfaceView = CreateInterface.Call(strInterfaceName, NULL);
if (!(InterfaceView instanceof Address) || (InterfaceView.Address !== InterfaceRecord.Address) || (InterfaceView.Owned !== false)) {
	throw new Error("Function return conversion did not create the expected borrowing view.");
}
```

### `Function.AddHook`

`AddHook(unHookTypeValue, HookCallback)` registers a function as
`HookType.Pre` or `HookType.Post`. It returns `true` when registration
succeeds. The example runs on the server thread with exclusive use of
the `CreateInterface` hook target.

`AddHook()` caches the handle from `memory/hooks.CreateFunctionHook()`
before registering the callback. The native result's `Created` flag says
whether that call created the record. Only a hook created in the current
registration attempt is eligible for automatic rollback. A failed
registration against a reused hook keeps its handle and other callbacks.

After a registration exception, eligible native rollback runs once.
If rollback also fails, `AggregateError.errors` contains the registration
failure followed by the rollback failure. In the status-return path, a
failed registration returns `false` unless eligible removal throws.
Successful rollback clears the cached handle. An unconfirmed removal
leaves the handle cached. Inspect the live hook list when native state
matters.

Parameterless `RemoveHook()` removes the entire record and all its
callbacks. Use callback-specific removal on shared hooks. Run the
examples below with exclusive use of their target. They attempt callback
and native removal independently and preserve operation and cleanup
failures in order, including cleanup of a retained handle after a
registration failure.

```js
const { Convention, DataType, Function, NULL } = require("memory");
const { GetAllInterfaceNames, GetInterfaceRecord } = require("interfaces");
const { GetHookList, HookType } = require("memory/hooks");
const { GetBinarySymbol } = require("memory/manager");

const IsServerGameDLLInterfaceName = (strInterfaceName) => strInterfaceName.startsWith("ServerGameDLL");
const unCreateInterfaceAddress = GetBinarySymbol("server", "CreateInterface");
const vecInterfaceNames = GetAllInterfaceNames();
const strInterfaceName = vecInterfaceNames.find(IsServerGameDLLInterfaceName);
if ((typeof unCreateInterfaceAddress !== "bigint") || (unCreateInterfaceAddress <= 0n) || (strInterfaceName === undefined)) {
	throw new Error("GetBinarySymbol() or GetAllInterfaceNames() could not resolve ServerGameDLL.");
}

const InterfaceRecord = GetInterfaceRecord(strInterfaceName);
if (
	(InterfaceRecord === null)
	|| (InterfaceRecord === undefined)
	|| (typeof InterfaceRecord.Address !== "bigint")
	|| (InterfaceRecord.Address <= 0n)
) {
	throw new Error("GetInterfaceRecord() did not return ServerGameDLL.");
}

if (GetHookList().some((Record) => Record.Address === unCreateInterfaceAddress)) {
	throw new Error("The AddHook example requires an unused target.");
}

const unExpectedInterfaceAddress = InterfaceRecord.Address;
const CreateInterfaceCallable = new Function(unCreateInterfaceAddress, Convention.Cdecl, [DataType.String, DataType.Address], DataType.Address);
let unPreHookCallbackCount = 0;

function OnCreateInterfacePreHookCallback(FunctionHookPayload) {
	if ((FunctionHookPayload.Arguments[0] !== strInterfaceName) || (FunctionHookPayload.Arguments[1] !== NULL)) {
		throw new Error("CreateInterface pre-hook received unexpected arguments.");
	}

	unPreHookCallbackCount += 1;
}

const vecErrors = [];
let bPreHookRegistered = false;

try {
	bPreHookRegistered = CreateInterfaceCallable.AddHook(HookType.Pre, OnCreateInterfacePreHookCallback);
	if (bPreHookRegistered !== true) {
		throw new Error("AddHook() failed to register the CreateInterface pre-hook.");
	}

	const unInterfaceAddress = CreateInterfaceCallable.Call(strInterfaceName, NULL);
	if ((unInterfaceAddress !== unExpectedInterfaceAddress) || (unPreHookCallbackCount !== 1)) {
		throw new Error("CreateInterface did not return the interface after one matching pre-hook callback.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (CreateInterfaceCallable.Hook !== null) {
			const bCallbackRemoved = CreateInterfaceCallable.RemoveHook(HookType.Pre, OnCreateInterfacePreHookCallback);
			if ((bCallbackRemoved !== true) && (bPreHookRegistered || (bCallbackRemoved !== false))) {
				throw new Error("The example's callback could not be removed.");
			}
		}
	} catch (CallbackCleanupError) {
		vecErrors.push(CallbackCleanupError);
	}

	try {
		if ((CreateInterfaceCallable.Hook !== null) && (CreateInterfaceCallable.RemoveHook() !== true)) {
			throw new Error("The example's native hook could not be removed.");
		}
	} catch (NativeCleanupError) {
		vecErrors.push(NativeCleanupError);
	}

	try {
		if (
			(CreateInterfaceCallable.Hook !== null)
			|| CreateInterfaceCallable.IsHooked()
			|| GetHookList().some((Record) => Record.Address === unCreateInterfaceAddress)
		) {
			throw new Error("The callable still owns an unconfirmed native hook after cleanup.");
		}
	} catch (VerificationError) {
		vecErrors.push(VerificationError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Function hook example and cleanup failed.");
}
```

### `Function.AddPostHook`

`AddPostHook(HookCallback)` delegates to `AddHook(HookType.Post, HookCallback)`
and returns its registration result. The post callback receives the
native `ReturnValue` before any JavaScript return converter is applied.
[`AddHook`](#functionaddhook)

```js
const { Convention, DataType, Function, NULL } = require("memory");
const { GetAllInterfaceNames, GetInterfaceRecord } = require("interfaces");
const { GetHookList } = require("memory/hooks");
const { GetBinarySymbol } = require("memory/manager");

const IsServerGameDLLInterfaceName = (strInterfaceName) => strInterfaceName.startsWith("ServerGameDLL");
const unCreateInterfaceAddress = GetBinarySymbol("server", "CreateInterface");
const vecInterfaceNames = GetAllInterfaceNames();
const strInterfaceName = vecInterfaceNames.find(IsServerGameDLLInterfaceName);
if ((typeof unCreateInterfaceAddress !== "bigint") || (unCreateInterfaceAddress <= 0n) || (strInterfaceName === undefined)) {
	throw new Error("GetBinarySymbol() or GetAllInterfaceNames() could not resolve ServerGameDLL.");
}

const InterfaceRecord = GetInterfaceRecord(strInterfaceName);
if (
	(InterfaceRecord === null)
	|| (InterfaceRecord === undefined)
	|| (typeof InterfaceRecord.Address !== "bigint")
	|| (InterfaceRecord.Address <= 0n)
) {
	throw new Error("GetInterfaceRecord() did not return ServerGameDLL.");
}

if (GetHookList().some((Record) => Record.Address === unCreateInterfaceAddress)) {
	throw new Error("The AddPostHook example requires an unused target.");
}

const unExpectedInterfaceAddress = InterfaceRecord.Address;
const CreateInterfaceCallable = new Function(unCreateInterfaceAddress, Convention.Cdecl, [DataType.String, DataType.Address], DataType.Address);
let unPostHookCallbackCount = 0;

function OnCreateInterfacePostHookCallback(FunctionHookPayload) {
	if (FunctionHookPayload.ReturnValue !== unExpectedInterfaceAddress) {
		throw new Error("CreateInterface post-hook observed the wrong return value.");
	}

	unPostHookCallbackCount += 1;
}

const vecErrors = [];
let bPostHookRegistered = false;

try {
	bPostHookRegistered = CreateInterfaceCallable.AddPostHook(OnCreateInterfacePostHookCallback);
	if (bPostHookRegistered !== true) {
		throw new Error("AddPostHook() failed to register the CreateInterface post-hook.");
	}

	const unInterfaceAddress = CreateInterfaceCallable.Call(strInterfaceName, NULL);
	if ((unInterfaceAddress !== unExpectedInterfaceAddress) || (unPostHookCallbackCount !== 1)) {
		throw new Error("CreateInterface post-hook was not dispatched exactly once.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (CreateInterfaceCallable.Hook !== null) {
			const bCallbackRemoved = CreateInterfaceCallable.RemovePostHook(OnCreateInterfacePostHookCallback);
			if ((bCallbackRemoved !== true) && (bPostHookRegistered || (bCallbackRemoved !== false))) {
				throw new Error("The example's callback could not be removed.");
			}
		}
	} catch (CallbackCleanupError) {
		vecErrors.push(CallbackCleanupError);
	}

	try {
		if ((CreateInterfaceCallable.Hook !== null) && (CreateInterfaceCallable.RemoveHook() !== true)) {
			throw new Error("The example's native hook could not be removed.");
		}
	} catch (NativeCleanupError) {
		vecErrors.push(NativeCleanupError);
	}

	try {
		if (
			(CreateInterfaceCallable.Hook !== null)
			|| CreateInterfaceCallable.IsHooked()
			|| GetHookList().some((Record) => Record.Address === unCreateInterfaceAddress)
		) {
			throw new Error("The callable still owns an unconfirmed native hook after cleanup.");
		}
	} catch (VerificationError) {
		vecErrors.push(VerificationError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Function hook example and cleanup failed.");
}
```

### `Function.AddPreHook`

`AddPreHook(HookCallback)` delegates to `AddHook(HookType.Pre, HookCallback)`
and returns its registration result. The callback receives the decoded
`Arguments` before native dispatch. [`AddHook`](#functionaddhook)

```js
const { Convention, DataType, Function, NULL } = require("memory");
const { GetAllInterfaceNames, GetInterfaceRecord } = require("interfaces");
const { GetHookList } = require("memory/hooks");
const { GetBinarySymbol } = require("memory/manager");

const IsServerGameDLLInterfaceName = (strInterfaceName) => strInterfaceName.startsWith("ServerGameDLL");
const unCreateInterfaceAddress = GetBinarySymbol("server", "CreateInterface");
const vecInterfaceNames = GetAllInterfaceNames();
const strInterfaceName = vecInterfaceNames.find(IsServerGameDLLInterfaceName);
if ((typeof unCreateInterfaceAddress !== "bigint") || (unCreateInterfaceAddress <= 0n) || (strInterfaceName === undefined)) {
	throw new Error("GetBinarySymbol() or GetAllInterfaceNames() could not resolve ServerGameDLL.");
}

const InterfaceRecord = GetInterfaceRecord(strInterfaceName);
if (
	(InterfaceRecord === null)
	|| (InterfaceRecord === undefined)
	|| (typeof InterfaceRecord.Address !== "bigint")
	|| (InterfaceRecord.Address <= 0n)
) {
	throw new Error("GetInterfaceRecord() did not return ServerGameDLL.");
}

if (GetHookList().some((Record) => Record.Address === unCreateInterfaceAddress)) {
	throw new Error("The AddPreHook example requires an unused target.");
}

const unExpectedInterfaceAddress = InterfaceRecord.Address;
const CreateInterfaceCallable = new Function(unCreateInterfaceAddress, Convention.Cdecl, [DataType.String, DataType.Address], DataType.Address);
let unPreHookCallbackCount = 0;

function OnCreateInterfacePreHookCallback(FunctionHookPayload) {
	if ((FunctionHookPayload.Arguments[0] !== strInterfaceName) || (FunctionHookPayload.Arguments[1] !== NULL)) {
		throw new Error("CreateInterface pre-hook received unexpected arguments.");
	}

	unPreHookCallbackCount += 1;
}

const vecErrors = [];
let bPreHookRegistered = false;

try {
	bPreHookRegistered = CreateInterfaceCallable.AddPreHook(OnCreateInterfacePreHookCallback);
	if (bPreHookRegistered !== true) {
		throw new Error("AddPreHook() failed to register the CreateInterface pre-hook.");
	}

	const unInterfaceAddress = CreateInterfaceCallable.Call(strInterfaceName, NULL);
	if ((unInterfaceAddress !== unExpectedInterfaceAddress) || (unPreHookCallbackCount !== 1)) {
		throw new Error("CreateInterface pre-hook was not dispatched exactly once.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (CreateInterfaceCallable.Hook !== null) {
			const bCallbackRemoved = CreateInterfaceCallable.RemovePreHook(OnCreateInterfacePreHookCallback);
			if ((bCallbackRemoved !== true) && (bPreHookRegistered || (bCallbackRemoved !== false))) {
				throw new Error("The example's callback could not be removed.");
			}
		}
	} catch (CallbackCleanupError) {
		vecErrors.push(CallbackCleanupError);
	}

	try {
		if ((CreateInterfaceCallable.Hook !== null) && (CreateInterfaceCallable.RemoveHook() !== true)) {
			throw new Error("The example's native hook could not be removed.");
		}
	} catch (NativeCleanupError) {
		vecErrors.push(NativeCleanupError);
	}

	try {
		if (
			(CreateInterfaceCallable.Hook !== null)
			|| CreateInterfaceCallable.IsHooked()
			|| GetHookList().some((Record) => Record.Address === unCreateInterfaceAddress)
		) {
			throw new Error("The callable still owns an unconfirmed native hook after cleanup.");
		}
	} catch (VerificationError) {
		vecErrors.push(VerificationError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Function hook example and cleanup failed.");
}
```

### `Function.Call`

`Call(...vecArgumentValues)` marshals arguments using `ArgumentTypes`,
invokes the address with the declared convention, decodes `ReturnType`
and applies `ReturnConverter` when supplied. The binding preserves
pending JavaScript exceptions and translates C++ failures. A native
`null` without an exception is a value and reaches the converter.
Verify the address, ABI and lifetime before invoking a native function.

Recognized arguments become `{ Type, Value }` descriptors with normalized
type names. Signed and unsigned 64-bit integers remain exact `bigint`
values. String types marshal temporary text. Other argument values pass
through unchanged. The example uses the loaded `CreateInterface`
factory's `void*(char const*, int*)` signature and checks its result against
the interface registry.

```js
const { Convention, DataType, Function, NULL } = require("memory");
const { GetAllInterfaceNames, GetInterfaceRecord } = require("interfaces");
const { GetBinarySymbol } = require("memory/manager");

const IsServerGameDLLInterfaceName = (strInterfaceName) => strInterfaceName.startsWith("ServerGameDLL");
const unCreateInterfaceAddress = GetBinarySymbol("server", "CreateInterface");
const vecInterfaceNames = GetAllInterfaceNames();
const strInterfaceName = vecInterfaceNames.find(IsServerGameDLLInterfaceName);
if ((typeof unCreateInterfaceAddress !== "bigint") || (unCreateInterfaceAddress <= 0n) || (strInterfaceName === undefined)) {
	throw new Error("GetBinarySymbol() or GetAllInterfaceNames() could not resolve ServerGameDLL.");
}

const InterfaceRecord = GetInterfaceRecord(strInterfaceName);
if (
	(InterfaceRecord === null)
	|| (InterfaceRecord === undefined)
	|| (typeof InterfaceRecord.Address !== "bigint")
	|| (InterfaceRecord.Address <= 0n)
) {
	throw new Error("GetInterfaceRecord() did not return ServerGameDLL.");
}

const CreateInterfaceCallable = new Function(unCreateInterfaceAddress, Convention.Cdecl, [DataType.String, DataType.Address], DataType.Address);
const unInterfaceAddress = CreateInterfaceCallable.Call(strInterfaceName, NULL);
if (unInterfaceAddress !== InterfaceRecord.Address) {
	throw new Error("CreateInterface returned an unexpected interface address.");
}
```

### `Function.IsCallable`

`IsCallable()` returns `true` for a nonzero address and `false` for `0n`.
The caller still verifies page accessibility and the target ABI.

```js
const { Convention, DataType, Function, NULL } = require("memory");
const { GetBinarySymbol } = require("memory/manager");

const unCreateInterfaceAddress = GetBinarySymbol("server", "CreateInterface");
if ((typeof unCreateInterfaceAddress !== "bigint") || (unCreateInterfaceAddress <= 0n)) {
	throw new Error("GetBinarySymbol() did not resolve CreateInterface.");
}

const CreateInterfaceCallable = new Function(unCreateInterfaceAddress, Convention.Cdecl, [DataType.String, DataType.Address], DataType.Address);
const NullCallable = new Function(NULL);
if ((CreateInterfaceCallable.IsCallable() !== true) || (NullCallable.IsCallable() !== false)) {
	throw new Error("IsCallable() reported inconsistent address state.");
}
```

### `Function.IsHooked`

`IsHooked()` returns whether the wrapper has a cached hook handle.
Removing one callback leaves that handle in place. Successful
parameterless `RemoveHook()` clears it. Query the native hook list
to confirm whether the record is still present.

```js
const { Convention, DataType, Function } = require("memory");
const { GetHookList } = require("memory/hooks");
const { GetBinarySymbol } = require("memory/manager");

const unCreateInterfaceAddress = GetBinarySymbol("server", "CreateInterface");
if ((typeof unCreateInterfaceAddress !== "bigint") || (unCreateInterfaceAddress <= 0n)) {
	throw new Error("GetBinarySymbol() did not resolve CreateInterface.");
}

if (GetHookList().some((Record) => Record.Address === unCreateInterfaceAddress)) {
	throw new Error("The IsHooked example requires an unused target.");
}

const CreateInterfaceHookCallback = () => undefined;
const CreateInterfaceCallable = new Function(unCreateInterfaceAddress, Convention.Cdecl, [DataType.String, DataType.Address], DataType.Address);
if (CreateInterfaceCallable.IsHooked() !== false) {
	throw new Error("A new Function unexpectedly owns a hook.");
}

const vecErrors = [];
let bPreHookRegistered = false;

try {
	bPreHookRegistered = CreateInterfaceCallable.AddPreHook(CreateInterfaceHookCallback);
	if (bPreHookRegistered !== true) {
		throw new Error("AddPreHook() failed to register the CreateInterface hook.");
	}

	if (CreateInterfaceCallable.IsHooked() !== true) {
		throw new Error("The Function did not retain its native hook handle.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (CreateInterfaceCallable.Hook !== null) {
			const bCallbackRemoved = CreateInterfaceCallable.RemovePreHook(CreateInterfaceHookCallback);
			if ((bCallbackRemoved !== true) && (bPreHookRegistered || (bCallbackRemoved !== false))) {
				throw new Error("The example's callback could not be removed.");
			}
		}
	} catch (CallbackCleanupError) {
		vecErrors.push(CallbackCleanupError);
	}

	try {
		if ((CreateInterfaceCallable.Hook !== null) && (CreateInterfaceCallable.RemoveHook() !== true)) {
			throw new Error("The example's native hook could not be removed.");
		}
	} catch (NativeCleanupError) {
		vecErrors.push(NativeCleanupError);
	}

	try {
		if (
			(CreateInterfaceCallable.Hook !== null)
			|| (CreateInterfaceCallable.IsHooked() !== false)
			|| GetHookList().some((Record) => Record.Address === unCreateInterfaceAddress)
		) {
			throw new Error("The callable still owns an unconfirmed native hook after cleanup.");
		}
	} catch (VerificationError) {
		vecErrors.push(VerificationError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Function hook example and cleanup failed.");
}
```

### `Function.RemoveHook`

`RemoveHook(unHookTypeValue = null, HookCallback = null)` removes one
callback when given `HookType.Pre` or `HookType.Post` and the registered
function. A partial or invalid pair throws. The callback form returns
the removal status and keeps the handle.

The parameterless form removes the native hook and all callbacks.
Successful removal clears the wrapper's handle. It returns `false` for
an absent handle or a failed native removal status. Thrown native
errors propagate.

```js
const { Convention, DataType, Function, NULL } = require("memory");
const { GetAllInterfaceNames, GetInterfaceRecord } = require("interfaces");
const { GetHookList, HookType } = require("memory/hooks");
const { GetBinarySymbol } = require("memory/manager");

const IsServerGameDLLInterfaceName = (strInterfaceName) => strInterfaceName.startsWith("ServerGameDLL");
const unCreateInterfaceAddress = GetBinarySymbol("server", "CreateInterface");
const vecInterfaceNames = GetAllInterfaceNames();
const strInterfaceName = vecInterfaceNames.find(IsServerGameDLLInterfaceName);
if ((typeof unCreateInterfaceAddress !== "bigint") || (unCreateInterfaceAddress <= 0n) || (strInterfaceName === undefined)) {
	throw new Error("GetBinarySymbol() or GetAllInterfaceNames() could not resolve ServerGameDLL.");
}

const InterfaceRecord = GetInterfaceRecord(strInterfaceName);
if (
	(InterfaceRecord === null)
	|| (InterfaceRecord === undefined)
	|| (typeof InterfaceRecord.Address !== "bigint")
	|| (InterfaceRecord.Address <= 0n)
) {
	throw new Error("GetInterfaceRecord() did not return ServerGameDLL.");
}

if (GetHookList().some((Record) => Record.Address === unCreateInterfaceAddress)) {
	throw new Error("The RemoveHook example requires an unused target.");
}

const unExpectedInterfaceAddress = InterfaceRecord.Address;
const CreateInterfaceCallable = new Function(unCreateInterfaceAddress, Convention.Cdecl, [DataType.String, DataType.Address], DataType.Address);
let unPreHookCallbackCount = 0;

function OnCreateInterfacePreHookCallback() {
	unPreHookCallbackCount += 1;
}

const vecErrors = [];
let bPreHookRegistered = false;
let bCallbackRemovalAttempted = false;

try {
	bPreHookRegistered = CreateInterfaceCallable.AddHook(HookType.Pre, OnCreateInterfacePreHookCallback);
	if (bPreHookRegistered !== true) {
		throw new Error("AddHook() failed to register the CreateInterface pre-hook.");
	}

	bCallbackRemovalAttempted = true;

	if (CreateInterfaceCallable.RemoveHook(HookType.Pre, OnCreateInterfacePreHookCallback) !== true) {
		throw new Error("The registered pre-hook callback was not removed.");
	}

	if (CreateInterfaceCallable.IsHooked() !== true) {
		throw new Error("Removing one callback cleared the native handle.");
	}

	if (CreateInterfaceCallable.Call(strInterfaceName, NULL) !== unExpectedInterfaceAddress) {
		throw new Error("CreateInterface returned an unexpected interface address.");
	}

	if (unPreHookCallbackCount !== 0) {
		throw new Error("A removed hook callback was invoked.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (!bCallbackRemovalAttempted && (CreateInterfaceCallable.Hook !== null)) {
			const bCallbackRemoved = CreateInterfaceCallable.RemoveHook(HookType.Pre, OnCreateInterfacePreHookCallback);
			if ((bCallbackRemoved !== true) && (bPreHookRegistered || (bCallbackRemoved !== false))) {
				throw new Error("The example's callback could not be removed.");
			}
		}
	} catch (CallbackCleanupError) {
		vecErrors.push(CallbackCleanupError);
	}

	try {
		if ((CreateInterfaceCallable.Hook !== null) && (CreateInterfaceCallable.RemoveHook() !== true)) {
			throw new Error("The example's native hook could not be removed.");
		}
	} catch (NativeCleanupError) {
		vecErrors.push(NativeCleanupError);
	}

	try {
		if (
			(CreateInterfaceCallable.Hook !== null)
			|| (CreateInterfaceCallable.IsHooked() !== false)
			|| GetHookList().some((Record) => Record.Address === unCreateInterfaceAddress)
		) {
			throw new Error("The callable still owns an unconfirmed native hook after cleanup.");
		}
	} catch (VerificationError) {
		vecErrors.push(VerificationError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Function hook example and cleanup failed.");
}
```

### `Function.RemovePostHook`

`RemovePostHook(HookCallback)` removes the exact post-callback and returns
the removal status. A non-function argument throws `TypeError`. The
wrapper retains its native handle for other callbacks.

```js
const { Convention, DataType, Function, NULL } = require("memory");
const { GetAllInterfaceNames, GetInterfaceRecord } = require("interfaces");
const { GetHookList } = require("memory/hooks");
const { GetBinarySymbol } = require("memory/manager");

const IsServerGameDLLInterfaceName = (strInterfaceName) => strInterfaceName.startsWith("ServerGameDLL");
const unCreateInterfaceAddress = GetBinarySymbol("server", "CreateInterface");
const vecInterfaceNames = GetAllInterfaceNames();
const strInterfaceName = vecInterfaceNames.find(IsServerGameDLLInterfaceName);
if ((typeof unCreateInterfaceAddress !== "bigint") || (unCreateInterfaceAddress <= 0n) || (strInterfaceName === undefined)) {
	throw new Error("GetBinarySymbol() or GetAllInterfaceNames() could not resolve ServerGameDLL.");
}

const InterfaceRecord = GetInterfaceRecord(strInterfaceName);
if (
	(InterfaceRecord === null)
	|| (InterfaceRecord === undefined)
	|| (typeof InterfaceRecord.Address !== "bigint")
	|| (InterfaceRecord.Address <= 0n)
) {
	throw new Error("GetInterfaceRecord() did not return ServerGameDLL.");
}

if (GetHookList().some((Record) => Record.Address === unCreateInterfaceAddress)) {
	throw new Error("The RemovePostHook example requires an unused target.");
}

const unExpectedInterfaceAddress = InterfaceRecord.Address;
const CreateInterfaceCallable = new Function(unCreateInterfaceAddress, Convention.Cdecl, [DataType.String, DataType.Address], DataType.Address);
let unPostHookCallbackCount = 0;

function OnCreateInterfacePostHookCallback() {
	unPostHookCallbackCount += 1;
}

const vecErrors = [];
let bPostHookRegistered = false;
let bCallbackRemovalAttempted = false;

try {
	bPostHookRegistered = CreateInterfaceCallable.AddPostHook(OnCreateInterfacePostHookCallback);
	if (bPostHookRegistered !== true) {
		throw new Error("AddPostHook() failed to register the CreateInterface post-hook.");
	}

	bCallbackRemovalAttempted = true;

	if (CreateInterfaceCallable.RemovePostHook(OnCreateInterfacePostHookCallback) !== true) {
		throw new Error("The registered post-hook callback was not removed.");
	}

	if (CreateInterfaceCallable.Call(strInterfaceName, NULL) !== unExpectedInterfaceAddress) {
		throw new Error("CreateInterface returned an unexpected interface address.");
	}

	if (unPostHookCallbackCount !== 0) {
		throw new Error("A removed post-hook callback was invoked.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (!bCallbackRemovalAttempted && (CreateInterfaceCallable.Hook !== null)) {
			const bCallbackRemoved = CreateInterfaceCallable.RemovePostHook(OnCreateInterfacePostHookCallback);
			if ((bCallbackRemoved !== true) && (bPostHookRegistered || (bCallbackRemoved !== false))) {
				throw new Error("The example's callback could not be removed.");
			}
		}
	} catch (CallbackCleanupError) {
		vecErrors.push(CallbackCleanupError);
	}

	try {
		if ((CreateInterfaceCallable.Hook !== null) && (CreateInterfaceCallable.RemoveHook() !== true)) {
			throw new Error("The example's native hook could not be removed.");
		}
	} catch (NativeCleanupError) {
		vecErrors.push(NativeCleanupError);
	}

	try {
		if (
			(CreateInterfaceCallable.Hook !== null)
			|| (CreateInterfaceCallable.IsHooked() !== false)
			|| GetHookList().some((Record) => Record.Address === unCreateInterfaceAddress)
		) {
			throw new Error("The callable still owns an unconfirmed native hook after cleanup.");
		}
	} catch (VerificationError) {
		vecErrors.push(VerificationError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Function hook example and cleanup failed.");
}
```

### `Function.RemovePreHook`

`RemovePreHook(HookCallback)` removes the exact pre-callback and returns
the removal status. A non-function argument throws `TypeError`. The
wrapper retains its native handle for other callbacks.

```js
const { Convention, DataType, Function, NULL } = require("memory");
const { GetAllInterfaceNames, GetInterfaceRecord } = require("interfaces");
const { GetHookList } = require("memory/hooks");
const { GetBinarySymbol } = require("memory/manager");

const IsServerGameDLLInterfaceName = (strInterfaceName) => strInterfaceName.startsWith("ServerGameDLL");
const unCreateInterfaceAddress = GetBinarySymbol("server", "CreateInterface");
const vecInterfaceNames = GetAllInterfaceNames();
const strInterfaceName = vecInterfaceNames.find(IsServerGameDLLInterfaceName);
if ((typeof unCreateInterfaceAddress !== "bigint") || (unCreateInterfaceAddress <= 0n) || (strInterfaceName === undefined)) {
	throw new Error("GetBinarySymbol() or GetAllInterfaceNames() could not resolve ServerGameDLL.");
}

const InterfaceRecord = GetInterfaceRecord(strInterfaceName);
if (
	(InterfaceRecord === null)
	|| (InterfaceRecord === undefined)
	|| (typeof InterfaceRecord.Address !== "bigint")
	|| (InterfaceRecord.Address <= 0n)
) {
	throw new Error("GetInterfaceRecord() did not return ServerGameDLL.");
}

if (GetHookList().some((Record) => Record.Address === unCreateInterfaceAddress)) {
	throw new Error("The RemovePreHook example requires an unused target.");
}

const unExpectedInterfaceAddress = InterfaceRecord.Address;
const CreateInterfaceCallable = new Function(unCreateInterfaceAddress, Convention.Cdecl, [DataType.String, DataType.Address], DataType.Address);
let unPreHookCallbackCount = 0;

function OnCreateInterfacePreHookCallback() {
	unPreHookCallbackCount += 1;
}

const vecErrors = [];
let bPreHookRegistered = false;
let bCallbackRemovalAttempted = false;

try {
	bPreHookRegistered = CreateInterfaceCallable.AddPreHook(OnCreateInterfacePreHookCallback);
	if (bPreHookRegistered !== true) {
		throw new Error("AddPreHook() failed to register the CreateInterface pre-hook.");
	}

	bCallbackRemovalAttempted = true;

	if (CreateInterfaceCallable.RemovePreHook(OnCreateInterfacePreHookCallback) !== true) {
		throw new Error("The registered pre-hook callback was not removed.");
	}

	if (CreateInterfaceCallable.Call(strInterfaceName, NULL) !== unExpectedInterfaceAddress) {
		throw new Error("CreateInterface returned an unexpected interface address.");
	}

	if (unPreHookCallbackCount !== 0) {
		throw new Error("A removed pre-hook callback was invoked.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (!bCallbackRemovalAttempted && (CreateInterfaceCallable.Hook !== null)) {
			const bCallbackRemoved = CreateInterfaceCallable.RemovePreHook(OnCreateInterfacePreHookCallback);
			if ((bCallbackRemoved !== true) && (bPreHookRegistered || (bCallbackRemoved !== false))) {
				throw new Error("The example's callback could not be removed.");
			}
		}
	} catch (CallbackCleanupError) {
		vecErrors.push(CallbackCleanupError);
	}

	try {
		if ((CreateInterfaceCallable.Hook !== null) && (CreateInterfaceCallable.RemoveHook() !== true)) {
			throw new Error("The example's native hook could not be removed.");
		}
	} catch (NativeCleanupError) {
		vecErrors.push(NativeCleanupError);
	}

	try {
		if (
			(CreateInterfaceCallable.Hook !== null)
			|| (CreateInterfaceCallable.IsHooked() !== false)
			|| GetHookList().some((Record) => Record.Address === unCreateInterfaceAddress)
		) {
			throw new Error("The callable still owns an unconfirmed native hook after cleanup.");
		}
	} catch (VerificationError) {
		vecErrors.push(VerificationError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Function hook example and cleanup failed.");
}
```

## FunctionInfo

`FunctionInfo` describes a native signature and optional virtual
dispatch. `GetFunctionInfo()`, `GetVirtualFunction()` and hook creation
use that metadata.

`new FunctionInfo(FunctionOptions = {})` accepts `ArgumentTypes`,
`CallingConvention`, `IsVirtual`, `ReturnType`, `ThisAddressOffset`,
`VTableIndex` and `VTableOffset`.

### `FunctionInfo.ArgumentTypes`

`ArgumentTypes` contains normalized signature types. The default is an
empty array. For virtual members, `MakeVirtualFunction()` binds a leading
`DataType.Address` as `this`. The caller supplies the remaining arguments.
The `CreateInterface` example describes a C string and a nullable address
for the integer result code.

```js
const { Convention, DataType, FunctionInfo } = require("memory");

const CreateInterfaceInformation = new FunctionInfo({ ArgumentTypes: [DataType.String, DataType.Address], CallingConvention: Convention.Cdecl, ReturnType: DataType.Address });
const vecArgumentTypes = CreateInterfaceInformation.ArgumentTypes;
if ((vecArgumentTypes.length !== 2) || (vecArgumentTypes[0] !== DataType.String) || (vecArgumentTypes[1] !== DataType.Address)) {
	throw new Error("FunctionInfo normalized argument data types incorrectly.");
}
```

### `FunctionInfo.CallingConvention`

`CallingConvention` stores the convention string and defaults to
`Convention.Cdecl`, which is used by the exported `CreateInterface`
factory.

```js
const { Convention, DataType, FunctionInfo } = require("memory");

const CreateInterfaceInformation = new FunctionInfo({ ArgumentTypes: [DataType.String, DataType.Address], CallingConvention: Convention.Cdecl, ReturnType: DataType.Address });
if (CreateInterfaceInformation.CallingConvention !== Convention.Cdecl) {
	throw new Error("FunctionInfo changed the calling convention.");
}
```

### `FunctionInfo.IsVirtual`

`IsVirtual` selects virtual dispatch. It defaults to `false` for direct
function metadata such as `CreateInterface`.

```js
const { Convention, DataType, FunctionInfo } = require("memory");

const CreateInterfaceInformation = new FunctionInfo({ ArgumentTypes: [DataType.String, DataType.Address], CallingConvention: Convention.Cdecl, ReturnType: DataType.Address });
if (CreateInterfaceInformation.IsVirtual !== false) {
	throw new Error("A direct FunctionInfo record was marked as virtual.");
}
```

### `FunctionInfo.ReturnType`

`ReturnType` is the normalized native return type and defaults to
`DataType.Void`. The `CreateInterface` factory returns an address.

```js
const { Convention, DataType, FunctionInfo } = require("memory");

const CreateInterfaceInformation = new FunctionInfo({ ArgumentTypes: [DataType.String, DataType.Address], CallingConvention: Convention.Cdecl, ReturnType: DataType.Address });
if (CreateInterfaceInformation.ReturnType !== DataType.Address) {
	throw new Error("FunctionInfo changed the return data type.");
}
```

### `FunctionInfo.ThisAddressOffset`

`ThisAddressOffset` stores a signed safe-integer byte adjustment and
defaults to `0`. Current helpers expose this as metadata. They bind the
address supplied by the caller directly.

```js
const { FunctionInfo } = require("memory");

const DefaultInformation = new FunctionInfo();
const AdjustedInformation = new FunctionInfo({ ThisAddressOffset: -8 });
if ((DefaultInformation.ThisAddressOffset !== 0) || (AdjustedInformation.ThisAddressOffset !== -8)) {
	throw new Error("FunctionInfo did not preserve the this-address offset metadata.");
}
```

### `FunctionInfo.ToHookOptions`

`ToHookOptions()` returns a fresh object with `Arguments`, `Convention`
and `ReturnType`. `Arguments` references the metadata's argument array.
Supply the target `Address` when using those fields to construct a hook.

```js
const { Convention, DataType, FunctionInfo } = require("memory");

const CreateInterfaceInformation = new FunctionInfo({ ArgumentTypes: [DataType.String, DataType.Address], CallingConvention: Convention.Cdecl, ReturnType: DataType.Address });
const Options = CreateInterfaceInformation.ToHookOptions();
if (
	(Options.Convention !== Convention.Cdecl)
	|| (Options.ReturnType !== DataType.Address)
	|| (Options.Arguments !== CreateInterfaceInformation.ArgumentTypes)
) {
	throw new Error("ToHookOptions() returned unexpected ABI fields.");
}
```

### `FunctionInfo.VTableIndex`

`VTableIndex` accepts a zero-based slot or the default sentinel `-1`.
A virtual call requires a valid slot for the live object's SDK layout.

```js
const { FunctionInfo } = require("memory");

const DirectInformation = new FunctionInfo();
const VirtualInformation = new FunctionInfo({ IsVirtual: true, VTableIndex: 2 });
if ((DirectInformation.VTableIndex !== -1) || (VirtualInformation.VTableIndex !== 2)) {
	throw new Error("FunctionInfo did not preserve the virtual slot metadata.");
}
```

### `FunctionInfo.VTableOffset`

`VTableOffset` stores a non-negative safe-integer byte offset and defaults
to `0`. It is metadata. Current helpers use the vtable at the supplied
object address.

```js
const { FunctionInfo } = require("memory");

const DefaultInformation = new FunctionInfo();
const OffsetInformation = new FunctionInfo({ VTableOffset: 8 });
if ((DefaultInformation.VTableOffset !== 0) || (OffsetInformation.VTableOffset !== 8)) {
	throw new Error("FunctionInfo did not preserve the virtual-table offset metadata.");
}
```

## Address

`Address` extends `memory/helpers.BaseAddress` with typed access and
optional allocation ownership. The generic methods operate on the
current address plus a signed `bigint` byte offset where supplied.

| Member | Contract |
| --- | --- |
| `GetMemoryAddress()` | Returns the current `bigint` address. |
| `HasMemoryAddress()` | Returns whether the current address is nonzero. |
| `Read(strDataType = "address", nAddressOffset = 0n)` | Reads one native value. |
| `ReadAddress(nAddressOffset = 0n)` | Reads one native address as a `bigint`. |
| `Write(strDataType, DataValue, nAddressOffset = 0n)` | Writes one native value and returns the native success boolean. |
| `WriteAddress(unStoredAddress, nAddressOffset = 0n)` | Writes a `bigint` address and returns the native success boolean. |
| `valueOf()` | Returns the current address as a `bigint`. |
| `toString()` | Returns the hexadecimal address as a string prefixed with `0x`. |

```js
const { Address, Allocate, DataType, Deallocate, GetDataTypeSize } = require("memory");

const unAllocationByteCount = Math.max(GetDataTypeSize(DataType.Address), GetDataTypeSize(DataType.Int));
const nExpectedValue = 123456;
const vecErrors = [];
let AllocationOwner = null;
const unAllocationAddress = Allocate(unAllocationByteCount);
if ((typeof unAllocationAddress !== "bigint") || (unAllocationAddress <= 0n)) {
	throw new Error("Allocate() returned an invalid address.");
}

try {
	AllocationOwner = new Address(unAllocationAddress, true);
	if (AllocationOwner.Null || (AllocationOwner.Owned !== true)) {
		throw new Error("Address() failed to create the owning allocation wrapper.");
	}

	if (
		(AllocationOwner.GetMemoryAddress() !== unAllocationAddress)
		|| (AllocationOwner.HasMemoryAddress() !== true)
		|| (AllocationOwner.valueOf() !== unAllocationAddress)
		|| (AllocationOwner.toString() !== `0x${unAllocationAddress.toString(16)}`)
	) {
		throw new Error("Address identity methods returned inconsistent values.");
	}

	if ((AllocationOwner.Write(DataType.Int, nExpectedValue) !== true) || (AllocationOwner.Read(DataType.Int) !== nExpectedValue)) {
		throw new Error("Write() or Read() failed the integer round trip.");
	}

	if ((AllocationOwner.WriteAddress(unAllocationAddress) !== true) || (AllocationOwner.ReadAddress() !== unAllocationAddress)) {
		throw new Error("WriteAddress() or ReadAddress() failed the address round trip.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (AllocationOwner === null) {
			if (Deallocate(unAllocationAddress) !== true) {
				throw new Error("Deallocate() failed after Address construction.");
			}

		} else if (AllocationOwner.Deallocate() !== true) {
			throw new Error("Address.Deallocate() failed to release the allocation.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}

	try {
		if ((AllocationOwner !== null) && (!AllocationOwner.Null || AllocationOwner.Owned)) {
			throw new Error("The owning Address still has unconfirmed allocation state after cleanup.");
		}
	} catch (VerificationError) {
		vecErrors.push(VerificationError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Address example and cleanup failed.");
}
```

### `new Address(unAddress = 0n, bOwned = false)`

The constructor accepts a non-negative `bigint` and a boolean ownership
flag. The default `false` creates a borrowing view. Pass `true` when the
wrapper takes responsibility for releasing an allocation you own.

```js
const { Address, Allocate, Deallocate } = require("memory");

const unAllocationByteCount = 8;
const vecErrors = [];
const unAllocationAddress = Allocate(unAllocationByteCount);
if ((typeof unAllocationAddress !== "bigint") || (unAllocationAddress <= 0n)) {
	throw new Error("Allocate() returned an invalid address.");
}

try {
	const BorrowedView = new Address(unAllocationAddress);
	if (
		(BorrowedView.Address !== unAllocationAddress)
		|| (BorrowedView.Owned !== false)
		|| (BorrowedView.Null !== false)
	) {
		throw new Error("Address constructor state is inconsistent.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Deallocate(unAllocationAddress) !== true) {
			throw new Error("Deallocate() failed to release the Address allocation.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Address example and cleanup failed.");
}
```

### `Address.Address`

`Address` is a read-only property containing the wrapped `bigint`
address. Successful `Reallocate()` updates it for an owning wrapper.
Successful `Deallocate()` sets it to `0n` and clears `Owned`.

```js
const { Address, Allocate, Deallocate } = require("memory");

const unAllocationByteCount = 8;
const vecErrors = [];
const unAllocationAddress = Allocate(unAllocationByteCount);
if ((typeof unAllocationAddress !== "bigint") || (unAllocationAddress <= 0n)) {
	throw new Error("Allocate() returned an invalid address.");
}

try {
	const BorrowedView = new Address(unAllocationAddress);
	const bAddressAssignmentAccepted = Reflect.set(BorrowedView, "Address", 0n);
	if (bAddressAssignmentAccepted || (BorrowedView.Address !== unAllocationAddress)) {
		throw new Error("Address did not preserve the read-only allocation address.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Deallocate(unAllocationAddress) !== true) {
			throw new Error("Deallocate() failed to release the Address allocation.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Address example and cleanup failed.");
}
```

### `Address.Owned`

`Owned` is a writable boolean property initialized from the constructor's
`bOwned` flag, which defaults to `false`. `Reallocate()` and `Deallocate()`
require an owning wrapper. The address itself carries no ownership information.
Set `Owned` to `true` only for a live SourceJS allocation whose cleanup you have
assigned exclusively to this wrapper. Successful `Deallocate()` sets `Owned`
to `false` and clears the address.

```js
const { Address, Allocate, Deallocate } = require("memory");

const unAllocationByteCount = 8;
const vecErrors = [];
let AllocationOwner = null;
let bDeallocationAttempted = false;
const unAllocationAddress = Allocate(unAllocationByteCount);
if ((typeof unAllocationAddress !== "bigint") || (unAllocationAddress <= 0n)) {
	throw new Error("Allocate() returned an invalid address.");
}

try {
	AllocationOwner = new Address(unAllocationAddress, true);
	if ((AllocationOwner.Owned !== true) || AllocationOwner.Null) {
		throw new Error("The allocation must be owned by its Address wrapper.");
	}

	bDeallocationAttempted = true;

	if ((AllocationOwner.Deallocate() !== true) || !AllocationOwner.Null || (AllocationOwner.Owned !== false)) {
		throw new Error("Address.Deallocate() did not clear the owning Address state.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (AllocationOwner === null) {
			if (Deallocate(unAllocationAddress) !== true) {
				throw new Error("Deallocate() failed to release the allocation after Address construction failed.");
			}

		} else if (!bDeallocationAttempted) {
			if (AllocationOwner.Deallocate() !== true) {
				throw new Error("Address.Deallocate() failed to release the allocation.");
			}
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}

	try {
		if ((AllocationOwner !== null) && (!AllocationOwner.Null || (AllocationOwner.Owned !== false))) {
			throw new Error("The owning Address still has unconfirmed allocation state after cleanup.");
		}
	} catch (VerificationError) {
		vecErrors.push(VerificationError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Address example and cleanup failed.");
}
```

### `Address.Null`

`Null` is a read-only boolean property. It returns `true` when the current
`Address` is the null-address sentinel `0n`. Use `HasMemoryAddress()` for the
inverse check. Both checks describe the stored address value.

```js
const { NULL, Address } = require("memory");

const NullAddress = new Address(NULL);
if (NullAddress.Null !== true) {
	throw new Error("Address.Null did not recognize the null-address sentinel.");
}
```

### `Address.CreateFromAddress`

`Address.CreateFromAddress(unAddress?)` wraps a nonnegative `bigint` in a new
`Address` with `Owned` set to `false`. Omitting `unAddress` wraps `0n`. The
caller must keep the referenced memory valid for the duration of any access
through the wrapper and release the allocation through its owner.

```js
const { Address, Allocate, Deallocate } = require("memory");

const unAllocationByteCount = 8;
const vecErrors = [];
const unAllocationAddress = Allocate(unAllocationByteCount);
if ((typeof unAllocationAddress !== "bigint") || (unAllocationAddress <= 0n)) {
	throw new Error("Allocate() returned an invalid address.");
}

try {
	const BorrowedAddress = Address.CreateFromAddress(unAllocationAddress);
	if ((BorrowedAddress.Address !== unAllocationAddress) || (BorrowedAddress.Owned !== false)) {
		throw new Error("CreateFromAddress() returned an invalid non-owning Address.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Deallocate(unAllocationAddress) !== true) {
			throw new Error("Deallocate() failed to release the Address allocation.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Address example and cleanup failed.");
}
```

### `Address.Add`

`Add(nAddressOffset?)` returns a new non-owning `Address` at the current
address plus the given signed `bigint` byte offset. The default offset is `0n`.
The method throws if the resulting address falls outside the native address
range. Before using the returned wrapper to access memory, ensure the full
access fits inside a live allocation. The original wrapper keeps its address
and ownership.

```js
const { Address, Allocate, Deallocate } = require("memory");

const unAllocationByteCount = 8;
const nAddressOffset = 4n;
const nExpectedIntegerValue = 20;

const vecErrors = [];
const unAllocationAddress = Allocate(unAllocationByteCount);
if ((typeof unAllocationAddress !== "bigint") || (unAllocationAddress <= 0n)) {
	throw new Error("Allocate() returned an invalid address.");
}

try {
	const SourceAddress = new Address(unAllocationAddress);
	SourceAddress.SetInt(nExpectedIntegerValue, nAddressOffset);

	const OffsetAddress = SourceAddress.Add(nAddressOffset);
	if ((OffsetAddress.Address !== (unAllocationAddress + nAddressOffset)) || (SourceAddress.Address !== unAllocationAddress) || (OffsetAddress.Owned !== false)) {
		throw new Error("Address.Add() did not preserve byte-offset semantics.");
	}

	if (OffsetAddress.GetInt() !== nExpectedIntegerValue) {
		throw new Error("Address.GetInt() did not read the value at the offset address.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Deallocate(unAllocationAddress) !== true) {
			throw new Error("Deallocate() failed to release the Address allocation.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Address operation and cleanup failed.");
}
```

### `Address.Compare`

`Compare(AddressLike, unByteCount)` compares two readable native byte ranges
starting at this address and at `AddressLike`, a `bigint` or `BaseAddress`
wrapper. Both addresses must be nonzero. Pass a positive byte count as a safe
integer `number` or a `bigint` that fits the native size type. The `number`
result is negative, zero, or positive according to the first differing unsigned
byte. For a nonzero result, the contract guarantees only its sign.

```js
const { Address, Allocate, Deallocate } = require("memory");

const unAllocationByteCount = 4;
const unExpectedIntegerValue = 0x12345678;

const IsInvalidAddress = (unAddress) => (typeof unAddress !== "bigint") || (unAddress <= 0n);
const vecErrors = [];
let unLeftMemoryAddress = 0n;
let unRightMemoryAddress = 0n;

try {
	unLeftMemoryAddress = Allocate(unAllocationByteCount);
	if (IsInvalidAddress(unLeftMemoryAddress)) {
		throw new Error("Allocate() failed to create left comparison storage.");
	}

	unRightMemoryAddress = Allocate(unAllocationByteCount);
	if (IsInvalidAddress(unRightMemoryAddress)) {
		throw new Error("Allocate() failed to create right comparison storage.");
	}

	const LeftAddress = new Address(unLeftMemoryAddress);
	const RightAddress = new Address(unRightMemoryAddress);
	if ((LeftAddress.Write("uint", unExpectedIntegerValue) !== true) || (RightAddress.Write("uint", unExpectedIntegerValue) !== true)) {
		throw new Error("Address.Write() failed to initialize the comparison ranges.");
	}

	if (LeftAddress.Compare(RightAddress, unAllocationByteCount) !== 0) {
		throw new Error("Equal byte ranges did not compare equal.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	for (const unAddress of [unRightMemoryAddress, unLeftMemoryAddress]) {
		if (IsInvalidAddress(unAddress)) {
			continue;
		}

		try {
			if (Deallocate(unAddress) !== true) {
				throw new Error("Deallocate() failed to release the Address allocation.");
			}
		} catch (CleanupError) {
			vecErrors.push(CleanupError);
		}
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Address operation and cleanup failed.");
}
```

### `Address.CompareTo`

`CompareTo(AddressLike)` compares the stored address with a `bigint` or
`BaseAddress` wrapper. It returns `-1` if this address is lower, `0` if the
addresses are equal, and `1` if this address is higher. The comparison uses
only address values, so it can also compare the `0n` sentinel.

```js
const { Address, Allocate, Deallocate } = require("memory");

const unAllocationByteCount = 4;

const IsInvalidAddress = (unAddress) => (typeof unAddress !== "bigint") || (unAddress <= 0n);
const vecErrors = [];
let unFirstMemoryAddress = 0n;
let unSecondMemoryAddress = 0n;

try {
	unFirstMemoryAddress = Allocate(unAllocationByteCount);
	if (IsInvalidAddress(unFirstMemoryAddress)) {
		throw new Error("Allocate() failed to create the first address-comparison allocation.");
	}

	unSecondMemoryAddress = Allocate(unAllocationByteCount);
	if (IsInvalidAddress(unSecondMemoryAddress)) {
		throw new Error("Allocate() failed to create the second address-comparison allocation.");
	}

	if (unFirstMemoryAddress === unSecondMemoryAddress) {
		unSecondMemoryAddress = 0n;
		throw new Error("Allocate() returned duplicate live addresses.");
	}

	const bFirstAddressIsLower = unFirstMemoryAddress < unSecondMemoryAddress;
	const unLowerMemoryAddress = bFirstAddressIsLower ? unFirstMemoryAddress : unSecondMemoryAddress;
	const unHigherMemoryAddress = bFirstAddressIsLower ? unSecondMemoryAddress : unFirstMemoryAddress;

	const nComparisonResult = new Address(unLowerMemoryAddress).CompareTo(unHigherMemoryAddress);
	if (nComparisonResult !== -1) {
		throw new Error("The lower numeric address did not compare first.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	for (const unAddress of [unSecondMemoryAddress, unFirstMemoryAddress]) {
		if (IsInvalidAddress(unAddress)) {
			continue;
		}

		try {
			if (Deallocate(unAddress) !== true) {
				throw new Error("Deallocate() failed to release the Address allocation.");
			}
		} catch (CleanupError) {
			vecErrors.push(CleanupError);
		}
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Address operation and cleanup failed.");
}
```

### `Address.CopyFrom`

`CopyFrom(SourceAddressLike, unByteCount)` copies bytes from a `bigint` address
or `BaseAddress` wrapper into this address and returns `true` when the copy
finishes. Pass a positive byte count as a safe integer `number` or a `bigint`
that fits the native size type. The source range must be readable and the
destination range writable. The method throws for a null address, an invalid
count, an address range that overflows, or overlapping ranges. Use
`MoveFrom()` when the ranges may overlap.

```js
const { Address, Allocate, Deallocate } = require("memory");

const unAllocationByteCount = 4;
const unExpectedIntegerValue = 0xDECAFBAD;

const IsInvalidAddress = (unAddress) => (typeof unAddress !== "bigint") || (unAddress <= 0n);
const vecErrors = [];
let unSourceMemoryAddress = 0n;
let unDestinationMemoryAddress = 0n;

try {
	unSourceMemoryAddress = Allocate(unAllocationByteCount);
	if (IsInvalidAddress(unSourceMemoryAddress)) {
		throw new Error("Allocate() failed to create source CopyFrom() storage.");
	}

	unDestinationMemoryAddress = Allocate(unAllocationByteCount);
	if (IsInvalidAddress(unDestinationMemoryAddress)) {
		throw new Error("Allocate() failed to create destination CopyFrom() storage.");
	}

	const SourceAddress = new Address(unSourceMemoryAddress);
	if (SourceAddress.Write("uint", unExpectedIntegerValue) !== true) {
		throw new Error("Address.Write() failed to initialize the source range.");
	}

	const DestinationAddress = new Address(unDestinationMemoryAddress);
	const bMemoryCopied = DestinationAddress.CopyFrom(unSourceMemoryAddress, unAllocationByteCount);
	if (bMemoryCopied !== true) {
		throw new Error("Address.CopyFrom() failed to copy the source range.");
	}

	if (DestinationAddress.GetUInt() !== unExpectedIntegerValue) {
		throw new Error("Address.CopyFrom() produced unexpected destination bytes.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	for (const unAddress of [unDestinationMemoryAddress, unSourceMemoryAddress]) {
		if (IsInvalidAddress(unAddress)) {
			continue;
		}

		try {
			if (Deallocate(unAddress) !== true) {
				throw new Error("Deallocate() failed to release the Address allocation.");
			}
		} catch (CleanupError) {
			vecErrors.push(CleanupError);
		}
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Address operation and cleanup failed.");
}
```

### `Address.CopyTo`

`CopyTo(DestinationAddressLike, unByteCount)` copies bytes from this address to
a `bigint` address or `BaseAddress` wrapper and returns `true` when the copy
finishes. Pass a positive byte count as a safe integer `number` or a `bigint`
that fits the native size type. The source range must be readable and the
destination range writable. The method throws for a null address, an invalid
count, an address range that overflows, or overlapping ranges. Use
`MoveTo()` when the ranges may overlap.

```js
const { Address, Allocate, Deallocate } = require("memory");

const unAllocationByteCount = 4;
const unExpectedIntegerValue = 0x10203040;

const IsInvalidAddress = (unAddress) => (typeof unAddress !== "bigint") || (unAddress <= 0n);
const vecErrors = [];
let unSourceMemoryAddress = 0n;
let unDestinationMemoryAddress = 0n;

try {
	unSourceMemoryAddress = Allocate(unAllocationByteCount);
	if (IsInvalidAddress(unSourceMemoryAddress)) {
		throw new Error("Allocate() failed to create source CopyTo() storage.");
	}

	unDestinationMemoryAddress = Allocate(unAllocationByteCount);
	if (IsInvalidAddress(unDestinationMemoryAddress)) {
		throw new Error("Allocate() failed to create destination CopyTo() storage.");
	}

	const SourceAddress = new Address(unSourceMemoryAddress);
	if (SourceAddress.Write("uint", unExpectedIntegerValue) !== true) {
		throw new Error("Address.Write() failed to initialize the source range.");
	}

	const DestinationAddress = new Address(unDestinationMemoryAddress);
	const bMemoryCopied = SourceAddress.CopyTo(DestinationAddress, unAllocationByteCount);
	if (bMemoryCopied !== true) {
		throw new Error("Address.CopyTo() failed to copy the source range.");
	}

	if (DestinationAddress.GetUInt() !== unExpectedIntegerValue) {
		throw new Error("Address.CopyTo() produced unexpected destination bytes.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	for (const unAddress of [unDestinationMemoryAddress, unSourceMemoryAddress]) {
		if (IsInvalidAddress(unAddress)) {
			continue;
		}

		try {
			if (Deallocate(unAddress) !== true) {
				throw new Error("Deallocate() failed to release the Address allocation.");
			}
		} catch (CleanupError) {
			vecErrors.push(CleanupError);
		}
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Address operation and cleanup failed.");
}
```

### `Address.Deallocate`

`Deallocate()` releases the live allocation represented by an owning wrapper.
It returns `true` on success, sets `Address` to `0n`, and sets `Owned` to
`false`. A falsy `Owned` flag or a null address causes an exception. Keep
`Owned` boolean and call this method only for a live allocation whose cleanup
belongs to this wrapper. Discard all other views of the allocation after
release. The example releases the raw allocation if wrapper construction
throws and preserves both failures if that cleanup also fails.

```js
const { Address, Allocate, Deallocate } = require("memory");

const unAllocationByteCount = 8;
const vecErrors = [];
let AllocationOwner = null;
const unAllocationAddress = Allocate(unAllocationByteCount);
if ((typeof unAllocationAddress !== "bigint") || (unAllocationAddress <= 0n)) {
	throw new Error("Allocate() returned an invalid address.");
}

try {
	AllocationOwner = new Address(unAllocationAddress, true);
	if (AllocationOwner.Deallocate() !== true) {
		throw new Error("Address.Deallocate() failed to release the allocation.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	if (AllocationOwner === null) {
		try {
			if (Deallocate(unAllocationAddress) !== true) {
				throw new Error("Deallocate() failed to release the allocation after Address construction failed.");
			}
		} catch (CleanupError) {
			vecErrors.push(CleanupError);
		}

	} else {
		try {
			if ((AllocationOwner.Address !== 0n) || (AllocationOwner.Owned !== false)) {
				throw new Error("Address.Deallocate() retained owning wrapper state.");
			}
		} catch (VerificationError) {
			vecErrors.push(VerificationError);
		}
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Address operation and cleanup failed.");
}
```

### `Address.Equals`

`Equals(AddressLike)` returns a boolean indicating whether this wrapper stores
the same numeric address as a `bigint` or `BaseAddress` wrapper. It performs
no memory access and accepts the `0n` address sentinel.

```js
const { Address, Allocate, Deallocate } = require("memory");

const unAllocationByteCount = 8;
const vecErrors = [];
const unAllocationAddress = Allocate(unAllocationByteCount);
if ((typeof unAllocationAddress !== "bigint") || (unAllocationAddress <= 0n)) {
	throw new Error("Allocate() returned an invalid address.");
}

try {
	const BorrowedAddress = new Address(unAllocationAddress);
	const bMatchesNumericAddress = BorrowedAddress.Equals(unAllocationAddress);
	const bMatchesAddressWrapper = BorrowedAddress.Equals(new Address(unAllocationAddress));
	const OffsetAddress = BorrowedAddress.Add(1n);
	const bMatchesOffsetAddress = BorrowedAddress.Equals(OffsetAddress);
	if ((bMatchesNumericAddress !== true) || (bMatchesAddressWrapper !== true) || (bMatchesOffsetAddress !== false)) {
		throw new Error("Equals() produced an unexpected result.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Deallocate(unAllocationAddress) !== true) {
			throw new Error("Deallocate() failed to release the Address allocation.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Address operation and cleanup failed.");
}
```

### `Address.GetBool`

`GetBool(nAddressOffset?)` returns the boolean stored at this address plus
the signed `bigint` byte offset, which defaults to `0n`. The full native
`bool` must lie within readable storage and hold a valid boolean value.

```js
const { Address, Allocate, Deallocate } = require("memory");

const unAllocationByteCount = 2;
const nAddressOffset = 0x1n;

const vecErrors = [];
const unAllocationAddress = Allocate(unAllocationByteCount);
if ((typeof unAllocationAddress !== "bigint") || (unAllocationAddress <= 0n)) {
	throw new Error("Allocate() returned an invalid address.");
}

try {
	const BooleanAddress = new Address(unAllocationAddress);
	BooleanAddress.SetBool(true, nAddressOffset);

	if (BooleanAddress.GetBool(nAddressOffset) !== true) {
		throw new Error("GetBool() did not read the written value.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Deallocate(unAllocationAddress) !== true) {
			throw new Error("Deallocate() failed to release the Address allocation.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Address operation and cleanup failed.");
}
```

### `Address.GetChar`

`GetChar(nAddressOffset?)` reads one native `char` at this address plus the
signed `bigint` byte offset, which defaults to `0n`. It returns an integer
`number` whose signedness follows the target compiler's plain-`char` type.
The addressed byte must be readable.

```js
const { Address, Allocate, Deallocate } = require("memory");

const unAllocationByteCount = 2;
const nAddressOffset = 0x1n;
const nExpectedCharacterValue = 12;

const vecErrors = [];
const unAllocationAddress = Allocate(unAllocationByteCount);
if ((typeof unAllocationAddress !== "bigint") || (unAllocationAddress <= 0n)) {
	throw new Error("Allocate() returned an invalid address.");
}

try {
	const CharacterAddress = new Address(unAllocationAddress);
	CharacterAddress.SetChar(nExpectedCharacterValue, nAddressOffset);

	if (CharacterAddress.GetChar(nAddressOffset) !== nExpectedCharacterValue) {
		throw new Error("GetChar() did not read the written value.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Deallocate(unAllocationAddress) !== true) {
			throw new Error("Deallocate() failed to release the Address allocation.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Address operation and cleanup failed.");
}
```

### `Address.GetDouble`

`GetDouble(nAddressOffset?)` returns a `number` read from the native `double`
at this address plus the signed `bigint` byte offset. The offset defaults to
`0n`. The entire `double` must lie within readable storage.

```js
const { Address, Allocate, Deallocate } = require("memory");

const unAllocationByteCount = 8;
const dblExpectedValue = Math.PI;

const vecErrors = [];
const unAllocationAddress = Allocate(unAllocationByteCount);
if ((typeof unAllocationAddress !== "bigint") || (unAllocationAddress <= 0n)) {
	throw new Error("Allocate() returned an invalid address.");
}

try {
	const DoubleAddress = new Address(unAllocationAddress);
	DoubleAddress.SetDouble(dblExpectedValue);

	if (DoubleAddress.GetDouble() !== dblExpectedValue) {
		throw new Error("GetDouble() did not read the written value.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Deallocate(unAllocationAddress) !== true) {
			throw new Error("Deallocate() failed to release the Address allocation.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Address operation and cleanup failed.");
}
```

### `Address.GetFloat`

`GetFloat(nAddressOffset?)` returns a `number` read from the native `float`
at this address plus the signed `bigint` byte offset. The offset defaults to
`0n`. The entire `float` must lie within readable storage. For a round-trip
check with an input that needs single-precision rounding, compare the result
with `Math.fround()` of the input.

```js
const { Address, Allocate, Deallocate } = require("memory");

const unAllocationByteCount = 4;
const flExpectedValue = 1.25;

const vecErrors = [];
const unAllocationAddress = Allocate(unAllocationByteCount);
if ((typeof unAllocationAddress !== "bigint") || (unAllocationAddress <= 0n)) {
	throw new Error("Allocate() returned an invalid address.");
}

try {
	const FloatAddress = new Address(unAllocationAddress);
	FloatAddress.SetFloat(flExpectedValue);

	if (FloatAddress.GetFloat() !== flExpectedValue) {
		throw new Error("GetFloat() did not read the written value.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Deallocate(unAllocationAddress) !== true) {
			throw new Error("Deallocate() failed to release the Address allocation.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Address operation and cleanup failed.");
}
```

### `Address.GetInt`

`GetInt(nAddressOffset?)` returns the signed integer `number` stored as a
native `int` at this address plus the signed `bigint` byte offset. The offset
defaults to `0n`. The entire `int` must lie within readable storage.

```js
const { Address, Allocate, Deallocate } = require("memory");

const unAllocationByteCount = 8;
const nAddressOffset = 0x4n;
const nExpectedValue = -123456;

const vecErrors = [];
const unAllocationAddress = Allocate(unAllocationByteCount);
if ((typeof unAllocationAddress !== "bigint") || (unAllocationAddress <= 0n)) {
	throw new Error("Allocate() returned an invalid address.");
}

try {
	const IntegerAddress = new Address(unAllocationAddress);
	IntegerAddress.SetInt(nExpectedValue, nAddressOffset);

	if (IntegerAddress.GetInt(nAddressOffset) !== nExpectedValue) {
		throw new Error("GetInt() did not read the written value.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Deallocate(unAllocationAddress) !== true) {
			throw new Error("Deallocate() failed to release the Address allocation.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Address operation and cleanup failed.");
}
```

### `Address.GetLong`

`GetLong(nAddressOffset?)` reads a signed native `long` at this address plus
the signed `bigint` byte offset, which defaults to `0n`. It returns `bigint`
when `sizeof(long) > sizeof(int)` and `number` otherwise. Use
`TYPE_SIZES[DataType.Long]` for the required readable byte count.

```js
const { Address, Allocate, DataType, Deallocate, TYPE_SIZES } = require("memory");

const unAllocationByteCount = TYPE_SIZES[DataType.Long];
const nExpectedValue = (unAllocationByteCount > TYPE_SIZES[DataType.Int]) ? -5_000_000_000n : -2000;
const vecErrors = [];
const unAllocationAddress = Allocate(unAllocationByteCount);
if ((typeof unAllocationAddress !== "bigint") || (unAllocationAddress <= 0n)) {
	throw new Error("Allocate() returned an invalid address.");
}

try {
	const LongAddress = new Address(unAllocationAddress);
	LongAddress.SetLong(nExpectedValue);

	if (LongAddress.GetLong() !== nExpectedValue) {
		throw new Error("GetLong() did not preserve the selected-platform value.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Deallocate(unAllocationAddress) !== true) {
			throw new Error("Deallocate() failed to release the Address allocation.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Address operation and cleanup failed.");
}
```

### `Address.GetLongLong`

`GetLongLong(nAddressOffset?)` returns a signed `bigint` read from the
native `long long` at this address plus the signed `bigint` byte offset.
The offset defaults to `0n`. The entire `long long` must lie within readable
storage.

```js
const { Address, Allocate, Deallocate } = require("memory");

const unAllocationByteCount = 8;
const nExpectedValue = -1_234_567_890_123n;

const vecErrors = [];
const unAllocationAddress = Allocate(unAllocationByteCount);
if ((typeof unAllocationAddress !== "bigint") || (unAllocationAddress <= 0n)) {
	throw new Error("Allocate() returned an invalid address.");
}

try {
	const LongLongAddress = new Address(unAllocationAddress);
	LongLongAddress.SetLongLong(nExpectedValue);

	if (LongLongAddress.GetLongLong() !== nExpectedValue) {
		throw new Error("GetLongLong() did not read the written value.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Deallocate(unAllocationAddress) !== true) {
			throw new Error("Deallocate() failed to release the Address allocation.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Address operation and cleanup failed.");
}
```

### `Address.GetShort`

`GetShort(nAddressOffset?)` returns an integer `number` read as a signed
native `short` at this address plus the signed `bigint` byte offset. The
offset defaults to `0n`. The entire `short` must lie within readable storage.

```js
const { Address, Allocate, Deallocate } = require("memory");

const unAllocationByteCount = 4;
const nAddressOffset = 0x2n;
const nExpectedValue = -32_000;

const vecErrors = [];
const unAllocationAddress = Allocate(unAllocationByteCount);
if ((typeof unAllocationAddress !== "bigint") || (unAllocationAddress <= 0n)) {
	throw new Error("Allocate() returned an invalid address.");
}

try {
	const ShortAddress = new Address(unAllocationAddress);
	ShortAddress.SetShort(nExpectedValue, nAddressOffset);

	if (ShortAddress.GetShort(nAddressOffset) !== nExpectedValue) {
		throw new Error("GetShort() did not read the written value.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Deallocate(unAllocationAddress) !== true) {
			throw new Error("Deallocate() failed to release the Address allocation.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Address operation and cleanup failed.");
}
```

### `Address.GetStringAddress`

`GetStringAddress(nAddressOffset?)` reads a native `char const*` slot at this
address plus the signed `bigint` byte offset, which defaults to `0n`. It
returns `null` for a null pointer and copies a non-null UTF-8 string into a
JavaScript `string`. The method borrows both memory ranges during the call.
Keep the entire pointer-sized slot and the string through its terminating zero
byte readable for that duration.

```js
const { Address, Allocate, DataType, Deallocate, TYPE_SIZES } = require("memory");

// ASCII fixture: each character occupies one UTF-8 byte.
const strExpectedText = "SourceJS";
const unTextByteCount = strExpectedText.length + 1;

const IsInvalidAddress = (unAddress) => (typeof unAddress !== "bigint") || (unAddress <= 0n);
const vecErrors = [];
let unTextMemoryAddress = 0n;
let unSlotAddress = 0n;

try {
	unTextMemoryAddress = Allocate(unTextByteCount);
	if (IsInvalidAddress(unTextMemoryAddress)) {
		throw new Error("Allocate() failed to create string storage.");
	}

	unSlotAddress = Allocate(TYPE_SIZES[DataType.Address]);
	if (IsInvalidAddress(unSlotAddress)) {
		throw new Error("Allocate() failed to create string-address slot storage.");
	}

	const TextAddress = new Address(unTextMemoryAddress);
	for (let unIndex = 0; unIndex < strExpectedText.length; unIndex++) {
		TextAddress.SetUChar(strExpectedText.charCodeAt(unIndex), BigInt(unIndex));
	}

	TextAddress.SetUChar(0, BigInt(strExpectedText.length));

	const AddressSlot = new Address(unSlotAddress);
	AddressSlot.SetAddress(unTextMemoryAddress);

	if (AddressSlot.GetStringAddress() !== strExpectedText) {
		throw new Error("GetStringAddress() did not decode the pointed text.");
	}

	AddressSlot.SetAddress(0n);
	if (AddressSlot.GetStringAddress() !== null) {
		throw new Error("GetStringAddress() did not return null for an empty string-address slot.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	for (const unAddress of [unSlotAddress, unTextMemoryAddress]) {
		if (IsInvalidAddress(unAddress)) {
			continue;
		}

		try {
			if (Deallocate(unAddress) !== true) {
				throw new Error("Deallocate() failed to release the Address allocation.");
			}
		} catch (CleanupError) {
			vecErrors.push(CleanupError);
		}
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Address operation and cleanup failed.");
}
```

### `Address.GetUChar`

`GetUChar(nAddressOffset?)` returns the unsigned byte as an integer `number`
at this address plus the signed `bigint` byte offset. The offset defaults to
`0n`. The addressed byte must be readable.

```js
const { Address, Allocate, Deallocate } = require("memory");

const unAllocationByteCount = 2;
const nAddressOffset = 0x1n;
const unExpectedByteValue = 0xFA;

const vecErrors = [];
const unAllocationAddress = Allocate(unAllocationByteCount);
if ((typeof unAllocationAddress !== "bigint") || (unAllocationAddress <= 0n)) {
	throw new Error("Allocate() returned an invalid address.");
}

try {
	const CharacterAddress = new Address(unAllocationAddress);
	CharacterAddress.SetUChar(unExpectedByteValue, nAddressOffset);

	if (CharacterAddress.GetUChar(nAddressOffset) !== unExpectedByteValue) {
		throw new Error("GetUChar() did not read the written value.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Deallocate(unAllocationAddress) !== true) {
			throw new Error("Deallocate() failed to release the Address allocation.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Address operation and cleanup failed.");
}
```

### `Address.GetUInt`

`GetUInt(nAddressOffset?)` returns an unsigned integer `number` read as a
native `unsigned int` at this address plus the signed `bigint` byte offset.
The offset defaults to `0n`. The entire `unsigned int` must lie within
readable storage.

```js
const { Address, Allocate, Deallocate } = require("memory");

const unAllocationByteCount = 4;
const unExpectedValue = 4_000_000_000;

const vecErrors = [];
const unAllocationAddress = Allocate(unAllocationByteCount);
if ((typeof unAllocationAddress !== "bigint") || (unAllocationAddress <= 0n)) {
	throw new Error("Allocate() returned an invalid address.");
}

try {
	const IntegerAddress = new Address(unAllocationAddress);
	IntegerAddress.SetUInt(unExpectedValue);

	if (IntegerAddress.GetUInt() !== unExpectedValue) {
		throw new Error("GetUInt() did not read the written value.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Deallocate(unAllocationAddress) !== true) {
			throw new Error("Deallocate() failed to release the Address allocation.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Address operation and cleanup failed.");
}
```

### `Address.GetULong`

`GetULong(nAddressOffset?)` reads a native `unsigned long` at this address
plus the signed `bigint` byte offset, which defaults to `0n`. It returns
`bigint` when `sizeof(unsigned long) > sizeof(unsigned int)` and `number`
otherwise. Use `TYPE_SIZES[DataType.ULong]` for the required readable byte count.

```js
const { Address, Allocate, DataType, Deallocate, TYPE_SIZES } = require("memory");

const unAllocationByteCount = TYPE_SIZES[DataType.ULong];
const unExpectedValue = (unAllocationByteCount > TYPE_SIZES[DataType.UInt]) ? 5_000_000_000n : 3_000_000_000;
const vecErrors = [];
const unAllocationAddress = Allocate(unAllocationByteCount);
if ((typeof unAllocationAddress !== "bigint") || (unAllocationAddress <= 0n)) {
	throw new Error("Allocate() returned an invalid address.");
}

try {
	const UnsignedLongAddress = new Address(unAllocationAddress);
	UnsignedLongAddress.SetULong(unExpectedValue);

	if (UnsignedLongAddress.GetULong() !== unExpectedValue) {
		throw new Error("GetULong() did not preserve the selected-platform value.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Deallocate(unAllocationAddress) !== true) {
			throw new Error("Deallocate() failed to release the Address allocation.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Address operation and cleanup failed.");
}
```

### `Address.GetULongLong`

`GetULongLong(nAddressOffset?)` returns a nonnegative `bigint` read from the
native `unsigned long long` at this address plus the signed `bigint` byte
offset. The offset defaults to `0n`. The entire `unsigned long long` must lie
within readable storage.

```js
const { Address, Allocate, Deallocate } = require("memory");

const unAllocationByteCount = 8;
const unExpectedValue = 12_345_678_901_234n;

const vecErrors = [];
const unAllocationAddress = Allocate(unAllocationByteCount);
if ((typeof unAllocationAddress !== "bigint") || (unAllocationAddress <= 0n)) {
	throw new Error("Allocate() returned an invalid address.");
}

try {
	const UnsignedLongLongAddress = new Address(unAllocationAddress);
	UnsignedLongLongAddress.SetULongLong(unExpectedValue);

	if (UnsignedLongLongAddress.GetULongLong() !== unExpectedValue) {
		throw new Error("GetULongLong() did not read the written value.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Deallocate(unAllocationAddress) !== true) {
			throw new Error("Deallocate() failed to release the Address allocation.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Address operation and cleanup failed.");
}
```

### `Address.GetUShort`

`GetUShort(nAddressOffset?)` returns an unsigned integer `number` read as a
native `unsigned short` at this address plus the signed `bigint` byte offset.
The offset defaults to `0n`. The entire `unsigned short` must lie within
readable storage.

```js
const { Address, Allocate, Deallocate } = require("memory");

const unAllocationByteCount = 4;
const nAddressOffset = 0x2n;
const unExpectedValue = 65_000;

const vecErrors = [];
const unAllocationAddress = Allocate(unAllocationByteCount);
if ((typeof unAllocationAddress !== "bigint") || (unAllocationAddress <= 0n)) {
	throw new Error("Allocate() returned an invalid address.");
}

try {
	const UnsignedShortAddress = new Address(unAllocationAddress);
	UnsignedShortAddress.SetUShort(unExpectedValue, nAddressOffset);

	if (UnsignedShortAddress.GetUShort(nAddressOffset) !== unExpectedValue) {
		throw new Error("GetUShort() did not read the written value.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Deallocate(unAllocationAddress) !== true) {
			throw new Error("Deallocate() failed to release the Address allocation.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Address operation and cleanup failed.");
}
```

### `Address.GetVirtualFunction`

`GetVirtualFunction(unVirtualFunctionIndex)` reads a virtual-table slot and
returns its function address as `bigint`. The object address must be nonzero.
The result is `0n` for a null virtual table or a null entry. Pass a known
valid slot index for the object's layout and keep the object and slot readable
throughout the call.

When a table is present, the binding converts the index to a number and
requires an integer from `0` through `2_147_483_647`. It reads the table again
after conversion because conversion can run JavaScript. An initially null
table returns `0n` without using the index. The example reads a table built in
plugin-owned memory and verifies the returned address and null cases.

```js
const { Address, Allocate, DataType, Deallocate, TYPE_SIZES } = require("memory");
const { GetBinarySymbol } = require("memory/manager");

const IsInvalidAddress = (unAddress) => (typeof unAddress !== "bigint") || (unAddress <= 0n);
const unAddressByteCount = TYPE_SIZES[DataType.Address];
const unVirtualFunctionIndex = 0;
const unCreateInterfaceAddress = GetBinarySymbol("server", "CreateInterface");
if (IsInvalidAddress(unCreateInterfaceAddress)) {
	throw new Error("GetBinarySymbol() did not resolve CreateInterface.");
}

const vecErrors = [];
let unObjectMemoryAddress = 0n;
let unVirtualTableMemoryAddress = 0n;

try {
	unObjectMemoryAddress = Allocate(unAddressByteCount);
	if (IsInvalidAddress(unObjectMemoryAddress)) {
		throw new Error("Allocate() failed to create object storage.");
	}

	unVirtualTableMemoryAddress = Allocate(unAddressByteCount);
	if (IsInvalidAddress(unVirtualTableMemoryAddress)) {
		throw new Error("Allocate() failed to create virtual-table storage.");
	}

	const ObjectAddress = new Address(unObjectMemoryAddress).SetAddress(unVirtualTableMemoryAddress);
	const VirtualTableAddress = new Address(unVirtualTableMemoryAddress).SetAddress(unCreateInterfaceAddress);

	const unVirtualFunctionAddress = ObjectAddress.GetVirtualFunction(unVirtualFunctionIndex);
	if (unVirtualFunctionAddress !== unCreateInterfaceAddress) {
		throw new Error("GetVirtualFunction() did not return the stored function address.");
	}

	VirtualTableAddress.SetAddress(0n);
	if (ObjectAddress.GetVirtualFunction(unVirtualFunctionIndex) !== 0n) {
		throw new Error("GetVirtualFunction() did not preserve a null virtual-table entry.");
	}

	ObjectAddress.SetAddress(0n);
	if (ObjectAddress.GetVirtualFunction(unVirtualFunctionIndex) !== 0n) {
		throw new Error("GetVirtualFunction() did not preserve a null virtual table.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	for (const unAddress of [unVirtualTableMemoryAddress, unObjectMemoryAddress]) {
		if (IsInvalidAddress(unAddress)) {
			continue;
		}

		try {
			if (Deallocate(unAddress) !== true) {
				throw new Error("Deallocate() failed to release the Address allocation.");
			}
		} catch (CleanupError) {
			vecErrors.push(CleanupError);
		}
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Address operation and cleanup failed.");
}
```

### `Address.IsOverlapping`

`IsOverlapping(DestinationAddressLike, unByteCount)` returns `true` when the
two half-open ranges share at least one byte. Each starts at its respective
address, includes that address, and ends just before `address + BigInt(unByteCount)`.
`DestinationAddressLike` can be a `bigint` or `BaseAddress` wrapper.
`unByteCount` must be a positive safe integer `number`. An invalid count
throws `TypeError`. The check compares address values. The caller must
establish that any subsequent memory access is valid.

```js
const { Address, Allocate, Deallocate } = require("memory");

const unAllocationByteCount = 32;
const nOverlappingAddressOffset = 0x8n;
const nDisjointAddressOffset = 0x10n;
const unComparedByteCount = 16;

const vecErrors = [];
const unAllocationAddress = Allocate(unAllocationByteCount);
if ((typeof unAllocationAddress !== "bigint") || (unAllocationAddress <= 0n)) {
	throw new Error("Allocate() returned an invalid address.");
}

try {
	const SourceAddress = new Address(unAllocationAddress);
	const OverlappingAddress = SourceAddress.Add(nOverlappingAddressOffset);
	const DisjointAddress = SourceAddress.Add(nDisjointAddressOffset);

	const bOverlappingRangesIntersect = SourceAddress.IsOverlapping(OverlappingAddress, unComparedByteCount);
	const bAdjacentRangesIntersect = SourceAddress.IsOverlapping(DisjointAddress, unComparedByteCount);
	if ((bOverlappingRangesIntersect !== true) || (bAdjacentRangesIntersect !== false)) {
		throw new Error("IsOverlapping() returned inconsistent range results.");
	}

	let bInvalidByteCountRejected = false;

	try {
		SourceAddress.IsOverlapping(OverlappingAddress, 0);
	} catch (InvalidCountError) {
		if ((InvalidCountError === null) || (InvalidCountError === undefined) || (InvalidCountError.name !== "TypeError")) {
			throw InvalidCountError;
		}

		bInvalidByteCountRejected = true;
	}

	if (!bInvalidByteCountRejected) {
		throw new Error("IsOverlapping() accepted a non-positive byte count.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Deallocate(unAllocationAddress) !== true) {
			throw new Error("Deallocate() failed to release the Address allocation.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Address operation and cleanup failed.");
}
```

### `Address.MakeFunction`

`MakeFunction(CallingConventionOrFunctionInformation?, vecArgumentTypes?, strReturnType?)`
returns a `Function` bound to this wrapper's address. Pass a convention from
`Convention`, a list of argument types from `DataType`, and a return type
from `DataType`. Their defaults are `Convention.Cdecl`, `[]`, and
`DataType.Void`.

A `FunctionInfo` argument supplies `CallingConvention`, `ArgumentTypes`, and
`ReturnType`. Both forms bind this wrapper's address as an ordinary function
with `ThisObject` set to `null`. Keep the code's binary loaded for every call
or hook. Use the actual signature of the selected export. The example uses
the C ABI of the server's `CreateInterface` export.

```js
const { Address, Convention, DataType, NULL } = require("memory");
const { GetAllInterfaceNames, GetInterfaceRecord } = require("interfaces");
const { GetBinarySymbol } = require("memory/manager");

const IsServerGameDLLInterfaceName = (strInterfaceName) => strInterfaceName.startsWith("ServerGameDLL");
const unCreateInterfaceAddress = GetBinarySymbol("server", "CreateInterface");
if ((typeof unCreateInterfaceAddress !== "bigint") || (unCreateInterfaceAddress <= 0n)) {
	throw new Error("GetBinarySymbol() did not resolve CreateInterface.");
}

const vecInterfaceNames = GetAllInterfaceNames();
const strInterfaceName = vecInterfaceNames.find(IsServerGameDLLInterfaceName);
if (strInterfaceName === undefined) {
	throw new Error("GetAllInterfaceNames() could not resolve ServerGameDLL.");
}

const InterfaceRecord = GetInterfaceRecord(strInterfaceName);
if (InterfaceRecord === null) {
	throw new Error("GetInterfaceRecord() did not return ServerGameDLL.");
}

const CreateInterfaceFunction = new Address(unCreateInterfaceAddress).MakeFunction(Convention.Cdecl, [DataType.String, DataType.Address], DataType.Address);
if (CreateInterfaceFunction.Address !== unCreateInterfaceAddress) {
	throw new Error("MakeFunction() did not bind the CreateInterface address.");
}

const unInterfaceAddress = CreateInterfaceFunction.Call(strInterfaceName, NULL);
if ((unInterfaceAddress === NULL) || (unInterfaceAddress !== InterfaceRecord.Address)) {
	throw new Error("The Address-backed function returned an unexpected interface.");
}
```

### `Address.MakeVirtualFunction`

`MakeVirtualFunction(VirtualFunctionIndexOrInformation, strCallingConvention?, vecArgumentTypes?, strReturnType?)`
returns a `Function` bound to a virtual-table entry. Pass a nonnegative slot
index `number` with the known signature. The defaults are `Convention.Thiscall`,
`[]`, and `DataType.Void`. The lookup and `ThisObject` use this wrapper's
unadjusted address. A null table or entry produces a `Function` with `Address`
set to `0n`.

A `FunctionInfo` supplies `VTableIndex`, `CallingConvention`, `ArgumentTypes`,
and `ReturnType`. If its argument types begin with `DataType.Address`, the
bound `ThisObject` supplies that argument. `SignatureArgumentTypes` retains
the complete signature and `ArgumentTypes` lists what the caller supplies.

Keep the borrowed object, table, and code addresses valid for the lifetime of
the calls or hooks that use them. The example uses a C factory address as a
fixture and inspects metadata only. Invoke or hook a member wrapper only with
a live object and a slot whose actual ABI matches the wrapper's signature.

```js
const { Address, Allocate, Convention, DataType, Deallocate, TYPE_SIZES } = require("memory");
const { GetBinarySymbol } = require("memory/manager");

const IsInvalidAddress = (unAddress) => (typeof unAddress !== "bigint") || (unAddress <= 0n);
const unAddressByteCount = TYPE_SIZES[DataType.Address];
const unVirtualFunctionIndex = 0;
const unCreateInterfaceAddress = GetBinarySymbol("server", "CreateInterface");
if (IsInvalidAddress(unCreateInterfaceAddress)) {
	throw new Error("GetBinarySymbol() did not resolve CreateInterface.");
}

const vecErrors = [];
let unObjectMemoryAddress = 0n;
let unVirtualTableMemoryAddress = 0n;

try {
	unObjectMemoryAddress = Allocate(unAddressByteCount);
	if (IsInvalidAddress(unObjectMemoryAddress)) {
		throw new Error("Allocate() failed to create object storage.");
	}

	unVirtualTableMemoryAddress = Allocate(unAddressByteCount);
	if (IsInvalidAddress(unVirtualTableMemoryAddress)) {
		throw new Error("Allocate() failed to create virtual-table storage.");
	}

	new Address(unObjectMemoryAddress).SetAddress(unVirtualTableMemoryAddress);
	new Address(unVirtualTableMemoryAddress).SetAddress(unCreateInterfaceAddress);

	const VirtualFunction = new Address(unObjectMemoryAddress).MakeVirtualFunction(unVirtualFunctionIndex, Convention.Thiscall, [], DataType.Address);
	const bMatchingFunctionAddress = VirtualFunction.Address === unCreateInterfaceAddress;
	const bMatchingThisObjectAddress = VirtualFunction.ThisObject === unObjectMemoryAddress;
	const bMatchingHookOptionAddress = VirtualFunction.Options.ThisObject === unObjectMemoryAddress;
	if (!bMatchingFunctionAddress || !bMatchingThisObjectAddress || !bMatchingHookOptionAddress) {
		throw new Error("MakeVirtualFunction() did not retain the virtual-table slot and object context.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	for (const unAddress of [unVirtualTableMemoryAddress, unObjectMemoryAddress]) {
		if (IsInvalidAddress(unAddress)) {
			continue;
		}

		try {
			if (Deallocate(unAddress) !== true) {
				throw new Error("Deallocate() failed to release the Address allocation.");
			}
		} catch (CleanupError) {
			vecErrors.push(CleanupError);
		}
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Address operation and cleanup failed.");
}
```

### `Address.MoveFrom`

`MoveFrom(SourceAddressLike, unByteCount)` copies bytes into this address from
a `bigint` address or `BaseAddress` wrapper. Pass a positive byte count as a
safe integer `number` or a `bigint` that fits the native size type. The source
range must be readable and the destination range writable. Both addresses must
be nonzero. The ranges may overlap, and the method returns `true` on success.

```js
const { Address, Allocate, Deallocate } = require("memory");

const vecInitialBytes = [0x01, 0x02, 0x03, 0x04];
const vecExpectedBytes = [0x01, 0x02, 0x01, 0x02, 0x03, 0x04];
const unAllocationByteCount = vecExpectedBytes.length;
const nDestinationAddressOffset = 0x2n;
const unMovedByteCount = vecInitialBytes.length;

const vecErrors = [];
const unAllocationAddress = Allocate(unAllocationByteCount);
if ((typeof unAllocationAddress !== "bigint") || (unAllocationAddress <= 0n)) {
	throw new Error("Allocate() returned an invalid address.");
}

try {
	const SourceAddress = new Address(unAllocationAddress);
	for (const [unIndex, unByteValue] of vecInitialBytes.entries()) {
		SourceAddress.SetUChar(unByteValue, BigInt(unIndex));
	}

	const DestinationAddress = SourceAddress.Add(nDestinationAddressOffset);
	if (DestinationAddress.Address !== (unAllocationAddress + nDestinationAddressOffset)) {
		throw new Error("Address.Add() did not compute the destination address.");
	}

	if (DestinationAddress.MoveFrom(SourceAddress, unMovedByteCount) !== true) {
		throw new Error("MoveFrom() returned failure.");
	}

	for (const [unIndex, unExpectedByte] of vecExpectedBytes.entries()) {
		if (SourceAddress.GetUChar(BigInt(unIndex)) !== unExpectedByte) {
			throw new Error(`Address.MoveFrom() produced an unexpected byte at index ${unIndex}.`);
		}
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Deallocate(unAllocationAddress) !== true) {
			throw new Error("Deallocate() failed to release the Address allocation.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Address operation and cleanup failed.");
}
```

### `Address.MoveTo`

`MoveTo(DestinationAddressLike, unByteCount)` copies bytes from this address
to a `bigint` address or `BaseAddress` wrapper. Pass a positive byte count
as a safe integer `number` or a `bigint` that fits the native size type.
The source range must be readable and the destination range writable. Both
addresses must be nonzero. The ranges may overlap, and the method returns
`true` on success.

```js
const { Address, Allocate, Deallocate } = require("memory");

const vecInitialBytes = [0x0A, 0x14, 0x1E, 0x28];
const vecExpectedBytes = [0x0A, 0x14, 0x0A, 0x14, 0x1E, 0x28];
const unAllocationByteCount = vecExpectedBytes.length;
const nDestinationAddressOffset = 0x2n;
const unMovedByteCount = vecInitialBytes.length;

const vecErrors = [];
const unAllocationAddress = Allocate(unAllocationByteCount);
if ((typeof unAllocationAddress !== "bigint") || (unAllocationAddress <= 0n)) {
	throw new Error("Allocate() returned an invalid address.");
}

try {
	const SourceAddress = new Address(unAllocationAddress);
	for (const [unIndex, unByteValue] of vecInitialBytes.entries()) {
		SourceAddress.SetUChar(unByteValue, BigInt(unIndex));
	}

	const DestinationAddress = SourceAddress.Add(nDestinationAddressOffset);
	if (DestinationAddress.Address !== (unAllocationAddress + nDestinationAddressOffset)) {
		throw new Error("Address.Add() did not compute the destination address.");
	}

	if (SourceAddress.MoveTo(DestinationAddress, unMovedByteCount) !== true) {
		throw new Error("MoveTo() returned failure.");
	}

	for (const [unIndex, unExpectedByte] of vecExpectedBytes.entries()) {
		if (SourceAddress.GetUChar(BigInt(unIndex)) !== unExpectedByte) {
			throw new Error(`Address.MoveTo() produced an unexpected byte at index ${unIndex}.`);
		}
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Deallocate(unAllocationAddress) !== true) {
			throw new Error("Deallocate() failed to release the Address allocation.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Address operation and cleanup failed.");
}
```

### `Address.ReadAddress`

`ReadAddress(nAddressOffset?)` returns the stored native address as `bigint`,
including `0n` for a null slot value. The slot starts at this address plus
the signed `bigint` byte offset, which defaults to `0n`. Keep the entire
`TYPE_SIZES[DataType.Address]` byte slot readable. The method accesses only
the slot itself.

```js
const { Address, Allocate, DataType, Deallocate, TYPE_SIZES } = require("memory");

const unTargetByteCount = 4;
const unAddressSlotByteCount = TYPE_SIZES[DataType.Address];

const IsInvalidAddress = (unAddress) => (typeof unAddress !== "bigint") || (unAddress <= 0n);
const vecErrors = [];
let unTargetMemoryAddress = 0n;
let unSlotAddress = 0n;

try {
	unTargetMemoryAddress = Allocate(unTargetByteCount);
	if (IsInvalidAddress(unTargetMemoryAddress)) {
		throw new Error("Allocate() failed to create target storage.");
	}

	unSlotAddress = Allocate(unAddressSlotByteCount);
	if (IsInvalidAddress(unSlotAddress)) {
		throw new Error("Allocate() failed to create address-slot storage.");
	}

	const AddressSlot = new Address(unSlotAddress);
	AddressSlot.SetAddress(unTargetMemoryAddress);

	if (AddressSlot.ReadAddress() !== unTargetMemoryAddress) {
		throw new Error("ReadAddress() did not return the stored address.");
	}

	AddressSlot.SetAddress(0n);
	if (AddressSlot.ReadAddress() !== 0n) {
		throw new Error("ReadAddress() did not preserve a null address slot.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	for (const unAddress of [unSlotAddress, unTargetMemoryAddress]) {
		if (IsInvalidAddress(unAddress)) {
			continue;
		}

		try {
			if (Deallocate(unAddress) !== true) {
				throw new Error("Deallocate() failed to release the Address allocation.");
			}
		} catch (CleanupError) {
			vecErrors.push(CleanupError);
		}
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Address operation and cleanup failed.");
}
```

### `Address.Reallocate`

`Reallocate(unByteCount)` resizes an owning wrapper's live allocation and
returns the same wrapper. Pass a positive byte count as a safe integer
`number` or a `bigint` that fits the native size type. The resized allocation
preserves the prefix up to the smaller of the old and new sizes. Initialize
any added bytes before reading them.

A successful resize can move the allocation and updates this wrapper's
`Address`. Recreate borrowed views from that address after a resize. A
non-owning call throws. If the allocator cannot resize the block, the method
throws and the original allocation remains owned by this wrapper.

```js
const { Address, Allocate, DataType, Deallocate, GetDataTypeSize } = require("memory");

const unInitialByteCount = GetDataTypeSize(DataType.Int);
const unResizedByteCount = unInitialByteCount * 2;
const nExtendedValueOffset = BigInt(unInitialByteCount);
const nInitialValue = 123_456;
const nExtendedValue = 654_321;

const vecErrors = [];
let AllocationOwner = null;

const unAllocationAddress = Allocate(unInitialByteCount);
if ((typeof unAllocationAddress !== "bigint") || (unAllocationAddress <= 0n)) {
	throw new Error("Allocate() returned an invalid address.");
}

try {
	AllocationOwner = new Address(unAllocationAddress, true);
	if ((AllocationOwner.Null !== false) || (AllocationOwner.Owned !== true)) {
		throw new Error("Address construction failed to establish ownership.");
	}

	AllocationOwner.SetInt(nInitialValue);

	if (AllocationOwner.Reallocate(unResizedByteCount) !== AllocationOwner) {
		throw new Error("Reallocate() did not return the owning Address.");
	}

	if ((AllocationOwner.Null !== false) || (AllocationOwner.Owned !== true)) {
		throw new Error("Reallocate() returned an invalid owning Address.");
	}

	if (AllocationOwner.GetInt() !== nInitialValue) {
		throw new Error("Reallocate() did not preserve the initial value.");
	}

	if (AllocationOwner.SetInt(nExtendedValue, nExtendedValueOffset) !== AllocationOwner) {
		throw new Error("SetInt() did not return the owning Address.");
	}

	if (AllocationOwner.GetInt(nExtendedValueOffset) !== nExtendedValue) {
		throw new Error("GetInt() did not return the value written in the extended range.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		const bMemoryReleased = (AllocationOwner === null) ? Deallocate(unAllocationAddress) : AllocationOwner.Deallocate();
		if (bMemoryReleased !== true) {
			throw new Error("Deallocate() failed to release the Address allocation.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}

	if (AllocationOwner !== null) {
		try {
			if ((AllocationOwner.Address !== 0n) || (AllocationOwner.Owned !== false)) {
				throw new Error("Address.Deallocate() retained owning wrapper state.");
			}
		} catch (VerificationError) {
			vecErrors.push(VerificationError);
		}
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Address operation and cleanup failed.");
}
```

### `Address.SearchBytes`

`SearchBytes(BytePattern, unByteCount)` searches forward from this nonzero
address. It returns the first matching address as `bigint`, or `0n` when
the pattern is absent.

Pass a nonempty string to search its UTF-8 bytes or a nonempty array of bytes.
Each converted array value must be an integer from `0` through `255`. Pass
`unByteCount` as a positive safe integer `number` or a `bigint` that fits
the native size type. The count must cover at least the pattern's byte length,
and the full search range must remain readable.

```js
const { Address, Allocate, Deallocate } = require("memory");

const vecMemoryBytes = [0x10, 0x20, 0xDE, 0xAD, 0xBE, 0xEF, 0x30, 0x40];
const vecSearchPattern = [0xDE, 0xAD, 0xBE, 0xEF];
const vecMissingPattern = [0xFF];
const unAllocationByteCount = vecMemoryBytes.length;
const nExpectedMatchOffset = 0x2n;

const vecErrors = [];
const unAllocationAddress = Allocate(unAllocationByteCount);
if ((typeof unAllocationAddress !== "bigint") || (unAllocationAddress <= 0n)) {
	throw new Error("Allocate() returned an invalid address.");
}

try {
	const SearchAddress = new Address(unAllocationAddress);
	for (const [unIndex, unByteValue] of vecMemoryBytes.entries()) {
		SearchAddress.SetUChar(unByteValue, BigInt(unIndex));
	}

	const unMatchAddress = SearchAddress.SearchBytes(vecSearchPattern, unAllocationByteCount);
	const unMissingPatternAddress = SearchAddress.SearchBytes(vecMissingPattern, unAllocationByteCount);
	if ((unMatchAddress !== (unAllocationAddress + nExpectedMatchOffset)) || (unMissingPatternAddress !== 0n)) {
		throw new Error("SearchBytes() returned an unexpected address.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Deallocate(unAllocationAddress) !== true) {
			throw new Error("Deallocate() failed to release the Address allocation.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Address operation and cleanup failed.");
}
```

### `Address.SetBool`

`SetBool(bBooleanValue, nAddressOffset?)` writes a JavaScript `boolean` as a
native `bool` at this address plus the signed `bigint` byte offset. The offset
defaults to `0n`. The entire `bool` must lie within writable storage. The
method throws for an invalid value and returns the same `Address` on success.

```js
const { Address, Allocate, Deallocate } = require("memory");

const unAllocationByteCount = 2;
const nBooleanOffset = 0x1n;

const vecErrors = [];
const unAllocationAddress = Allocate(unAllocationByteCount);
if ((typeof unAllocationAddress !== "bigint") || (unAllocationAddress <= 0n)) {
	throw new Error("Allocate() returned an invalid address.");
}

try {
	const BooleanAddress = new Address(unAllocationAddress);
	const bReturnedReceiver = BooleanAddress.SetBool(true, nBooleanOffset) === BooleanAddress;
	const bBooleanWritten = BooleanAddress.GetBool(nBooleanOffset) === true;
	if (!bReturnedReceiver || !bBooleanWritten) {
		throw new Error("SetBool() did not write or return its receiver.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Deallocate(unAllocationAddress) !== true) {
			throw new Error("Deallocate() failed to release the Address allocation.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Address operation and cleanup failed.");
}
```

### `Address.SetChar`

`SetChar(nCharacterValue, nAddressOffset?)` writes a signed eight-bit `char`
at this address plus the signed `bigint` byte offset, which defaults to `0n`.
Pass an integer `number` from `-128` through `127` and ensure the addressed
byte is writable. The binding checks the converted integer before narrowing.
On success, the method returns the same `Address`.

```js
const { Address, Allocate, Deallocate } = require("memory");

const unAllocationByteCount = 2;
const nCharacterOffset = 0x1n;
const nExpectedCharacterValue = 12;

const vecErrors = [];
const unAllocationAddress = Allocate(unAllocationByteCount);
if ((typeof unAllocationAddress !== "bigint") || (unAllocationAddress <= 0n)) {
	throw new Error("Allocate() returned an invalid address.");
}

try {
	const CharacterAddress = new Address(unAllocationAddress);
	const bReturnedReceiver = CharacterAddress.SetChar(nExpectedCharacterValue, nCharacterOffset) === CharacterAddress;
	const bCharacterWritten = CharacterAddress.GetChar(nCharacterOffset) === nExpectedCharacterValue;
	if (!bReturnedReceiver || !bCharacterWritten) {
		throw new Error("SetChar() did not write or return its receiver.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Deallocate(unAllocationAddress) !== true) {
			throw new Error("Deallocate() failed to release the Address allocation.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Address operation and cleanup failed.");
}
```

### `Address.SetDouble`

`SetDouble(dblDoubleValue, nAddressOffset?)` writes a finite `number` as a
native `double` at this address plus the signed `bigint` byte offset. The
offset defaults to `0n`. The entire `double` must lie within writable storage.
On success, the method returns the same `Address`.

```js
const { Address, Allocate, Deallocate } = require("memory");

const unAllocationByteCount = 16;
const nDoubleOffset = 0x8n;
const dblExpectedValue = Math.PI;

const vecErrors = [];
const unAllocationAddress = Allocate(unAllocationByteCount);
if ((typeof unAllocationAddress !== "bigint") || (unAllocationAddress <= 0n)) {
	throw new Error("Allocate() returned an invalid address.");
}

try {
	const DoubleAddress = new Address(unAllocationAddress);
	const bReturnedReceiver = DoubleAddress.SetDouble(dblExpectedValue, nDoubleOffset) === DoubleAddress;
	const bDoubleWritten = DoubleAddress.GetDouble(nDoubleOffset) === dblExpectedValue;
	if (!bReturnedReceiver || !bDoubleWritten) {
		throw new Error("SetDouble() did not write or return its receiver.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Deallocate(unAllocationAddress) !== true) {
			throw new Error("Deallocate() failed to release the Address allocation.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Address operation and cleanup failed.");
}
```

### `Address.SetFloat`

`SetFloat(flFloatValue, nAddressOffset?)` writes a finite `number` as a
native `float` at this address plus the signed `bigint` byte offset. The
offset defaults to `0n`. The value must fit within the finite `float` range
and is rounded to single precision. The entire `float` must lie within
writable storage. On success, the method returns the same `Address`.

```js
const { Address, Allocate, Deallocate } = require("memory");

const unAllocationByteCount = 8;
const nFloatOffset = 0x4n;
const flExpectedValue = 1.25;

const vecErrors = [];
const unAllocationAddress = Allocate(unAllocationByteCount);
if ((typeof unAllocationAddress !== "bigint") || (unAllocationAddress <= 0n)) {
	throw new Error("Allocate() returned an invalid address.");
}

try {
	const FloatAddress = new Address(unAllocationAddress);
	const bReturnedReceiver = FloatAddress.SetFloat(flExpectedValue, nFloatOffset) === FloatAddress;
	const bFloatWritten = FloatAddress.GetFloat(nFloatOffset) === flExpectedValue;
	if (!bReturnedReceiver || !bFloatWritten) {
		throw new Error("SetFloat() did not write or return its receiver.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Deallocate(unAllocationAddress) !== true) {
			throw new Error("Deallocate() failed to release the Address allocation.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Address operation and cleanup failed.");
}
```

### `Address.SetInt`

`SetInt(nIntegerValue, nAddressOffset?)` writes a signed 32-bit `int` at
this address plus the signed `bigint` byte offset, which defaults to `0n`.
Pass an integer `number` from `-2_147_483_648` through `2_147_483_647`.
The entire `int` must lie within writable storage. The binding checks the
converted value before narrowing and returns the same `Address` on success.

```js
const { Address, Allocate, Deallocate } = require("memory");

const unAllocationByteCount = 8;
const nIntegerOffset = 0x4n;
const nExpectedValue = -123_456;

const vecErrors = [];
const unAllocationAddress = Allocate(unAllocationByteCount);
if ((typeof unAllocationAddress !== "bigint") || (unAllocationAddress <= 0n)) {
	throw new Error("Allocate() returned an invalid address.");
}

try {
	const IntegerAddress = new Address(unAllocationAddress);
	const bReturnedReceiver = IntegerAddress.SetInt(nExpectedValue, nIntegerOffset) === IntegerAddress;
	const bIntegerWritten = IntegerAddress.GetInt(nIntegerOffset) === nExpectedValue;
	if (!bReturnedReceiver || !bIntegerWritten) {
		throw new Error("SetInt() did not write or return its receiver.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Deallocate(unAllocationAddress) !== true) {
			throw new Error("Deallocate() failed to release the Address allocation.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Address operation and cleanup failed.");
}
```

### `Address.SetLong`

`SetLong(nLongValue, nAddressOffset?)` writes a signed native `long` at
this address plus the signed `bigint` byte offset, which defaults to `0n`.
Pass an in-range `bigint` when `TYPE_SIZES[DataType.Long]` exceeds
`TYPE_SIZES[DataType.Int]`. For the 32-bit `long` branch, pass an integer
`number` in the signed 32-bit range. Ensure the entire `long` is writable.
The binding checks the value before narrowing and returns the same `Address`
on success.

```js
const { Address, Allocate, DataType, Deallocate, TYPE_SIZES } = require("memory");

const unAllocationByteCount = TYPE_SIZES[DataType.Long];
const nExpectedValue = (unAllocationByteCount > TYPE_SIZES[DataType.Int]) ? -5_000_000_000n : -2000;
const vecErrors = [];
const unAllocationAddress = Allocate(unAllocationByteCount);
if ((typeof unAllocationAddress !== "bigint") || (unAllocationAddress <= 0n)) {
	throw new Error("Allocate() returned an invalid address.");
}

try {
	const LongAddress = new Address(unAllocationAddress);
	const bReturnedReceiver = LongAddress.SetLong(nExpectedValue) === LongAddress;
	const bLongWritten = LongAddress.GetLong() === nExpectedValue;
	if (!bReturnedReceiver || !bLongWritten) {
		throw new Error("SetLong() did not preserve the selected-platform value.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Deallocate(unAllocationAddress) !== true) {
			throw new Error("Deallocate() failed to release the Address allocation.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Address operation and cleanup failed.");
}
```

### `Address.SetLongLong`

`SetLongLong(nLongLongValue, nAddressOffset?)` writes a `bigint` in the
signed 64-bit range as a native `long long`. It writes at this address plus
the signed `bigint` byte offset, which defaults to `0n`. The entire `long long`
must lie within writable storage. On success, the method returns the same
`Address`.

```js
const { Address, Allocate, Deallocate } = require("memory");

const unAllocationByteCount = 8;
const nExpectedValue = -1_234_567_890_123n;

const vecErrors = [];
const unAllocationAddress = Allocate(unAllocationByteCount);
if ((typeof unAllocationAddress !== "bigint") || (unAllocationAddress <= 0n)) {
	throw new Error("Allocate() returned an invalid address.");
}

try {
	const LongLongAddress = new Address(unAllocationAddress);
	const bReturnedReceiver = LongLongAddress.SetLongLong(nExpectedValue) === LongLongAddress;
	const bLongLongWritten = LongLongAddress.GetLongLong() === nExpectedValue;
	if (!bReturnedReceiver || !bLongLongWritten) {
		throw new Error("SetLongLong() did not write or return its receiver.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Deallocate(unAllocationAddress) !== true) {
			throw new Error("Deallocate() failed to release the Address allocation.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Address operation and cleanup failed.");
}
```

### `Address.SetAddress`

`SetAddress(AddressLike, nAddressOffset?)` writes a `bigint` address or the
stored address of a `BaseAddress` wrapper into a native address slot. Pass
`0n` to store a null address. The slot starts at this address plus the signed
`bigint` byte offset, which defaults to `0n`. Keep the entire
`TYPE_SIZES[DataType.Address]` byte slot writable. On success, the method
returns the same `Address`. A stored value borrows the referenced memory.
Keep that memory live for any later access through the stored address.

```js
const { Address, Allocate, DataType, Deallocate, TYPE_SIZES } = require("memory");

const unTargetByteCount = 4;

const IsInvalidAddress = (unAddress) => (typeof unAddress !== "bigint") || (unAddress <= 0n);
const vecErrors = [];
let unTargetMemoryAddress = 0n;
let unSlotAddress = 0n;

try {
	unTargetMemoryAddress = Allocate(unTargetByteCount);
	if (IsInvalidAddress(unTargetMemoryAddress)) {
		throw new Error("Allocate() failed to create target storage.");
	}

	unSlotAddress = Allocate(TYPE_SIZES[DataType.Address]);
	if (IsInvalidAddress(unSlotAddress)) {
		throw new Error("Allocate() failed to create address-slot storage.");
	}

	const AddressSlot = new Address(unSlotAddress);
	const bReturnedReceiver = AddressSlot.SetAddress(unTargetMemoryAddress) === AddressSlot;
	const bAddressWritten = AddressSlot.ReadAddress() === unTargetMemoryAddress;
	if (!bReturnedReceiver || !bAddressWritten) {
		throw new Error("SetAddress() did not write or return its receiver.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	for (const unAddress of [unSlotAddress, unTargetMemoryAddress]) {
		if (IsInvalidAddress(unAddress)) {
			continue;
		}

		try {
			if (Deallocate(unAddress) !== true) {
				throw new Error("Deallocate() failed to release the Address allocation.");
			}
		} catch (CleanupError) {
			vecErrors.push(CleanupError);
		}
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Address operation and cleanup failed.");
}
```

### `Address.SetProtection`

`SetProtection(MemoryProtection, unByteCount)` requests a protection mode for
the range beginning at this nonzero address. Pass a positive byte count as a
safe integer `number` or a `bigint` that fits the native size type. The entire
range must fit within the native address space.

`MemoryProtection` accepts `""`, `"R"`, `"RW"`, `"X"`, `"RX"`, or `"RWX"`,
or an integer `number` from `0` through `5` in the same order. Invalid modes
or ranges throw. The boolean result reports success of the request, including
when the pages already had the requested protection.

Protection applies to whole OS pages that intersect the range. Ordinary heap
allocations can share pages with other allocations and allocator metadata.
The example requests read/write protection so it can still release the heap
allocation.

```js
const { Address, Allocate, Deallocate } = require("memory");

const unAllocationByteCount = 16;

const vecErrors = [];
const unAllocationAddress = Allocate(unAllocationByteCount);
if ((typeof unAllocationAddress !== "bigint") || (unAllocationAddress <= 0n)) {
	throw new Error("Allocate() returned an invalid address.");
}

try {
	const AllocationView = new Address(unAllocationAddress);
	if (AllocationView.SetProtection("RW", unAllocationByteCount) !== true) {
		throw new Error("SetProtection() could not apply read/write protection.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Deallocate(unAllocationAddress) !== true) {
			throw new Error("Deallocate() failed to release the Address allocation.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Address operation and cleanup failed.");
}
```

### `Address.SetShort`

`SetShort(nShortValue, nAddressOffset?)` writes a signed 16-bit `short` at
this address plus the signed `bigint` byte offset, which defaults to `0n`.
Pass an integer `number` from `-32_768` through `32_767`. The binding checks
the converted value before narrowing. The entire `short` must lie within
writable storage. On success, the method returns the same `Address`.

```js
const { Address, Allocate, Deallocate } = require("memory");

const unAllocationByteCount = 4;
const nShortOffset = 0x2n;
const nExpectedValue = -32_000;

const vecErrors = [];
const unAllocationAddress = Allocate(unAllocationByteCount);
if ((typeof unAllocationAddress !== "bigint") || (unAllocationAddress <= 0n)) {
	throw new Error("Allocate() returned an invalid address.");
}

try {
	const ShortAddress = new Address(unAllocationAddress);
	const bReturnedReceiver = ShortAddress.SetShort(nExpectedValue, nShortOffset) === ShortAddress;
	const bShortWritten = ShortAddress.GetShort(nShortOffset) === nExpectedValue;
	if (!bReturnedReceiver || !bShortWritten) {
		throw new Error("SetShort() did not write or return its receiver.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Deallocate(unAllocationAddress) !== true) {
			throw new Error("Deallocate() failed to release the Address allocation.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Address operation and cleanup failed.");
}
```

### `Address.SetUChar`

`SetUChar(unByteValue, nAddressOffset?)` writes an unsigned byte at this
address plus the signed `bigint` byte offset, which defaults to `0n`. Pass
an integer `number` from `0` through `255`. The binding checks the converted
value before narrowing. The addressed byte must be writable. On success, the
method returns the same `Address`.

```js
const { Address, Allocate, Deallocate } = require("memory");

const unAllocationByteCount = 2;
const nByteOffset = 0x1n;
const unExpectedByteValue = 0xFA;

const vecErrors = [];
const unAllocationAddress = Allocate(unAllocationByteCount);
if ((typeof unAllocationAddress !== "bigint") || (unAllocationAddress <= 0n)) {
	throw new Error("Allocate() returned an invalid address.");
}

try {
	const ByteAddress = new Address(unAllocationAddress);
	const bReturnedReceiver = ByteAddress.SetUChar(unExpectedByteValue, nByteOffset) === ByteAddress;
	const bByteWritten = ByteAddress.GetUChar(nByteOffset) === unExpectedByteValue;
	if (!bReturnedReceiver || !bByteWritten) {
		throw new Error("SetUChar() did not write or return its receiver.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Deallocate(unAllocationAddress) !== true) {
			throw new Error("Deallocate() failed to release the Address allocation.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Address operation and cleanup failed.");
}
```

### `Address.SetUInt`

`SetUInt(unIntegerValue, nAddressOffset?)` writes an unsigned 32-bit integer
at this address plus the signed `bigint` byte offset, which defaults to `0n`.
Pass an integer `number` from `0` through `0xFFFFFFFF`. The binding checks the
converted value before narrowing. The entire value must lie within writable
storage. On success, the method returns the same `Address`.

```js
const { Address, Allocate, Deallocate } = require("memory");

const unAllocationByteCount = 4;
const unExpectedValue = 4_000_000_000;

const vecErrors = [];
const unAllocationAddress = Allocate(unAllocationByteCount);
if ((typeof unAllocationAddress !== "bigint") || (unAllocationAddress <= 0n)) {
	throw new Error("Allocate() returned an invalid address.");
}

try {
	const IntegerAddress = new Address(unAllocationAddress);
	const bReturnedReceiver = IntegerAddress.SetUInt(unExpectedValue) === IntegerAddress;
	const bIntegerWritten = IntegerAddress.GetUInt() === unExpectedValue;
	if (!bReturnedReceiver || !bIntegerWritten) {
		throw new Error("SetUInt() did not write or return its receiver.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Deallocate(unAllocationAddress) !== true) {
			throw new Error("Deallocate() failed to release the Address allocation.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Address operation and cleanup failed.");
}
```

### `Address.SetULong`

`SetULong(unLongValue, nAddressOffset?)` writes a native `unsigned long` at
this address plus the signed `bigint` byte offset, which defaults to `0n`.
Pass an in-range, nonnegative `bigint` when `TYPE_SIZES[DataType.ULong]`
exceeds `TYPE_SIZES[DataType.UInt]`. For the 32-bit branch, pass an integer
`number` from `0` through `0xFFFFFFFF`. The binding checks the value before
narrowing. Ensure the entire `unsigned long` is writable. On success, the
method returns the same `Address`.

```js
const { Address, Allocate, DataType, Deallocate, TYPE_SIZES } = require("memory");

const unAllocationByteCount = TYPE_SIZES[DataType.ULong];
const unExpectedValue = (unAllocationByteCount > TYPE_SIZES[DataType.UInt]) ? 5_000_000_000n : 3_000_000_000;
const vecErrors = [];
const unAllocationAddress = Allocate(unAllocationByteCount);
if ((typeof unAllocationAddress !== "bigint") || (unAllocationAddress <= 0n)) {
	throw new Error("Allocate() returned an invalid address.");
}

try {
	const UnsignedLongAddress = new Address(unAllocationAddress);
	const bReturnedReceiver = UnsignedLongAddress.SetULong(unExpectedValue) === UnsignedLongAddress;
	const bUnsignedLongWritten = UnsignedLongAddress.GetULong() === unExpectedValue;
	if (!bReturnedReceiver || !bUnsignedLongWritten) {
		throw new Error("SetULong() did not preserve the selected-platform value.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Deallocate(unAllocationAddress) !== true) {
			throw new Error("Deallocate() failed to release the Address allocation.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Address operation and cleanup failed.");
}
```

### `Address.SetULongLong`

`SetULongLong(unLongLongValue, nAddressOffset?)` writes a `bigint` in the
unsigned 64-bit range as a native `unsigned long long`. It writes at this
address plus the signed `bigint` byte offset, which defaults to `0n`. The
entire `unsigned long long` must lie within writable storage. On success,
the method returns the same `Address`.

```js
const { Address, Allocate, Deallocate } = require("memory");

const unAllocationByteCount = 8;
const unExpectedValue = 12_345_678_901_234n;

const vecErrors = [];
const unAllocationAddress = Allocate(unAllocationByteCount);
if ((typeof unAllocationAddress !== "bigint") || (unAllocationAddress <= 0n)) {
	throw new Error("Allocate() returned an invalid address.");
}

try {
	const UnsignedLongLongAddress = new Address(unAllocationAddress);
	const bReturnedReceiver = UnsignedLongLongAddress.SetULongLong(unExpectedValue) === UnsignedLongLongAddress;
	const bUnsignedLongLongWritten = UnsignedLongLongAddress.GetULongLong() === unExpectedValue;
	if (!bReturnedReceiver || !bUnsignedLongLongWritten) {
		throw new Error("SetULongLong() did not write or return its receiver.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Deallocate(unAllocationAddress) !== true) {
			throw new Error("Deallocate() failed to release the Address allocation.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Address operation and cleanup failed.");
}
```

### `Address.SetUShort`

`SetUShort(unShortValue, nAddressOffset?)` writes an unsigned 16-bit `short`
at this address plus the signed `bigint` byte offset, which defaults to `0n`.
Pass an integer `number` from `0` through `65_535`. The binding checks the
converted value before narrowing. The entire `unsigned short` must lie within
writable storage. On success, the method returns the same `Address`.

```js
const { Address, Allocate, Deallocate } = require("memory");

const unAllocationByteCount = 4;
const nShortOffset = 0x2n;
const unExpectedValue = 65_000;

const vecErrors = [];
const unAllocationAddress = Allocate(unAllocationByteCount);
if ((typeof unAllocationAddress !== "bigint") || (unAllocationAddress <= 0n)) {
	throw new Error("Allocate() returned an invalid address.");
}

try {
	const UnsignedShortAddress = new Address(unAllocationAddress);
	const bReturnedReceiver = UnsignedShortAddress.SetUShort(unExpectedValue, nShortOffset) === UnsignedShortAddress;
	const bUnsignedShortWritten = UnsignedShortAddress.GetUShort(nShortOffset) === unExpectedValue;
	if (!bReturnedReceiver || !bUnsignedShortWritten) {
		throw new Error("SetUShort() did not write or return its receiver.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Deallocate(unAllocationAddress) !== true) {
			throw new Error("Deallocate() failed to release the Address allocation.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Address operation and cleanup failed.");
}
```

### `Address.Subtract`

`Subtract(nAddressOffset?)` returns a new non-owning `Address` at this
address minus the signed `bigint` byte offset, which defaults to `0n`. It
throws if the calculation goes outside the native address range. Use the
original owner to release the allocation. Any access through the new view
must fit within live storage.

```js
const { Address, Allocate, Deallocate } = require("memory");

const unAllocationByteCount = 16;
const nTailAddressOffset = 0xCn;

const vecErrors = [];
const unAllocationAddress = Allocate(unAllocationByteCount);
if ((typeof unAllocationAddress !== "bigint") || (unAllocationAddress <= 0n)) {
	throw new Error("Allocate() returned an invalid address.");
}

try {
	const unTailAddress = unAllocationAddress + nTailAddressOffset;
	const TailAddress = new Address(unTailAddress);
	const BeginningAddress = TailAddress.Subtract(nTailAddressOffset);
	const bMatchingBeginningAddress = BeginningAddress.Address === unAllocationAddress;
	const bMatchingTailAddress = TailAddress.Address === unTailAddress;
	const bNonOwningResult = BeginningAddress.Owned === false;
	if (!bMatchingBeginningAddress || !bMatchingTailAddress || !bNonOwningResult) {
		throw new Error("Subtract() returned an unexpected Address.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Deallocate(unAllocationAddress) !== true) {
			throw new Error("Deallocate() failed to release the Address allocation.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Address operation and cleanup failed.");
}
```

## Errors and lifecycle

- Use a nonnegative JavaScript `bigint` for raw addresses. `GetObjectAddress()`
  extracts an address from an address-backed object and returns `0n` for
  `null` or `undefined`.
- Release or resize an allocation only through its owner. `Allocate()`,
  `Reallocate()`, and `AllocateObject()` return raw addresses. Use `Owned` as
  a boolean and set it to `true` only when assigning exclusive cleanup of a
  live allocation to the wrapper. `Address.Deallocate()` and
  `Address.Reallocate()` throw when the flag is falsy.
- A successful resize may move the allocation. Rebuild borrowed views from
  the address returned by the root `Reallocate()` or from the owning
  wrapper's updated `Address`. Keep each view within the new allocation size.
- Built-in object views and address-arithmetic wrappers borrow storage.
  `MakeObject()` delegates to the registered `CreateFromAddress()` factory.
  Custom factories must also return borrowed views. Keep the native storage
  live for the duration of their use.
- Use `bigint` for function and hidden-context addresses. Match virtual-table
  slots, conventions, argument types, and return types to the selected binary.
- The native scalar writes check types and ranges before writing. `char`,
  `unsigned char`, and `short` use the signed 8-bit, unsigned 8-bit, and signed
  16-bit ranges, respectively. Finite `float` values must also fit the native
  range. `double` writes require finite values. For `number` integer setters,
  the converted value must be finite, integral, and in range. Check the
  individual contracts for `bigint` and direct `boolean` inputs.
- Track page protection separately if it must be restored. `SetProtection()`
  reports a boolean result.
- Native argument validation can throw `Error`. JavaScript guards can throw
  a subtype such as `TypeError`. The example accepts `Error` instances and
  preserves unexpected thrown values and any cleanup failure.

```js
const { Address, Allocate, Deallocate } = require("memory");

const unAllocationByteCount = 8;

const vecErrors = [];
const unAllocationAddress = Allocate(unAllocationByteCount);
if ((typeof unAllocationAddress !== "bigint") || (unAllocationAddress <= 0n)) {
	throw new Error("Allocate() returned an invalid address.");
}

function CreateInvalidAddress() {
	return new Address("0x1234");
}

function CallNonOwningAddressReallocate() {
	return new Address(unAllocationAddress).Reallocate(unAllocationByteCount);
}

function CallInvalidSetBool() {
	return new Address(unAllocationAddress).SetBool(1);
}

try {
	const vecInvalidOperations = [CreateInvalidAddress, CallNonOwningAddressReallocate, CallInvalidSetBool];
	for (const Operation of vecInvalidOperations) {
		try {
			Operation();
		} catch (ThrownValue) {
			if (!(ThrownValue instanceof Error)) {
				throw ThrownValue;
			}

			continue;
		}

		throw new Error("Invalid memory operation did not throw an Error.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Deallocate(unAllocationAddress) !== true) {
			throw new Error("Deallocate() failed to release the Address allocation.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Address operation and cleanup failed.");
}
```

## Address-backed QAngle examples

`AllocateObject(QAngle)` allocates storage for the registered mathlib type.
`MakeObject(QAngle, unAllocationAddress)` creates a borrowed `QAngle` view
whose `X`, `Y`, and `Z` properties access the three native floats. Release
the allocation with `Deallocate()` after use.

```js
const { AllocateObject, Deallocate, MakeObject } = require("memory");
const { ReadFloat } = require("memory/helpers");
const { QAngle } = require("mathlib");

const flPitch = 90;
const flYaw = 15;
const flRoll = 0;
const nYawOffset = BigInt(Float32Array.BYTES_PER_ELEMENT);
const nRollOffset = nYawOffset * 2n;

const vecErrors = [];
const unAllocationAddress = AllocateObject(QAngle);
if ((typeof unAllocationAddress !== "bigint") || (unAllocationAddress <= 0n)) {
	throw new Error("AllocateObject() returned an invalid QAngle address.");
}

try {
	const Angle = MakeObject(QAngle, unAllocationAddress);
	Angle.X = flPitch;
	Angle.Y = flYaw;
	Angle.Z = flRoll;

	if ((ReadFloat(unAllocationAddress) !== flPitch) || (ReadFloat(unAllocationAddress, nYawOffset) !== flYaw) || (ReadFloat(unAllocationAddress, nRollOffset) !== flRoll)) {
		throw new Error("QAngle did not write through to native memory.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Deallocate(unAllocationAddress) !== true) {
			throw new Error("The QAngle allocation was not released.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "QAngle write and cleanup failed.");
}
```

`ObjectTypeSize(ObjectTypeValue)` returns the byte size of a registered type.
`AllocateObject(ObjectTypeValue)` allocates that many bytes.

`CopyObjectToAddress()` writes an address-backed or detached value into a
destination allocation and returns the destination address. Pass a type to
`CopyAddressToObject()` to create a borrowed view of the copied storage. Pass
an existing address-backed target to copy into that target and return it.

```js
const {
	AllocateObject,
	CopyAddressToObject,
	CopyObjectToAddress,
	Deallocate,
	GetObjectAddress,
	MakeObject,
} = require("memory");
const { QAngle } = require("mathlib");

const IsInvalidAddress = (unAddress) => (typeof unAddress !== "bigint") || (unAddress <= 0n);
const vecErrors = [];
let unSourceAddress = 0n;
let unTargetAddress = 0n;

try {
	unSourceAddress = AllocateObject(QAngle);
	if (IsInvalidAddress(unSourceAddress)) {
		throw new Error("AllocateObject() returned an invalid source QAngle address.");
	}

	unTargetAddress = AllocateObject(QAngle);
	if (IsInvalidAddress(unTargetAddress)) {
		throw new Error("AllocateObject() returned an invalid target QAngle address.");
	}

	const Angle = MakeObject(QAngle, unSourceAddress);
	if (GetObjectAddress(Angle) !== unSourceAddress) {
		throw new Error("MakeObject() did not wrap the source QAngle address.");
	}

	Angle.X = 15;
	Angle.Y = 30;
	Angle.Z = 45;

	if (CopyObjectToAddress(Angle, unTargetAddress) !== unTargetAddress) {
		throw new Error("QAngle copy returned a different target address.");
	}

	const CopiedAngle = CopyAddressToObject(unTargetAddress, QAngle);
	if (GetObjectAddress(CopiedAngle) !== unTargetAddress) {
		throw new Error("CopyAddressToObject() did not wrap the target QAngle address.");
	}

	if (CopiedAngle.IsMathStructureEqual(Angle) !== true) {
		throw new Error("QAngle copy did not preserve its components.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	const vecAllocations = [
		[unTargetAddress, "target"],
		[unSourceAddress, "source"],
	];
	for (const [unAddress, strRole] of vecAllocations) {
		if (IsInvalidAddress(unAddress)) {
			continue;
		}

		try {
			if (Deallocate(unAddress) !== true) {
				throw new Error(`The ${strRole} QAngle allocation was not released.`);
			}
		} catch (CleanupError) {
			vecErrors.push(CleanupError);
		}
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "QAngle copy or cleanup failed.");
}
```
