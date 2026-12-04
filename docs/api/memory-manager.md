# `require("memory/manager")`

> AI navigation: see Runtime model for GameData resolution, CustomType and
> TypeManager for allocation and ownership, and JSON-compatible memory helpers
> for values that cross a JSON boundary.

`memory/manager` lives at `packages/sourcejs/memory/manager.js`. It combines the
GameData resolver with JavaScript type descriptors, converters, callable pipes
and global-address objects. Use the module for reusable memory layouts and
addresses resolved from data for the selected SDK.

Resolved addresses are JavaScript `bigint` values. A `CustomType` created with
`new` owns its allocation. `CreateFromAddress()` creates a borrowing view, so
the allocation's owner remains responsible for freeing it. Verify the SDK,
platform, architecture and lifetime before using a resolved address.

Related documentation:

- [memory.md](memory.md) for allocation, calls and native data types.
- [memory-gamedata.md](memory-gamedata.md) for branch-aware Source data files.
- [memory-helpers.md](memory-helpers.md) for descriptors and address views.
- [memory-hooks.md](memory-hooks.md) for Detours hooks and trampolines.

Type registration describes a layout. Check that the selected build exposes
the native operations it needs and uses the ABI the descriptor expects.

## Contents

- [Import](#import)
- [Runtime model](#runtime-model)
- [Exports](#exports)
- [`CustomType`](#customtype)
- [`TypeManager`](#typemanager)
- [Examples](#examples)
- [Errors and lifecycle](#errors-and-lifecycle)
- [JSON-compatible memory helpers](#json-compatible-memory-helpers)

## Import

```js
const {
	ARCHITECTURE,
	BRANCH,
	DATA_ROOT,
	Manager,
	PLATFORM,
	ROOT,
	SOURCE_MOD_GAME_DATA_ROOT,
	CustomType,
	TypeManager,
	CallMemoryJSON,
	CreateGameDataCallableOptions,
	CreateMemoryHookJSON,
	GetAllBinaries,
	GetAllGameDataFiles,
	GetBinary,
	GetBinarySymbol,
	GetGameDataOffset,
	GetGameDataPaths,
	GetGameDataAddress,
	GetGameDataAddressText,
	GetGameDataSignature,
	GetGameDataValue,
	GetPackagedGameDataRootPath,
	GetProjectGameDataRootPath,
	LoadGameData,
	LoadGameDataFile,
	ReadMemoryJSON,
	ResolveBinaryIdentifier,
	ScanBinary,
	SelectRuntimeValue,
	WriteMemoryJSON,
} = require("memory/manager");

const vecFunctionExports = [
	CallMemoryJSON,
	CreateGameDataCallableOptions,
	CreateMemoryHookJSON,
	GetAllBinaries,
	GetAllGameDataFiles,
	GetBinary,
	GetBinarySymbol,
	GetGameDataOffset,
	GetGameDataPaths,
	GetGameDataAddress,
	GetGameDataAddressText,
	GetGameDataSignature,
	GetGameDataValue,
	GetPackagedGameDataRootPath,
	GetProjectGameDataRootPath,
	LoadGameData,
	LoadGameDataFile,
	ReadMemoryJSON,
	ResolveBinaryIdentifier,
	ScanBinary,
	SelectRuntimeValue,
	WriteMemoryJSON,
];

function IsNonEmptyString(Value) {
	return (typeof Value === "string") && (Value.length > 0);
}

if (
	(typeof CustomType !== "function")
	|| (typeof TypeManager !== "function")
	|| !(Manager instanceof TypeManager)
	|| !vecFunctionExports.every((Value) => typeof Value === "function")
) {
	throw new Error("Memory manager did not expose its complete callable API.");
}

if (![ARCHITECTURE, BRANCH, DATA_ROOT, PLATFORM, ROOT].every(IsNonEmptyString) || (typeof SOURCE_MOD_GAME_DATA_ROOT !== "string")) {
	throw new Error("Memory manager did not expose the selected runtime metadata.");
}
```

Each plugin context owns its `Manager` singleton and its type and converter
registrations.

## Runtime model

- `ROOT` and `DATA_ROOT` both point at `addons/sourcejs/gamedata`. Manager
  GameData resolves relative files there and preserves the native meaning
  of POSIX-rooted and Windows rooted or drive-qualified paths. Only pass
  trusted paths. Relative `.txt` lookups prefer the managed snapshot selected
  at startup. [GameData resolution](memory-gamedata.md)
- File-load paths must be non-empty strings. Other values throw
  `TypeError` before filesystem access or caller-defined conversion.
- `LoadGameData()` and `TypeManager.CreateTypeFromGameData()` use the
  branch-aware data under `SOURCE_DATA_ROOT` (`addons/sourcejs/data/sourcejs`).
- Binary inspection, file loading and parsing run synchronously and can
  block the game thread.
- Memory-backed properties on `CustomType` read or write the live address.
  Value and function properties follow their JavaScript descriptors.
- `TypeManager` extends `Map` from registered names to type constructors.

## Exports

| Export | Kind | Result |
| --- | --- | --- |
| `ARCHITECTURE` | String | Selected build architecture, `x86` or `x64`. |
| [`BRANCH`](#branch) | String | Selected HL2SDK branch. |
| [`PLATFORM`](#platform) | String | Selected build platform, `linux` or `windows`. |
| [`ROOT`](#root) | String | Addon GameData root. |
| [`DATA_ROOT`](#data_root) | String | Same path as `ROOT`. |
| `SOURCE_MOD_GAME_DATA_ROOT` | String | Active managed snapshot directory at runtime startup; an empty string means no downloaded snapshot is available. |
| [`CustomType`](#customtype-1) | Class | Base class for an owned allocation or a non-owning address view. |
| [`TypeManager`](#typemanager-1) | Class | Context-local registry for memory types, converters and global-address objects. |
| [`Manager`](#manager) | `TypeManager` | Context-local default type manager. |
| [`GetPackagedGameDataRootPath()`](#getpackagedgamedatarootpath) | Function | Returns the native addon GameData root path, the same path as `ROOT` and `DATA_ROOT`. |
| [`GetProjectGameDataRootPath()`](#getprojectgamedatarootpath) | Function | Returns the native addon GameData root path, the same path as `ROOT` and `DATA_ROOT`. |
| [`GetAllGameDataFiles()`](#getallgamedatafiles) | Function | Returns `{ Name, Path }` records for addon GameData and the active snapshot, without duplicate relative file paths or backup copies. |
| [`GetGameDataPaths(strGameDataKind, strGameDataFileName, strSDKBranch = BRANCH)`](#getgamedatapaths) | Function | Builds ordered candidate paths under `SOURCE_DATA_ROOT` for the requested kind, file and SDK branch; it does not check whether the files exist. |
| [`LoadGameDataFile(strFilePath)`](#loadgamedatafile) | Function | Reads the path; `.txt` files are parsed as KeyValues, and other extensions as JSON. |
| [`LoadGameData(strGameDataKind, strGameDataFileName, strSDKBranch = BRANCH)`](#loadgamedata) | Function | Loads existing common and branch-specific files from `SOURCE_DATA_ROOT` in order, recursively merges them, and caches the resulting object. |
| [`SelectRuntimeValue(RuntimeValue)`](#selectruntimevalue) | Function | Recursively selects matching keys in order: `BRANCH`, platform with `64` appended on x64, `PLATFORM`, then `ARCHITECTURE`. Returns unmatched objects unchanged. |
| [`GetGameDataValue(strFilePath, strPropertyPath = null)`](#getgamedatavalue) | Function | Loads `strFilePath`, optionally traverses a dot-separated property path (`null` when a segment is absent), then selects matching branch/platform/architecture values. |
| [`GetGameDataOffset(strFilePath, strOffsetName)`](#getgamedataoffset) | Function | Returns the selected `Offsets[strOffsetName]` value, or `null` when the section or key is absent; the helper does not enforce an integer result. |
| [`GetGameDataSignature(strFilePath, strSignatureName)`](#getgamedatasignature) | Function | Returns the selected `Signatures[strSignatureName]` value, or `null` when the section or key is absent. |
| [`GetAllBinaries()`](#getallbinaries) | Function | Returns loaded binary records with `Name`, `Path`, `bigint` `Address` and `ByteCount`. |
| [`GetBinary(strBinaryName = "")`](#getbinary) | Function | Returns one loaded binary record or `null`. An empty name chooses the first binary in native enumeration order. |
| [`GetBinarySymbol(strBinaryName, strSymbolName)`](#getbinarysymbol) | Function | Returns a symbol's `bigint` address or `null`. Windows uses exports. Linux also searches local ELF symbols in a named module's intact on-disk symbol table. |
| [`ScanBinary(strBinaryName, strBytePattern)`](#scanbinary) | Function | Searches a loaded binary for a byte pattern and returns a `bigint` address or `null`. |
| [`ResolveBinaryIdentifier(strBinaryName, Identifier)`](#resolvebinaryidentifier) | Function | Accepts a `bigint`, string, or object with exactly one own selector key (`Address`, `Identifier`, `Symbol` or `Pattern`) and optional `Module`. Returns the address or `null` for unresolved lookups and unsupported types. A Number or invalid selector-key count throws. Supplied `bigint` addresses pass through without validation. |
| [`GetGameDataAddress(strFilePath, strAddressName)`](#getgamedataaddress) | Function | Resolves selected `Signatures[strAddressName]` data to a `bigint` address with default module `server`. Returns `null` for an absent, non-object or array entry. |
| [`CreateGameDataCallableOptions(strFilePath, strCallableName)`](#creategamedatacallableoptions) | Function | Returns `{ Arguments, Convention, Address, ReturnType }` for the named `Functions` entry, applying defaults and resolving its binary identifier; absent, non-object, or array entries return `null`. An unresolved identifier leaves `Address` as `null`. |
| [`GetGameDataAddressText(strFilePath, strAddressName)`](#getgamedataaddresstext) | Function | Resolves a selected GameData signature and returns its address as a decimal string for JSON-safe transport, or `null`. |
| [`ReadMemoryJSON(strAddress, strDataType, strAddressOffset = "0", unLength = 0)`](#readmemoryjson) | Function | Reads a native value and converts BigInt results to decimal strings. The `"string"` type requires a byte limit from 1 through 4096. |
| [`WriteMemoryJSON(strAddress, strDataType, DataValue, strAddressOffset = "0")`](#writememoryjson) | Function | Writes one native value or a bounded null-terminated string. Returns `true` when the underlying calls finish without throwing. |
| [`CallMemoryJSON(strAddress, strCallingConvention, vecArgumentValues, vecArgumentTypes, strReturnType)`](#callmemoryjson) | Function | Calls a native function with typed JSON arguments and converts BigInt results to JSON-safe strings. |
| [`CreateMemoryHookJSON(strAddress, strHookType, strCallingConvention, vecArgumentTypes, strReturnType)`](#creatememoryhookjson) | Function | Registers a no-op pre or post native hook callback and returns JSON-compatible hook metadata. |

## `CustomType`

`CustomType` extends `BaseAddress`. Register a subclass through a
`TypeManager` before constructing instances.

Ownership state is private. `OwnsAddress`, `AllocatedAddresses` and
`AddressValues` are read-only properties. The returned `Set` and `Map`
remain live and mutable. Generated address and array attributes use the same
private tracking state even if caller code shadows a public getter.

`new RegisteredType(...vecConstructorArguments)` validates the allocation
size and callback metadata before acquiring native storage. It rejects
arguments when no constructor callback is defined. If base construction or
ownership setup throws, rollback releases the raw allocation.
If `ConstructorCallback` throws after
ownership is established, rollback calls the instance's `Deallocate()`.
When rollback succeeds, the original thrown value is rethrown. If rollback
fails, `AggregateError.errors` contains the construction failure followed by
the cleanup failure.

Lifecycle callbacks run synchronously with the instance as `this`. Their
return values are ignored, including promises. A synchronous throw takes the
failure path. Creating a borrowing view skips allocation and
`ConstructorCallback`. Keep the storage live and verify its layout before
using that view.

### Static properties

| Property | Meaning |
| --- | --- |
| [`Manager`](#manager) | The registering `TypeManager`; `null` before registration. |
| `Binary` | Binary name used to resolve this type's `Function` properties. |
| `ServerCheck` | Defaults to `true` and is copied to each instance's internal server-address check state. |
| `TypeSize` | Positive safe integer allocation size in bytes, required by `new`. |
| `ClassInfo` | Metadata passed to the memory object-type registry. |
| `ConstructorCallback` | Function invoked as `ConstructorCallback(...vecConstructorArguments)` with the allocated instance as `this`, or `null`. |
| `DestructorCallback` | Function invoked with no arguments and the instance as `this` before owned deallocation, or `null`. |

### Instance properties

| Property | Meaning |
| --- | --- |
| `Address` | Read-only current base address as a `bigint`, inherited from `BaseAddress`. |
| `OwnsAddress` | `true` while the instance owns its allocation; `false` for wrapped views or after deallocation. |
| `AllocatedAddresses` | Mutable `Set` tracking child addresses; successful owned deallocation releases them and clears the set. |
| `AddressValues` | Mutable `Map` retaining JavaScript values for custom address attributes; cleared after successful owned deallocation. |
| `ServerAddressCheck` | Read/write per-instance flag initialized from the registered type's `ServerCheck`; changing it does not change the type's default. |

Track only uniquely owned child allocations in `AllocatedAddresses`.
Deallocation removes each released child from the set as it goes. A failed
child release leaves the base allocation and `AddressValues` available for
retry. A retry skips a destructor that already returned normally. It can
rerun a destructor that threw. Recursive `Deallocate()` calls from the
destructor would reenter it before its completion flag is set.

### Methods

| Member | Result |
| --- | --- |
| `new RegisteredType(...vecConstructorArguments)` | Allocates `TypeSize` bytes and optionally invokes `ConstructorCallback`. |
| `RegisteredType.CreateFromAddress(unAddress, nAddressOffset = 0n)` | Returns a non-owning live view at `unAddress + nAddressOffset`. |
| `GetMemoryAddress()` | Returns the current address as a `bigint`. |
| `Add(nAddressOffset)` | Returns a non-owning object of the same class at `Address + nAddressOffset`. |
| `Subtract(nAddressOffset)` | Returns a non-owning object of the same class at `Address - nAddressOffset`. |
| `Deallocate()` | Runs the destructor, releases tracked children, then releases the base allocation. On release it sets `Address` to `0n`, clears tracking and returns `true`. Returns `false` for a borrowing view, a null address, or a release that reports failure. Tracking, destructor or release errors may throw after partial progress. |
| `OnDeallocate()` | Invokes `DestructorCallback` and returns `undefined`. Subclasses may override it. A direct call bypasses the ownership check and completion guard used by `Deallocate()`. |

## `TypeManager`

`GlobalAddresses`, `Converters` and `FunctionTypedefs` are read-only
properties returning the manager's live, mutable maps.

### Properties

| Property | Meaning |
| --- | --- |
| Map entries | Each registered type name maps to its `CustomType` subclass constructor. |
| `GlobalAddresses` | Each type name maps to its live global-address object. |
| `Converters` | Each converter name maps to a callback invoked with the address to convert. |
| `FunctionTypedefs` | Function-typedef name to a factory that creates its typed callable from an address. |

### Methods

#### Type registration and conversion

| Signature | Result |
| --- | --- |
| `RegisterType(strTypeName, TypeConstructor)` | Registers and returns the constructor. |
| `DefineType(strTypeName, TypeConstructor, TypeDescriptor = {})` | Applies the descriptor and returns the registered constructor. |
| `CreateType(strTypeName, TypeDescriptor = {}, BaseType = CustomType)` | Creates, registers and returns a subclass of `BaseType`. |
| `CreateTypeFromObject(strTypeName, TypeDefinition, BaseType = CustomType)` | Parses the definition and returns the registered subclass. |
| `CreateTypeFromFile(strTypeName, strFilePath, BaseType = CustomType)` | Loads a manager GameData file and returns the registered subclass. |
| `CreateTypeFromGameData(strTypeName, strGameDataKind, strGameDataFileName, BaseType = CustomType, strSDKBranch = BRANCH)` | Loads branch-aware Source data and returns the registered subclass. |
| `GetClass(strTypeName)` | Returns the local or runtime type constructor, or `null` if absent. |
| `RegisterConverter(strConverterName, Converter)` | Stores and returns the callback, replacing the previous converter under that name. |
| `UnregisterConverter(strConverterName)` | Returns `true` if it removed a converter, otherwise `false`. |
| `Convert(strTypeName, unAddress)` | Takes a non-negative `bigint` address. Returns a type view, a callable from a typedef, or a converter's result, in that lookup order. An unknown name throws `ReferenceError`. |
| `CreateConverter(strTypeName)` | Returns a function that forwards `unAddress` to `Convert` with that type name. |

#### Property and function descriptors

| Signature | Result |
| --- | --- |
| `InstanceAttribute(strTypeName, nAddressOffset, strDocumentationText = null)` | Descriptor for an inline value at the offset. |
| `AddressAttribute(strTypeName, nAddressOffset, strDocumentationText = null)` | Descriptor for a value reached through the address stored at the offset. |
| `StaticInstanceArray(strTypeName, nAddressOffset, unArrayLength = null, strDocumentationText = null)` | Descriptor for an inline array of values. |
| `DynamicInstanceArray(strTypeName, nAddressOffset, unArrayLength = null, strDocumentationText = null)` | Descriptor for an array of values reached through the address at the offset. |
| `StaticAddressArray(strTypeName, nAddressOffset, unArrayLength = null, strDocumentationText = null)` | Descriptor for an inline array of address slots. |
| `DynamicAddressArray(strTypeName, nAddressOffset, unArrayLength = null, strDocumentationText = null)` | Descriptor for an array of address slots reached through the address at the offset. |
| `VirtualFunction(unVTableIndex, vecArgumentTypes = [], strReturnType = "void", strConvention = "thiscall", strDocumentationText = null)` | Descriptor for a method resolved through a virtual table slot. |
| `Function(FunctionIdentifier, vecArgumentTypes = [], strReturnType = "void", strConvention = "thiscall", strDocumentationText = null)` | Descriptor for a method resolved in the registered type's binary. |
| `FunctionTypedef(strTypeName, vecArgumentTypes = [], strReturnType = "void", strConvention = "cdecl", strDocumentationText = null)` | Stores and returns a factory taking an address and returning a typed callable. |
| `CreateFunctionTypedefsFromFile(strFilePath)` | Registers the typedefs in the file and returns `undefined`. |

#### Callable pipes and global addresses

| Signature | Result |
| --- | --- |
| `PipeFunction(strBinaryName, FunctionIdentifier, vecArgumentTypes = [], strReturnType = "void", strConvention = "cdecl", bServerCheck = true, strDocumentationText = null)` | Returns a managed callable for the binary identifier. |
| `CreatePipe(PipeDescriptor = {})` | Returns a class whose static properties are copied from the descriptor. |
| `CreatePipeFromObject(PipeDefinition)` | Returns a class with the defined functions as static properties. |
| `CreatePipeFromFile(strFilePath)` | Loads the definition file and returns the pipe class. |
| `GlobalAddress(TypeReference, strBinaryName, AddressIdentifier, nAddressOffset = 0n, unDereferenceCount = 0, bServerCheck = true, bIsAccessor = false, nAccessorAddressOffset = 0n)` | Resolves, wraps and registers an address for the requested type, then returns the borrowing view. Unresolved or null addresses throw. |
| `CreateGlobalAddressesFromObject(GlobalAddressDefinitions)` | Registers each definition and returns `undefined`. |
| `CreateGlobalAddressesFromFile(strFilePath)` | Loads and registers definitions from a manager GameData file. Returns `undefined`. |
| `CreateGlobalAddressesFromGameData(strSDKBranch = BRANCH)` | Loads and registers `memory/GlobalAddresses.ini` for the given SDK branch. Returns `undefined`. |
| `GetGlobalAddress(TypeReference)` | Returns an existing global-address object by type name or constructor. A missing registration throws `ReferenceError`. |

## Examples

### `CustomType`

Define a registered subclass with a size in bytes and a descriptor for its
live counter field. Release the owned allocation in `finally`. If both the
operation and cleanup fail, the operation failure appears first in
`AggregateError.errors`.

```js
const { DataType } = require("memory");
const { CustomType, TypeManager } = require("memory/manager");

class DocumentationCounter extends CustomType {
}

const mapTypeManager = new TypeManager();

const RegisteredType = mapTypeManager.DefineType("DocumentationCounter", DocumentationCounter, {
	Size: 4,
	Properties: {
		Value: mapTypeManager.InstanceAttribute(DataType.Int, 0n, "Current counter value."),
	},
});
if (RegisteredType !== DocumentationCounter) {
	throw new Error("DefineType did not return the registered constructor.");
}

const vecErrors = [];
const Counter = new RegisteredType();

try {
	Counter.Value = 41;
	Counter.Value += 1;

	if (
		(typeof Counter.Address !== "bigint")
		|| (Counter.Address <= 0n)
		|| (Counter.OwnsAddress !== true)
		|| (Counter.Value !== 42)
		|| (Counter.GetMemoryAddress() !== Counter.Address)
	) {
		throw new Error("The registered type did not expose its owned live allocation.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Counter.Deallocate() !== true) {
			throw new Error("The registered type did not release its owned allocation.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "CustomType example and cleanup failed.");
}

if ((Counter.Deallocate() !== false) || (Counter.Address !== 0n) || !Counter.Null || Counter.OwnsAddress) {
	throw new Error("CustomType reported an invalid state after deallocation.");
}
```

### `TypeManager`

Use a private `TypeManager` for a component's own registrations. This example
registers a converter that returns the hexadecimal representation of a
`bigint` address, then removes the converter.

```js
const { GetBinary, TypeManager } = require("memory/manager");

const mapTypeManager = new TypeManager();
const strConverterName = "AddressHexadecimal";
const vecErrors = [];

function ConvertAddressToHexadecimal(unAddress) {
	return `0x${unAddress.toString(16).toUpperCase()}`;
}

try {
	if (mapTypeManager.RegisterConverter(strConverterName, ConvertAddressToHexadecimal) !== ConvertAddressToHexadecimal) {
		throw new Error("TypeManager.RegisterConverter() did not retain the converter callback.");
	}

	const ServerBinary = GetBinary("server");
	if (ServerBinary === null) {
		throw new Error("The server binary is not loaded.");
	}

	const strConvertedAddress = mapTypeManager.Convert(strConverterName, ServerBinary.Address);
	if (strConvertedAddress !== ConvertAddressToHexadecimal(ServerBinary.Address)) {
		throw new Error("TypeManager.Convert() did not invoke the registered address converter.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (
			(mapTypeManager.Converters.get(strConverterName) === ConvertAddressToHexadecimal)
			&& (mapTypeManager.UnregisterConverter(strConverterName) !== true)
		) {
			throw new Error("TypeManager.UnregisterConverter() did not remove its converter.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}

	try {
		if (mapTypeManager.Converters.get(strConverterName) === ConvertAddressToHexadecimal) {
			throw new Error("TypeManager retained the example's converter after cleanup.");
		}
	} catch (VerificationError) {
		vecErrors.push(VerificationError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "TypeManager example and cleanup failed.");
}
```

### `ARCHITECTURE` and `PLATFORM`

`ARCHITECTURE` and `PLATFORM` identify the current SourceJS build target. Use
both when selecting ABI-specific metadata for loaded binaries.

```js
const { ARCHITECTURE, PLATFORM } = require("memory/manager");

if (!["linux", "windows"].includes(PLATFORM) || !["x86", "x64"].includes(ARCHITECTURE)) {
	throw new Error(`Unsupported selected ABI: ${PLATFORM}/${ARCHITECTURE}.`);
}
```

### `GetAllBinaries`

`GetAllBinaries()` returns an array of records. Each contains `Name`, `Path`,
a base `Address` of type `bigint`, and the loaded range's `ByteCount`.

```js
const { GetAllBinaries } = require("memory/manager");

const vecLoadedBinaries = GetAllBinaries();
if (!Array.isArray(vecLoadedBinaries) || (vecLoadedBinaries.length === 0)) {
	throw new Error("The engine did not report any loaded binaries.");
}

for (const BinaryRecord of vecLoadedBinaries) {
	const bValidName = (typeof BinaryRecord.Name === "string") && (BinaryRecord.Name.length > 0);
	const bValidAddress = (typeof BinaryRecord.Address === "bigint") && (BinaryRecord.Address > 0n);
	const bValidByteCount = Number.isSafeInteger(BinaryRecord.ByteCount) && (BinaryRecord.ByteCount > 0);
	const bValidPath = typeof BinaryRecord.Path === "string";

	if (!bValidName || !bValidAddress || !bValidByteCount || !bValidPath) {
		throw new Error("GetAllBinaries() returned an invalid loaded-module record.");
	}
}
```

### `GetBinary`

`GetBinary(strBinaryName = "")` returns the same record shape for one loaded
module, or `null` if no module matches. This example looks up the server module.

```js
const { GetBinary } = require("memory/manager");

const ServerBinary = GetBinary("server");
if (ServerBinary === null) {
	throw new Error("The server binary is not loaded.");
}

if (
	(typeof ServerBinary.Address !== "bigint")
	|| (ServerBinary.Address <= 0n)
	|| !Number.isSafeInteger(ServerBinary.ByteCount)
	|| (ServerBinary.ByteCount <= 0)
) {
	throw new Error("GetBinary() returned an invalid server-module range.");
}
```

### `BRANCH`

`BRANCH` is the current HL2SDK identifier and the default SDK branch for
`LoadGameData` and `GetGameDataPaths`.

```js
const { ARCHITECTURE, BRANCH, PLATFORM } = require("memory/manager");

if (
	(typeof BRANCH !== "string")
	|| (BRANCH.length === 0)
	|| !["linux", "windows"].includes(PLATFORM)
	|| !["x86", "x64"].includes(ARCHITECTURE)
) {
	throw new Error("The selected SDK metadata is incomplete.");
}
```

### `CreateGameDataCallableOptions`

`CreateGameDataCallableOptions(strFilePath, strCallableName)` returns
`{ Arguments, Convention, Address, ReturnType }` for a selected
`Functions` record. An absent, non-object or array entry returns `null`.
A well-formed record with an unresolved identifier returns options with
`Address: null`. The defaults are `[]` for `Arguments`, `"thiscall"` for
`Convention`, `"void"` for `ReturnType` and `"server"` for the module.
The example inspects metadata for the SDK's `CreateInterface(const char*, int*)`
signature with its explicit `"cdecl"` convention. Verify the resolved address
and ABI metadata against the loaded binary before using callable options.

Run the file-writing examples on paths reserved for the examples. The
existence check and write are separate operations, so keep other writers off
those paths. Each example tries to remove its file once, checks that the file
is gone, and preserves operation, cleanup and verification failures in order,
including thrown primitive values.

```js
const { DoesFileExist, RemoveFile, WriteTextFile } = require("filesystem");
const {
	ROOT,
	CreateGameDataCallableOptions,
	GetBinary,
	GetBinarySymbol,
} = require("memory/manager");

const ServerBinary = GetBinary("server");
if (ServerBinary === null) {
	throw new Error("The server binary is not loaded.");
}

const unCreateInterfaceAddress = GetBinarySymbol("server", "CreateInterface");
if ((typeof unCreateInterfaceAddress !== "bigint") || (unCreateInterfaceAddress <= 0n)) {
	throw new Error("The server binary does not expose a CreateInterface address.");
}

const strFilePath = `${ROOT}/sourcejs-docs/memory-manager-options.json`;
if (DoesFileExist(strFilePath)) {
	throw new Error(`Refusing to overwrite ${strFilePath}.`);
}

const strCallingConvention = "cdecl";
const GameDataDefinition = {
	Functions: {
		DocumentationCreateInterface: {
			Arguments: ["string", "address"],
			Convention: strCallingConvention,
			Identifier: "CreateInterface",
			ReturnType: "address",
		},
		DocumentationUnresolved: {},
	},
};

const vecErrors = [];

try {
	if (WriteTextFile(strFilePath, JSON.stringify(GameDataDefinition, null, "  ")) !== true) {
		throw new Error(`Unable to write ${strFilePath}.`);
	}

	const CallOptions = CreateGameDataCallableOptions(strFilePath, "DocumentationCreateInterface");
	if (CallOptions === null) {
		throw new Error("CreateGameDataCallableOptions() did not return callable options.");
	}

	const bMatchingAddress = CallOptions.Address === unCreateInterfaceAddress;
	const bMatchingCallingConvention = CallOptions.Convention === strCallingConvention;
	const bMatchingReturnDataType = CallOptions.ReturnType === "address";
	const bValidArgumentDataTypes = Array.isArray(CallOptions.Arguments)
		&& (CallOptions.Arguments.length === 2)
		&& (CallOptions.Arguments[0] === "string")
		&& (CallOptions.Arguments[1] === "address");
	if (!bMatchingAddress || !bMatchingCallingConvention || !bMatchingReturnDataType || !bValidArgumentDataTypes) {
		throw new Error("CreateGameDataCallableOptions() did not preserve the selected ABI record.");
	}

	if (CreateGameDataCallableOptions(strFilePath, "DocumentationAbsent") !== null) {
		throw new Error("An absent Functions entry should return null.");
	}

	const UnresolvedOptions = CreateGameDataCallableOptions(strFilePath, "DocumentationUnresolved");
	if (
		(UnresolvedOptions === null)
		|| (UnresolvedOptions.Address !== null)
		|| (UnresolvedOptions.Convention !== "thiscall")
		|| (UnresolvedOptions.ReturnType !== "void")
		|| !Array.isArray(UnresolvedOptions.Arguments)
		|| (UnresolvedOptions.Arguments.length !== 0)
	) {
		throw new Error("An unresolved Functions entry should retain the default options and a null address.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (DoesFileExist(strFilePath) && (RemoveFile(strFilePath) !== true)) {
			throw new Error(`Unable to remove ${strFilePath}.`);
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}

	try {
		if (DoesFileExist(strFilePath)) {
			throw new Error(`Temporary GameData file remains after cleanup: ${strFilePath}.`);
		}
	} catch (VerificationError) {
		vecErrors.push(VerificationError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "GameData example and cleanup failed.");
}
```

### `DATA_ROOT`

`DATA_ROOT` holds the addon GameData directory captured at startup.

```js
const { DATA_ROOT, GetPackagedGameDataRootPath } = require("memory/manager");

if (
	(typeof DATA_ROOT !== "string")
	|| (DATA_ROOT.length === 0)
	|| (GetPackagedGameDataRootPath() !== DATA_ROOT)
) {
	throw new Error("The packaged GameData root does not match the binding-initialization path.");
}
```

### `GetPackagedGameDataRootPath`

`GetPackagedGameDataRootPath()` returns the cached addon `gamedata` path.
Its value matches both `ROOT` and `DATA_ROOT`.

```js
const { DATA_ROOT, ROOT, GetPackagedGameDataRootPath } = require("memory/manager");

const strPackagedGameDataRootPath = GetPackagedGameDataRootPath();
if (
	(typeof strPackagedGameDataRootPath !== "string")
	|| (strPackagedGameDataRootPath.length === 0)
	|| (strPackagedGameDataRootPath !== DATA_ROOT)
	|| (strPackagedGameDataRootPath !== ROOT)
) {
	throw new Error("GetPackagedGameDataRootPath() did not return the packaged GameData path.");
}
```

### `GetAllGameDataFiles`

`GetAllGameDataFiles()` returns `{ Name, Path }` records for `.json`, `.ini`
and `.txt` files in the addon tree and the active managed snapshot.
`Name` is the relative path with its extension removed and slash separators.
`Path` is the normalized filesystem path to the file. The snapshot takes
precedence for duplicate relative paths with the same extension.

```js
const { DoesFileExist, RemoveFile, WriteTextFile } = require("filesystem");
const { ROOT, GetAllGameDataFiles } = require("memory/manager");

const strGameDataRelativePath = "sourcejs-docs/memory-manager-files";
const strGameDataFilePath = `${ROOT}/${strGameDataRelativePath}.json`;

function IsTargetGameDataFile(GameDataFileRecord) {
	return (GameDataFileRecord.Name === strGameDataRelativePath)
		&& (typeof GameDataFileRecord.Path === "string")
		&& GameDataFileRecord.Path.replaceAll("\\", "/").endsWith(`/${strGameDataRelativePath}.json`);
}

if (DoesFileExist(strGameDataFilePath)) {
	throw new Error(`Refusing to overwrite ${strGameDataFilePath}.`);
}

const vecErrors = [];

try {
	if (WriteTextFile(strGameDataFilePath, "{}") !== true) {
		throw new Error(`Unable to write ${strGameDataFilePath}.`);
	}

	const vecGameDataFiles = GetAllGameDataFiles();
	if (!Array.isArray(vecGameDataFiles) || !vecGameDataFiles.some(IsTargetGameDataFile)) {
		throw new Error("GetAllGameDataFiles() did not enumerate the addon GameData file.");
	}

	for (const GameDataFileRecord of vecGameDataFiles) {
		const bValidName = (typeof GameDataFileRecord.Name === "string") && (GameDataFileRecord.Name.length > 0);
		const bValidPath = (typeof GameDataFileRecord.Path === "string") && (GameDataFileRecord.Path.length > 0);

		if (!bValidName || !bValidPath) {
			throw new Error("GetAllGameDataFiles() returned an invalid GameData file record.");
		}
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (DoesFileExist(strGameDataFilePath) && (RemoveFile(strGameDataFilePath) !== true)) {
			throw new Error(`Unable to remove ${strGameDataFilePath}.`);
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}

	try {
		if (DoesFileExist(strGameDataFilePath)) {
			throw new Error(`Temporary GameData file remains after cleanup: ${strGameDataFilePath}.`);
		}
	} catch (VerificationError) {
		vecErrors.push(VerificationError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "GameData example and cleanup failed.");
}
```

### `LoadGameData`

`LoadGameData(strGameDataKind, strGameDataFileName, strSDKBranch = BRANCH)`
reads the existing candidates under `SOURCE_DATA_ROOT`. It merges common data
first and applies the selected branch overlays in order. It returns the cached
merged object for the same root, kind, file and branch. With no existing
candidates, the result is an empty object.

```js
const { BRANCH, LoadGameData } = require("memory/manager");

const GameDataDefinition = LoadGameData("entities", "CBaseEntity.ini", BRANCH);
const Inputs = GameDataDefinition.Input;
if ((Inputs === null) || (Inputs === undefined) || (Inputs.AddContext !== "AddContext")) {
	throw new Error(`The installed CBaseEntity data is incomplete for ${BRANCH}.`);
}
```

### `GetGameDataPaths`

`GetGameDataPaths(strGameDataKind, strGameDataFileName, strSDKBranch = BRANCH)`
returns candidate paths in merge order. The first is the common file. The
remaining paths reflect the selected groups and branch, including files
that may be absent.

```js
const { BRANCH, GetGameDataPaths } = require("memory/manager");

const vecCandidatePaths = GetGameDataPaths("entities", "CBaseEntity.ini", BRANCH);
if (
	!Array.isArray(vecCandidatePaths)
	|| (vecCandidatePaths.length === 0)
	|| (new Set(vecCandidatePaths).size !== vecCandidatePaths.length)
) {
	throw new Error("GetGameDataPaths() did not return a nonempty candidate list without duplicates.");
}

for (const strFilePath of vecCandidatePaths) {
	if ((typeof strFilePath !== "string") || !strFilePath.endsWith("CBaseEntity.ini")) {
		throw new Error("GetGameDataPaths() returned an invalid entity-data candidate.");
	}
}

if (!vecCandidatePaths[0].replaceAll("\\", "/").endsWith("/entities/CBaseEntity.ini")) {
	throw new Error("GetGameDataPaths() did not list the common file first.");
}
```

### `GetGameDataValue`

`GetGameDataValue(strFilePath, strPropertyPath = null)` loads the file and
selects runtime metadata from the root value when the property path is
`null`. A non-empty string selects a dotted path through own properties
before applying branch, platform and architecture selection. A missing
segment returns `null`. Invalid property paths throw before file access.

```js
const { DoesFileExist, RemoveFile, WriteTextFile } = require("filesystem");
const {
	ARCHITECTURE,
	BRANCH,
	PLATFORM,
	ROOT,
	GetGameDataValue,
} = require("memory/manager");

const strFilePath = `${ROOT}/sourcejs-docs/memory-manager-get.json`;
if (DoesFileExist(strFilePath)) {
	throw new Error(`Refusing to overwrite ${strFilePath}.`);
}

const GameDataDefinition = {
	Values: {
		Selected: {
			[BRANCH]: {
				[PLATFORM]: {
					[ARCHITECTURE]: "selected-runtime",
				},
			},
		},
	},
};

const vecErrors = [];

try {
	if (WriteTextFile(strFilePath, JSON.stringify(GameDataDefinition, null, "  ")) !== true) {
		throw new Error(`Unable to write ${strFilePath}.`);
	}

	if (GetGameDataValue(strFilePath, "Values.Selected") !== "selected-runtime") {
		throw new Error("GetGameDataValue() did not apply the exact runtime selection path.");
	}

	if (GetGameDataValue(strFilePath, "Values.Missing") !== null) {
		throw new Error("GetGameDataValue() did not return null for a missing segment.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (DoesFileExist(strFilePath) && (RemoveFile(strFilePath) !== true)) {
			throw new Error(`Unable to remove ${strFilePath}.`);
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}

	try {
		if (DoesFileExist(strFilePath)) {
			throw new Error(`Temporary GameData file remains after cleanup: ${strFilePath}.`);
		}
	} catch (VerificationError) {
		vecErrors.push(VerificationError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "GameData example and cleanup failed.");
}
```

### `LoadGameDataFile`

`LoadGameDataFile(strFilePath)` reads and parses the file on every call.
`.txt` files are parsed as KeyValues and converted to nested JavaScript
objects under their root name, usually `Games`. Other extensions use
`JSON.parse`.

Before KeyValues parsing, the loader strips `//`, `;`, and `/*...*/` comments
outside quoted strings and removes a leading UTF-8 BOM. Comment replacement
preserves line endings and offsets in the remaining text. Unterminated
quoted strings and block comments throw `SyntaxError` before native
allocation. Quoted signature text, including `\xNN` sequences and line
breaks, stays intact.

For ordinary quoted or bare key/value blocks, the loader recovers the source
spelling of root and field names and preserves native scalar types. For
example, a source key spelled `left4dead2` keeps that spelling even when the
SDK symbol table contains `Left4Dead2`. Differently cased source names stay
distinct. Native directives, conditions and expanded records with ambiguous
source correspondence retain the parser's spelling and semantics.

Repeated siblings form arrays in occurrence order for each name. Single
entries keep their scalar or object shape. Use a numeric segment such as
`Games.#default.0.Offsets` with `GetGameDataValue` to select an occurrence.
Both `#default` and `#supported` data remain available to the caller, including
repeated `engine` values. Consumers handle entry merging and filtering.
Occurrence order is local to each name.

KeyValues escape decoding is deliberately disabled: backslashes remain literal, and a quote closes the token even when preceded by a backslash. Embedded escaped quotes are not supported by this loader; this matches the disabled-escape mode described by [Valve's KeyValues contract](https://github.com/ValveSoftware/source-sdk-2013/blob/master/src/public/tier1/KeyValues.h).

The loader releases the temporary KeyValues owner after conversion, including
when conversion throws. A false cleanup status or a thrown cleanup error
fails the load. When both phases fail, `AggregateError.errors` contains the
conversion failure first and the cleanup failure second. A single thrown
failure is preserved.

Relative `.txt` lookups prefer the [snapshot downloaded at startup](memory-gamedata.md), then fall back to an existing local file under `DATA_ROOT` (`addons/sourcejs/gamedata`). The installer does not ship the snapshot. For a platform-specific signature, select its `windows`, `linux`, `windows64`, or `linux64` value and call `ResolveBinaryIdentifier(strBinaryName, strSignature)`, using the record's `library` value for `strBinaryName`.

```js
const { DoesFileExist, RemoveFile, WriteTextFile } = require("filesystem");
const { ROOT, LoadGameDataFile } = require("memory/manager");

const strFilePath = `${ROOT}/sourcejs-docs/memory-manager-load.json`;
if (DoesFileExist(strFilePath)) {
	throw new Error(`Refusing to overwrite ${strFilePath}.`);
}

const vecErrors = [];

try {
	if (WriteTextFile(strFilePath, JSON.stringify({ Revision: 1 })) !== true) {
		throw new Error(`Unable to write ${strFilePath}.`);
	}

	const FirstGameData = LoadGameDataFile(strFilePath);
	if (
		(FirstGameData === null)
		|| (typeof FirstGameData !== "object")
		|| Array.isArray(FirstGameData)
		|| (FirstGameData.Revision !== 1)
	) {
		throw new Error("LoadGameDataFile() did not read the initial project GameData file.");
	}

	if (WriteTextFile(strFilePath, JSON.stringify({ Revision: 2 })) !== true) {
		throw new Error(`Unable to write ${strFilePath}.`);
	}

	const SecondGameData = LoadGameDataFile(strFilePath);
	if (
		(SecondGameData === null)
		|| (typeof SecondGameData !== "object")
		|| Array.isArray(SecondGameData)
		|| (SecondGameData.Revision !== 2)
		|| (SecondGameData === FirstGameData)
	) {
		throw new Error("LoadGameDataFile() retained a stale project GameData object.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (DoesFileExist(strFilePath) && (RemoveFile(strFilePath) !== true)) {
			throw new Error(`Unable to remove ${strFilePath}.`);
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}

	try {
		if (DoesFileExist(strFilePath)) {
			throw new Error(`Temporary GameData file remains after cleanup: ${strFilePath}.`);
		}
	} catch (VerificationError) {
		vecErrors.push(VerificationError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "GameData example and cleanup failed.");
}
```

Run this lookup on a TF2 server with the managed GameData snapshot. It uses
the file's external keys `tf` and `library` and selects the signature for the
running platform and architecture. The result is a resolved address.
[GameData snapshot](memory-gamedata.md)

```js
const { ARCHITECTURE, PLATFORM, LoadGameDataFile, ResolveBinaryIdentifier } = require("memory/manager");

const GameData = LoadGameDataFile("sm-tf2.games.txt");
const BurnSignature = GameData.Games?.tf?.Signatures?.Burn;
if ((BurnSignature === null) || (typeof BurnSignature !== "object") || Array.isArray(BurnSignature)) {
	throw new Error("The TF2 GameData file has no Burn signature record.");
}

const strPlatformKey = `${PLATFORM}${(ARCHITECTURE === "x64") ? "64" : ""}`;
const strBurnSignature = BurnSignature[strPlatformKey];
if ((typeof strBurnSignature !== "string") || (strBurnSignature.length === 0)) {
	throw new Error(`The Burn GameData record has no signature for ${strPlatformKey}.`);
}

const strBinaryName = BurnSignature.library;
if ((typeof strBinaryName !== "string") || (strBinaryName.length === 0)) {
	throw new Error("The Burn GameData record has no library name.");
}

const unBurnAddress = ResolveBinaryIdentifier(strBinaryName, strBurnSignature);
if ((typeof unBurnAddress !== "bigint") || (unBurnAddress <= 0n)) {
	throw new Error("The Burn GameData signature did not resolve.");
}
```

### `Manager`

The exported `Manager` is the current plugin context's default
`TypeManager`. The example registers a type in that context, allocates a
live unsigned-integer cell and releases the cell in `finally`. The type
registration belongs to the context and outlives the cell.

```js
const { DataType } = require("memory");
const { CustomType, Manager } = require("memory/manager");

class DocumentationFlagsCell extends CustomType {
}

const strTypeName = "DocumentationFlagsCell";
const RegisteredType = Manager.DefineType(strTypeName, DocumentationFlagsCell, {
	Size: 4,
	Properties: {
		Value: Manager.InstanceAttribute(DataType.UInt, 0n),
	},
});
if (RegisteredType !== DocumentationFlagsCell) {
	throw new Error("The default manager did not register the flags-cell type.");
}

const vecErrors = [];
const unFlagMask = 0x20;
const FlagsCell = new RegisteredType();

try {
	FlagsCell.Value = unFlagMask;

	if ((Manager.GetClass(strTypeName) !== RegisteredType) || (FlagsCell.Value !== unFlagMask)) {
		throw new Error("The default manager did not retain the live flags-cell type.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (FlagsCell.Deallocate() !== true) {
			throw new Error("The default manager's owned instance was not released.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Manager example and cleanup failed.");
}
```

### `GetGameDataOffset`

`GetGameDataOffset(strFilePath, strOffsetName)` returns the runtime-selected
value in `Offsets`, or `null` if the section or key is absent. The caller
decides how to interpret the value and validates it before using it as an
address offset.

```js
const { DoesFileExist, RemoveFile, WriteTextFile } = require("filesystem");
const {
	ARCHITECTURE,
	BRANCH,
	PLATFORM,
	ROOT,
	GetGameDataOffset,
} = require("memory/manager");

const strFilePath = `${ROOT}/sourcejs-docs/memory-manager-offset.json`;
if (DoesFileExist(strFilePath)) {
	throw new Error(`Refusing to overwrite ${strFilePath}.`);
}

const nExpectedOffset = 0x48;
const GameDataDefinition = {
	Offsets: {
		DocumentationOffset: {
			[BRANCH]: {
				[PLATFORM]: {
					[ARCHITECTURE]: nExpectedOffset,
				},
			},
		},
		DocumentationZeroOffset: 0,
	},
};

const vecErrors = [];

try {
	if (WriteTextFile(strFilePath, JSON.stringify(GameDataDefinition, null, "  ")) !== true) {
		throw new Error(`Unable to write ${strFilePath}.`);
	}

	if (GetGameDataOffset(strFilePath, "DocumentationOffset") !== nExpectedOffset) {
		throw new Error("GetGameDataOffset() did not select the exact runtime value.");
	}

	if ((GetGameDataOffset(strFilePath, "DocumentationZeroOffset") !== 0) || (GetGameDataOffset(strFilePath, "DocumentationMissingOffset") !== null)) {
		throw new Error("GetGameDataOffset() did not distinguish a zero offset from a missing entry.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (DoesFileExist(strFilePath) && (RemoveFile(strFilePath) !== true)) {
			throw new Error(`Unable to remove ${strFilePath}.`);
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}

	try {
		if (DoesFileExist(strFilePath)) {
			throw new Error(`Temporary GameData file remains after cleanup: ${strFilePath}.`);
		}
	} catch (VerificationError) {
		vecErrors.push(VerificationError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "GameData example and cleanup failed.");
}
```

### `PLATFORM`

`PLATFORM` returns the build platform as `"linux"` or `"windows"`. The
platform and architecture select the native ABI. `Convention` describes the
target prototype using `"cdecl"`, `"stdcall"`, `"thiscall"` or `"fastcall"`.
`NormalizeConvention` accepts the supported strings from
`CALLING_CONVENTIONS` and returns the supplied string. Strings such as
`"win64"` and `"sysv"` throw `TypeError`. For the free `CreateInterface`
function, specify `"cdecl"` on x86 and x64.

```js
const { CALLING_CONVENTIONS, NormalizeConvention } = require("memory/helpers");
const { ARCHITECTURE, PLATFORM } = require("memory/manager");

if (!["linux", "windows"].includes(PLATFORM) || !["x86", "x64"].includes(ARCHITECTURE)) {
	throw new Error(`Unsupported selected ABI: ${PLATFORM}/${ARCHITECTURE}.`);
}

const strCallingConvention = NormalizeConvention("cdecl");
if ((strCallingConvention !== "cdecl") || !CALLING_CONVENTIONS.includes(strCallingConvention)) {
	throw new Error("The selected target does not expose the native CreateInterface convention.");
}
```

### `ROOT`

`ROOT` is the SourceJS addon's GameData root. `GetProjectGameDataRootPath()`
returns that same path.

```js
const { ROOT, GetProjectGameDataRootPath } = require("memory/manager");

if ((typeof ROOT !== "string") || (ROOT.length === 0) || (GetProjectGameDataRootPath() !== ROOT)) {
	throw new Error("The project GameData root does not match the binding-initialization path.");
}
```

### `GetGameDataAddress`

`GetGameDataAddress(strFilePath, strAddressName)` resolves the selected
`Signatures` record to a `bigint` address, using `"server"` if `Module` is
absent. It returns `null` for a missing, non-object or array entry and for
an unresolved identifier. An object with an invalid selector can throw.

```js
const { DoesFileExist, RemoveFile, WriteTextFile } = require("filesystem");
const {
	ROOT,
	GetBinary,
	GetBinarySymbol,
	GetGameDataAddress,
} = require("memory/manager");

const ServerBinary = GetBinary("server");
if (ServerBinary === null) {
	throw new Error("The server binary is not loaded.");
}

const unCreateInterfaceAddress = GetBinarySymbol("server", "CreateInterface");
if ((typeof unCreateInterfaceAddress !== "bigint") || (unCreateInterfaceAddress <= 0n)) {
	throw new Error("The server binary does not expose a CreateInterface address.");
}

const strFilePath = `${ROOT}/sourcejs-docs/memory-manager-address.json`;
if (DoesFileExist(strFilePath)) {
	throw new Error(`Refusing to overwrite ${strFilePath}.`);
}

const GameDataDefinition = {
	Signatures: {
		DocumentationCreateInterface: {
			Module: "server",
			Identifier: "CreateInterface",
		},
	},
};

const vecErrors = [];

try {
	if (WriteTextFile(strFilePath, JSON.stringify(GameDataDefinition, null, "  ")) !== true) {
		throw new Error(`Unable to write ${strFilePath}.`);
	}

	if (GetGameDataAddress(strFilePath, "DocumentationCreateInterface") !== unCreateInterfaceAddress) {
		throw new Error("GetGameDataAddress() did not resolve the BigInt GameData address.");
	}

	if (GetGameDataAddress(strFilePath, "DocumentationAbsent") !== null) {
		throw new Error("GetGameDataAddress() did not return null for an absent signature.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (DoesFileExist(strFilePath) && (RemoveFile(strFilePath) !== true)) {
			throw new Error(`Unable to remove ${strFilePath}.`);
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}

	try {
		if (DoesFileExist(strFilePath)) {
			throw new Error(`Temporary GameData file remains after cleanup: ${strFilePath}.`);
		}
	} catch (VerificationError) {
		vecErrors.push(VerificationError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "GameData example and cleanup failed.");
}
```

### `ScanBinary`

`ScanBinary(strBinaryName, strBytePattern)` returns the first matching
`bigint` address in the loaded module or `null` when there is no match.
The pattern accepts hexadecimal bytes separated by spaces or commas,
`0xNN`, literal `\xNN` and `?` or `*` wildcards. Write `"\\x55"` in
JavaScript to pass a four-character pattern. JavaScript decodes `"\x55"`
to a single character before calling SourceJS.

Hexadecimal byte pairs may be adjacent. A run of `?` and `*` characters
matches one byte, as does a literal `\x??`. Empty or malformed patterns
throw.

The example reads the first 16 bytes of the loaded `server` module after
checking the reported range, then verifies that its pattern matches at the
module's base address.

```js
const { Address } = require("memory");
const { GetBinary, ScanBinary } = require("memory/manager");

const unSignatureByteCount = 16;

const ServerBinary = GetBinary("server");
if (
	(ServerBinary === null)
	|| (typeof ServerBinary.Address !== "bigint")
	|| (ServerBinary.Address <= 0n)
	|| !Number.isSafeInteger(ServerBinary.ByteCount)
	|| (ServerBinary.ByteCount < unSignatureByteCount)
) {
	throw new Error("The server binary is not available for signature scanning.");
}

const ServerBytes = new Address(ServerBinary.Address);
const vecSignatureBytes = [];
for (let unByteOffset = 0; unByteOffset < unSignatureByteCount; unByteOffset += 1) {
	const unByte = ServerBytes.GetUChar(BigInt(unByteOffset));
	vecSignatureBytes.push(unByte.toString(16).toUpperCase().padStart(2, "0"));
}

const strSignature = vecSignatureBytes.join(" ");
const unMatchedAddress = ScanBinary("server", strSignature);
if (unMatchedAddress === null) {
	throw new Error("The live server signature was not found.");
}

if (unMatchedAddress !== ServerBinary.Address) {
	throw new Error("ScanBinary() did not return the beginning of the matched server bytes.");
}
```

### `SelectRuntimeValue`

`SelectRuntimeValue(RuntimeValue)` checks own keys in order from branch to
combined platform and architecture, platform, then architecture. The combined
key appends `64` to the platform on x64. After selecting a key the function repeats
the lookup on its value. Arrays, primitives, `null` and objects without a
matching key are returned unchanged.

```js
const {
	ARCHITECTURE,
	BRANCH,
	PLATFORM,
	SelectRuntimeValue,
} = require("memory/manager");

const nExpectedOffset = 0x48;
const nSelectedOffset = SelectRuntimeValue({
	[BRANCH]: {
		[PLATFORM]: {
			[ARCHITECTURE]: nExpectedOffset,
		},
	},
	[PLATFORM]: 0x20,
});
if (nSelectedOffset !== nExpectedOffset) {
	throw new Error("SelectRuntimeValue() did not follow the exact branch/platform/architecture path.");
}

const UnmatchedValue = { Documentation: "No runtime selectors." };
if (SelectRuntimeValue(UnmatchedValue) !== UnmatchedValue) {
	throw new Error("SelectRuntimeValue() did not preserve the unmatched object.");
}
```

### `GetGameDataSignature`

`GetGameDataSignature(strFilePath, strSignatureName)` returns the
runtime-selected metadata in `Signatures`. The value can be a string or a
structured record. A missing section or name returns `null`.

```js
const { DoesFileExist, RemoveFile, WriteTextFile } = require("filesystem");
const { ROOT, GetGameDataSignature } = require("memory/manager");

const strFilePath = `${ROOT}/sourcejs-docs/memory-manager-signature.json`;
if (DoesFileExist(strFilePath)) {
	throw new Error(`Refusing to overwrite ${strFilePath}.`);
}

const strBinaryName = "server";
const strSymbolName = "CreateInterface";
const GameDataDefinition = {
	Signatures: {
		DocumentationCreateInterface: {
			Module: strBinaryName,
			Identifier: strSymbolName,
		},
		DocumentationSymbolText: strSymbolName,
	},
};

const vecErrors = [];

try {
	if (WriteTextFile(strFilePath, JSON.stringify(GameDataDefinition, null, "  ")) !== true) {
		throw new Error(`Unable to write ${strFilePath}.`);
	}

	const SelectedSignature = GetGameDataSignature(strFilePath, "DocumentationCreateInterface");
	if (
		(SelectedSignature === null)
		|| (typeof SelectedSignature !== "object")
		|| Array.isArray(SelectedSignature)
		|| (SelectedSignature.Module !== strBinaryName)
		|| (SelectedSignature.Identifier !== strSymbolName)
	) {
		throw new Error("GetGameDataSignature() did not return the selected GameData record.");
	}

	if (GetGameDataSignature(strFilePath, "DocumentationSymbolText") !== strSymbolName) {
		throw new Error("GetGameDataSignature() did not preserve string metadata.");
	}

	if (GetGameDataSignature(strFilePath, "DocumentationMissing") !== null) {
		throw new Error("GetGameDataSignature() did not return null for missing metadata.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (DoesFileExist(strFilePath) && (RemoveFile(strFilePath) !== true)) {
			throw new Error(`Unable to remove ${strFilePath}.`);
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}

	try {
		if (DoesFileExist(strFilePath)) {
			throw new Error(`Temporary GameData file remains after cleanup: ${strFilePath}.`);
		}
	} catch (VerificationError) {
		vecErrors.push(VerificationError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "GameData example and cleanup failed.");
}
```

### `ResolveBinaryIdentifier`

`ResolveBinaryIdentifier(strBinaryName, Identifier)` accepts a `bigint`
address, symbol name, byte pattern or selector object. An object needs
exactly one own key from `Address`, `Identifier`, `Symbol` and `Pattern`.
An own `Module` overrides `strBinaryName`. A Number or an invalid selector
key count throws `TypeError`. An unsupported type or unresolved lookup
returns `null`.

A leading `@` selects a symbol after dropping the marker. Other strings
select a scan when they contain a space or comma or start with `0x` or
literal `\x`. Remaining strings look up symbols. Pass a standalone wildcard
pattern to `ScanBinary` directly. A supplied `bigint` passes through unchanged
and still requires caller validation before use.

```js
const { GetBinarySymbol, ResolveBinaryIdentifier } = require("memory/manager");

const unCreateInterfaceAddress = ResolveBinaryIdentifier("server", {
	Module: "server",
	Symbol: "CreateInterface",
});
const unExportedAddress = GetBinarySymbol("server", "CreateInterface");
if (
	(typeof unCreateInterfaceAddress !== "bigint")
	|| (unCreateInterfaceAddress <= 0n)
	|| (unCreateInterfaceAddress !== unExportedAddress)
) {
	throw new Error("ResolveBinaryIdentifier() could not resolve server!CreateInterface.");
}
```

### `GetProjectGameDataRootPath`

`GetProjectGameDataRootPath()` returns the addon `gamedata` directory
captured at binding initialization as `ROOT`. The matching `DATA_ROOT` is
the base for relative JSON and KeyValues paths. `LoadGameData()` and
`GetGameDataPaths()` use the current `SOURCE_DATA_ROOT` through
`memory/gamedata`.

```js
const { ROOT, GetProjectGameDataRootPath } = require("memory/manager");

if (GetProjectGameDataRootPath() !== ROOT) {
	throw new Error("GetProjectGameDataRootPath() did not return the captured GameData root.");
}
```

### `GetBinarySymbol`

`GetBinarySymbol(strBinaryName, strSymbolName)` returns the symbol's
`bigint` address or `null`. Windows resolves exports. Linux uses the
dynamic loader first. On a miss for a named module, Linux also checks the
module's on-disk ELF `.symtab` for local symbols. Pass the platform's exact
symbol name, including any ABI mangling.

The Linux fallback requires the matching, readable x86 or x64 ELF image
with its symbol table intact. It rejects missing or stripped files,
malformed tables, TLS and indirect functions, special section indices and
same-name symbols at different addresses. Supported defined object,
function and untyped symbols must belong to both an allocated section and
a loaded segment. Resolution uses the module's actual load base.
An empty module name uses only the dynamic loader's process scope.

The address borrows loaded-module storage. Keep the module loaded and its
file in place for lookups, and check the target object's lifetime before
using an address.

```js
const { PLATFORM, GetBinarySymbol } = require("memory/manager");

const unCreateInterfaceAddress = GetBinarySymbol("server", "CreateInterface");
if (unCreateInterfaceAddress === null) {
	throw new Error("The loaded server binary does not export CreateInterface.");
}

if ((typeof unCreateInterfaceAddress !== "bigint") || (unCreateInterfaceAddress <= 0n)) {
	throw new Error("GetBinarySymbol() did not return the BigInt CreateInterface address.");
}

const unCoreSurfaceAddress = (PLATFORM === "linux") ? GetBinarySymbol("server", "_ZN16CCoreDispSurface4InitEv") : null;
if ((unCoreSurfaceAddress !== null) && ((typeof unCoreSurfaceAddress !== "bigint") || (unCoreSurfaceAddress <= 0n))) {
	throw new Error("The optional Linux CCoreDispSurface symbol returned an invalid address.");
}
```

### `CustomType.Add`

`CustomType.Add(nAddressOffset)` returns a borrowing view of the same type
at `Address + nAddressOffset`. The caller must keep the original allocation
alive and check that the full view fits. The example allocates room for
two cells and derives the second cell's byte offset from the type's size.

```js
const { Allocate, DataType, Deallocate } = require("memory");
const { Manager } = require("memory/manager");

const unCellByteCount = 4;
const CellType = Manager.CreateType("AddCell", {
	Size: unCellByteCount,
	Properties: {
		Value: Manager.InstanceAttribute(DataType.Int, 0n),
	},
});
const nSecondCellOffset = BigInt(unCellByteCount);
const unBackingByteCount = 2 * unCellByteCount;
const unBackingAddress = Allocate(unBackingByteCount);
if ((typeof unBackingAddress !== "bigint") || (unBackingAddress <= 0n)) {
	throw new Error("The backing allocation failed.");
}

const vecErrors = [];

try {
	const FirstCell = CellType.CreateFromAddress(unBackingAddress);
	const SecondCell = FirstCell.Add(nSecondCellOffset);
	FirstCell.Value = 10;
	SecondCell.Value = 20;

	const bHasInvalidViews = (FirstCell.Address !== unBackingAddress)
		|| (SecondCell.Address !== (FirstCell.Address + nSecondCellOffset))
		|| (FirstCell.OwnsAddress !== false)
		|| (SecondCell.OwnsAddress !== false);
	const bHasInvalidValues = (FirstCell.Value !== 10) || (SecondCell.Value !== 20);
	if (bHasInvalidViews || bHasInvalidValues) {
		throw new Error("CustomType.Add() did not create a live non-owning adjacent view.");
	}

	if ((FirstCell.Deallocate() !== false) || (SecondCell.Deallocate() !== false)) {
		throw new Error("A non-owning adjacent view attempted to release the backing allocation.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Deallocate(unBackingAddress) !== true) {
			throw new Error("The backing allocation was not released.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "CustomType.Add() example and cleanup failed.");
}
```

### `CustomType.Deallocate`

The first successful `Deallocate()` call releases the owned allocation,
sets `Address` to `0n` and returns `true`. The example then calls it again
and checks for `false` and a single destructor invocation. If release
reports failure, the example stops at that result.

```js
const { Manager } = require("memory/manager");

let unDestructorCallCount = 0;

function ObserveDeallocation() {
	unDestructorCallCount += 1;
}

const CellType = Manager.CreateType("DeallocateCell", {
	Size: 4,
	DestructorCallback: ObserveDeallocation,
});
const Cell = new CellType();

const bFirstRelease = Cell.Deallocate();
if (bFirstRelease !== true) {
	throw new Error("The initial owned release did not complete.");
}

const bSecondRelease = Cell.Deallocate();
if (
	(bSecondRelease !== false)
	|| (Cell.Address !== 0n)
	|| (Cell.OwnsAddress !== false)
	|| (unDestructorCallCount !== 1)
) {
	throw new Error("CustomType.Deallocate() did not clear ownership after one destructor call.");
}
```

### `CustomType.CreateFromAddress`

`CreateFromAddress(unAddress, nAddressOffset = 0n)` constructs a borrowing
view at the offset. The caller keeps the backing allocation live and checks
that the full registered type fits. Here the owner allocates room for two
cells and wraps the second one.

```js
const { Allocate, DataType, Deallocate } = require("memory");
const { Read } = require("memory/helpers");
const { Manager } = require("memory/manager");

const unCellByteCount = 4;
const CellType = Manager.CreateType("WrappedCell", {
	Size: unCellByteCount,
	Properties: {
		Value: Manager.InstanceAttribute(DataType.Int, 0n),
	},
});
const nCellOffset = BigInt(unCellByteCount);
const unAllocationAddress = Allocate(2 * unCellByteCount);
if ((typeof unAllocationAddress !== "bigint") || (unAllocationAddress <= 0n)) {
	throw new Error("The backing allocation failed.");
}

const vecErrors = [];

try {
	const CellView = CellType.CreateFromAddress(unAllocationAddress, nCellOffset);
	if ((CellView.Address !== (unAllocationAddress + nCellOffset)) || (CellView.OwnsAddress !== false)) {
		throw new Error("CustomType.CreateFromAddress() returned an invalid non-owning view.");
	}

	CellView.Value = 73;

	if (Read(unAllocationAddress, DataType.Int, nCellOffset) !== 73) {
		throw new Error("CustomType.CreateFromAddress() did not preserve live memory access.");
	}

	if (CellView.Deallocate() !== false) {
		throw new Error("CustomType.CreateFromAddress() attempted to release foreign memory.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Deallocate(unAllocationAddress) !== true) {
			throw new Error("The backing allocation was not released by its owner.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "CustomType example and cleanup failed.");
}
```

### `CustomType.GetMemoryAddress`

`GetMemoryAddress()` reads the instance's current `bigint` address, the same
value as `Address`. A successful owned deallocation changes both to `0n`.

```js
const { Manager } = require("memory/manager");

const CellType = Manager.CreateType("AddressCell", { Size: 4 });
const Cell = new CellType();

const vecErrors = [];

try {
	const unCellAddress = Cell.GetMemoryAddress();
	if ((typeof unCellAddress !== "bigint") || (unCellAddress <= 0n) || (unCellAddress !== Cell.Address)) {
		throw new Error("CustomType.GetMemoryAddress() did not return the live BigInt allocation address.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Cell.Deallocate() !== true) {
			throw new Error("The address-cell allocation was not released.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "CustomType example and cleanup failed.");
}

if ((Cell.GetMemoryAddress() !== 0n) || (Cell.Address !== 0n)) {
	throw new Error("CustomType.GetMemoryAddress() did not return 0n after release.");
}
```

### `CustomType.OnDeallocate`

`Deallocate()` invokes `OnDeallocate()` before releasing an owned address.
An override can call `super.OnDeallocate()` to invoke the registered
`DestructorCallback`. Keep the override synchronous. A direct call
invokes the hook outside the release lifecycle, so the next
`Deallocate()` can invoke it again.

```js
const { CustomType, Manager } = require("memory/manager");

let unOverrideCallCount = 0;
let unDestructorCallCount = 0;
let unAddressDuringDestructor = 0n;

class TrackedCell extends CustomType {
	OnDeallocate() {
		unOverrideCallCount += 1;
		super.OnDeallocate();
	}
}

Manager.DefineType("TrackedCell", TrackedCell, {
	Size: 4,
	DestructorCallback() {
		unDestructorCallCount += 1;
		unAddressDuringDestructor = this.Address;
	},
});

const Cell = new TrackedCell();
const unOwnedAddress = Cell.Address;
const bReleased = Cell.Deallocate();
if (
	(bReleased !== true)
	|| (unOverrideCallCount !== 1)
	|| (unDestructorCallCount !== 1)
	|| (unAddressDuringDestructor !== unOwnedAddress)
	|| (Cell.Address !== 0n)
) {
	throw new Error("The OnDeallocate override did not forward to the destructor before release.");
}

if ((Cell.Deallocate() !== false) || (unOverrideCallCount !== 1) || (unDestructorCallCount !== 1)) {
	throw new Error("A repeated deallocation invoked a lifecycle callback again.");
}
```

### `CustomType.Subtract`

`CustomType.Subtract(nAddressOffset)` returns a borrowing view of the same
type at `Address - nAddressOffset`, where the offset is a signed `bigint` in
bytes. The example moves back from the second cell to the first within one
live allocation.

```js
const { Allocate, DataType, Deallocate } = require("memory");
const { Manager } = require("memory/manager");

const unCellByteCount = 4;
const CellType = Manager.CreateType("SubtractCell", {
	Size: unCellByteCount,
	Properties: {
		Value: Manager.InstanceAttribute(DataType.Int, 0n),
	},
});
const nCellOffset = BigInt(unCellByteCount);
const unBackingByteCount = 2 * unCellByteCount;
const unBackingAddress = Allocate(unBackingByteCount);
if ((typeof unBackingAddress !== "bigint") || (unBackingAddress <= 0n)) {
	throw new Error("The backing allocation failed.");
}

const vecErrors = [];

try {
	const FirstCell = CellType.CreateFromAddress(unBackingAddress);
	const SecondCell = FirstCell.Add(nCellOffset);
	const RestoredCell = SecondCell.Subtract(nCellOffset);
	if (
		(FirstCell.Address !== unBackingAddress)
		|| (SecondCell.Address !== (unBackingAddress + nCellOffset))
		|| (RestoredCell.Address !== unBackingAddress)
		|| (FirstCell.OwnsAddress !== false)
		|| (SecondCell.OwnsAddress !== false)
		|| (RestoredCell.OwnsAddress !== false)
	) {
		throw new Error("CustomType.Subtract() did not return the expected live non-owning view.");
	}

	FirstCell.Value = 11;
	SecondCell.Value = 22;

	if ((FirstCell.Value !== 11) || (SecondCell.Value !== 22) || (RestoredCell.Value !== 11)) {
		throw new Error("The view returned by Subtract() did not read the first cell.");
	}

	if ((FirstCell.Deallocate() !== false) || (SecondCell.Deallocate() !== false) || (RestoredCell.Deallocate() !== false)) {
		throw new Error("A non-owning cell view attempted to release the backing allocation.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Deallocate(unBackingAddress) !== true) {
			throw new Error("The backing allocation was not released.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "CustomType example and cleanup failed.");
}
```

### `TypeManager.Convert`

`Convert(strTypeName, unAddress)` takes a non-negative `bigint` address.
It returns a borrowing view for a registered class, a typed callable for
a function typedef, or the converter's result, in that lookup order.
An unknown name throws `ReferenceError`.

```js
const { GetBinarySymbol, TypeManager } = require("memory/manager");

const unCreateInterfaceAddress = GetBinarySymbol("server", "CreateInterface");
if ((typeof unCreateInterfaceAddress !== "bigint") || (unCreateInterfaceAddress <= 0n)) {
	throw new Error("The loaded server binary does not export CreateInterface.");
}

const mapTypeManager = new TypeManager();
const strConverterName = "ExportAddress";
const vecErrors = [];

function WrapExportAddress(unAddress) {
	return { Address: unAddress };
}

try {
	if (mapTypeManager.RegisterConverter(strConverterName, WrapExportAddress) !== WrapExportAddress) {
		throw new Error("The export-address converter was not registered.");
	}

	const Result = mapTypeManager.Convert(strConverterName, unCreateInterfaceAddress);
	if ((Result === null) || (Result === undefined) || (Result.Address !== unCreateInterfaceAddress)) {
		throw new Error("TypeManager.Convert() did not invoke the registered converter.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (
			(mapTypeManager.Converters.get(strConverterName) === WrapExportAddress)
			&& (mapTypeManager.UnregisterConverter(strConverterName) !== true)
		) {
			throw new Error("The example's converter was not removed.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}

	try {
		if (mapTypeManager.Converters.get(strConverterName) === WrapExportAddress) {
			throw new Error("The example's converter remains registered after cleanup.");
		}
	} catch (VerificationError) {
		vecErrors.push(VerificationError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Converter example and cleanup failed.");
}
```

### `TypeManager.CreateConverter`

`CreateConverter(strTypeName)` returns a function that delegates to
`Convert(strTypeName, unAddress)`. Call it with a non-negative `bigint`.
It looks up the current registration on every call, so the example creates
the function before registering its converter.

```js
const { GetBinarySymbol, TypeManager } = require("memory/manager");

const unCreateInterfaceAddress = GetBinarySymbol("server", "CreateInterface");
if ((typeof unCreateInterfaceAddress !== "bigint") || (unCreateInterfaceAddress <= 0n)) {
	throw new Error("The loaded server binary does not export CreateInterface.");
}

const mapTypeManager = new TypeManager();
const strConverterName = "AddressHexadecimal";
const vecErrors = [];

function ConvertAddressToHexadecimal(unAddress) {
	return `0x${unAddress.toString(16).toUpperCase()}`;
}

try {
	const ConvertAddress = mapTypeManager.CreateConverter(strConverterName);
	if (typeof ConvertAddress !== "function") {
		throw new Error("TypeManager.CreateConverter() did not return a callable.");
	}

	if (mapTypeManager.RegisterConverter(strConverterName, ConvertAddressToHexadecimal) !== ConvertAddressToHexadecimal) {
		throw new Error("The address converter was not registered.");
	}

	if (ConvertAddress(unCreateInterfaceAddress) !== ConvertAddressToHexadecimal(unCreateInterfaceAddress)) {
		throw new Error("TypeManager.CreateConverter() did not bind the requested converter name.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (
			(mapTypeManager.Converters.get(strConverterName) === ConvertAddressToHexadecimal)
			&& (mapTypeManager.UnregisterConverter(strConverterName) !== true)
		) {
			throw new Error("The example's converter was not removed.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}

	try {
		if (mapTypeManager.Converters.get(strConverterName) === ConvertAddressToHexadecimal) {
			throw new Error("The example's converter remains registered after cleanup.");
		}
	} catch (VerificationError) {
		vecErrors.push(VerificationError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Converter example and cleanup failed.");
}
```

### `TypeManager.CreateFunctionTypedefsFromFile`

`CreateFunctionTypedefsFromFile(strFilePath)` registers factories from
top-level GameData definitions and returns `undefined`. A later call to
`Convert` can construct a callable from a factory and a supplied address.
The example inspects the callable's metadata for the SDK's free
`CreateInterface` function. Check the metadata against the actual loaded
binary and its ABI before invoking a callable.

Registration is incremental and replaces each existing typedef under the same
name. If a later definition fails, earlier registrations remain. The example
uses a fresh manager so it can remove its own entry after partial registration.
Registry and file cleanup run independently.

```js
const { DoesFileExist, RemoveFile, WriteTextFile } = require("filesystem");
const {
	ROOT,
	TypeManager,
	GetBinarySymbol,
} = require("memory/manager");

const unCreateInterfaceAddress = GetBinarySymbol("server", "CreateInterface");
if ((typeof unCreateInterfaceAddress !== "bigint") || (unCreateInterfaceAddress <= 0n)) {
	throw new Error("The loaded server binary does not export CreateInterface.");
}

const mapTypeManager = new TypeManager();
const strFilePath = `${ROOT}/sourcejs-docs/memory-manager-function-typedefs.json`;
if (DoesFileExist(strFilePath)) {
	throw new Error(`Refusing to overwrite ${strFilePath}.`);
}

const strTypedefName = "DocumentationCreateInterface";
const strCallingConvention = "cdecl";
const strDocumentationText = "Resolve one Source interface by name.";
const FunctionTypedefDefinitions = {
	[strTypedefName]: {
		Arguments: ["string", "address"],
		Convention: strCallingConvention,
		Documentation: strDocumentationText,
		ReturnType: "address",
	},
};

const vecErrors = [];

try {
	if (WriteTextFile(strFilePath, JSON.stringify(FunctionTypedefDefinitions, null, "  ")) !== true) {
		throw new Error(`Unable to write ${strFilePath}.`);
	}

	if (mapTypeManager.CreateFunctionTypedefsFromFile(strFilePath) !== undefined) {
		throw new Error("TypeManager.CreateFunctionTypedefsFromFile() returned an unexpected value.");
	}

	const CreateInterface = mapTypeManager.Convert(strTypedefName, unCreateInterfaceAddress);
	if (typeof CreateInterface !== "function") {
		throw new Error("TypeManager.Convert() did not create the registered callable.");
	}

	const bMatchingAddress = CreateInterface.Address === unCreateInterfaceAddress;
	const Options = CreateInterface.Options;
	const vecArgumentTypes = Options.Arguments;
	if (
		!bMatchingAddress
		|| (Options.Address !== unCreateInterfaceAddress)
		|| (Options.Convention !== strCallingConvention)
		|| (Options.ReturnType !== "address")
		|| (CreateInterface.Documentation !== strDocumentationText)
		|| !Array.isArray(vecArgumentTypes)
		|| (vecArgumentTypes.length !== 2)
		|| (vecArgumentTypes[0] !== "string")
		|| (vecArgumentTypes[1] !== "address")
	) {
		throw new Error("The loaded function typedef did not create the expected callable.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (mapTypeManager.FunctionTypedefs.has(strTypedefName) && (mapTypeManager.FunctionTypedefs.delete(strTypedefName) !== true)) {
			throw new Error("The loaded function typedef was not removed.");
		}
	} catch (RegistryCleanupError) {
		vecErrors.push(RegistryCleanupError);
	}

	try {
		if (mapTypeManager.FunctionTypedefs.has(strTypedefName)) {
			throw new Error("The example's function typedef remains registered after cleanup.");
		}
	} catch (RegistryVerificationError) {
		vecErrors.push(RegistryVerificationError);
	}

	try {
		if (DoesFileExist(strFilePath) && (RemoveFile(strFilePath) !== true)) {
			throw new Error(`Unable to remove ${strFilePath}.`);
		}
	} catch (FileCleanupError) {
		vecErrors.push(FileCleanupError);
	}

	try {
		if (DoesFileExist(strFilePath)) {
			throw new Error(`Temporary GameData file remains after cleanup: ${strFilePath}.`);
		}
	} catch (FileVerificationError) {
		vecErrors.push(FileVerificationError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Function typedef example and cleanup failed.");
}
```

### `TypeManager.CreateGlobalAddressesFromObject`

`CreateGlobalAddressesFromObject(GlobalAddressDefinitions)` takes an object
of named definitions, resolves each address and stores a borrowing typed view
in `GlobalAddresses`. It returns `undefined`. Register the referenced types
first and keep the backing storage alive for the views.

An entry with `Accessor: true` invokes the configured native accessor
synchronously. Use definitions whose transformations and accessor ABI match
the loaded binary. Registration replaces views under the same name. A later
failure leaves earlier entries in the map.

```js
const { CustomType, GetBinarySymbol, TypeManager } = require("memory/manager");

class DocumentationInterfaceExport extends CustomType {
}

const unExportedAddress = GetBinarySymbol("server", "CreateInterface");
if ((typeof unExportedAddress !== "bigint") || (unExportedAddress <= 0n)) {
	throw new Error("The loaded server binary does not export CreateInterface.");
}

const mapTypeManager = new TypeManager();
const strTypeName = "DocumentationInterfaceExport";
if (mapTypeManager.DefineType(strTypeName, DocumentationInterfaceExport, { Size: 1 }) !== DocumentationInterfaceExport) {
	throw new Error("The manager did not register the global address view type.");
}

const GlobalAddressDefinitions = {
	[strTypeName]: {
		Binary: "server",
		Identifier: "CreateInterface",
	},
};
if (mapTypeManager.CreateGlobalAddressesFromObject(GlobalAddressDefinitions) !== undefined) {
	throw new Error("TypeManager.CreateGlobalAddressesFromObject() returned an unexpected value.");
}

const InterfaceExport = mapTypeManager.GetGlobalAddress(strTypeName);
if (
	!(InterfaceExport instanceof DocumentationInterfaceExport)
	|| (InterfaceExport.Address !== unExportedAddress)
	|| (InterfaceExport.OwnsAddress !== false)
	|| (InterfaceExport.ServerAddressCheck !== true)
) {
	throw new Error("The object definition did not create the expected non-owning global address.");
}
```

### `TypeManager.CreateGlobalAddressesFromFile`

`CreateGlobalAddressesFromFile(strFilePath)` parses a GameData file with
`LoadGameDataFile()`, registers its borrowing views and returns `undefined`.
Registration uses the object form's accessor and partial-failure behavior.
[`CreateGlobalAddressesFromObject`](#typemanagercreateglobaladdressesfromobject)

```js
const { DoesFileExist, RemoveFile, WriteTextFile } = require("filesystem");
const {
	ROOT,
	CustomType,
	TypeManager,
	GetBinarySymbol,
} = require("memory/manager");

class DocumentationFileInterfaceExport extends CustomType {
}

const mapTypeManager = new TypeManager();
const strFilePath = `${ROOT}/sourcejs-docs/memory-manager-global-addresses.json`;
if (DoesFileExist(strFilePath)) {
	throw new Error(`Refusing to overwrite ${strFilePath}.`);
}

const unExportedAddress = GetBinarySymbol("server", "CreateInterface");
if ((typeof unExportedAddress !== "bigint") || (unExportedAddress <= 0n)) {
	throw new Error("The loaded server binary does not export CreateInterface.");
}

const strTypeName = "DocumentationFileInterfaceExport";
if (mapTypeManager.DefineType(strTypeName, DocumentationFileInterfaceExport, { Size: 1 }) !== DocumentationFileInterfaceExport) {
	throw new Error("The manager did not register the global address view type.");
}

const GlobalAddressDefinitions = {
	[strTypeName]: {
		Binary: "server",
		Identifier: "CreateInterface",
	},
};

const vecErrors = [];

try {
	if (WriteTextFile(strFilePath, JSON.stringify(GlobalAddressDefinitions, null, "  ")) !== true) {
		throw new Error(`Unable to write ${strFilePath}.`);
	}

	if (mapTypeManager.CreateGlobalAddressesFromFile(strFilePath) !== undefined) {
		throw new Error("TypeManager.CreateGlobalAddressesFromFile() returned an unexpected value.");
	}

	const InterfaceExport = mapTypeManager.GetGlobalAddress(strTypeName);
	if (
		!(InterfaceExport instanceof DocumentationFileInterfaceExport)
		|| (InterfaceExport.Address !== unExportedAddress)
		|| (InterfaceExport.OwnsAddress !== false)
	) {
		throw new Error("The file definition did not create the expected global address.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (DoesFileExist(strFilePath) && (RemoveFile(strFilePath) !== true)) {
			throw new Error(`Unable to remove ${strFilePath}.`);
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}

	try {
		if (DoesFileExist(strFilePath)) {
			throw new Error(`Temporary GameData file remains after cleanup: ${strFilePath}.`);
		}
	} catch (VerificationError) {
		vecErrors.push(VerificationError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "GameData example and cleanup failed.");
}
```

### `TypeManager.CreateGlobalAddressesFromGameData`

`CreateGlobalAddressesFromGameData(strSDKBranch = BRANCH)` loads
`memory/GlobalAddresses.ini` from `paths.SOURCE_DATA_ROOT` for the selected
branch. It resolves the definitions into borrowing views and returns
`undefined`. Register the referenced types before calling it. The example
uses existing registered classes and creates placeholder types only for
missing names. [`CreateGlobalAddressesFromObject`](#typemanagercreateglobaladdressesfromobject)

```js
const { BRANCH, LoadGameData, TypeManager } = require("memory/manager");

const GlobalAddressDefinitions = LoadGameData("memory", "GlobalAddresses.ini", BRANCH);
const vecTypeNames = Object.keys(GlobalAddressDefinitions);
if (vecTypeNames.length === 0) {
	throw new Error(`No installed global-address data is available for ${BRANCH}.`);
}

const mapTypeManager = new TypeManager();
for (const strTypeName of vecTypeNames) {
	if (mapTypeManager.GetClass(strTypeName) === null) {
		mapTypeManager.CreateType(strTypeName);
	}
}

const RegistrationResult = mapTypeManager.CreateGlobalAddressesFromGameData(BRANCH);
if ((RegistrationResult !== undefined) || (mapTypeManager.GlobalAddresses.size !== vecTypeNames.length)) {
	throw new Error("TypeManager.CreateGlobalAddressesFromGameData() did not resolve the complete selected set.");
}

for (const [strTypeName, GlobalAddress] of mapTypeManager.GlobalAddresses) {
	const bKnownType = vecTypeNames.includes(strTypeName);
	const bValidAddress = (typeof GlobalAddress.Address === "bigint") && (GlobalAddress.Address > 0n);

	if (!bKnownType || !bValidAddress || (GlobalAddress.OwnsAddress !== false)) {
		throw new Error(`Invalid installed global address: ${strTypeName}.`);
	}
}
```

### `TypeManager.CreatePipe`

`CreatePipe(PipeDescriptor = {})` returns a class with the descriptor's own
properties installed as static members, including non-enumerable and
symbol-keyed properties. Flags and referenced values are preserved.
Accessors receive the class as `this`. Incompatible replacements of class
properties such as `prototype` throw. The example uses a non-enumerable
property containing a callable and inspects its metadata.

```js
const { GetBinarySymbol, TypeManager } = require("memory/manager");

const unExportedAddress = GetBinarySymbol("server", "CreateInterface");
if ((typeof unExportedAddress !== "bigint") || (unExportedAddress <= 0n)) {
	throw new Error("The loaded server binary does not export CreateInterface.");
}

const mapTypeManager = new TypeManager();
const strCallingConvention = "cdecl";
const strDocumentationText = "Resolve one Source interface.";
const CreateInterface = mapTypeManager.PipeFunction("server", "CreateInterface", ["string", "address"], "address", strCallingConvention, true, strDocumentationText);
const PipeDescriptor = { CreateInterface };
Object.defineProperty(PipeDescriptor, "CreateInterface", { enumerable: false });

const InterfacePipe = mapTypeManager.CreatePipe(PipeDescriptor);
PipeDescriptor.CreateInterface = null;

if (typeof InterfacePipe !== "function") {
	throw new Error("TypeManager.CreatePipe() did not return a pipe class.");
}

const InstalledDescriptor = Object.getOwnPropertyDescriptor(InterfacePipe, "CreateInterface");
if ((InstalledDescriptor === undefined) || (InstalledDescriptor.enumerable !== false) || (InstalledDescriptor.value !== CreateInterface)) {
	throw new Error("TypeManager.CreatePipe() did not install the callable descriptor.");
}

const PipeCreateInterface = InterfacePipe.CreateInterface;
if (
	(PipeCreateInterface.Address !== unExportedAddress)
	|| (PipeCreateInterface.Options.Convention !== strCallingConvention)
	|| (PipeCreateInterface.Documentation !== strDocumentationText)
	|| (PipeCreateInterface.ServerAddressCheck !== true)
) {
	throw new Error("TypeManager.CreatePipe() did not create the callable pipe class.");
}
```

### `TypeManager.CreatePipeFromObject`

`CreatePipeFromObject(PipeDefinition)` takes an object keyed by static
member name and returns the pipe class. Each definition requires `Binary`
and `Identifier`. Defaults are `[]` for `Arguments`, `"void"` for
`ReturnType`, `"cdecl"` for `Convention`, `true` for `ServerCheck` and
`null` for `Documentation`. The example resolves the callable and
inspects its metadata.

```js
const { GetBinarySymbol, TypeManager } = require("memory/manager");

const unExportedAddress = GetBinarySymbol("server", "CreateInterface");
if ((typeof unExportedAddress !== "bigint") || (unExportedAddress <= 0n)) {
	throw new Error("The loaded server binary does not export CreateInterface.");
}

const mapTypeManager = new TypeManager();
const strCallingConvention = "cdecl";
const strDocumentationText = "Resolve one Source interface.";
const PipeDefinition = {
	CreateInterface: {
		Arguments: ["string", "address"],
		Binary: "server",
		Convention: strCallingConvention,
		Documentation: strDocumentationText,
		Identifier: "CreateInterface",
		ReturnType: "address",
	},
};

const InterfacePipe = mapTypeManager.CreatePipeFromObject(PipeDefinition);
if (typeof InterfacePipe !== "function") {
	throw new Error("TypeManager.CreatePipeFromObject() did not return a pipe class.");
}

const CreateInterface = InterfacePipe.CreateInterface;
if (typeof CreateInterface !== "function") {
	throw new Error("TypeManager.CreatePipeFromObject() did not install the selected callable.");
}

const Options = CreateInterface.Options;
if (
	(CreateInterface.Address !== unExportedAddress)
	|| (Options.Convention !== strCallingConvention)
	|| (Options.ReturnType !== "address")
	|| (CreateInterface.Documentation !== strDocumentationText)
	|| (CreateInterface.ServerAddressCheck !== true)
) {
	throw new Error("TypeManager.CreatePipeFromObject() did not build the selected callable.");
}
```

### `TypeManager.CreatePipeFromFile`

`CreatePipeFromFile(strFilePath)` parses the GameData file with
`LoadGameDataFile()` and returns a class with the resolved callables as
static members. Its file format uses the object form's function definitions.
[`CreatePipeFromObject`](#typemanagercreatepipefromobject)

```js
const { DoesFileExist, RemoveFile, WriteTextFile } = require("filesystem");
const {
	ROOT,
	TypeManager,
	GetBinarySymbol,
} = require("memory/manager");

const mapTypeManager = new TypeManager();
const strFilePath = `${ROOT}/memory-manager-pipe.json`;
if (DoesFileExist(strFilePath)) {
	throw new Error(`Refusing to overwrite ${strFilePath}.`);
}

const unExportedAddress = GetBinarySymbol("server", "CreateInterface");
if ((typeof unExportedAddress !== "bigint") || (unExportedAddress <= 0n)) {
	throw new Error("The loaded server binary does not export CreateInterface.");
}

const strCallingConvention = "cdecl";
const PipeDefinition = {
	CreateInterface: {
		Arguments: ["string", "address"],
		Binary: "server",
		Convention: strCallingConvention,
		Identifier: "CreateInterface",
		ReturnType: "address",
	},
};

const vecErrors = [];

try {
	if (WriteTextFile(strFilePath, JSON.stringify(PipeDefinition, null, "  ")) !== true) {
		throw new Error(`Unable to write ${strFilePath}.`);
	}

	const InterfacePipe = mapTypeManager.CreatePipeFromFile(strFilePath);
	if (typeof InterfacePipe !== "function") {
		throw new Error("TypeManager.CreatePipeFromFile() did not return a pipe class.");
	}

	const CreateInterface = InterfacePipe.CreateInterface;
	if (typeof CreateInterface !== "function") {
		throw new Error("TypeManager.CreatePipeFromFile() did not install the callable descriptor.");
	}

	const Options = CreateInterface.Options;
	if (
		(CreateInterface.Address !== unExportedAddress)
		|| (Options.Address !== unExportedAddress)
		|| (Options.Convention !== strCallingConvention)
		|| (Options.ReturnType !== "address")
	) {
		throw new Error("TypeManager.CreatePipeFromFile() did not load the callable descriptor.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (DoesFileExist(strFilePath) && (RemoveFile(strFilePath) !== true)) {
			throw new Error(`Unable to remove ${strFilePath}.`);
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}

	try {
		if (DoesFileExist(strFilePath)) {
			throw new Error(`Temporary GameData file remains after cleanup: ${strFilePath}.`);
		}
	} catch (VerificationError) {
		vecErrors.push(VerificationError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "GameData example and cleanup failed.");
}
```

### `TypeManager.CreateType`

`CreateType(strTypeName, TypeDescriptor = {}, BaseType = CustomType)`
registers and returns a named subclass of `BaseType`. Pass `CustomType`
or a subclass as the base. To allocate instances, supply a positive
byte size in `TypeDescriptor.Size`.

```js
const { DataType } = require("memory");
const { TypeManager } = require("memory/manager");

const mapTypeManager = new TypeManager();
const strTypeName = "CreatedCounter";
const CounterType = mapTypeManager.CreateType(strTypeName, {
	Size: 4,
	Properties: {
		Value: mapTypeManager.InstanceAttribute(DataType.Int, 0n),
	},
});

const nExpectedValue = 12;
const vecErrors = [];
const Counter = new CounterType();

try {
	if (
		(CounterType.name !== strTypeName)
		|| (mapTypeManager.GetClass(strTypeName) !== CounterType)
		|| (Counter.OwnsAddress !== true)
	) {
		throw new Error("TypeManager.CreateType() did not register an owned live type.");
	}

	Counter.Value = nExpectedValue;

	if (Counter.Value !== nExpectedValue) {
		throw new Error("The generated counter did not retain its live value.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Counter.Deallocate() !== true) {
			throw new Error("The created counter allocation was not released.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Type example and cleanup failed.");
}
```

### `TypeManager.CreateTypeFromObject`

`CreateTypeFromObject(strTypeName, TypeDefinition, BaseType = CustomType)`
parses a definition, then registers and returns a subclass of `BaseType`.
It reads each enumerable own string-keyed top-level field once. Omitted
sections default to empty records. An explicit `null` section throws.

```js
const { DataType } = require("memory");
const { TypeManager } = require("memory/manager");

const mapTypeManager = new TypeManager();
const strTypeName = "ObjectCounter";
const unCounterByteCount = 4;
const TypeDefinition = {
	Size: unCounterByteCount,
	InstanceAttribute: {
		Value: {
			TypeName: DataType.Int,
			Offset: 0n,
		},
	},
};

const CounterType = mapTypeManager.CreateTypeFromObject(strTypeName, TypeDefinition);
const nExpectedValue = 25;
const vecErrors = [];
const Counter = new CounterType();

try {
	if (
		(mapTypeManager.GetClass(strTypeName) !== CounterType)
		|| (CounterType.TypeSize !== unCounterByteCount)
		|| (Counter.OwnsAddress !== true)
	) {
		throw new Error("TypeManager.CreateTypeFromObject() did not register the declared layout.");
	}

	Counter.Value = nExpectedValue;

	if (Counter.Value !== nExpectedValue) {
		throw new Error("TypeManager.CreateTypeFromObject() did not apply the declared live layout.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Counter.Deallocate() !== true) {
			throw new Error("The object-defined counter allocation was not released.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Type example and cleanup failed.");
}
```

### `TypeManager.CreateTypeFromFile`

`CreateTypeFromFile(strTypeName, strFilePath, BaseType = CustomType)` parses
the GameData file, then registers and returns the constructed type. The
JSON definition uses `"0"` for its offset. The loader converts that string
to the `bigint` offset used by the object form.
[`CreateTypeFromObject`](#typemanagercreatetypefromobject)

```js
const { DoesFileExist, RemoveFile, WriteTextFile } = require("filesystem");
const { DataType } = require("memory");
const { ROOT, TypeManager } = require("memory/manager");

const mapTypeManager = new TypeManager();
const strFilePath = `${ROOT}/memory-manager-counter-type.json`;
if (DoesFileExist(strFilePath)) {
	throw new Error(`Refusing to overwrite ${strFilePath}.`);
}

const strTypeName = "FileCounter";
const unCounterByteCount = 4;
const TypeDefinition = {
	InstanceAttribute: {
		Value: {
			TypeName: DataType.Int,
			Offset: "0",
		},
	},
	Size: unCounterByteCount,
};

const nExpectedValue = 37;
const vecErrors = [];

try {
	if (WriteTextFile(strFilePath, JSON.stringify(TypeDefinition, null, "  ")) !== true) {
		throw new Error(`Unable to write ${strFilePath}.`);
	}

	const CounterType = mapTypeManager.CreateTypeFromFile(strTypeName, strFilePath);
	const Counter = new CounterType();

	try {
		if ((Counter.OwnsAddress !== true) || (CounterType.TypeSize !== unCounterByteCount)) {
			throw new Error("TypeManager.CreateTypeFromFile() did not apply the file layout.");
		}

		Counter.Value = nExpectedValue;

		if (Counter.Value !== nExpectedValue) {
			throw new Error("TypeManager.CreateTypeFromFile() did not apply the file layout.");
		}
	} catch (OperationError) {
		vecErrors.push(OperationError);
	} finally {
		try {
			if (Counter.Deallocate() !== true) {
				throw new Error("The file-defined counter allocation was not released.");
			}
		} catch (OwnerCleanupError) {
			vecErrors.push(OwnerCleanupError);
		}
	}
} catch (SetupError) {
	vecErrors.push(SetupError);
} finally {
	try {
		if (DoesFileExist(strFilePath) && (RemoveFile(strFilePath) !== true)) {
			throw new Error(`Unable to remove ${strFilePath}.`);
		}
	} catch (FileCleanupError) {
		vecErrors.push(FileCleanupError);
	}

	try {
		if (DoesFileExist(strFilePath)) {
			throw new Error(`Temporary GameData file remains after cleanup: ${strFilePath}.`);
		}
	} catch (FileVerificationError) {
		vecErrors.push(FileVerificationError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Nested resource example and cleanup failed.");
}
```

### `TypeManager.CreateTypeFromGameData`

`CreateTypeFromGameData(strTypeName, strGameDataKind, strGameDataFileName, BaseType = CustomType, strSDKBranch = BRANCH)`
loads and merges the selected Source GameData, then returns the constructor
registered by `CreateTypeFromObject`. The shipped `CBaseEntity.ini`
definitions omit `Size`, so this example uses the resulting type for
metadata inspection. Allocating an instance requires a positive size.

```js
const { BRANCH, CustomType, TypeManager } = require("memory/manager");

const mapTypeManager = new TypeManager();
const strTypeName = "DocumentationBaseEntityLayout";
const BaseEntityType = mapTypeManager.CreateTypeFromGameData(strTypeName, "entities", "CBaseEntity.ini", CustomType, BRANCH);
if (typeof BaseEntityType !== "function") {
	throw new Error("TypeManager.CreateTypeFromGameData() did not return a registered class.");
}

if (
	(mapTypeManager.GetClass(strTypeName) !== BaseEntityType)
	|| (BaseEntityType.Manager !== mapTypeManager)
	|| (BaseEntityType.TypeSize !== null)
	|| !(BaseEntityType.prototype instanceof CustomType)
) {
	throw new Error(`TypeManager.CreateTypeFromGameData() did not register the selected ${BRANCH} entity metadata.`);
}
```

### `TypeManager.DefineType`

`DefineType(strTypeName, TypeConstructor, TypeDescriptor = {})` applies
metadata and property descriptors to an existing `CustomType` subclass,
registers it and returns the same constructor. A positive `Size` sets the
allocation size in bytes. Use `Size: null` for layouts intended for
borrowing views. Memory descriptors access live storage and ordinary
JavaScript descriptors keep their property behavior.

If definition or registration fails, `DefineType()` tries to restore
constructor metadata and prototype properties. If restoration fails,
`AggregateError.errors` starts with the definition failure and continues
with the restoration failures.

```js
const { DataType } = require("memory");
const { CustomType, TypeManager } = require("memory/manager");

class DamageSample extends CustomType {
}

const mapTypeManager = new TypeManager();
const strTypeName = "DamageSample";
const unSampleByteCount = 8;
const RegisteredType = mapTypeManager.DefineType(strTypeName, DamageSample, {
	Size: unSampleByteCount,
	ConstructorCallback(flDamage, nAttackerIndex) {
		this.Damage = flDamage;
		this.AttackerIndex = nAttackerIndex;
	},
	Properties: {
		Damage: mapTypeManager.InstanceAttribute(DataType.Float, 0n),
		AttackerIndex: mapTypeManager.InstanceAttribute(DataType.Int, 4n),
	},
});
if (
	(RegisteredType !== DamageSample)
	|| (DamageSample.Manager !== mapTypeManager)
	|| (DamageSample.TypeSize !== unSampleByteCount)
	|| (DamageSample.ServerCheck !== true)
	|| (DamageSample.ClassInfo === null)
	|| (typeof DamageSample.ClassInfo !== "object")
	|| (typeof DamageSample.ConstructorCallback !== "function")
	|| (DamageSample.DestructorCallback !== null)
) {
	throw new Error("TypeManager.DefineType() did not apply the registered class metadata.");
}

const flInitialDamage = 31.5;
const nAttackerIndex = 2;
const vecErrors = [];
const Sample = new RegisteredType(flInitialDamage, nAttackerIndex);

try {
	if (
		(mapTypeManager.GetClass(strTypeName) !== DamageSample)
		|| (Sample.OwnsAddress !== true)
		|| (Sample.Damage !== flInitialDamage)
		|| (Sample.AttackerIndex !== nAttackerIndex)
	) {
		throw new Error("TypeManager.DefineType() did not apply its constructor and live attributes.");
	}

	Sample.Damage *= 1.25;

	if (Sample.Damage !== 39.375) {
		throw new Error("The damage sample did not retain the changed live value.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Sample.Deallocate() !== true) {
			throw new Error("The damage-sample allocation was not released.");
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

### `TypeManager.DynamicInstanceArray`

`DynamicInstanceArray(strTypeName, nAddressOffset, unArrayLength = null, strDocumentationText = null)`
returns a descriptor for contiguous values at an address stored at
`nAddressOffset`. Each getter creates a borrowing `ArrayView` at the
address read for that call. The view keeps that address even if the
containing field changes. Keep the original backing storage alive.
A `null` length leaves the element count to the caller. Assigning an array
writes its elements in order through `ArrayView.Set()`. A later write
failure can leave earlier elements updated.

The array examples attempt each release once and report operation,
owner-release and backing-release failures in that order. A failed cleanup
can leave allocations outstanding.

```js
const { Allocate, DataType, Deallocate, GetDataTypeSize } = require("memory");
const { CustomType, TypeManager } = require("memory/manager");

class RecentScores extends CustomType {
}

const unValueCount = 3;
const mapTypeManager = new TypeManager();

mapTypeManager.DefineType("RecentScores", RecentScores, {
	Size: GetDataTypeSize(DataType.Address),
	Properties: {
		Values: mapTypeManager.DynamicInstanceArray(DataType.Int, 0n, unValueCount),
	},
});

const vecErrors = [];
const unValuesAddress = Allocate(unValueCount * GetDataTypeSize(DataType.Int));
if ((typeof unValuesAddress !== "bigint") || (unValuesAddress <= 0n)) {
	throw new Error("The external value-array allocation failed.");
}

try {
	const Scores = new RecentScores();

	try {
		if ((Scores.WriteAddress(unValuesAddress) !== true) || (Scores.ReadAddress() !== unValuesAddress)) {
			throw new Error("The external value-array address write failed.");
		}

		const FirstView = Scores.Values;
		if (FirstView.Set(0, 120) !== FirstView) {
			throw new Error("ArrayView.Set() did not return the written view.");
		}

		Scores.Values.Set(1, 95);
		Scores.Values.Set(2, 140);

		const Values = Scores.Values;
		if (
			(Values.Address !== unValuesAddress)
			|| (Values.Length !== unValueCount)
			|| (Values.At(0) !== 120)
			|| (Values.At(1) !== 95)
			|| (Values.At(2) !== 140)
		) {
			throw new Error("TypeManager.DynamicInstanceArray() did not expose the external contiguous values.");
		}
	} catch (OperationError) {
		vecErrors.push(OperationError);
	} finally {
		try {
			if (Scores.Deallocate() !== true) {
				throw new Error("The dynamic-array owner was not released.");
			}
		} catch (OwnerCleanupError) {
			vecErrors.push(OwnerCleanupError);
		}
	}
} catch (SetupError) {
	vecErrors.push(SetupError);
} finally {
	try {
		if (Deallocate(unValuesAddress) !== true) {
			throw new Error("The external value array was not released.");
		}
	} catch (BackingCleanupError) {
		vecErrors.push(BackingCleanupError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Nested resource example and cleanup failed.");
}
```

### `TypeManager.DynamicAddressArray`

`DynamicAddressArray(strTypeName, nAddressOffset, unArrayLength = null, strDocumentationText = null)`
returns a descriptor for address slots reached through the field at
`nAddressOffset`. Each getter creates an `ArrayView` over the current
backing address. Keep the backing storage alive for the lifetime of that view.

Writing a native value through a null slot allocates its target. The view
shares that allocation record with the containing instance. An owning
instance releases the targets during successful deallocation. For a
borrowing instance, the caller must manage those targets. Assigning an
array to the property writes elements in order with the same tracking.
A later write failure can leave earlier assignments in place.

```js
const { Allocate, DataType, Deallocate, GetDataTypeSize } = require("memory");
const { Write } = require("memory/helpers");
const { CustomType, TypeManager } = require("memory/manager");

class ScoreAddresses extends CustomType {
}

const unValueCount = 3;
const unAddressByteCount = GetDataTypeSize(DataType.Address);
const mapTypeManager = new TypeManager();

mapTypeManager.DefineType("ScoreAddresses", ScoreAddresses, {
	Size: unAddressByteCount,
	Properties: {
		Values: mapTypeManager.DynamicAddressArray(DataType.Int, 0n, unValueCount),
	},
});

const vecErrors = [];
const unSlotsAddress = Allocate(unValueCount * unAddressByteCount);
if ((typeof unSlotsAddress !== "bigint") || (unSlotsAddress <= 0n)) {
	throw new Error("The external address-slot allocation failed.");
}

try {
	const Scores = new ScoreAddresses();

	try {
		for (let unSlotIndex = 0; unSlotIndex < unValueCount; unSlotIndex += 1) {
			const nSlotOffset = BigInt(unSlotIndex * unAddressByteCount);
			if (Write(unSlotsAddress, DataType.Address, 0n, nSlotOffset) !== true) {
				throw new Error(`The external address slot write failed at index ${unSlotIndex}.`);
			}
		}

		if ((Scores.WriteAddress(unSlotsAddress) !== true) || (Scores.ReadAddress() !== unSlotsAddress)) {
			throw new Error("The external address-slot address write failed.");
		}

		Scores.Values.Set(0, 120);
		Scores.Values.Set(1, 95);
		Scores.Values.Set(2, 140);

		const Values = Scores.Values;
		if (
			(Values.Address !== unSlotsAddress)
			|| (Values.Length !== unValueCount)
			|| (Values.At(0) !== 120)
			|| (Values.At(1) !== 95)
			|| (Values.At(2) !== 140)
			|| (Scores.AllocatedAddresses.size !== unValueCount)
		) {
			throw new Error("TypeManager.DynamicAddressArray() did not allocate and expose its native-value targets.");
		}
	} catch (OperationError) {
		vecErrors.push(OperationError);
	} finally {
		try {
			if (Scores.Deallocate() !== true) {
				throw new Error("The address-array owner did not release its target values.");
			}
		} catch (OwnerCleanupError) {
			vecErrors.push(OwnerCleanupError);
		}
	}
} catch (SetupError) {
	vecErrors.push(SetupError);
} finally {
	try {
		if (Deallocate(unSlotsAddress) !== true) {
			throw new Error("The external address-slot array was not released.");
		}
	} catch (BackingCleanupError) {
		vecErrors.push(BackingCleanupError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Nested resource example and cleanup failed.");
}
```

### `TypeManager.Function`

`Function(FunctionIdentifier, vecArgumentTypes = [], strReturnType = "void", strConvention = "thiscall", strDocumentationText = null)`
returns a descriptor for a non-virtual native function. Accessing the
property resolves the identifier in the class's binary. The callable passes
the current object's address as context, followed by the declared arguments.
The descriptor retains `vecArgumentTypes` by reference, so edits affect
existing callables.

The example uses a borrowing object whose address points to the SDK's
interface-name string. That supplies `CreateInterface` with its first
argument. The explicit `0n` is the optional result-code address. The return
value is compared with the registered `ServerGameDLL` interface address.

```js
const { GetAllInterfaceNames, GetInterfaceRecord } = require("interfaces");
const { Allocate, Convention, DataType, Deallocate } = require("memory");
const { Write } = require("memory/helpers");
const { CustomType, TypeManager } = require("memory/manager");

class InterfaceNameArgument extends CustomType {
}

const IsServerGameDLLInterface = (strInterfaceName) => strInterfaceName.startsWith("ServerGameDLL");
const mapTypeManager = new TypeManager();
const strCallingConvention = Convention.Cdecl;

mapTypeManager.DefineType("InterfaceNameArgument", InterfaceNameArgument, {
	Binary: "server",
	Size: 1,
	Properties: {
		CreateInterface: mapTypeManager.Function("CreateInterface", [DataType.Address], DataType.Address, strCallingConvention),
	},
});

const strInterfaceName = GetAllInterfaceNames().find(IsServerGameDLLInterface);
if (strInterfaceName === undefined) {
	throw new Error("The selected SDK did not expose a ServerGameDLL interface.");
}

if (!/^[\x20-\x7E]+$/.test(strInterfaceName)) {
	throw new Error("The selected interface name is not an ASCII string.");
}

const unInterfaceNameByteCount = strInterfaceName.length + 1;
const vecErrors = [];
const unInterfaceNameAddress = Allocate(unInterfaceNameByteCount);
if ((typeof unInterfaceNameAddress !== "bigint") || (unInterfaceNameAddress <= 0n)) {
	throw new Error("The interface-name allocation failed.");
}

try {
	for (let unCharacterIndex = 0; unCharacterIndex < strInterfaceName.length; unCharacterIndex += 1) {
		const unCharacterByte = strInterfaceName.charCodeAt(unCharacterIndex);
		if (Write(unInterfaceNameAddress, DataType.UChar, unCharacterByte, BigInt(unCharacterIndex)) !== true) {
			throw new Error(`The interface-name write failed at index ${unCharacterIndex}.`);
		}
	}

	if (Write(unInterfaceNameAddress, DataType.UChar, 0, BigInt(strInterfaceName.length)) !== true) {
		throw new Error("The interface-name terminator write failed.");
	}

	const NameArgument = InterfaceNameArgument.CreateFromAddress(unInterfaceNameAddress);
	if ((NameArgument.Address !== unInterfaceNameAddress) || (NameArgument.OwnsAddress !== false)) {
		throw new Error("The interface-name argument did not borrow its allocated string.");
	}

	const unInterfaceAddress = NameArgument.CreateInterface(0n);
	const RegisteredInterfaceRecord = GetInterfaceRecord(strInterfaceName);
	if (
		(RegisteredInterfaceRecord === null)
		|| (RegisteredInterfaceRecord === undefined)
		|| (typeof unInterfaceAddress !== "bigint")
		|| (unInterfaceAddress <= 0n)
		|| (unInterfaceAddress !== RegisteredInterfaceRecord.Address)
	) {
		throw new Error("TypeManager.Function() did not call CreateInterface with the live object context.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Deallocate(unInterfaceNameAddress) !== true) {
			throw new Error("The interface-name allocation was not released.");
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

### `TypeManager.FunctionTypedef`

`FunctionTypedef(strTypeName, vecArgumentTypes = [], strReturnType = "void", strConvention = "cdecl", strDocumentationText = null)`
registers a signature and returns a factory. The factory takes a verified
`bigint` function address and returns a typed callable. The callable keeps
the original argument-type array and exposes a stable live `Options` view.
Each call applies the current options. The example uses
`DataType.StringAddress` for a JavaScript interface-name string and
`DataType.Address` for the optional result-code address.

```js
const { GetAllInterfaceNames, GetInterfaceRecord } = require("interfaces");
const { Convention, DataType } = require("memory");
const { GetBinarySymbol, TypeManager } = require("memory/manager");

const IsServerGameDLLInterface = (strInterfaceName) => strInterfaceName.startsWith("ServerGameDLL");
const mapTypeManager = new TypeManager();
const strTypeName = "InterfaceFactory";
const strCallingConvention = Convention.Cdecl;
const vecErrors = [];

try {
	const CreateInterfaceFromAddress = mapTypeManager.FunctionTypedef(strTypeName, [DataType.StringAddress, DataType.Address], DataType.Address, strCallingConvention);
	if (typeof CreateInterfaceFromAddress !== "function") {
		throw new Error("TypeManager.FunctionTypedef() did not return a callable converter.");
	}

	const unFactoryAddress = GetBinarySymbol("server", "CreateInterface");
	if ((typeof unFactoryAddress !== "bigint") || (unFactoryAddress <= 0n)) {
		throw new Error("The loaded server binary does not export CreateInterface.");
	}

	const strInterfaceName = GetAllInterfaceNames().find(IsServerGameDLLInterface);
	if (strInterfaceName === undefined) {
		throw new Error("The selected SDK did not expose a ServerGameDLL interface.");
	}

	const CreateInterface = CreateInterfaceFromAddress(unFactoryAddress);
	if (typeof CreateInterface !== "function") {
		throw new Error("TypeManager.FunctionTypedef() did not wrap the function address.");
	}

	if (
		(CreateInterface.Address !== unFactoryAddress)
		|| (CreateInterface.Options.Convention !== strCallingConvention)
		|| (CreateInterface.Options.ReturnType !== DataType.Address)
	) {
		throw new Error("The generated factory callable did not retain the declared ABI.");
	}

	const unInterfaceAddress = CreateInterface(strInterfaceName, 0n);
	const RegisteredInterfaceRecord = GetInterfaceRecord(strInterfaceName);
	if (
		(RegisteredInterfaceRecord === null)
		|| (RegisteredInterfaceRecord === undefined)
		|| (typeof unInterfaceAddress !== "bigint")
		|| (unInterfaceAddress <= 0n)
		|| (unInterfaceAddress !== RegisteredInterfaceRecord.Address)
	) {
		throw new Error("TypeManager.FunctionTypedef() did not create the expected callable factory.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (mapTypeManager.FunctionTypedefs.has(strTypeName) && (mapTypeManager.FunctionTypedefs.delete(strTypeName) !== true)) {
			throw new Error("The interface-factory typedef was not removed.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}

	try {
		if (mapTypeManager.FunctionTypedefs.has(strTypeName)) {
			throw new Error("The example's interface-factory typedef remains registered after cleanup.");
		}
	} catch (VerificationError) {
		vecErrors.push(VerificationError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Function typedef example and cleanup failed.");
}
```

### `TypeManager.GetClass`

`GetClass(strTypeName)` first checks the manager, then the plugin context's
object-type registry. It returns the registered constructor or `null` for
an unknown name. Invalid names throw `TypeError`.

```js
const { DataType } = require("memory");
const { CustomType, TypeManager } = require("memory/manager");

class SpawnCounter extends CustomType {
}

const mapTypeManager = new TypeManager();
const strTypeName = "SpawnCounter";
mapTypeManager.DefineType(strTypeName, SpawnCounter, {
	Size: 4,
	Properties: {
		SpawnCount: mapTypeManager.InstanceAttribute(DataType.UInt, 0n),
	},
});

const CounterType = mapTypeManager.GetClass(strTypeName);
if (CounterType !== SpawnCounter) {
	throw new Error("SpawnCounter was not registered.");
}

const unExpectedSpawnCount = 7;
const vecErrors = [];
const Counter = new CounterType();

try {
	Counter.SpawnCount = unExpectedSpawnCount;

	if (Counter.SpawnCount !== unExpectedSpawnCount) {
		throw new Error("The registered counter did not retain the spawn count.");
	}

	if (mapTypeManager.GetClass("MissingType") !== null) {
		throw new Error("TypeManager.GetClass() did not distinguish registered and missing types.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Counter.Deallocate() !== true) {
			throw new Error("The registered counter allocation was not released.");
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

### `TypeManager.GetGlobalAddress`

`GetGlobalAddress(TypeReference)` accepts the registered type name or
constructor and returns the view already stored by the manager. A missing
entry throws `ReferenceError`.

```js
const { CustomType, GetBinarySymbol, TypeManager } = require("memory/manager");

class InterfaceFactoryExport extends CustomType {
}

const unExportedAddress = GetBinarySymbol("server", "CreateInterface");
if ((typeof unExportedAddress !== "bigint") || (unExportedAddress <= 0n)) {
	throw new Error("The loaded server binary does not export CreateInterface.");
}

const mapTypeManager = new TypeManager();
const strTypeName = "InterfaceFactoryExport";
mapTypeManager.DefineType(strTypeName, InterfaceFactoryExport, { Size: 1 });

const StoredView = mapTypeManager.GlobalAddress(strTypeName, "server", "CreateInterface");
const ViewByName = mapTypeManager.GetGlobalAddress(strTypeName);
const ViewByConstructor = mapTypeManager.GetGlobalAddress(InterfaceFactoryExport);
if (
	!(StoredView instanceof InterfaceFactoryExport)
	|| (ViewByName !== StoredView)
	|| (ViewByConstructor !== StoredView)
	|| (StoredView.Address !== unExportedAddress)
	|| (StoredView.OwnsAddress !== false)
) {
	throw new Error("TypeManager.GetGlobalAddress() did not return the stored non-owning view.");
}
```

### `TypeManager.GlobalAddress`

`GlobalAddress(TypeReference, strBinaryName, AddressIdentifier, nAddressOffset = 0n, unDereferenceCount = 0, bServerCheck = true, bIsAccessor = false, nAccessorAddressOffset = 0n)`
resolves the identifier, adds the `bigint` byte offset and applies the
requested dereference count. It stores and returns a borrowing typed view.
A string type name uses `GetClass`. A constructor must be registered with
this manager. A missing or null resolved address throws. The view stores
`bServerCheck` as editable `ServerAddressCheck` metadata. The caller still
verifies the address and backing lifetime.

With `bIsAccessor`, dereferencing occurs after the accessor call.
SourceJS forms the accessor address by adding the address-sized
displacement read from the original resolved address at
`nAccessorAddressOffset` to the offset-adjusted address. The native
`memory/hooks.CallFunction` receives an empty `Arguments` array,
`Convention: "cdecl"` and `ReturnType: "address"`. Use this mode for a
verified accessor thunk. Call failures propagate unchanged, and the map
updates only after a non-null result has been resolved successfully.

```js
const { CustomType, GetBinarySymbol, TypeManager } = require("memory/manager");

class CreateInterfaceExport extends CustomType {
}

const unExportedAddress = GetBinarySymbol("server", "CreateInterface");
if ((typeof unExportedAddress !== "bigint") || (unExportedAddress <= 0n)) {
	throw new Error("The loaded server binary does not export CreateInterface.");
}

const mapTypeManager = new TypeManager();
mapTypeManager.DefineType("CreateInterfaceExport", CreateInterfaceExport, { Size: 1 });

const InterfaceExport = mapTypeManager.GlobalAddress(CreateInterfaceExport, "server", "CreateInterface", 0n, 0, false);
if (
	!(InterfaceExport instanceof CreateInterfaceExport)
	|| (InterfaceExport.Address !== unExportedAddress)
	|| (InterfaceExport.ServerAddressCheck !== false)
	|| (InterfaceExport.OwnsAddress !== false)
	|| (mapTypeManager.GetGlobalAddress(CreateInterfaceExport) !== InterfaceExport)
) {
	throw new Error("TypeManager.GlobalAddress() did not store the expected non-owning export view.");
}
```

### `TypeManager.InstanceAttribute`

`InstanceAttribute(strTypeName, nAddressOffset, strDocumentationText = null)`
returns a descriptor for the inline field at a `bigint` byte offset from
the object. Native values are read and written in place. Other getters
pass the field address to the class manager's `Convert` method. A registered
object type yields a borrowing nested view. Its setter requires a positive
safe-integer `TypeSize` and copies that many bytes from the supplied source.
Keep the backing storage live for every access.

```js
const { Allocate, DataType, Deallocate } = require("memory");
const { Read } = require("memory/helpers");
const { CustomType, TypeManager } = require("memory/manager");

class PlayerVitals extends CustomType {
}

const unVitalsByteCount = 8;
const nHealthOffset = 0n;
const nMaxHealthOffset = 4n;
const mapTypeManager = new TypeManager();

mapTypeManager.DefineType("PlayerVitals", PlayerVitals, {
	Size: unVitalsByteCount,
	Properties: {
		Health: mapTypeManager.InstanceAttribute(DataType.Float, nHealthOffset),
		MaxHealth: mapTypeManager.InstanceAttribute(DataType.Float, nMaxHealthOffset),
	},
});

const vecErrors = [];
const unVitalsAddress = Allocate(unVitalsByteCount);
if ((typeof unVitalsAddress !== "bigint") || (unVitalsAddress <= 0n)) {
	throw new Error("The external vitals allocation failed.");
}

try {
	const VitalsView = PlayerVitals.CreateFromAddress(unVitalsAddress);
	if ((VitalsView.Address !== unVitalsAddress) || (VitalsView.OwnsAddress !== false)) {
		throw new Error("The vitals object did not borrow its allocated fields.");
	}

	const flHealth = 73.5;
	const flMaxHealth = 100;
	VitalsView.Health = flHealth;
	VitalsView.MaxHealth = flMaxHealth;

	if (
		(VitalsView.Health !== flHealth)
		|| (VitalsView.MaxHealth !== flMaxHealth)
		|| (Read(unVitalsAddress, DataType.Float, nHealthOffset) !== flHealth)
		|| (Read(unVitalsAddress, DataType.Float, nMaxHealthOffset) !== flMaxHealth)
	) {
		throw new Error("TypeManager.InstanceAttribute() did not read and write the external inline fields.");
	}

	if (VitalsView.Deallocate() !== false) {
		throw new Error("The non-owning vitals view attempted to release external memory.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Deallocate(unVitalsAddress) !== true) {
			throw new Error("The external vitals allocation was not released.");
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

### `TypeManager.PipeFunction`

`PipeFunction(strBinaryName, FunctionIdentifier, vecArgumentTypes = [], strReturnType = "void", strConvention = "cdecl", bServerCheck = true, strDocumentationText = null)`
resolves the function immediately and returns an unbound typed callable.
It forwards only the explicit arguments. An unresolved address throws
`ReferenceError`. The callable retains the argument-type array and exposes
a stable live `Options` object. The stored `ServerAddressCheck` flag is
editable metadata. Verify the target address and ABI before invoking it.

```js
const { GetAllInterfaceNames, GetInterfaceRecord } = require("interfaces");
const { Convention, DataType } = require("memory");
const { TypeManager } = require("memory/manager");

const IsServerGameDLLInterface = (strInterfaceName) => strInterfaceName.startsWith("ServerGameDLL");
const mapTypeManager = new TypeManager();
const strCallingConvention = Convention.Cdecl;
const strInterfaceName = GetAllInterfaceNames().find(IsServerGameDLLInterface);
if (strInterfaceName === undefined) {
	throw new Error("The selected SDK did not expose a ServerGameDLL interface.");
}

const CreateInterface = mapTypeManager.PipeFunction("server", "CreateInterface", [DataType.StringAddress, DataType.Address], DataType.Address, strCallingConvention);
const Options = CreateInterface.Options;
if (
	(typeof CreateInterface.Address !== "bigint")
	|| (CreateInterface.Address <= 0n)
	|| (Options.Address !== CreateInterface.Address)
	|| (Options.Convention !== strCallingConvention)
	|| (Options.ReturnType !== DataType.Address)
	|| (CreateInterface.ServerAddressCheck !== true)
) {
	throw new Error("TypeManager.PipeFunction() did not preserve the exported factory ABI.");
}

const unInterfaceAddress = CreateInterface(strInterfaceName, 0n);
const RegisteredInterfaceRecord = GetInterfaceRecord(strInterfaceName);
if ((RegisteredInterfaceRecord === null) || (RegisteredInterfaceRecord === undefined)) {
	throw new Error(`${strInterfaceName} disappeared from the interface registry.`);
}

if (
	(typeof unInterfaceAddress !== "bigint")
	|| (unInterfaceAddress <= 0n)
	|| (unInterfaceAddress !== RegisteredInterfaceRecord.Address)
) {
	throw new Error("TypeManager.PipeFunction() did not invoke the verified exported factory.");
}
```

### `TypeManager.AddressAttribute`

`AddressAttribute(strTypeName, nAddressOffset, strDocumentationText = null)`
returns a descriptor for an address slot at a `bigint` byte offset.
Initialize uninitialized native-value slots to `0n` before assigning values. A
native getter reads through the address in the slot. Setting a null slot
allocates a target that the owning instance tracks for release.

For a custom type, the getter converts the stored address to a view. The
setter keeps a reference to the supplied object and stores its address.
The object's owner remains responsible for releasing it. On a slot-write
failure, the setter attempts to restore the old address and retained
reference. Rollback failures appear after the primary failure in
`AggregateError.errors`. If writing the value fails after the slot was
installed, the target remains tracked for cleanup.

The example releases the parent and the separately owned nested value
independently, and reports failures from either release.

```js
const { DataType, GetDataTypeSize } = require("memory");
const { CustomType, TypeManager } = require("memory/manager");

class NestedIntValue extends CustomType {
}

class OwnedIntAddress extends CustomType {
}

const unAddressByteCount = GetDataTypeSize(DataType.Address);
const nNestedSlotOffset = BigInt(unAddressByteCount);
const mapTypeManager = new TypeManager();

mapTypeManager.DefineType("NestedIntValue", NestedIntValue, {
	Size: GetDataTypeSize(DataType.Int),
	Properties: {
		Value: mapTypeManager.InstanceAttribute(DataType.Int, 0n),
	},
});

mapTypeManager.DefineType("OwnedIntAddress", OwnedIntAddress, {
	Size: 2 * unAddressByteCount,
	Properties: {
		Value: mapTypeManager.AddressAttribute(DataType.Int, 0n),
		NestedValue: mapTypeManager.AddressAttribute("NestedIntValue", nNestedSlotOffset),
	},
});

const vecErrors = [];
let NestedCell = null;
const Cell = new OwnedIntAddress();

try {
	NestedCell = new NestedIntValue();

	if ((Cell.WriteAddress(0n) !== true) || (Cell.WriteAddress(0n, nNestedSlotOffset) !== true)) {
		throw new Error("TypeManager.AddressAttribute() did not initialize its address slots.");
	}

	Cell.Value = 64;
	NestedCell.Value = 17;
	Cell.NestedValue = NestedCell;

	const NestedView = Cell.NestedValue;
	if ((NestedView.Address !== NestedCell.Address) || (NestedView.OwnsAddress !== false)) {
		throw new Error("The address attribute did not return a borrowing nested view.");
	}

	NestedView.Value += 1;

	const unValueAddress = Cell.ReadAddress();
	if (
		(typeof unValueAddress !== "bigint")
		|| (unValueAddress <= 0n)
		|| (Cell.Value !== 64)
		|| (Cell.AllocatedAddresses.size !== 1)
		|| !Cell.AllocatedAddresses.has(unValueAddress)
		|| (Cell.ReadAddress(nNestedSlotOffset) !== NestedCell.Address)
		|| (Cell.AddressValues.get(nNestedSlotOffset) !== NestedCell)
		|| (NestedCell.Value !== 18)
	) {
		throw new Error("TypeManager.AddressAttribute() did not allocate its native address target or retain its nested object.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Cell.Deallocate() !== true) {
			throw new Error("The address-attribute owner did not release its native address target.");
		}
	} catch (ParentCleanupError) {
		vecErrors.push(ParentCleanupError);
	}

	try {
		if ((NestedCell !== null) && (NestedCell.Deallocate() !== true)) {
			throw new Error("The separately owned nested value was not released.");
		}
	} catch (NestedCleanupError) {
		vecErrors.push(NestedCleanupError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Address attribute example and cleanup failed.");
}

if ((Cell.AllocatedAddresses.size !== 0) || (Cell.AddressValues.size !== 0)) {
	throw new Error("Address-attribute ownership metadata was not cleared after release.");
}
```

### `TypeManager.RegisterConverter`

`RegisterConverter(strConverterName, Converter)` stores and returns the
callback. It replaces a converter already registered under that name.
`Convert()` passes the address as a non-negative `bigint` when it falls
through to that converter.

The example creates a non-owning `Address` wrapper. Its native owner must keep the referenced interface memory alive.

```js
const { GetAllInterfaceNames, GetInterfaceRecord } = require("interfaces");
const { Address } = require("memory");
const { TypeManager } = require("memory/manager");

const IsServerGameDLLInterface = (strInterfaceName) => strInterfaceName.startsWith("ServerGameDLL");
const CreateAddressView = (unAddress) => new Address(unAddress);
const mapTypeManager = new TypeManager();
const strConverterName = "InterfaceAddressView";
const vecErrors = [];

try {
	if (mapTypeManager.RegisterConverter(strConverterName, CreateAddressView) !== CreateAddressView) {
		throw new Error("TypeManager.RegisterConverter() did not return the converter callback.");
	}

	const strInterfaceName = GetAllInterfaceNames().find(IsServerGameDLLInterface);
	if (strInterfaceName === undefined) {
		throw new Error("The selected SDK did not expose a ServerGameDLL interface.");
	}

	const InterfaceRecord = GetInterfaceRecord(strInterfaceName);
	if (
		(InterfaceRecord === null)
		|| (InterfaceRecord === undefined)
		|| (typeof InterfaceRecord.Address !== "bigint")
		|| (InterfaceRecord.Address <= 0n)
	) {
		throw new Error(`The interface registry lost ${strInterfaceName}.`);
	}

	const View = mapTypeManager.Convert(strConverterName, InterfaceRecord.Address);
	if (
		!(View instanceof Address)
		|| (View.Address !== InterfaceRecord.Address)
		|| (View.Owned !== false)
		|| (mapTypeManager.Converters.get(strConverterName) !== CreateAddressView)
	) {
		throw new Error("The registered converter did not create the expected address view.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (
			(mapTypeManager.Converters.get(strConverterName) === CreateAddressView)
			&& (mapTypeManager.UnregisterConverter(strConverterName) !== true)
		) {
			throw new Error("The interface-address converter was not removed.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}

	try {
		if (mapTypeManager.Converters.get(strConverterName) === CreateAddressView) {
			throw new Error("The example's interface-address converter remains registered after cleanup.");
		}
	} catch (VerificationError) {
		vecErrors.push(VerificationError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Converter example and cleanup failed.");
}
```

### `TypeManager.RegisterType`

`RegisterType(strTypeName, TypeConstructor)` registers and returns a
preconfigured `CustomType` subclass. It sets `TypeConstructor.Manager`
and uses the class's existing size, metadata and prototype descriptors.
Use `DefineType()` to apply a descriptor object during registration.

```js
const { DataType } = require("memory");
const { CustomType, TypeManager } = require("memory/manager");

class TickCounter extends CustomType {
	get Value() {
		return this.Read(DataType.UInt);
	}

	set Value(unValue) {
		if (this.Write(DataType.UInt, unValue) !== true) {
			throw new Error("TickCounter.Value could not be written.");
		}
	}
}

const unCounterByteCount = 4;
TickCounter.TypeSize = unCounterByteCount;

const mapTypeManager = new TypeManager();
const strTypeName = "TickCounter";
const RegisteredType = mapTypeManager.RegisterType(strTypeName, TickCounter);
if (
	(RegisteredType !== TickCounter)
	|| (TickCounter.Manager !== mapTypeManager)
	|| (TickCounter.TypeSize !== unCounterByteCount)
) {
	throw new Error("TypeManager.RegisterType() did not return the registered constructor.");
}

const unExpectedValue = 128;
const vecErrors = [];
const Counter = new RegisteredType();

try {
	Counter.Value = unExpectedValue;

	if ((Counter.Value !== unExpectedValue) || (mapTypeManager.GetClass(strTypeName) !== TickCounter)) {
		throw new Error("TypeManager.RegisterType() did not preserve the configured live type.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Counter.Deallocate() !== true) {
			throw new Error("The registered tick-counter allocation was not released.");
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

### `TypeManager.StaticInstanceArray`

`StaticInstanceArray(strTypeName, nAddressOffset, unArrayLength = null, strDocumentationText = null)`
returns a descriptor for contiguous inline values. Each getter creates a
borrowing `ArrayView` at the current field address. The view keeps that
address, so its original backing storage must remain live. Assigning an
array to the property writes each value in order through `ArrayView.Set()`.
A later failure leaves earlier writes in place.

```js
const { DataType, GetDataTypeSize } = require("memory");
const { CustomType, TypeManager } = require("memory/manager");

class RecentDamage extends CustomType {
}

const unValueCount = 3;
const mapTypeManager = new TypeManager();

mapTypeManager.DefineType("RecentDamage", RecentDamage, {
	Size: unValueCount * GetDataTypeSize(DataType.Float),
	Properties: {
		Values: mapTypeManager.StaticInstanceArray(DataType.Float, 0n, unValueCount),
	},
});

const vecErrors = [];
const DamageHistory = new RecentDamage();

try {
	DamageHistory.Values.Set(0, 12.5);
	DamageHistory.Values.Set(1, 8);
	DamageHistory.Values.Set(2, 21.25);
	DamageHistory.Values.Set(1, DamageHistory.Values.At(1) + 4);

	const Values = DamageHistory.Values;
	if (
		(Values.Length !== unValueCount)
		|| (Values.Address !== DamageHistory.Address)
		|| (Values.At(0) !== 12.5)
		|| (Values.At(1) !== 12)
		|| (Values.At(2) !== 21.25)
	) {
		throw new Error("TypeManager.StaticInstanceArray() did not expose its inline live values.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (DamageHistory.Deallocate() !== true) {
			throw new Error("The inline damage array was not released with its owner.");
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

### `TypeManager.StaticAddressArray`

`StaticAddressArray(strTypeName, nAddressOffset, unArrayLength = null, strDocumentationText = null)`
returns a descriptor for address slots embedded at the `bigint` byte
offset. The getter returns a borrowing `ArrayView` at that field address.
Each slot must contain `0n` or a valid target address before use.

Writing a native value to a null slot allocates a target tracked by the
containing instance. An owning instance releases those targets. For a
borrowing instance, the caller releases them. A custom value is retained
and its address stored, with ownership remaining with its original owner.
Assigning an array writes values in order. A later failure can leave earlier
elements updated.

```js
const { DataType, GetDataTypeSize } = require("memory");
const { CustomType, TypeManager } = require("memory/manager");

class RecentScores extends CustomType {
}

const unValueCount = 3;
const unAddressByteCount = GetDataTypeSize(DataType.Address);
const mapTypeManager = new TypeManager();

mapTypeManager.DefineType("RecentScores", RecentScores, {
	Size: unValueCount * unAddressByteCount,
	Properties: {
		Values: mapTypeManager.StaticAddressArray(DataType.Int, 0n, unValueCount),
	},
});

const vecErrors = [];
const Scores = new RecentScores();

try {
	for (let unSlotIndex = 0; unSlotIndex < unValueCount; unSlotIndex += 1) {
		const nSlotOffset = BigInt(unSlotIndex * unAddressByteCount);
		if (Scores.WriteAddress(0n, nSlotOffset) !== true) {
			throw new Error("TypeManager.StaticAddressArray() did not initialize an address slot.");
		}
	}

	Scores.Values.Set(0, 120);
	Scores.Values.Set(1, 95);
	Scores.Values.Set(2, 140);

	const Values = Scores.Values;
	if (
		(Values.Length !== unValueCount)
		|| (Values.Address !== Scores.Address)
		|| (Values.At(0) !== 120)
		|| (Values.At(1) !== 95)
		|| (Values.At(2) !== 140)
		|| (Scores.AllocatedAddresses.size !== unValueCount)
	) {
		throw new Error("TypeManager.StaticAddressArray() did not allocate and expose all native address targets.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Scores.Deallocate() !== true) {
			throw new Error("The static address array did not release its owned address targets.");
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

### `TypeManager.UnregisterConverter`

`UnregisterConverter(strConverterName)` returns `true` when it removes the
named converter and `false` when the name is absent. A later `Convert()` can
still resolve a same-name class or function typedef. If all three lookups
miss, it throws `ReferenceError`.

```js
const { Address } = require("memory");
const { GetBinarySymbol, TypeManager } = require("memory/manager");

const CreateAddressView = (unAddress) => new Address(unAddress);
const mapTypeManager = new TypeManager();
const strConverterName = "AddressView";
const unConverterAddress = GetBinarySymbol("server", "CreateInterface");
if ((typeof unConverterAddress !== "bigint") || (unConverterAddress <= 0n)) {
	throw new Error("The loaded server binary does not export CreateInterface.");
}

const vecErrors = [];
let bRemovalAttempted = false;

try {
	if (mapTypeManager.RegisterConverter(strConverterName, CreateAddressView) !== CreateAddressView) {
		throw new Error("TypeManager.RegisterConverter() did not register AddressView.");
	}

	const ViewBeforeRemoval = mapTypeManager.Convert(strConverterName, unConverterAddress);
	if (!(ViewBeforeRemoval instanceof Address) || (ViewBeforeRemoval.Address !== unConverterAddress) || (ViewBeforeRemoval.Owned !== false)) {
		throw new Error("The converter did not create its expected address view.");
	}

	bRemovalAttempted = true;
	const bRemoved = mapTypeManager.UnregisterConverter(strConverterName);
	if (bRemoved !== true) {
		throw new Error("TypeManager.UnregisterConverter() did not remove the converter.");
	}

	const bRemovedAgain = mapTypeManager.UnregisterConverter(strConverterName);
	if (bRemovedAgain !== false) {
		throw new Error("The repeated removal did not report a missing converter.");
	}

	let ConversionError = null;
	try {
		mapTypeManager.Convert(strConverterName, unConverterAddress);
	} catch (ErrorValue) {
		ConversionError = ErrorValue;
	}

	if (!(ConversionError instanceof ReferenceError)) {
		throw new Error("Conversion after removal did not throw ReferenceError.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (!bRemovalAttempted && (mapTypeManager.Converters.get(strConverterName) === CreateAddressView)) {
			if (mapTypeManager.UnregisterConverter(strConverterName) !== true) {
				throw new Error("The example's converter cleanup did not complete.");
			}
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}

	try {
		if (mapTypeManager.Converters.get(strConverterName) === CreateAddressView) {
			throw new Error("The example's converter remains registered after its removal attempt.");
		}
	} catch (VerificationError) {
		vecErrors.push(VerificationError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Converter removal example and cleanup failed.");
}
```

### `TypeManager.VirtualFunction`

`VirtualFunction(unVTableIndex, vecArgumentTypes = [], strReturnType = "void", strConvention = "thiscall", strDocumentationText = null)`
returns a descriptor whose getter resolves a zero-based virtual-table
slot into a bound `MemberFunction`. A null slot throws `ReferenceError`.
`Call()` passes the instance as native context. Existing member functions
see edits to the retained argument-type array.

The example uses slot `1` for `IPlayerInfoManager::GetGlobalVars()` on
`PlayerInfoManager002`. Verify that interface version and slot against
`public/game/server/iplayerinfo.h` for the selected SDK. The call reads the
live `CGlobalVars` address exposed by `globals`. The example selects
`"thiscall"` on Windows and `"cdecl"` on Linux. On x64 the build selects
the native ABI.

```js
const { GetGlobalVariables } = require("globals");
const { GetInterfaceRecord } = require("interfaces");
const { Convention, DataType } = require("memory");
const { PLATFORM, CustomType, TypeManager } = require("memory/manager");

class PlayerInfoManagerView extends CustomType {
}

const mapTypeManager = new TypeManager();
const unGetGlobalVariablesVTableIndex = 1;
const strCallingConvention = (PLATFORM === "windows") ? Convention.Thiscall : Convention.Cdecl;

mapTypeManager.DefineType("PlayerInfoManagerView", PlayerInfoManagerView, {
	Size: 1,
	Properties: {
		GetGlobalVariables: mapTypeManager.VirtualFunction(unGetGlobalVariablesVTableIndex, [], DataType.Address, strCallingConvention),
	},
});

const PlayerInfoManagerInterfaceRecord = GetInterfaceRecord("PlayerInfoManager002");
if (
	(PlayerInfoManagerInterfaceRecord === null)
	|| (PlayerInfoManagerInterfaceRecord === undefined)
	|| (typeof PlayerInfoManagerInterfaceRecord.Address !== "bigint")
	|| (PlayerInfoManagerInterfaceRecord.Address <= 0n)
) {
	throw new Error("The selected SDK did not expose PlayerInfoManager002.");
}

const PlayerInfoManager = PlayerInfoManagerView.CreateFromAddress(PlayerInfoManagerInterfaceRecord.Address);
if ((PlayerInfoManager.Address !== PlayerInfoManagerInterfaceRecord.Address) || (PlayerInfoManager.OwnsAddress !== false)) {
	throw new Error("The view did not borrow the selected player-info interface.");
}

const GlobalVariablesMemberFunction = PlayerInfoManager.GetGlobalVariables;
if (GlobalVariablesMemberFunction.Convention !== strCallingConvention) {
	throw new Error("The virtual function did not retain the selected calling convention.");
}

const unGlobalVariablesAddress = GlobalVariablesMemberFunction.Call();
const GlobalVariables = GetGlobalVariables();
if ((unGlobalVariablesAddress !== GlobalVariables.Address) || (PlayerInfoManager.Deallocate() !== false)) {
	throw new Error("TypeManager.VirtualFunction() did not call GetGlobalVars through the non-owning interface view.");
}
```

## Errors and lifecycle

- `LoadGameDataFile()` resolves ordinary relative paths under `ROOT`/`DATA_ROOT`.
  The file-writing examples reserve their paths and check for a pre-existing
  file before writing.
- File access and parsing can throw. Lookup methods can return `null` after
  a successful parse. In particular, check both the
  `CreateGameDataCallableOptions()` result and its `Address` before using it.
- A resolved module address stays valid only while its module is loaded.
  For a direct `bigint` identifier, the caller supplies the lifetime and
  range guarantees. Before invoking a callable, verify the loaded SDK,
  address, argument and return types, calling convention and object
  lifetime.
- Release owned `CustomType` allocations with `Deallocate()`. A borrowing
  view shares the lifetime of the storage it references. In particular,
  inline arrays belong to their containing allocation, while the
  external backing of a dynamic array has its own owner.
- Type registration lasts for the plugin context. Removing a local map
  entry may still leave the constructor visible through the context
  registry. Converters, function typedefs and global-address entries are
  per-manager. Remove owned entries with `UnregisterConverter()` or the
  corresponding map's `delete()`.

## JSON-compatible memory helpers

### `GetGameDataAddressText`

`GetGameDataAddressText(strFilePath, strAddressName)` resolves the selected
`Signatures[strAddressName]` entry through `GetGameDataAddress()`.
`strFilePath` is a GameData file path accepted by
`LoadGameDataFile()`, relative to `ROOT` or absolute. The result is an exact
decimal string suitable for JSON. A missing, non-object or array entry and
an unresolved identifier return `null`. File errors and invalid selector
objects can throw. [`LoadGameDataFile`](#loadgamedatafile)

```js
const { DoesFileExist, RemoveFile, WriteTextFile } = require("filesystem");
const { ROOT, GetBinarySymbol, GetGameDataAddressText } = require("memory/manager");

const strFilePath = `${ROOT}/sourcejs-docs/memory-manager-address-text.json`;
const unFactoryAddress = GetBinarySymbol("server", "CreateInterface");
if ((typeof unFactoryAddress !== "bigint") || (unFactoryAddress <= 0n)) {
	throw new Error("The loaded server binary does not export CreateInterface.");
}

if (DoesFileExist(strFilePath)) {
	throw new Error(`Refusing to overwrite ${strFilePath}.`);
}

const GameData = {
	Signatures: {
		ExampleFactory: { Module: "server", Identifier: "CreateInterface" },
	},
};
const vecErrors = [];

try {
	if (WriteTextFile(strFilePath, JSON.stringify(GameData)) !== true) {
		throw new Error(`Unable to write ${strFilePath}.`);
	}

	const strAddress = GetGameDataAddressText(strFilePath, "ExampleFactory");
	if ((strAddress !== String(unFactoryAddress)) || (GetGameDataAddressText(strFilePath, "Missing") !== null)) {
		throw new Error("Unexpected GameData address lookup result.");
	}

	if (JSON.parse(JSON.stringify(strAddress)) !== strAddress) {
		throw new Error("The address changed during JSON serialization.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (DoesFileExist(strFilePath) && (RemoveFile(strFilePath) !== true)) {
			throw new Error(`Unable to remove ${strFilePath}.`);
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}

	try {
		if (DoesFileExist(strFilePath)) {
			throw new Error(`Temporary GameData file remains after cleanup: ${strFilePath}.`);
		}
	} catch (VerificationError) {
		vecErrors.push(VerificationError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "GameData address example and cleanup failed.");
}
```

### `ReadMemoryJSON`

`ReadMemoryJSON(strAddress, strDataType, strAddressOffset = "0", unLength = 0)`
converts the decimal address and signed byte offset to `bigint` before
reading. For `"string"`, supply a safe-integer `unLength` between 1 and
4096 bytes. The result contains one code unit per byte up to the first
zero byte or the limit. Other types follow `Read()` and leave
`unLength` unused. The result converts `bigint` values to decimal
strings, including values nested in arrays or records. Keep the requested
range readable for the call. Invalid input or a failed read can throw.
[`Read`](memory-helpers.md#read)

```js
const { Allocate, Deallocate } = require("memory");
const { ADDRESS_SIZE, WriteAddress } = require("memory/helpers");
const { ReadMemoryJSON } = require("memory/manager");

const nSlotOffset = BigInt(ADDRESS_SIZE);
const vecErrors = [];
const unStorageAddress = Allocate(2 * ADDRESS_SIZE);
if ((typeof unStorageAddress !== "bigint") || (unStorageAddress <= 0n)) {
	throw new Error("Unable to allocate the address slots.");
}

try {
	if (WriteAddress(unStorageAddress, unStorageAddress, nSlotOffset) !== true) {
		throw new Error("Unable to initialize the address slot.");
	}

	const strStoredAddress = ReadMemoryJSON(String(unStorageAddress), "address", String(nSlotOffset));
	if (strStoredAddress !== String(unStorageAddress)) {
		throw new Error("The stored address did not survive the conversion.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Deallocate(unStorageAddress) !== true) {
			throw new Error("Unable to release the address slots.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Memory read example and cleanup failed.");
}
```

### `WriteMemoryJSON`

`WriteMemoryJSON(strAddress, strDataType, DataValue, strAddressOffset = "0")`
writes at the decimal address plus a signed decimal byte offset. For
`"string"`, `DataValue` must be a JavaScript string of at most 4095 UTF-16
code units. Each code unit goes to the byte writer and a zero byte follows
the last character. Use single-byte characters and reserve a byte for the
terminator. For `"address"` and `"stringaddress"`, supply `DataValue` as a
decimal string. Other types follow the native write contract.

The wrapper returns `true` if its calls complete without throwing. It
ignores individual write status values, so verify the result when it
matters. A thrown failure during string writing can leave earlier bytes
updated. [`Write`](memory-helpers.md#write)

```js
const { Allocate, Deallocate } = require("memory");
const { ReadMemoryJSON, WriteMemoryJSON } = require("memory/manager");

const strMessage = "SourceJS";
const unPrefixByteCount = 1;
const unByteCount = strMessage.length + 1;
const vecErrors = [];
const unStorageAddress = Allocate(unPrefixByteCount + unByteCount);
if ((typeof unStorageAddress !== "bigint") || (unStorageAddress <= 0n)) {
	throw new Error("Unable to allocate a string buffer.");
}

try {
	const strAddress = String(unStorageAddress);
	const strAddressOffset = String(unPrefixByteCount);
	if (WriteMemoryJSON(strAddress, "string", strMessage, strAddressOffset) !== true) {
		throw new Error("WriteMemoryJSON() did not report completion.");
	}

	const strRestoredMessage = ReadMemoryJSON(strAddress, "string", strAddressOffset, unByteCount);
	if (strRestoredMessage !== strMessage) {
		throw new Error("The string did not survive the write and read.");
	}

	const unShortReadLength = 3;
	const strPrefix = ReadMemoryJSON(strAddress, "string", strAddressOffset, unShortReadLength);
	if (strPrefix !== strMessage.slice(0, unShortReadLength)) {
		throw new Error("The bounded string read did not stop at the byte limit.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	try {
		if (Deallocate(unStorageAddress) !== true) {
			throw new Error("Unable to release the string buffer.");
		}
	} catch (CleanupError) {
		vecErrors.push(CleanupError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Memory write example and cleanup failed.");
}
```

### `CallMemoryJSON`

`CallMemoryJSON(strAddress, strCallingConvention, vecArgumentValues, vecArgumentTypes, strReturnType)`
calls the native function at the live decimal address `strAddress`. The two
arrays must have equal lengths. Each value follows the corresponding native
type in `vecArgumentTypes`. Supply decimal strings for `"address"` and
`"stringaddress"` values. Set `strCallingConvention` and `strReturnType`
from the target prototype. The result converts `bigint` values to decimal
strings and an `undefined` return to `null`. Invalid arguments and native
dispatch failures can throw. [`memory.Function`](memory.md#function)

```js
const { CallMemoryJSON, GetBinarySymbol } = require("memory/manager");

const unFactoryAddress = GetBinarySymbol("server", "CreateInterface");
if ((typeof unFactoryAddress !== "bigint") || (unFactoryAddress <= 0n)) {
	throw new Error("The loaded server binary does not export CreateInterface.");
}

const vecArgumentValues = ["SourceJS_Documentation_MissingInterface", "0"];
const vecArgumentTypes = ["string", "address"];
const strInterfaceAddress = CallMemoryJSON(String(unFactoryAddress), "cdecl", vecArgumentValues, vecArgumentTypes, "address");
if (strInterfaceAddress !== "0") {
	throw new Error("CreateInterface() returned an address for an unknown interface.");
}
```

### `CreateMemoryHookJSON`

`CreateMemoryHookJSON(strAddress, strHookType, strCallingConvention, vecArgumentTypes, strReturnType)`
registers a no-op callback at a live native function address supplied as a
decimal string. `strHookType` is `"pre"` or `"post"`. Supply the target
function's calling convention, at most 16 argument type names, and its actual
return type. Invalid hook kinds or argument lists raise `RangeError`; native
registration failures raise an error. Success returns a record with numeric
`id`, decimal strings `address` and `trampoline_address`, the chosen
`hook_type`, and `callback_mode: "mcp_noop"`. Use the example on the server
thread with exclusive ownership of the hook. `RemoveHook(id)` removes the
entire native record and its callbacks. [`RemoveHook`](memory-hooks.md#removehook)

```js
const { GetHookList, RemoveHook } = require("memory/hooks");
const { CreateMemoryHookJSON, GetBinarySymbol } = require("memory/manager");

const unFactoryAddress = GetBinarySymbol("server", "CreateInterface");
if ((typeof unFactoryAddress !== "bigint") || (unFactoryAddress <= 0n)) {
	throw new Error("The loaded server binary does not export CreateInterface.");
}

if (GetHookList().some((Record) => Record.Address === unFactoryAddress)) {
	throw new Error("The target already has a hook.");
}

const vecErrors = [];
const strAddress = String(unFactoryAddress);
const strHookType = "pre";
const Hook = CreateMemoryHookJSON(strAddress, strHookType, "cdecl", ["string", "address"], "address");
const unHookID = Hook.id;
const bValidHookID = Number.isSafeInteger(unHookID) && (unHookID > 0);

try {
	const bValidTrampolineAddress = (typeof Hook.trampoline_address === "string") && /^[1-9]\d*$/.test(Hook.trampoline_address);
	if (
		!bValidHookID
		|| !bValidTrampolineAddress
		|| (Hook.address !== strAddress)
		|| (Hook.hook_type !== strHookType)
		|| (Hook.callback_mode !== "mcp_noop")
	) {
		throw new Error("Unexpected native hook metadata.");
	}
} catch (OperationError) {
	vecErrors.push(OperationError);
} finally {
	if (bValidHookID) {
		try {
			if (RemoveHook(unHookID) !== true) {
				throw new Error("Unable to remove the example hook.");
			}
		} catch (CleanupError) {
			vecErrors.push(CleanupError);
		}

		try {
			if (GetHookList().some((Record) => Record.ID === unHookID)) {
				throw new Error("The example hook is still registered after cleanup.");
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
	throw new AggregateError(vecErrors, "Memory hook example and cleanup failed.");
}
```
