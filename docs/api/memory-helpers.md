# `require("memory/helpers")`

> Use the contents list to review this reference one section at a time. Verify the selected SDK ABI before accessing engine memory. The caller must supply valid addresses, types, lengths, virtual-table indexes, and calling conventions.

`memory/helpers` provides `bigint` address arithmetic, typed memory access, borrowed address views, declarative-data conversion, and native call helpers. It is shared by [`memory`](memory.md), [`memory/manager`](memory-manager.md), and typed packages. Use it when the operation requires managing a native layout or address directly.

## Contents

- [Contract](#contract)
- [Import](#import)
- [Exports](#exports)
- [Constants](#constants)
- [Classes](#classes)
- [API](#api)

## Contract

- Stored and returned addresses are nonnegative JavaScript `bigint` values within the native address width. `Address()` and the `BaseAddress` constructor normalize omitted, `undefined`, or `null` input to the null address `0n`. Operations that access memory require a valid effective address. The caller must ensure that the entire range is live and has the required access permissions.
- Address arithmetic and typed-access helpers borrow their target memory. If an owning `CustomType` supplies its `AllocatedAddresses` set, `ArrayView.Set()` can allocate and track storage for an empty slot in an array of addresses to native values. Pair direct allocations from [`memory.Allocate()`](memory.md#allocation-and-object-conversion) with `memory.Deallocate()` in a `finally` block.
- `ArrayView` and `BaseAddress` are live views. Their reads and writes reach the referenced memory immediately.
- `ArrayView` requires an explicit `unArrayLength` for iteration and `ToArray()`. With an unknown length, `At()` and `Set()` still accept nonnegative safe integer indexes. The caller is responsible for the upper bound.
- `MemberFunction` calls the supplied native address synchronously. Its ABI metadata must match the selected SDK exactly.
- Validation failures and native V8 errors propagate to the caller.

## Import

Use the native size for the selected type when allocating storage. In this example `BaseAddress` borrows the allocation, `Write()` stores one integer, and `Read()` retrieves it before the caller frees the memory.

```js
const { Allocate, Deallocate } = require("memory");
const { BaseAddress, Type } = require("memory/helpers");

const nExpectedIntegerValue = 123;
const unAllocatedMemoryAddress = Allocate(Type.GetDataTypeSize(Type.Int));
if ((typeof unAllocatedMemoryAddress !== "bigint") || (unAllocatedMemoryAddress <= 0n)) {
	throw new Error("memory/helpers import check could not allocate memory.");
}

const vecImportErrors = [];
try {
	const IntegerAddress = new BaseAddress(unAllocatedMemoryAddress);
	if (!IntegerAddress.Write(Type.Int, nExpectedIntegerValue) || (IntegerAddress.Read(Type.Int) !== nExpectedIntegerValue)) {
		throw new Error("memory/helpers import check failed.");
	}
} catch (ImportError) {
	vecImportErrors.push(ImportError);
} finally {
	try {
		if (!Deallocate(unAllocatedMemoryAddress)) {
			throw new Error("memory/helpers import allocation cleanup failed.");
		}
	} catch (CleanupError) {
		vecImportErrors.push(CleanupError);
	}
}

if (vecImportErrors.length === 1) {
	throw vecImportErrors[0];
}

if (vecImportErrors.length > 1) {
	throw new AggregateError(vecImportErrors, "memory/helpers import and allocation cleanup failed.");
}
```

## Exports

The module exposes 41 named CommonJS properties. Use the export names below when destructuring `require("memory/helpers")`.

| Export | Kind | Signature or value |
| --- | --- | --- |
| [`ArrayView`](#arrayview) | class | `new ArrayView(TypeManager, bIsAddressArray, strTypeName, unAddressValue, unArrayLength = null, setAllocatedAddresses = null, mapAddressValues = new Map())` |
| [`BaseAddress`](#baseaddress) | class | `new BaseAddress(unAddress = 0n)` |
| [`DataKey`](#datakey) | static class | Declarative layout keys and converters. |
| [`KeyError`](#keyerror) | error class | `new KeyError(strErrorMessage)` |
| [`MemberFunction`](#memberfunction) | class | `new MemberFunction(TypeManager, strReturnType, unFunctionAddress, ThisObject, vecArgumentTypes = [], strConvention = "thiscall")` |
| [`Type`](#type) | static class | Native type constants and normalization helpers. |
| [`CALLING_CONVENTIONS`](#calling_conventions) | frozen array | Native convention names compiled into SourceJS. |
| [`DATA_TYPES`](#data_types) | frozen array | Native ABI type names, including `void`. |
| [`NO_DEFAULT`](#no_default) | symbol | Marks a required declarative-data key. |
| [`ADDRESS_SIZE`](#address_size) | number | Native address width in bytes. |
| [`TYPE_SIZES`](#type_sizes) | frozen object | Storage size by non-void native type. |
| [`Add`](#add) | function | `Add(unAddressValue, nAddressOffset?)` |
| [`Compare`](#compare) | function | `Compare(unLeftAddress, unRightAddress, unByteCount)` |
| [`Copy`](#copy) | function | `Copy(unSourceAddress, unDestinationAddress, unByteCount)` |
| [`GetDataTypeSize`](#getdatatypesize) | function | `GetDataTypeSize(strDataType)` |
| [`Difference`](#difference) | function | `Difference(unLeftAddress, unRightAddress)` |
| [`IsNull`](#isnull) | function | `IsNull(unAddress)` |
| [`Move`](#move) | function | `Move(unSourceAddress, unDestinationAddress, unByteCount)` |
| [`NormalizeConvention`](#normalizeconvention) | function | `NormalizeConvention(strCallingConvention)` |
| [`NormalizeDataType`](#normalizedatatype) | function | `NormalizeDataType(strDataType)` |
| [`ParseData`](#parsedata) | function | `ParseData(TypeManager, Definitions, vecKeyDescriptors)` |
| [`Address`](#address) | function | `Address(unAddress = 0n)` |
| [`Read`](#read) | function | `Read(unAddress, strDataType = "address", nAddressOffset = 0n)` |
| [`ReadBool`](#readbool) | function | `ReadBool(unAddress, nAddressOffset = 0n)` |
| [`ReadDouble`](#readdouble) | function | `ReadDouble(unAddress, nAddressOffset = 0n)` |
| [`ReadFloat`](#readfloat) | function | `ReadFloat(unAddress, nAddressOffset = 0n)` |
| [`ReadInt`](#readint) | function | `ReadInt(unAddress, nAddressOffset = 0n)` |
| [`ReadAddress`](#readaddress) | function | `ReadAddress(unAddress, nAddressOffset = 0n)` |
| [`ReadUInt`](#readuint) | function | `ReadUInt(unAddress, nAddressOffset = 0n)` |
| [`SearchBytes`](#searchbytes) | function | `SearchBytes(unAddress, BytePattern, unByteCount)` |
| [`SetProtection`](#setprotection) | function | `SetProtection(unAddress, unByteCount, MemoryProtection)` |
| [`Subtract`](#subtract) | function | `Subtract(unAddressValue, nAddressOffset?)` |
| [`VirtualFunction`](#virtualfunction) | function | `VirtualFunction(unAddress, unVirtualFunctionIndex)` |
| [`VirtualTable`](#virtualtable) | function | `VirtualTable(unAddress)` |
| [`Write`](#write) | function | `Write(unAddress, strDataType, DataValue, nAddressOffset = 0n)` |
| [`WriteBool`](#writebool) | function | `WriteBool(unAddress, bBooleanValue, nAddressOffset = 0n)` |
| [`WriteDouble`](#writedouble) | function | `WriteDouble(unAddress, dblDoubleValue, nAddressOffset = 0n)` |
| [`WriteFloat`](#writefloat) | function | `WriteFloat(unAddress, flFloatValue, nAddressOffset = 0n)` |
| [`WriteInt`](#writeint) | function | `WriteInt(unAddress, nSignedIntegerValue, nAddressOffset = 0n)` |
| [`WriteAddress`](#writeaddress) | function | `WriteAddress(unAddress, unStoredAddress, nAddressOffset = 0n)` |
| [`WriteUInt`](#writeuint) | function | `WriteUInt(unAddress, unUnsignedIntegerValue, nAddressOffset = 0n)` |

## Constants

`DATA_TYPES` contains `void`, `bool`, `char`, `uchar`, `short`, `ushort`, `int`, `uint`, `long`, `ulong`, `longlong`, `ulonglong`, `float`, `double`, `address`, `string`, `stringaddress`, and `stringarray`. `TYPE_SIZES` intentionally has no `void` entry because `void` has no storage. `CALLING_CONVENTIONS` contains `cdecl`, `stdcall`, `thiscall`, and `fastcall`; a convention may still be invalid for the current platform or target function.

`Type` exposes these static constants: `Bool`, `Char`, `UChar`, `Short`, `UShort`, `Int`, `UInt`, `Long`, `ULong`, `LongLong`, `ULongLong`, `Float`, `Double`, `Address`, `StringAddress`, and `StringArray`.

`DataKey` exposes `Binary`, `ServerCheck`, `Size`, `Offset`, `TypeName`, `Length`, `Level`, `Accessor`, `AccessorOffset`, `Arguments`, `ReturnType`, `Convention`, `Identifier`, and `Documentation` for declarative manager records.

`DATA_TYPES`, `CALLING_CONVENTIONS`, and `TYPE_SIZES` are frozen snapshots. The named `Type` and `DataKey` properties are writable and configurable. Other packages rely on their canonical values.

## Classes

| Class | Live state and ownership | Public members |
| --- | --- | --- |
| [`ArrayView`](#arrayview) | Live view over contiguous values or address slots; the base address is borrowed, while separately allocated element addresses may be tracked in `AllocatedAddresses`. | `Address`, `Null`, `TypeManager`, `AddressArray`, `TypeName`, `Length`, `AllocatedAddresses`, `AddressValues`, `GetOffset()`, `At()`, `Set()`, `Add()`, `Subtract()`, `ToArray()`, `Keys()`, `Values()`, `Entries()`, `ForEach()`, `[Symbol.iterator]()`, and inherited address methods. |
| [`BaseAddress`](#baseaddress) | Borrowed `bigint` address view. | `Address`, `Null`, `HasAddress()`, `Add()`, `Subtract()`, `Read()`, `Write()`, `ReadAddress()`, `WriteAddress()`, `valueOf()`, `toString()`, and the static lifecycle helper `RebindAddress()`. |
| [`DataKey`](#datakey) | Static declarative-data utility. | Nine conversion methods plus the key constants listed above. |
| [`KeyError`](#keyerror) | Ordinary `Error` subclass for a required missing data key. | `name`, `message`, and standard `Error` members. |
| [`MemberFunction`](#memberfunction) | Non-owning synchronous callable over one native function address and context. | `TypeManager`, `ReturnType`, `FunctionAddress`, `ThisObject`, `ArgumentTypes`, `Convention`, and `Call()`. |
| [`Type`](#type) | Static native-type utility. | Type constants, `NormalizeDataType()`, `IsNativeDataType()`, and `GetDataTypeSize()`. |

## API

### `ArrayView`

`new ArrayView(TypeManager, bIsAddressArray, strTypeName, unAddressValue, unArrayLength = null, setAllocatedAddresses = null, mapAddressValues = new Map())` creates a live view over borrowed storage. Set `bIsAddressArray` to `false` for inline values or `true` for one native address per slot. The optional `setAllocatedAddresses` tracks native elements allocated on behalf of an owner. The `mapAddressValues` map keeps assigned custom objects reachable. Direct construction creates a fresh map by default. Manager-created address-array views share these collections with the owner.

The constructor stores metadata. Reading a custom element requires a `TypeManager` with `Convert()`. Inline custom elements also require `GetClass()` with a positive `TypeSize` for computing offsets. Pass `null` as `TypeManager` for native values. The `Length` getter is fixed at construction, with `null` for an unknown length. `AllocatedAddresses` exposes the owner's live set or `null`. `AddressValues` exposes the live retention map. Both getters are read-only. The caller must keep the entire referenced range valid while using the view.

`ArrayView.Add(nAddressOffset)` and `ArrayView.Subtract(nAddressOffset)` return a new `ArrayView` at the shifted byte address. The new view retains `TypeManager`, `AddressArray`, `TypeName`, `Length`, and the identities of `AllocatedAddresses` and `AddressValues`. The original view and native allocation are unaffected by the shift. Validate the entire shifted range before access because the declared length stays the same.

```js
const { Allocate, Deallocate } = require("memory");
const { ArrayView, Type } = require("memory/helpers");

const vecExpectedValues = [100, 200, 300];
const unArrayLength = vecExpectedValues.length;
const unStorageAddress = Allocate(Type.GetDataTypeSize(Type.Int) * unArrayLength);
if ((typeof unStorageAddress !== "bigint") || (unStorageAddress <= 0n)) {
	throw new Error("ArrayView allocation returned an invalid address.");
}

const vecArrayViewErrors = [];
try {
	const IntegerArrayView = new ArrayView(null, false, Type.Int, unStorageAddress, unArrayLength);
	if (IntegerArrayView.Set(0, vecExpectedValues[0]) !== IntegerArrayView) {
		throw new Error("ArrayView.Set() did not return its receiver.");
	}

	IntegerArrayView.Set(1, vecExpectedValues[1]);
	IntegerArrayView.Set(2, vecExpectedValues[2]);

	const vecCurrentValues = IntegerArrayView.ToArray();
	if (vecCurrentValues.length !== unArrayLength) {
		throw new Error("ArrayView.ToArray() returned an incorrect length.");
	}

	if (IntegerArrayView.At(1) !== vecExpectedValues[1]) {
		throw new Error("ArrayView did not expose the written live value.");
	}

	for (let unArrayIndex = 0; unArrayIndex < vecExpectedValues.length; unArrayIndex += 1) {
		if (vecCurrentValues[unArrayIndex] !== vecExpectedValues[unArrayIndex]) {
			throw new Error(`ArrayView value ${unArrayIndex} is incorrect.`);
		}
	}
} catch (ArrayViewError) {
	vecArrayViewErrors.push(ArrayViewError);
} finally {
	try {
		if (!Deallocate(unStorageAddress)) {
			throw new Error("ArrayView allocation cleanup failed.");
		}
	} catch (CleanupError) {
		vecArrayViewErrors.push(CleanupError);
	}
}

if (vecArrayViewErrors.length === 1) {
	throw vecArrayViewErrors[0];
}

if (vecArrayViewErrors.length > 1) {
	throw new AggregateError(vecArrayViewErrors, "ArrayView operation and allocation cleanup failed.");
}
```

### `BaseAddress`

`new BaseAddress(unAddress = 0n)` wraps a borrowed `bigint` address. Omitted or nullish input gives `0n`. The read-only `Address` getter returns the address, and `Null` reports whether it is zero. `Add()` and `Subtract()` construct a new view using the receiver's constructor. Subclasses with a different constructor signature must supply their own arithmetic methods. Reads and writes go directly to the referenced storage.

`BaseAddress.RebindAddress(AddressValue, unAddress)` is the lifecycle helper used internally after allocation changes. It takes an existing `BaseAddress` instance, validates and normalizes the address as construction does, and returns `undefined`. Invalid input throws before assignment. The helper only changes the view's stored address. Use the owning object's `Reallocate()` and `Deallocate()` methods when allocation state needs to change.

```js
const { Allocate, Deallocate } = require("memory");
const { BaseAddress, Type } = require("memory/helpers");

const nExpectedIntegerValue = 150;
const unStorageAddress = Allocate(Type.GetDataTypeSize(Type.Int));
if ((typeof unStorageAddress !== "bigint") || (unStorageAddress <= 0n)) {
	throw new Error("BaseAddress allocation returned an invalid address.");
}

const vecBaseAddressErrors = [];
try {
	const StorageAddress = new BaseAddress(unStorageAddress);
	if (!StorageAddress.HasAddress()) {
		throw new Error("BaseAddress allocation returned a null address.");
	}

	if (!StorageAddress.Write(Type.Int, nExpectedIntegerValue)) {
		throw new Error("BaseAddress write failed.");
	}

	if (
		(StorageAddress.Address !== unStorageAddress)
		|| !StorageAddress.HasAddress()
		|| (StorageAddress.Read(Type.Int) !== nExpectedIntegerValue)
		|| (StorageAddress.toString() !== `0x${unStorageAddress.toString(16)}`)
	) {
		throw new Error("BaseAddress live state is inconsistent.");
	}
} catch (BaseAddressError) {
	vecBaseAddressErrors.push(BaseAddressError);
} finally {
	try {
		if (!Deallocate(unStorageAddress)) {
			throw new Error("BaseAddress allocation cleanup failed.");
		}
	} catch (CleanupError) {
		vecBaseAddressErrors.push(CleanupError);
	}
}

if (vecBaseAddressErrors.length === 1) {
	throw vecBaseAddressErrors[0];
}

if (vecBaseAddressErrors.length > 1) {
	throw new AggregateError(vecBaseAddressErrors, "BaseAddress operation and allocation cleanup failed.");
}
```

### `CALLING_CONVENTIONS`

This frozen array lists the recognized calling-convention strings. Names are case-sensitive. Before a native call, confirm that the selected convention matches the target function and is supported on the current architecture.

```js
const { CALLING_CONVENTIONS, NormalizeConvention } = require("memory/helpers");

const strConvention = NormalizeConvention("cdecl");
if (!CALLING_CONVENTIONS.includes(strConvention)) {
	throw new Error(`The runtime does not expose ${strConvention}.`);
}

if (!Object.isFrozen(CALLING_CONVENTIONS) || (new Set(CALLING_CONVENTIONS).size !== CALLING_CONVENTIONS.length)) {
	throw new Error("CALLING_CONVENTIONS is not a frozen unique inventory.");
}
```

### `DataKey`

`DataKey` provides keys and converters for [`ParseData()`](#parsedata) and [`memory/manager`](memory-manager.md). Each key's string value matches its exact PascalCase name, such as `"Offset"` or `"ReturnType"`. Use compact lowercase strings for native type discriminators. This example parses a sample descriptor into constructor arguments in the order of the four supplied key descriptors.

```js
const { DataKey, ParseData } = require("memory/helpers");

const Definitions = {
	ExampleFunction: {
		Offset: "0x20",
		Arguments: ["address", "float"],
		ReturnType: "bool",
		Convention: "thiscall",
	},
};

const [[strFunctionName, vecConstructorArguments]] = ParseData(null, Definitions, [
	[DataKey.Offset, DataKey.AsInt64],
	[DataKey.Arguments, DataKey.AsArguments, []],
	[DataKey.ReturnType, DataKey.AsReturnType, "void"],
	[DataKey.Convention, DataKey.AsConvention, "thiscall"],
]);

if (strFunctionName !== "ExampleFunction") {
	throw new Error("ParseData() returned an unexpected descriptor row.");
}

if (
	(vecConstructorArguments[0] !== 0x20n)
	|| (vecConstructorArguments[1].join(",") !== "address,float")
	|| (vecConstructorArguments[2] !== "bool")
	|| (vecConstructorArguments[3] !== "thiscall")
) {
	throw new Error("DataKey conversion methods produced unexpected values.");
}
```

### `DATA_TYPES`

`DATA_TYPES` is a frozen array of native type names. It includes `"void"` for function returns. Use `TYPE_SIZES` when allocating storage because it contains only types with a positive byte size.

```js
const { DATA_TYPES, TYPE_SIZES } = require("memory/helpers");

if (!Object.isFrozen(DATA_TYPES) || !Object.isFrozen(TYPE_SIZES) || !DATA_TYPES.includes("void") || Object.hasOwn(TYPE_SIZES, "void")) {
	throw new Error("Native type inventories do not distinguish callable void from storage types.");
}

for (const strTypeName of DATA_TYPES) {
	if (strTypeName === "void") {
		continue;
	}

	const unTypeSize = TYPE_SIZES[strTypeName];
	if (!Number.isSafeInteger(unTypeSize) || (unTypeSize <= 0)) {
		throw new Error(`Invalid native storage size for ${strTypeName}.`);
	}
}
```

### `KeyError`

`new KeyError(strErrorMessage)` creates an `Error` with `name` set to `"KeyError"` and the supplied message. `ParseData()` uses this class for missing required descriptor keys. Callers can catch it to handle an incomplete layout separately from a native address error.

```js
const { KeyError } = require("memory/helpers");

function RequireLayout(MemoryLayouts, strLayoutName) {
	if (!Object.hasOwn(MemoryLayouts, strLayoutName)) {
		throw new KeyError(`Unknown memory layout: ${strLayoutName}`);
	}

	return MemoryLayouts[strLayoutName];
}

const strMissingLayoutName = "CBaseEntity";
let CaughtError = null;
try {
	RequireLayout({}, strMissingLayoutName);
} catch (CaughtLayoutError) {
	CaughtError = CaughtLayoutError;
}

if (!(CaughtError instanceof KeyError) || (CaughtError.name !== "KeyError") || !CaughtError.message.includes(strMissingLayoutName)) {
	throw new Error("Missing layout did not throw the expected KeyError.");
}
```

### `MemberFunction`

`MemberFunction` wraps a borrowed native function address. `TypeManager.VirtualFunction()` supplies one for an existing engine object. Direct construction takes a type manager, return type, function address, receiver, argument types, and calling convention. `Call(...vecArgumentValues)` requires exactly one value for each argument type. It returns the native result or converts a custom return address through `TypeManager.Convert()`.

The writable metadata properties are `TypeManager`, `ReturnType`, `FunctionAddress`, `ThisObject`, `ArgumentTypes`, and `Convention`. `ArgumentTypes` retains the supplied array, and `Call()` validates its current contents. Use a function address and receiver only while their native storage remains valid.

The example requires the `server` module's `CreateInterface` export and a connected `ServerGameDLL` interface. It compares the address returned by the export with the corresponding registry entry.

```js
const { Convention } = require("memory");
const { GetAllInterfaceNames, GetInterfaceRecord } = require("interfaces");
const { MemberFunction, Type } = require("memory/helpers");
const { GetBinarySymbol } = require("memory/manager");

const vecInterfaceNames = GetAllInterfaceNames();
const unCreateInterfaceAddress = GetBinarySymbol("server", "CreateInterface");
let strServerGameDLLInterfaceName = "";

for (const strInterfaceName of vecInterfaceNames) {
	if (strInterfaceName.startsWith("ServerGameDLL")) {
		strServerGameDLLInterfaceName = strInterfaceName;
		break;
	}
}

if (
	(strServerGameDLLInterfaceName === "")
	|| (typeof unCreateInterfaceAddress !== "bigint")
	|| (unCreateInterfaceAddress <= 0n)
) {
	throw new Error("The selected SDK did not expose CreateInterface or connect ServerGameDLL.");
}

const CreateInterfaceFunction = new MemberFunction(null, Type.Address, unCreateInterfaceAddress, null, [Type.StringAddress, Type.Address], Convention.Cdecl);
const unResolvedInterfaceAddress = CreateInterfaceFunction.Call(strServerGameDLLInterfaceName, 0n);

const InterfaceRecord = GetInterfaceRecord(strServerGameDLLInterfaceName);
if (
	(InterfaceRecord === null)
	|| !InterfaceRecord.Available
	|| (InterfaceRecord.Name !== strServerGameDLLInterfaceName)
	|| (typeof InterfaceRecord.Address !== "bigint")
	|| (InterfaceRecord.Address <= 0n)
) {
	throw new Error("GetInterfaceRecord() returned an invalid ServerGameDLL record.");
}

const unRegisteredInterfaceAddress = InterfaceRecord.Address;
if (
	(unResolvedInterfaceAddress !== unRegisteredInterfaceAddress)
	|| (CreateInterfaceFunction.FunctionAddress !== unCreateInterfaceAddress)
	|| (CreateInterfaceFunction.Convention !== Convention.Cdecl)
) {
	throw new Error(`CreateInterface returned an unexpected address for ${strServerGameDLLInterfaceName}.`);
}
```

### `NO_DEFAULT`

`NO_DEFAULT` is the exported symbol for a required declarative field. Supply it as the third descriptor entry or omit that entry. `ParseData()` validates descriptors immediately. A missing required key raises `KeyError` when the returned iterator processes the corresponding definition.

```js
const { DataKey, KeyError, NO_DEFAULT, ParseData } = require("memory/helpers");

const ParsedData = ParseData(null, { Health: {} }, [[DataKey.Offset, DataKey.AsInt64, NO_DEFAULT]]);
let CaughtError = null;
try {
	ParsedData.next();
} catch (CaughtParseError) {
	CaughtError = CaughtParseError;
}

if (!(CaughtError instanceof KeyError) || !CaughtError.message.includes(DataKey.Offset)) {
	throw new Error("Required declarative field did not throw KeyError.");
}
```

### `ADDRESS_SIZE`

`ADDRESS_SIZE` is the native address width in bytes. It is `4` on x86 and `8` on x86_64. This example uses it to size a two-entry address table and compute the byte offset of the second slot. The caller owns all three allocations.

```js
const { Allocate, Deallocate } = require("memory");
const { ADDRESS_SIZE, ReadAddress, WriteAddress } = require("memory/helpers");

const unAddressCount = 2;
const unPlaceholderByteCount = 1;
let unFirstAddress = 0n;
let unSecondAddress = 0n;
let unAddressTableAddress = 0n;

function IsInvalidMemoryAddress(unAddress) {
	return (typeof unAddress !== "bigint") || (unAddress <= 0n);
}

const vecAddressTableErrors = [];
try {
	unFirstAddress = Allocate(unPlaceholderByteCount);
	unSecondAddress = Allocate(unPlaceholderByteCount);
	unAddressTableAddress = Allocate(ADDRESS_SIZE * unAddressCount);
	if (![4, 8].includes(ADDRESS_SIZE) || [unFirstAddress, unSecondAddress, unAddressTableAddress].some(IsInvalidMemoryAddress)) {
		throw new Error("Address-table allocation failed.");
	}

	const unSecondSlotOffset = BigInt(ADDRESS_SIZE);
	if (!WriteAddress(unAddressTableAddress, unFirstAddress, 0n) || !WriteAddress(unAddressTableAddress, unSecondAddress, unSecondSlotOffset)) {
		throw new Error("Address-table write failed.");
	}

	if ((ReadAddress(unAddressTableAddress, 0n) !== unFirstAddress) || (ReadAddress(unAddressTableAddress, unSecondSlotOffset) !== unSecondAddress)) {
		throw new Error("Address-table readback failed.");
	}
} catch (AddressTableError) {
	vecAddressTableErrors.push(AddressTableError);
} finally {
	for (const unAddress of [unAddressTableAddress, unSecondAddress, unFirstAddress]) {
		if (IsInvalidMemoryAddress(unAddress)) {
			continue;
		}

		try {
			if (!Deallocate(unAddress)) {
				throw new Error("Address-table allocation cleanup failed.");
			}
		} catch (CleanupError) {
			vecAddressTableErrors.push(CleanupError);
		}
	}
}

if (vecAddressTableErrors.length === 1) {
	throw vecAddressTableErrors[0];
}

if (vecAddressTableErrors.length > 1) {
	throw new AggregateError(vecAddressTableErrors, "Address-table operation and allocation cleanup failed.");
}
```

### `Type`

`Type` groups static constants and operations for native storage types. `IsNativeDataType(strTypeName)` tests a string for exact membership. `NormalizeDataType(strTypeName)` validates the same spelling and returns it, or throws `TypeError` for an invalid type. `GetDataTypeSize(strTypeName)` returns the validated type's size in bytes.

```js
const { Type } = require("memory/helpers");

const strDataTypeName = Type.NormalizeDataType(Type.Int);
if (!Type.IsNativeDataType(strDataTypeName)) {
	throw new Error(`${strDataTypeName} is not a native storage type.`);
}

if ((strDataTypeName !== Type.Int) || (Type.GetDataTypeSize(strDataTypeName) !== 4) || Type.IsNativeDataType("void")) {
	throw new Error("Type normalization or storage metadata is inconsistent.");
}
```

### `TYPE_SIZES`

`TYPE_SIZES` is a frozen object mapping native storage type names to byte sizes for the running build. `TYPE_SIZES.address` equals `ADDRESS_SIZE`. Use this table when calculating storage sizes for packages that run on multiple platforms or architectures.

```js
const { ADDRESS_SIZE, TYPE_SIZES, Type } = require("memory/helpers");

if (
	!Object.isFrozen(TYPE_SIZES)
	|| (TYPE_SIZES[Type.Int] !== 4)
	|| (TYPE_SIZES[Type.Address] !== ADDRESS_SIZE)
	|| ![4, 8].includes(ADDRESS_SIZE)
) {
	throw new Error("TYPE_SIZES does not match the current architecture.");
}
```

### `Add`

`Add(unAddressValue, nAddressOffset?)` returns `unAddressValue + nAddressOffset` as a `bigint`. The optional byte offset must fit a signed 64-bit integer and defaults to `0n` when omitted or nullish. Negative offsets move toward lower addresses. A result outside the native address width throws. The result borrows the original storage. Keep any derived field address inside the allocation and free the allocation by its original address.

```js
const { Allocate, Deallocate } = require("memory");
const { Add, ReadInt, Type, WriteInt } = require("memory/helpers");

const unIntegerByteCount = Type.GetDataTypeSize(Type.Int);
const unIntegerCount = 2;
const unSecondIntegerOffset = BigInt(unIntegerByteCount);
const nFirstInteger = 17;
const nSecondInteger = 29;
let unIntegerValuesAddress = 0n;

const vecAddressArithmeticErrors = [];
try {
	unIntegerValuesAddress = Allocate(unIntegerByteCount * unIntegerCount);
	if ((typeof unIntegerValuesAddress !== "bigint") || (unIntegerValuesAddress <= 0n)) {
		throw new Error("Address-arithmetic allocation failed.");
	}

	const unSecondIntegerAddress = Add(unIntegerValuesAddress, unSecondIntegerOffset);
	if (
		(unSecondIntegerAddress !== (unIntegerValuesAddress + unSecondIntegerOffset))
		|| !WriteInt(unIntegerValuesAddress, nFirstInteger)
		|| !WriteInt(unSecondIntegerAddress, nSecondInteger)
	) {
		throw new Error("Address arithmetic or writes failed.");
	}

	if ((ReadInt(unIntegerValuesAddress) !== nFirstInteger) || (ReadInt(unSecondIntegerAddress) !== nSecondInteger)) {
		throw new Error("Address-arithmetic readback failed.");
	}
} catch (AddressArithmeticError) {
	vecAddressArithmeticErrors.push(AddressArithmeticError);
} finally {
	try {
		if ((typeof unIntegerValuesAddress === "bigint") && (unIntegerValuesAddress > 0n) && !Deallocate(unIntegerValuesAddress)) {
			throw new Error("Address-arithmetic allocation cleanup failed.");
		}
	} catch (CleanupError) {
		vecAddressArithmeticErrors.push(CleanupError);
	}
}

if (vecAddressArithmeticErrors.length === 1) {
	throw vecAddressArithmeticErrors[0];
}

if (vecAddressArithmeticErrors.length > 1) {
	throw new AggregateError(vecAddressArithmeticErrors, "Address-arithmetic operation and allocation cleanup failed.");
}
```

### `Compare`

`Compare(unLeftAddress, unRightAddress, unByteCount)` returns the signed `number` result of native `memcmp`. Zero means the ranges match. The sign of a nonzero result reflects the order of the first differing unsigned bytes. `unByteCount` accepts a positive safe-integer `number` or a positive `bigint` within the native size limit. Both starting addresses must be nonzero `bigint` values. Arithmetic overflow is rejected before access. The caller must ensure both complete ranges are live and readable.

```js
const { Allocate, Deallocate } = require("memory");
const { Compare, Type, WriteInt } = require("memory/helpers");

const unIntegerByteCount = Type.GetDataTypeSize(Type.Int);
const nInitialValue = 42;
let unLeftMemoryAddress = 0n;
let unRightMemoryAddress = 0n;

function IsInvalidMemoryAddress(unAddress) {
	return (typeof unAddress !== "bigint") || (unAddress <= 0n);
}

const vecComparisonErrors = [];
try {
	unLeftMemoryAddress = Allocate(unIntegerByteCount);
	unRightMemoryAddress = Allocate(unIntegerByteCount);
	if ([unLeftMemoryAddress, unRightMemoryAddress].some(IsInvalidMemoryAddress)) {
		throw new Error("Byte-comparison allocation failed.");
	}

	if (!WriteInt(unLeftMemoryAddress, nInitialValue) || !WriteInt(unRightMemoryAddress, nInitialValue)) {
		throw new Error("Byte-comparison initial writes failed.");
	}

	const nEqualComparisonResult = Compare(unLeftMemoryAddress, unRightMemoryAddress, unIntegerByteCount);

	if (!WriteInt(unRightMemoryAddress, 7)) {
		throw new Error("Byte-comparison changed write failed.");
	}

	const nChangedComparisonResult = Compare(unLeftMemoryAddress, unRightMemoryAddress, unIntegerByteCount);
	if ((nEqualComparisonResult !== 0) || (nChangedComparisonResult === 0)) {
		throw new Error("Compare() did not distinguish equal and changed byte ranges.");
	}
} catch (ComparisonError) {
	vecComparisonErrors.push(ComparisonError);
} finally {
	for (const unAddress of [unRightMemoryAddress, unLeftMemoryAddress]) {
		if (IsInvalidMemoryAddress(unAddress)) {
			continue;
		}

		try {
			if (!Deallocate(unAddress)) {
				throw new Error("Byte-comparison allocation cleanup failed.");
			}
		} catch (CleanupError) {
			vecComparisonErrors.push(CleanupError);
		}
	}
}

if (vecComparisonErrors.length === 1) {
	throw vecComparisonErrors[0];
}

if (vecComparisonErrors.length > 1) {
	throw new AggregateError(vecComparisonErrors, "Byte-comparison operation and allocation cleanup failed.");
}
```

### `Copy`

`Copy(unSourceAddress, unDestinationAddress, unByteCount)` copies bytes with native `memcpy` and returns `true` on success. Both addresses must be nonzero `bigint` values. The size must be a positive safe-integer `number` or a positive `bigint` within the native size limit. Overflowing and overlapping ranges, including two identical ranges, throw before the copy. The caller must keep the entire source readable and the destination writable through the call. Use [`Move()`](#move) for overlapping ranges.

```js
const { Allocate, Deallocate } = require("memory");
const { Copy, ReadInt, Type, WriteInt } = require("memory/helpers");

const unIntegerByteCount = Type.GetDataTypeSize(Type.Int);
const nSourceValue = 9001;
let unSourceMemoryAddress = 0n;
let unDestinationMemoryAddress = 0n;

function IsInvalidMemoryAddress(unAddress) {
	return (typeof unAddress !== "bigint") || (unAddress <= 0n);
}

const vecCopyErrors = [];
try {
	unSourceMemoryAddress = Allocate(unIntegerByteCount);
	unDestinationMemoryAddress = Allocate(unIntegerByteCount);
	if ([unSourceMemoryAddress, unDestinationMemoryAddress].some(IsInvalidMemoryAddress)) {
		throw new Error("Byte-copy allocation failed.");
	}

	if (
		!WriteInt(unSourceMemoryAddress, nSourceValue)
		|| !Copy(unSourceMemoryAddress, unDestinationMemoryAddress, unIntegerByteCount)
		|| (ReadInt(unDestinationMemoryAddress) !== nSourceValue)
	) {
		throw new Error("Copy() did not reproduce the source bytes.");
	}
} catch (CopyError) {
	vecCopyErrors.push(CopyError);
} finally {
	for (const unAddress of [unDestinationMemoryAddress, unSourceMemoryAddress]) {
		if (IsInvalidMemoryAddress(unAddress)) {
			continue;
		}

		try {
			if (!Deallocate(unAddress)) {
				throw new Error("Byte-copy allocation cleanup failed.");
			}
		} catch (CleanupError) {
			vecCopyErrors.push(CleanupError);
		}
	}
}

if (vecCopyErrors.length === 1) {
	throw vecCopyErrors[0];
}

if (vecCopyErrors.length > 1) {
	throw new AggregateError(vecCopyErrors, "Byte-copy operation and allocation cleanup failed.");
}
```

### `GetDataTypeSize`

`GetDataTypeSize(strDataType)` returns the positive byte size of a canonical native storage type for the running build. It raises `TypeError` for a non-string value or a name absent from `TYPE_SIZES`, including `"void"` and custom class names.

```js
const { GetDataTypeSize, Type } = require("memory/helpers");

if ((GetDataTypeSize(Type.Int) !== 4) || (GetDataTypeSize(Type.Double) !== 8) || ![4, 8].includes(GetDataTypeSize(Type.Address))) {
	throw new Error("GetDataTypeSize() returned an unsupported native layout.");
}
```

### `Difference`

`Difference(unLeftAddress, unRightAddress)` returns `unLeftAddress - unRightAddress` in bytes as a signed `bigint`. Both addresses must fit the native address width, and the difference must fit a signed 64-bit integer. Use addresses within the same allocation or native object when deriving a relative field offset.

```js
const { Allocate, Deallocate } = require("memory");
const { Add, Difference } = require("memory/helpers");

const unStorageByteCount = 16;
const nFieldAddressOffset = 0x0Cn;
let unStorageAddress = 0n;

const vecAddressDifferenceErrors = [];
try {
	unStorageAddress = Allocate(unStorageByteCount);
	if ((typeof unStorageAddress !== "bigint") || (unStorageAddress <= 0n)) {
		throw new Error("Address-difference allocation failed.");
	}

	const unFieldMemoryAddress = Add(unStorageAddress, nFieldAddressOffset);
	if (
		(Difference(unFieldMemoryAddress, unStorageAddress) !== nFieldAddressOffset)
		|| (Difference(unStorageAddress, unFieldMemoryAddress) !== -nFieldAddressOffset)
	) {
		throw new Error("Difference() returned the wrong byte offset.");
	}
} catch (AddressDifferenceError) {
	vecAddressDifferenceErrors.push(AddressDifferenceError);
} finally {
	try {
		if ((typeof unStorageAddress === "bigint") && (unStorageAddress > 0n) && !Deallocate(unStorageAddress)) {
			throw new Error("Address-difference allocation cleanup failed.");
		}
	} catch (CleanupError) {
		vecAddressDifferenceErrors.push(CleanupError);
	}
}

if (vecAddressDifferenceErrors.length === 1) {
	throw vecAddressDifferenceErrors[0];
}

if (vecAddressDifferenceErrors.length > 1) {
	throw new AggregateError(vecAddressDifferenceErrors, "Address-difference operation and allocation cleanup failed.");
}
```

### `IsNull`

`IsNull(unAddress)` takes a nonnegative `bigint` within the native address width and returns `true` for `0n` or `false` for any other accepted value. It checks the numeric address alone. For an optional value that may be `null` or `undefined`, normalize it with [`Address()`](#address) first.

```js
const { Allocate, Deallocate } = require("memory");
const { IsNull } = require("memory/helpers");

let unStorageAddress = 0n;

const vecNullCheckErrors = [];
try {
	unStorageAddress = Allocate(1);
	if ((typeof unStorageAddress !== "bigint") || (unStorageAddress <= 0n)) {
		throw new Error("Null-check allocation failed.");
	}

	if (!IsNull(0n) || IsNull(unStorageAddress)) {
		throw new Error("IsNull() classified a bigint address incorrectly.");
	}
} catch (NullCheckError) {
	vecNullCheckErrors.push(NullCheckError);
} finally {
	try {
		if ((typeof unStorageAddress === "bigint") && (unStorageAddress > 0n) && !Deallocate(unStorageAddress)) {
			throw new Error("Null-check allocation cleanup failed.");
		}
	} catch (CleanupError) {
		vecNullCheckErrors.push(CleanupError);
	}
}

if (vecNullCheckErrors.length === 1) {
	throw vecNullCheckErrors[0];
}

if (vecNullCheckErrors.length > 1) {
	throw new AggregateError(vecNullCheckErrors, "Null-check operation and allocation cleanup failed.");
}
```

### `Move`

`Move(unSourceAddress, unDestinationAddress, unByteCount)` copies bytes with native `memmove` and returns `true` on success. The source and destination may overlap. Both addresses must be nonzero `bigint` values. The size must be a positive safe-integer `number` or a positive `bigint` within the native size limit. Overflowing ranges throw before the copy. The caller must keep the entire source readable and the destination writable through the call.

This example shifts the first two integers one slot to the right in a single allocation. The final values are `[1, 1, 2]`.

```js
const { Allocate, Deallocate } = require("memory");
const { Add, Move, ReadInt, Type, WriteInt } = require("memory/helpers");

const unIntegerByteCount = Type.GetDataTypeSize(Type.Int);
const unIntegerCount = 3;
const unMovedIntegerByteCount = unIntegerByteCount * (unIntegerCount - 1);
const unSecondIntegerOffset = BigInt(unIntegerByteCount);
const unLastIntegerOffset = BigInt(unMovedIntegerByteCount);
let unIntegerValuesAddress = 0n;

const vecMoveErrors = [];
try {
	unIntegerValuesAddress = Allocate(unIntegerByteCount * unIntegerCount);
	if ((typeof unIntegerValuesAddress !== "bigint") || (unIntegerValuesAddress <= 0n)) {
		throw new Error("Overlap-move allocation failed.");
	}

	if (
		!WriteInt(unIntegerValuesAddress, 1, 0n)
		|| !WriteInt(unIntegerValuesAddress, 2, unSecondIntegerOffset)
		|| !WriteInt(unIntegerValuesAddress, 3, unLastIntegerOffset)
	) {
		throw new Error("Overlap-move initial writes failed.");
	}

	if (!Move(unIntegerValuesAddress, Add(unIntegerValuesAddress, unSecondIntegerOffset), unMovedIntegerByteCount)) {
		throw new Error("Move() returned failure.");
	}

	const vecMovedValues = [
		ReadInt(unIntegerValuesAddress, 0n),
		ReadInt(unIntegerValuesAddress, unSecondIntegerOffset),
		ReadInt(unIntegerValuesAddress, unLastIntegerOffset),
	];
	const vecExpectedValues = [1, 1, 2];
	for (let unArrayIndex = 0; unArrayIndex < vecExpectedValues.length; unArrayIndex += 1) {
		if (vecMovedValues[unArrayIndex] !== vecExpectedValues[unArrayIndex]) {
			throw new Error(`Move() produced incorrect value ${unArrayIndex}.`);
		}
	}
} catch (MoveError) {
	vecMoveErrors.push(MoveError);
} finally {
	try {
		if ((typeof unIntegerValuesAddress === "bigint") && (unIntegerValuesAddress > 0n) && !Deallocate(unIntegerValuesAddress)) {
			throw new Error("Overlap-move allocation cleanup failed.");
		}
	} catch (CleanupError) {
		vecMoveErrors.push(CleanupError);
	}
}

if (vecMoveErrors.length === 1) {
	throw vecMoveErrors[0];
}

if (vecMoveErrors.length > 1) {
	throw new AggregateError(vecMoveErrors, "Overlap-move operation and allocation cleanup failed.");
}
```

### `NormalizeConvention`

`NormalizeConvention(strCallingConvention)` returns the original string if it exactly matches an entry in `CALLING_CONVENTIONS`. It raises `TypeError` for other values. Verify that the convention fits both the current architecture and the target's ABI before calling or hooking the target.

```js
const { Convention } = require("memory");
const { NormalizeConvention } = require("memory/helpers");

const strConvention = NormalizeConvention(Convention.Cdecl);
if (strConvention !== Convention.Cdecl) {
	throw new Error("NormalizeConvention() changed a canonical convention.");
}
```

### `NormalizeDataType`

`NormalizeDataType(strDataType)` validates an exact key in `TYPE_SIZES` and returns the original string. It raises `TypeError` for other values, including `"void"` and custom type names. Use it to validate native storage metadata before passing it to `Read()`, `Write()`, or a manager descriptor.

```js
const { DataType } = require("memory");
const { NormalizeDataType } = require("memory/helpers");

const strDataTypeName = NormalizeDataType(DataType.Int);
if (strDataTypeName !== DataType.Int) {
	throw new Error("NormalizeDataType() changed a canonical data type.");
}
```

### `ParseData`

`ParseData(TypeManager, Definitions, vecKeyDescriptors)` returns an iterator yielding `[strDefinitionName, vecConstructorArguments]` for each own enumerable definition. It validates `Definitions` and takes a shallow snapshot of the key descriptors immediately. Definition records remain live and are read as the iterator advances.

Each descriptor is `[strPropertyName, ValueConverter, DefaultValue?]`. The argument order follows the descriptor order. For each value, the iterator looks for an own platform-specific property such as `OffsetWindows` or `OffsetLinux`, then the own common property `Offset`, then the default. Omitting the default or using `NO_DEFAULT` makes a missing key raise `KeyError`. The iterator calls `ValueConverter(TypeManager, Value)` unless `Object.is(Value, DefaultValue)` is true, in which case it uses the value directly.

```js
const { DataKey, ParseData } = require("memory/helpers");

const Definitions = {
	ExampleFunction: {
		Binary: "server",
		Identifier: "10 20 30",
		Offset: "0x20",
		ServerCheck: "true",
	},
};

const [[strFunctionName, vecConstructorArguments]] = ParseData(null, Definitions, [
	[DataKey.Binary, DataKey.AsString],
	[DataKey.Identifier, DataKey.AsIdentifier],
	[DataKey.Offset, DataKey.AsInt64, 0n],
	[DataKey.ServerCheck, DataKey.AsBoolean, false],
]);

const vecExpectedArguments = ["server", "\\x10\\x20\\x30", 0x20n, true];

if (strFunctionName !== "ExampleFunction") {
	throw new Error("ParseData() produced an unexpected descriptor row.");
}

function IsExpectedArgument(ArgumentValue, unArgumentIndex) {
	return ArgumentValue === vecExpectedArguments[unArgumentIndex];
}

if ((vecConstructorArguments.length !== vecExpectedArguments.length) || !vecConstructorArguments.every(IsExpectedArgument)) {
	throw new Error("ParseData() produced unexpected constructor arguments.");
}
```

### `Address`

`Address(unAddress = 0n)` returns the original nonnegative `bigint` if it fits the native address width. An omitted, `undefined`, or `null` input returns `0n`. Invalid input throws. The function checks only the numeric address and leaves the referenced memory untouched.

```js
const { Allocate, Deallocate } = require("memory");
const { Address } = require("memory/helpers");

let unStorageAddress = 0n;
const vecAddressErrors = [];

try {
	unStorageAddress = Allocate(1);
	if ((typeof unStorageAddress !== "bigint") || (unStorageAddress <= 0n)) {
		throw new Error("Address-normalization allocation failed.");
	}

	if ((Address() !== 0n) || (Address(null) !== 0n) || (Address(unStorageAddress) !== unStorageAddress)) {
		throw new Error("Address() changed a valid bigint address.");
	}
} catch (OperationError) {
	vecAddressErrors.push(OperationError);
} finally {
	try {
		if ((typeof unStorageAddress === "bigint") && (unStorageAddress > 0n) && !Deallocate(unStorageAddress)) {
			throw new Error("Address-normalization allocation cleanup failed.");
		}
	} catch (CleanupError) {
		vecAddressErrors.push(CleanupError);
	}
}

if (vecAddressErrors.length === 1) {
	throw vecAddressErrors[0];
}

if (vecAddressErrors.length > 1) {
	throw new AggregateError(vecAddressErrors, "Memory helper example and allocation cleanup failed.");
}
```

### `Read`

`Read(unAddress, strDataType = "address", nAddressOffset = 0n)` reads one value at `unAddress + nAddressOffset`. The base and effective addresses must be nonzero `bigint` values within the native address width. The byte offset is a signed 64-bit `bigint`. For `Read()` and the typed read helpers, an omitted or nullish offset defaults to `0n`. An omitted or nullish type defaults to `"address"`. Pass an exact primitive string to select a type.

| Type | JavaScript result |
| --- | --- |
| `bool` | `boolean` |
| `char`, `uchar`, `short`, `ushort`, `int`, `uint`, `float`, `double` | `number` |
| `long`, `ulong` | `number` for 32-bit storage or `bigint` for 64-bit storage |
| `longlong`, `ulonglong`, `address` | `bigint` |
| `string` | String decoded from UTF-8 bytes at the effective address |
| `stringaddress` | String decoded from UTF-8 bytes at the address stored in the slot, or `null` if the slot contains `0n` |

Fixed-size reads check the complete range for arithmetic overflow and copy bytes into aligned local storage. This supports packed slots when they contain a valid representation of the selected type. The caller must ensure the complete range remains mapped and readable. For string reads this includes the terminating null byte, and for `"stringaddress"` it also includes the address slot. Native validation and result-construction failures surface as JavaScript errors. An invalid mapping can fault the process.

```js
const { Allocate, Deallocate } = require("memory");
const { Read, Type, Write } = require("memory/helpers");

const nExpectedValue = -256;
let unStorageAddress = 0n;
const vecReadErrors = [];

try {
	unStorageAddress = Allocate(Type.GetDataTypeSize(Type.Int));
	if ((typeof unStorageAddress !== "bigint") || (unStorageAddress <= 0n)) {
		throw new Error("Generic-read allocation failed.");
	}

	if (!Write(unStorageAddress, Type.Int, nExpectedValue) || (Read(unStorageAddress, Type.Int) !== nExpectedValue)) {
		throw new Error("Generic memory read/write did not round-trip an integer.");
	}
} catch (OperationError) {
	vecReadErrors.push(OperationError);
} finally {
	try {
		if ((typeof unStorageAddress === "bigint") && (unStorageAddress > 0n) && !Deallocate(unStorageAddress)) {
			throw new Error("Generic-read allocation cleanup failed.");
		}
	} catch (CleanupError) {
		vecReadErrors.push(CleanupError);
	}
}

if (vecReadErrors.length === 1) {
	throw vecReadErrors[0];
}

if (vecReadErrors.length > 1) {
	throw new AggregateError(vecReadErrors, "Memory helper example and allocation cleanup failed.");
}
```

### `ReadBool`

`ReadBool(unAddress, nAddressOffset = 0n)` reads a native `bool` at the effective byte address and returns a JavaScript `boolean`. The slot must contain a valid native `bool` representation. The address and offset follow the [rules for `Read()`](#read).

```js
const { Allocate, Deallocate } = require("memory");
const { ReadBool, Type, WriteBool } = require("memory/helpers");

let unStorageAddress = 0n;
const vecReadBoolErrors = [];

try {
	unStorageAddress = Allocate(Type.GetDataTypeSize(Type.Bool));
	if ((typeof unStorageAddress !== "bigint") || (unStorageAddress <= 0n)) {
		throw new Error("Boolean allocation failed.");
	}

	for (const bExpectedValue of [true, false]) {
		if (!WriteBool(unStorageAddress, bExpectedValue) || (ReadBool(unStorageAddress) !== bExpectedValue)) {
			throw new Error("ReadBool() did not return the written boolean.");
		}
	}
} catch (OperationError) {
	vecReadBoolErrors.push(OperationError);
} finally {
	try {
		if ((typeof unStorageAddress === "bigint") && (unStorageAddress > 0n) && !Deallocate(unStorageAddress)) {
			throw new Error("Boolean allocation cleanup failed.");
		}
	} catch (CleanupError) {
		vecReadBoolErrors.push(CleanupError);
	}
}

if (vecReadBoolErrors.length === 1) {
	throw vecReadBoolErrors[0];
}

if (vecReadBoolErrors.length > 1) {
	throw new AggregateError(vecReadBoolErrors, "Memory helper example and allocation cleanup failed.");
}
```

### `ReadDouble`

`ReadDouble(unAddress, nAddressOffset = 0n)` reads a native 64-bit `double` and returns a JavaScript `number`. The offset is measured in bytes from `unAddress`. The [range and offset rules for `Read()`](#read) apply to the eight-byte slot.

```js
const { Allocate, Deallocate } = require("memory");
const { ReadDouble, Type, WriteDouble } = require("memory/helpers");

let unStorageAddress = 0n;
const vecReadDoubleErrors = [];

try {
	unStorageAddress = Allocate(Type.GetDataTypeSize(Type.Double));
	if ((typeof unStorageAddress !== "bigint") || (unStorageAddress <= 0n)) {
		throw new Error("Double allocation failed.");
	}

	if (!WriteDouble(unStorageAddress, Math.PI) || (ReadDouble(unStorageAddress) !== Math.PI)) {
		throw new Error("ReadDouble() did not return the written value.");
	}
} catch (OperationError) {
	vecReadDoubleErrors.push(OperationError);
} finally {
	try {
		if ((typeof unStorageAddress === "bigint") && (unStorageAddress > 0n) && !Deallocate(unStorageAddress)) {
			throw new Error("Double allocation cleanup failed.");
		}
	} catch (CleanupError) {
		vecReadDoubleErrors.push(CleanupError);
	}
}

if (vecReadDoubleErrors.length === 1) {
	throw vecReadDoubleErrors[0];
}

if (vecReadDoubleErrors.length > 1) {
	throw new AggregateError(vecReadDoubleErrors, "Memory helper example and allocation cleanup failed.");
}
```

### `ReadFloat`

`ReadFloat(unAddress, nAddressOffset = 0n)` reads a native 32-bit `float` and returns a JavaScript `number` representing the stored value. The [range and offset rules for `Read()`](#read) apply to the four-byte slot. Use `Math.fround()` to compute the float32 value expected after writing a JavaScript number.

```js
const { Allocate, Deallocate } = require("memory");
const { ReadFloat, Type, WriteFloat } = require("memory/helpers");

const flExpectedFloatValue = 9.81;
let unStorageAddress = 0n;
const vecReadFloatErrors = [];

try {
	unStorageAddress = Allocate(Type.GetDataTypeSize(Type.Float));
	if ((typeof unStorageAddress !== "bigint") || (unStorageAddress <= 0n)) {
		throw new Error("Float allocation failed.");
	}

	if (!WriteFloat(unStorageAddress, flExpectedFloatValue) || (ReadFloat(unStorageAddress) !== Math.fround(flExpectedFloatValue))) {
		throw new Error("ReadFloat() did not return the written float32 value.");
	}
} catch (OperationError) {
	vecReadFloatErrors.push(OperationError);
} finally {
	try {
		if ((typeof unStorageAddress === "bigint") && (unStorageAddress > 0n) && !Deallocate(unStorageAddress)) {
			throw new Error("Float allocation cleanup failed.");
		}
	} catch (CleanupError) {
		vecReadFloatErrors.push(CleanupError);
	}
}

if (vecReadFloatErrors.length === 1) {
	throw vecReadFloatErrors[0];
}

if (vecReadFloatErrors.length > 1) {
	throw new AggregateError(vecReadFloatErrors, "Memory helper example and allocation cleanup failed.");
}
```

### `ReadInt`

`ReadInt(unAddress, nAddressOffset = 0n)` reads a signed 32-bit `int` and returns a JavaScript `number`. The [range and offset rules for `Read()`](#read) apply to the four-byte slot. The example uses the size of one integer as the byte offset to read the second slot in an allocation.

```js
const { Allocate, Deallocate } = require("memory");
const { ReadInt, Type, WriteInt } = require("memory/helpers");

const unIntegerByteCount = Type.GetDataTypeSize(Type.Int);
const unIntegerCount = 2;
const unSecondIntegerOffset = BigInt(unIntegerByteCount);
const nExpectedValue = -64;
let unPairAddress = 0n;
const vecReadIntErrors = [];

try {
	unPairAddress = Allocate(unIntegerByteCount * unIntegerCount);
	if ((typeof unPairAddress !== "bigint") || (unPairAddress <= 0n)) {
		throw new Error("Integer-pair allocation failed.");
	}

	if (!WriteInt(unPairAddress, nExpectedValue, unSecondIntegerOffset) || (ReadInt(unPairAddress, unSecondIntegerOffset) !== nExpectedValue)) {
		throw new Error("ReadInt() did not return the offset value.");
	}
} catch (OperationError) {
	vecReadIntErrors.push(OperationError);
} finally {
	try {
		if ((typeof unPairAddress === "bigint") && (unPairAddress > 0n) && !Deallocate(unPairAddress)) {
			throw new Error("Integer-pair allocation cleanup failed.");
		}
	} catch (CleanupError) {
		vecReadIntErrors.push(CleanupError);
	}
}

if (vecReadIntErrors.length === 1) {
	throw vecReadIntErrors[0];
}

if (vecReadIntErrors.length > 1) {
	throw new AggregateError(vecReadIntErrors, "Memory helper example and allocation cleanup failed.");
}
```

### `ReadAddress`

`ReadAddress(unAddress, nAddressOffset = 0n)` reads one `ADDRESS_SIZE`-byte slot and returns the stored address as a `bigint`, including `0n` for a null slot. The [range and offset rules for `Read()`](#read) apply. The caller must keep the entire slot readable and provide a valid native address representation. The operation reads the slot alone. Ownership and lifetime of the referenced storage remain with its owner.

```js
const { Allocate, Deallocate } = require("memory");
const { ADDRESS_SIZE, ReadAddress, WriteAddress } = require("memory/helpers");

let unTargetAddress = 0n;
let unSlotAddress = 0n;
const vecReadAddressErrors = [];

function IsInvalidMemoryAddress(unAddress) {
	return (typeof unAddress !== "bigint") || (unAddress <= 0n);
}

try {
	unTargetAddress = Allocate(1);
	unSlotAddress = Allocate(ADDRESS_SIZE);
	if ([unTargetAddress, unSlotAddress].some(IsInvalidMemoryAddress)) {
		throw new Error("Address-slot allocation failed.");
	}

	if (!WriteAddress(unSlotAddress, unTargetAddress) || (ReadAddress(unSlotAddress) !== unTargetAddress)) {
		throw new Error("ReadAddress() did not return the written bigint address.");
	}
} catch (OperationError) {
	vecReadAddressErrors.push(OperationError);
} finally {
	for (const unAddress of [unSlotAddress, unTargetAddress]) {
		if (IsInvalidMemoryAddress(unAddress)) {
			continue;
		}

		try {
			if (!Deallocate(unAddress)) {
				throw new Error("Address-slot allocation cleanup failed.");
			}
		} catch (CleanupError) {
			vecReadAddressErrors.push(CleanupError);
		}
	}
}

if (vecReadAddressErrors.length === 1) {
	throw vecReadAddressErrors[0];
}

if (vecReadAddressErrors.length > 1) {
	throw new AggregateError(vecReadAddressErrors, "Memory helper example and allocation cleanup failed.");
}
```

### `ReadUInt`

`ReadUInt(unAddress, nAddressOffset = 0n)` reads an unsigned 32-bit `int` and returns a JavaScript `number` between `0` and `0xFFFFFFFF`. The [range and offset rules for `Read()`](#read) apply to the four-byte slot. The example uses a value above the signed 32-bit maximum to verify that the high bit is preserved.

```js
const { Allocate, Deallocate } = require("memory");
const { ReadUInt, Type, WriteUInt } = require("memory/helpers");

const unExpectedValue = 0xFEEDBEEF;
let unStorageAddress = 0n;
const vecReadUIntErrors = [];

try {
	unStorageAddress = Allocate(Type.GetDataTypeSize(Type.UInt));
	if ((typeof unStorageAddress !== "bigint") || (unStorageAddress <= 0n)) {
		throw new Error("Unsigned-integer allocation failed.");
	}

	if (!WriteUInt(unStorageAddress, unExpectedValue) || (ReadUInt(unStorageAddress) !== unExpectedValue)) {
		throw new Error("ReadUInt() did not return the written value.");
	}
} catch (OperationError) {
	vecReadUIntErrors.push(OperationError);
} finally {
	try {
		if ((typeof unStorageAddress === "bigint") && (unStorageAddress > 0n) && !Deallocate(unStorageAddress)) {
			throw new Error("Unsigned-integer allocation cleanup failed.");
		}
	} catch (CleanupError) {
		vecReadUIntErrors.push(CleanupError);
	}
}

if (vecReadUIntErrors.length === 1) {
	throw vecReadUIntErrors[0];
}

if (vecReadUIntErrors.length > 1) {
	throw new AggregateError(vecReadUIntErrors, "Memory helper example and allocation cleanup failed.");
}
```

### `SearchBytes`

`SearchBytes(unAddress, BytePattern, unByteCount)` scans a readable range starting at a nonzero `bigint` address. It returns the first matching address as a `bigint`, or `0n` when the pattern is absent.

`BytePattern` accepts a nonempty string or JavaScript array. Strings are encoded as UTF-8 and retain embedded zero bytes. For an array, each entry must convert to an integer from `0` through `255`. The function validates the entire pattern before scanning and propagates errors from getters or numeric conversion.

`unByteCount` must be a positive safe-integer `number` or a positive `bigint` within the native size limit. It must be at least the encoded pattern length in bytes. Arithmetic overflow is rejected before the scan. The caller must keep the entire search range readable and alive. This example searches a buffer allocated and initialized by the plugin.

```js
const { Allocate, Deallocate } = require("memory");
const { Difference, SearchBytes, Type, Write } = require("memory/helpers");

const vecBytePattern = [0xDE, 0xAD, 0xBE, 0xEF];
const vecMemoryBytes = [0x00, 0x01, ...vecBytePattern, 0x02, 0x03];
const unExpectedByteOffset = 0x02n;
let unStorageAddress = 0n;
const vecSearchErrors = [];

try {
	unStorageAddress = Allocate(vecMemoryBytes.length);
	if ((typeof unStorageAddress !== "bigint") || (unStorageAddress <= 0n)) {
		throw new Error("Byte-search allocation failed.");
	}

	for (const [unByteOffset, unByteValue] of vecMemoryBytes.entries()) {
		if (!Write(unStorageAddress, Type.UChar, unByteValue, BigInt(unByteOffset))) {
			throw new Error(`Byte-search write failed at offset ${unByteOffset}.`);
		}
	}

	const unMatchedMemoryAddress = SearchBytes(unStorageAddress, vecBytePattern, vecMemoryBytes.length);
	if (
		(unMatchedMemoryAddress !== (unStorageAddress + unExpectedByteOffset))
		|| (Difference(unMatchedMemoryAddress, unStorageAddress) !== unExpectedByteOffset)
		|| (SearchBytes(unStorageAddress, [0xFF], vecMemoryBytes.length) !== 0n)
	) {
		throw new Error("SearchBytes() returned an unexpected match address.");
	}
} catch (OperationError) {
	vecSearchErrors.push(OperationError);
} finally {
	try {
		if ((typeof unStorageAddress === "bigint") && (unStorageAddress > 0n) && !Deallocate(unStorageAddress)) {
			throw new Error("Byte-search allocation cleanup failed.");
		}
	} catch (CleanupError) {
		vecSearchErrors.push(CleanupError);
	}
}

if (vecSearchErrors.length === 1) {
	throw vecSearchErrors[0];
}

if (vecSearchErrors.length > 1) {
	throw new AggregateError(vecSearchErrors, "Memory helper example and allocation cleanup failed.");
}
```

### `SetProtection`

`SetProtection(unAddress, unByteCount, MemoryProtection)` changes protections on the native pages covering a mapped range. `unAddress` must be a nonzero `bigint`. `unByteCount` accepts a positive safe-integer `number` or a positive `bigint` within the native size limit. An overflowing range throws before the platform call.

`MemoryProtection` accepts an integer `number` from `0` through `5` or one of the exact string codes `""`, `"R"`, `"RW"`, `"X"`, `"RX"`, and `"RWX"`. Invalid input or a string conversion failure throws. The function returns `true` if the platform call succeeds and `false` on OS failure, including when POSIX cannot determine the page size.

On POSIX the native helper aligns the address down to the page boundary and includes the leading bytes in the protected length. On both platforms protections apply to whole pages, including any surrounding storage on those pages. This example requests read/write protection for the pages of a plugin-owned allocation.

```js
const { Allocate, Deallocate, Protection } = require("memory");
const { SetProtection } = require("memory/helpers");

const unAllocationByteCount = 64;
let unStorageAddress = 0n;
const vecProtectionErrors = [];

try {
	unStorageAddress = Allocate(unAllocationByteCount);
	if ((typeof unStorageAddress !== "bigint") || (unStorageAddress <= 0n)) {
		throw new Error("Protection allocation failed.");
	}

	if (!SetProtection(unStorageAddress, unAllocationByteCount, Protection.ReadWrite)) {
		throw new Error("SetProtection() returned failure.");
	}
} catch (OperationError) {
	vecProtectionErrors.push(OperationError);
} finally {
	try {
		if ((typeof unStorageAddress === "bigint") && (unStorageAddress > 0n) && !Deallocate(unStorageAddress)) {
			throw new Error("Protection allocation cleanup failed.");
		}
	} catch (CleanupError) {
		vecProtectionErrors.push(CleanupError);
	}
}

if (vecProtectionErrors.length === 1) {
	throw vecProtectionErrors[0];
}

if (vecProtectionErrors.length > 1) {
	throw new AggregateError(vecProtectionErrors, "Memory helper example and allocation cleanup failed.");
}
```

### `Subtract`

`Subtract(unAddressValue, nAddressOffset?)` returns `unAddressValue - nAddressOffset` in bytes as a `bigint`. A base or result outside the native address width throws. The signed 64-bit `bigint` offset defaults to `0n` when omitted or nullish. A negative offset moves toward higher addresses. The result is a numeric address, and ownership remains with the original allocation.

```js
const { Allocate, Deallocate } = require("memory");
const { Add, Subtract } = require("memory/helpers");

const unStorageByteCount = 16;
const unTailOffset = 0x0Cn;
let unStorageAddress = 0n;
const vecSubtractErrors = [];

try {
	unStorageAddress = Allocate(unStorageByteCount);
	if ((typeof unStorageAddress !== "bigint") || (unStorageAddress <= 0n)) {
		throw new Error("Address-subtraction allocation failed.");
	}

	const unTailMemoryAddress = Add(unStorageAddress, unTailOffset);
	if (
		(Subtract(unTailMemoryAddress, unTailOffset) !== unStorageAddress)
		|| (Subtract(unStorageAddress, -unTailOffset) !== unTailMemoryAddress)
	) {
		throw new Error("Subtract() returned the wrong bigint address.");
	}
} catch (OperationError) {
	vecSubtractErrors.push(OperationError);
} finally {
	try {
		if ((typeof unStorageAddress === "bigint") && (unStorageAddress > 0n) && !Deallocate(unStorageAddress)) {
			throw new Error("Address-subtraction allocation cleanup failed.");
		}
	} catch (CleanupError) {
		vecSubtractErrors.push(CleanupError);
	}
}

if (vecSubtractErrors.length === 1) {
	throw vecSubtractErrors[0];
}

if (vecSubtractErrors.length > 1) {
	throw new AggregateError(vecSubtractErrors, "Memory helper example and allocation cleanup failed.");
}
```

### `VirtualFunction`

`VirtualFunction(unAddress, unVirtualFunctionIndex)` reads one address from the vtable referenced by the first native address slot at `unAddress`. `unAddress` must be a nonzero `bigint`. The zero-based index must convert to an integer from `0` through `2147483647` when the initial table address is nonzero. Conversion may execute JavaScript, so the helper rereads the object's table address after converting the index. If the initial table address is zero, the helper returns `0n` without converting the index.

The result is the address stored in the selected slot as a `bigint`, or `0n` if the table or entry is null. An invalid index or overflowing range throws. The helper reads the native address slots through byte copies. The caller must supply a valid layout for the selected ABI and keep the object slot and table readable throughout the call. The result is a borrowed address. This example tests lookup using placeholder values in a plugin-owned allocation.

```js
const { Allocate, Deallocate } = require("memory");
const { ADDRESS_SIZE, Add, VirtualFunction, WriteAddress } = require("memory/helpers");

const unAddressSlotCount = 3;
const unPlaceholderByteCount = 2;
const unAddressSlotByteCount = BigInt(ADDRESS_SIZE);
const unSecondFunctionByteOffset = 0x01n;
let unStorageAddress = 0n;
const vecVirtualFunctionErrors = [];

try {
	unStorageAddress = Allocate(ADDRESS_SIZE * unAddressSlotCount + unPlaceholderByteCount);
	if ((typeof unStorageAddress !== "bigint") || (unStorageAddress <= 0n)) {
		throw new Error("Virtual-function allocation failed.");
	}

	const unObjectAddress = unStorageAddress;
	const unTableAddress = Add(unStorageAddress, unAddressSlotByteCount);
	const unFirstFunctionAddress = Add(unStorageAddress, BigInt(ADDRESS_SIZE * unAddressSlotCount));
	const unSecondFunctionAddress = Add(unFirstFunctionAddress, unSecondFunctionByteOffset);

	if (
		!WriteAddress(unTableAddress, unFirstFunctionAddress)
		|| !WriteAddress(unTableAddress, unSecondFunctionAddress, unAddressSlotByteCount)
		|| !WriteAddress(unObjectAddress, unTableAddress)
	) {
		throw new Error("Virtual-function table setup failed.");
	}

	if (VirtualFunction(unObjectAddress, 1) !== unSecondFunctionAddress) {
		throw new Error("VirtualFunction() returned the wrong slot address.");
	}
} catch (OperationError) {
	vecVirtualFunctionErrors.push(OperationError);
} finally {
	try {
		if ((typeof unStorageAddress === "bigint") && (unStorageAddress > 0n) && !Deallocate(unStorageAddress)) {
			throw new Error("Virtual-function allocation cleanup failed.");
		}
	} catch (CleanupError) {
		vecVirtualFunctionErrors.push(CleanupError);
	}
}

if (vecVirtualFunctionErrors.length === 1) {
	throw vecVirtualFunctionErrors[0];
}

if (vecVirtualFunctionErrors.length > 1) {
	throw new AggregateError(vecVirtualFunctionErrors, "Memory helper example and allocation cleanup failed.");
}
```

### `VirtualTable`

`VirtualTable(unAddress)` reads the first `ADDRESS_SIZE`-byte slot at a nonzero `bigint` object address. It returns the stored vtable address as a `bigint`, or `0n` for a null slot. The helper uses a byte copy, so the slot may be unaligned, and rejects range overflow before reading. The caller must supply a readable slot with a valid native address representation for the selected ABI. The returned address borrows the table's storage.

```js
const { Allocate, Deallocate } = require("memory");
const { ADDRESS_SIZE, Add, VirtualTable, WriteAddress } = require("memory/helpers");

const unAddressSlotCount = 2;
let unStorageAddress = 0n;
const vecVirtualTableErrors = [];

try {
	unStorageAddress = Allocate(ADDRESS_SIZE * unAddressSlotCount);
	if ((typeof unStorageAddress !== "bigint") || (unStorageAddress <= 0n)) {
		throw new Error("Virtual-table allocation failed.");
	}

	const unObjectAddress = unStorageAddress;
	const unTableAddress = Add(unStorageAddress, BigInt(ADDRESS_SIZE));
	if (!WriteAddress(unObjectAddress, unTableAddress) || (VirtualTable(unObjectAddress) !== unTableAddress)) {
		throw new Error("VirtualTable() did not return the stored table address.");
	}
} catch (OperationError) {
	vecVirtualTableErrors.push(OperationError);
} finally {
	try {
		if ((typeof unStorageAddress === "bigint") && (unStorageAddress > 0n) && !Deallocate(unStorageAddress)) {
			throw new Error("Virtual-table allocation cleanup failed.");
		}
	} catch (CleanupError) {
		vecVirtualTableErrors.push(CleanupError);
	}
}

if (vecVirtualTableErrors.length === 1) {
	throw vecVirtualTableErrors[0];
}

if (vecVirtualTableErrors.length > 1) {
	throw new AggregateError(vecVirtualTableErrors, "Memory helper example and allocation cleanup failed.");
}
```

### `Write`

`Write(unAddress, strDataType, DataValue, nAddressOffset = 0n)` stores one value at `unAddress + nAddressOffset` and returns `true` on success. The base and effective addresses must be nonzero `bigint` values within the native address width. The byte offset is a signed 64-bit `bigint` and defaults to `0n` when omitted or nullish. Pass the exact primitive string shown in the table for `strDataType`.

| Type | Accepted `DataValue` |
| --- | --- |
| `bool` | Primitive `boolean` |
| `char`, `uchar`, `short`, `ushort`, `int`, `uint` | Value that converts to an integer within the selected type's range |
| `long`, `ulong` | In-range `bigint` for 64-bit storage or an in-range integer after numeric conversion for 32-bit storage |
| `longlong`, `ulonglong` | In-range signed or unsigned 64-bit `bigint`, respectively |
| `float`, `double` | Value that converts to a finite number in the selected type's range |
| `address` | Nonnegative `bigint` within the native address width, including `0n` |

The helper validates the arguments and checks the complete slot for address overflow before copying bytes into the destination. Packed or unaligned slots are supported. The caller owns or borrows the destination and must ensure the entire slot is mapped, writable, and suitable for the selected type. Invalid types, values, offsets and arithmetic ranges throw. Conversion exceptions propagate to the caller. An invalid mapping can fault the process.

```js
const { Allocate, Deallocate } = require("memory");
const { ReadInt, Type, Write } = require("memory/helpers");

const unIntegerByteCount = Type.GetDataTypeSize(Type.Int);
const unIntegerValueCount = 2;
const nExpectedIntegerValue = -12;
const unSecondIntegerOffset = BigInt(unIntegerByteCount);
let unPairAddress = 0n;
const vecWriteErrors = [];

try {
	unPairAddress = Allocate(unIntegerByteCount * unIntegerValueCount);
	if ((typeof unPairAddress !== "bigint") || (unPairAddress <= 0n)) {
		throw new Error("Generic-write allocation failed.");
	}

	if (!Write(unPairAddress, Type.Int, nExpectedIntegerValue, unSecondIntegerOffset) || (ReadInt(unPairAddress, unSecondIntegerOffset) !== nExpectedIntegerValue)) {
		throw new Error("Write() did not store the integer at the requested offset.");
	}
} catch (OperationError) {
	vecWriteErrors.push(OperationError);
} finally {
	try {
		if ((typeof unPairAddress === "bigint") && (unPairAddress > 0n) && !Deallocate(unPairAddress)) {
			throw new Error("Generic-write allocation cleanup failed.");
		}
	} catch (CleanupError) {
		vecWriteErrors.push(CleanupError);
	}
}

if (vecWriteErrors.length === 1) {
	throw vecWriteErrors[0];
}

if (vecWriteErrors.length > 1) {
	throw new AggregateError(vecWriteErrors, "Memory helper example and allocation cleanup failed.");
}
```

### `WriteAddress`

`WriteAddress(unAddress, unStoredAddress, nAddressOffset = 0n)` stores a nonnegative `bigint` address in an `ADDRESS_SIZE`-byte slot and returns `true` on success. Use `0n` to store a null address. The [destination and offset rules for `Write()`](#write) apply. The caller must keep the entire slot writable. Storing the address leaves ownership of the referenced storage with its owner.

```js
const { Allocate, Deallocate } = require("memory");
const { ADDRESS_SIZE, ReadAddress, WriteAddress } = require("memory/helpers");

let unAddressSlot = 0n;
let unTargetMemoryAddress = 0n;
const vecWriteAddressErrors = [];

function IsInvalidMemoryAddress(unAddress) {
	return (typeof unAddress !== "bigint") || (unAddress <= 0n);
}

try {
	unAddressSlot = Allocate(ADDRESS_SIZE);
	unTargetMemoryAddress = Allocate(1);
	if ([unAddressSlot, unTargetMemoryAddress].some(IsInvalidMemoryAddress)) {
		throw new Error("Address-write allocation failed.");
	}

	if (!WriteAddress(unAddressSlot, unTargetMemoryAddress) || (ReadAddress(unAddressSlot) !== unTargetMemoryAddress)) {
		throw new Error("WriteAddress() did not store the bigint target address.");
	}
} catch (OperationError) {
	vecWriteAddressErrors.push(OperationError);
} finally {
	for (const unAddress of [unTargetMemoryAddress, unAddressSlot]) {
		if (IsInvalidMemoryAddress(unAddress)) {
			continue;
		}

		try {
			if (!Deallocate(unAddress)) {
				throw new Error("Address-write allocation cleanup failed.");
			}
		} catch (CleanupError) {
			vecWriteAddressErrors.push(CleanupError);
		}
	}
}

if (vecWriteAddressErrors.length === 1) {
	throw vecWriteAddressErrors[0];
}

if (vecWriteAddressErrors.length > 1) {
	throw new AggregateError(vecWriteAddressErrors, "Memory helper example and allocation cleanup failed.");
}
```

### `WriteBool`

`WriteBool(unAddress, bBooleanValue, nAddressOffset = 0n)` stores a primitive JavaScript `boolean` in a native `bool` slot and returns `true` on success. Invalid inputs throw. The [destination and offset rules for `Write()`](#write) apply to the caller's storage.

```js
const { Allocate, Deallocate } = require("memory");
const { ReadBool, Type, WriteBool } = require("memory/helpers");

let unStorageAddress = 0n;
const vecWriteBoolErrors = [];

try {
	unStorageAddress = Allocate(Type.GetDataTypeSize(Type.Bool));
	if ((typeof unStorageAddress !== "bigint") || (unStorageAddress <= 0n)) {
		throw new Error("Boolean-write allocation failed.");
	}

	if (!WriteBool(unStorageAddress, true) || (ReadBool(unStorageAddress) !== true)) {
		throw new Error("WriteBool() did not store true.");
	}
} catch (OperationError) {
	vecWriteBoolErrors.push(OperationError);
} finally {
	try {
		if ((typeof unStorageAddress === "bigint") && (unStorageAddress > 0n) && !Deallocate(unStorageAddress)) {
			throw new Error("Boolean-write allocation cleanup failed.");
		}
	} catch (CleanupError) {
		vecWriteBoolErrors.push(CleanupError);
	}
}

if (vecWriteBoolErrors.length === 1) {
	throw vecWriteBoolErrors[0];
}

if (vecWriteBoolErrors.length > 1) {
	throw new AggregateError(vecWriteBoolErrors, "Memory helper example and allocation cleanup failed.");
}
```

### `WriteDouble`

`WriteDouble(unAddress, dblDoubleValue, nAddressOffset = 0n)` stores a native 64-bit `double` and returns `true` on success. The value must convert to a finite JavaScript number. Invalid input throws, including `NaN` and infinities. The [destination and offset rules for `Write()`](#write) apply to the eight-byte slot.

```js
const { Allocate, Deallocate } = require("memory");
const { ReadDouble, Type, WriteDouble } = require("memory/helpers");

let unStorageAddress = 0n;
const vecWriteDoubleErrors = [];

try {
	unStorageAddress = Allocate(Type.GetDataTypeSize(Type.Double));
	if ((typeof unStorageAddress !== "bigint") || (unStorageAddress <= 0n)) {
		throw new Error("Double-write allocation failed.");
	}

	if (!WriteDouble(unStorageAddress, Math.PI) || (ReadDouble(unStorageAddress) !== Math.PI)) {
		throw new Error("WriteDouble() did not store the supplied value.");
	}
} catch (OperationError) {
	vecWriteDoubleErrors.push(OperationError);
} finally {
	try {
		if ((typeof unStorageAddress === "bigint") && (unStorageAddress > 0n) && !Deallocate(unStorageAddress)) {
			throw new Error("Double-write allocation cleanup failed.");
		}
	} catch (CleanupError) {
		vecWriteDoubleErrors.push(CleanupError);
	}
}

if (vecWriteDoubleErrors.length === 1) {
	throw vecWriteDoubleErrors[0];
}

if (vecWriteDoubleErrors.length > 1) {
	throw new AggregateError(vecWriteDoubleErrors, "Memory helper example and allocation cleanup failed.");
}
```

### `WriteFloat`

`WriteFloat(unAddress, flFloatValue, nAddressOffset = 0n)` stores a native 32-bit `float` and returns `true` on success. The converted JavaScript number must be finite and its magnitude must fit float32. Invalid inputs throw before the store. Readback reflects float32 rounding. The [destination and offset rules for `Write()`](#write) apply to the four-byte slot.

```js
const { Allocate, Deallocate } = require("memory");
const { ReadFloat, Type, WriteFloat } = require("memory/helpers");

const flExpectedFloatValue = 9.81;
let unStorageAddress = 0n;
const vecWriteFloatErrors = [];

try {
	unStorageAddress = Allocate(Type.GetDataTypeSize(Type.Float));
	if ((typeof unStorageAddress !== "bigint") || (unStorageAddress <= 0n)) {
		throw new Error("Float-write allocation failed.");
	}

	if (!WriteFloat(unStorageAddress, flExpectedFloatValue) || (ReadFloat(unStorageAddress) !== Math.fround(flExpectedFloatValue))) {
		throw new Error("WriteFloat() did not store the float32 value.");
	}
} catch (OperationError) {
	vecWriteFloatErrors.push(OperationError);
} finally {
	try {
		if ((typeof unStorageAddress === "bigint") && (unStorageAddress > 0n) && !Deallocate(unStorageAddress)) {
			throw new Error("Float-write allocation cleanup failed.");
		}
	} catch (CleanupError) {
		vecWriteFloatErrors.push(CleanupError);
	}
}

if (vecWriteFloatErrors.length === 1) {
	throw vecWriteFloatErrors[0];
}

if (vecWriteFloatErrors.length > 1) {
	throw new AggregateError(vecWriteFloatErrors, "Memory helper example and allocation cleanup failed.");
}
```

### `WriteInt`

`WriteInt(unAddress, nSignedIntegerValue, nAddressOffset = 0n)` stores a signed 32-bit `int` and returns `true` on success. The value must convert to an integer from `-2147483648` through `2147483647`. Invalid input throws before the store. The [destination and offset rules for `Write()`](#write) apply to the four-byte slot.

```js
const { Allocate, Deallocate } = require("memory");
const { ReadInt, Type, WriteInt } = require("memory/helpers");

const nExpectedIntegerValue = -64;
let unStorageAddress = 0n;
const vecWriteIntErrors = [];

try {
	unStorageAddress = Allocate(Type.GetDataTypeSize(Type.Int));
	if ((typeof unStorageAddress !== "bigint") || (unStorageAddress <= 0n)) {
		throw new Error("Integer-write allocation failed.");
	}

	if (!WriteInt(unStorageAddress, nExpectedIntegerValue) || (ReadInt(unStorageAddress) !== nExpectedIntegerValue)) {
		throw new Error("WriteInt() did not store the supplied value.");
	}
} catch (OperationError) {
	vecWriteIntErrors.push(OperationError);
} finally {
	try {
		if ((typeof unStorageAddress === "bigint") && (unStorageAddress > 0n) && !Deallocate(unStorageAddress)) {
			throw new Error("Integer-write allocation cleanup failed.");
		}
	} catch (CleanupError) {
		vecWriteIntErrors.push(CleanupError);
	}
}

if (vecWriteIntErrors.length === 1) {
	throw vecWriteIntErrors[0];
}

if (vecWriteIntErrors.length > 1) {
	throw new AggregateError(vecWriteIntErrors, "Memory helper example and allocation cleanup failed.");
}
```

### `WriteUInt`

`WriteUInt(unAddress, unUnsignedIntegerValue, nAddressOffset = 0n)` stores an unsigned 32-bit `int` and returns `true` on success. The value must convert to an integer from `0` through `0xFFFFFFFF`. Invalid input throws before the store. The [destination and offset rules for `Write()`](#write) apply to the four-byte slot.

```js
const { Allocate, Deallocate } = require("memory");
const { ReadUInt, Type, WriteUInt } = require("memory/helpers");

const unExpectedUnsignedValue = 0xFEEDBEEF;
let unStorageAddress = 0n;
const vecWriteUIntErrors = [];

try {
	unStorageAddress = Allocate(Type.GetDataTypeSize(Type.UInt));
	if ((typeof unStorageAddress !== "bigint") || (unStorageAddress <= 0n)) {
		throw new Error("Unsigned-write allocation failed.");
	}

	if (!WriteUInt(unStorageAddress, unExpectedUnsignedValue) || (ReadUInt(unStorageAddress) !== unExpectedUnsignedValue)) {
		throw new Error("WriteUInt() did not store the supplied value.");
	}
} catch (OperationError) {
	vecWriteUIntErrors.push(OperationError);
} finally {
	try {
		if ((typeof unStorageAddress === "bigint") && (unStorageAddress > 0n) && !Deallocate(unStorageAddress)) {
			throw new Error("Unsigned-write allocation cleanup failed.");
		}
	} catch (CleanupError) {
		vecWriteUIntErrors.push(CleanupError);
	}
}

if (vecWriteUIntErrors.length === 1) {
	throw vecWriteUIntErrors[0];
}

if (vecWriteUIntErrors.length > 1) {
	throw new AggregateError(vecWriteUIntErrors, "Memory helper example and allocation cleanup failed.");
}
```

### `ArrayView.At`

`ArrayView.At(unArrayIndex)` reads and returns the live element at a zero-based index. `unArrayIndex` must be a nonnegative safe integer. If `Length` is known, the index must be smaller than it. An invalid index raises `RangeError`. The caller must keep the element readable, including the referenced value when the slot stores an address.

For native types the result is the value returned by `Read()`. For custom types the view returns the result of `TypeManager.Convert()` on the element's address. This example declares the length of an inline native integer view and reads its middle element after writing it.

```js
const { Allocate, Deallocate } = require("memory");
const { ArrayView, Type } = require("memory/helpers");

const unIntegerByteCount = Type.GetDataTypeSize(Type.Int);
const unArrayLength = 3;
const unFirstArrayIndex = 0;
const unMiddleArrayIndex = 1;
const unLastArrayIndex = 2;
const nExpectedMiddleIntegerValue = 20;
let unStorageAddress = 0n;
const vecArrayReadErrors = [];

try {
	unStorageAddress = Allocate(unIntegerByteCount * unArrayLength);
	if ((typeof unStorageAddress !== "bigint") || (unStorageAddress <= 0n)) {
		throw new Error("ArrayView example allocation failed.");
	}

	const IntegerArrayView = new ArrayView(null, false, Type.Int, unStorageAddress, unArrayLength);
	const FirstSetResult = IntegerArrayView.Set(unFirstArrayIndex, 10);
	const MiddleSetResult = IntegerArrayView.Set(unMiddleArrayIndex, nExpectedMiddleIntegerValue);
	const LastSetResult = IntegerArrayView.Set(unLastArrayIndex, 30);

	if (
		(FirstSetResult !== IntegerArrayView)
		|| (MiddleSetResult !== IntegerArrayView)
		|| (LastSetResult !== IntegerArrayView)
		|| (IntegerArrayView.At(unMiddleArrayIndex) !== nExpectedMiddleIntegerValue)
	) {
		throw new Error("ArrayView.At() did not return the live element.");
	}
} catch (OperationError) {
	vecArrayReadErrors.push(OperationError);
} finally {
	try {
		if ((typeof unStorageAddress === "bigint") && (unStorageAddress > 0n) && !Deallocate(unStorageAddress)) {
			throw new Error("ArrayView example allocation cleanup failed.");
		}
	} catch (CleanupError) {
		vecArrayReadErrors.push(CleanupError);
	}
}

if (vecArrayReadErrors.length === 1) {
	throw vecArrayReadErrors[0];
}

if (vecArrayReadErrors.length > 1) {
	throw new AggregateError(vecArrayReadErrors, "Memory helper example and allocation cleanup failed.");
}
```

### `ArrayView.Entries`

`ArrayView.Entries()` returns a lazy iterator over `[unArrayIndex, ElementValue]` pairs in ascending index order. An unknown `Length` raises `TypeError`. Each `next()` reads the current element from the view. If the read throws, the next attempt starts at the same index. After reaching the declared length, subsequent calls remain complete.

```js
const { Allocate, Deallocate } = require("memory");
const { ArrayView, Type } = require("memory/helpers");

const vecExpectedValues = [3, 5, 8];
const unArrayLength = vecExpectedValues.length;
const unIntegerByteCount = Type.GetDataTypeSize(Type.Int);
let unStorageAddress = 0n;
const vecArrayEntryErrors = [];

try {
	unStorageAddress = Allocate(unIntegerByteCount * unArrayLength);
	if ((typeof unStorageAddress !== "bigint") || (unStorageAddress <= 0n)) {
		throw new Error("ArrayView.Entries() example allocation failed.");
	}

	const IntegerArrayView = new ArrayView(null, false, Type.Int, unStorageAddress, unArrayLength);
	for (const [unArrayIndex, nElementValue] of vecExpectedValues.entries()) {
		if (IntegerArrayView.Set(unArrayIndex, nElementValue) !== IntegerArrayView) {
			throw new Error(`ArrayView.Entries() setup failed at index ${unArrayIndex}.`);
		}
	}

	const vecEntries = [...IntegerArrayView.Entries()];
	if (vecEntries.length !== unArrayLength) {
		throw new Error("ArrayView.Entries() returned the wrong pair count.");
	}

	for (const [unExpectedIndex, vecEntry] of vecEntries.entries()) {
		const [unArrayIndex, nElementValue] = vecEntry;
		if ((unArrayIndex !== unExpectedIndex) || (nElementValue !== vecExpectedValues[unExpectedIndex])) {
			throw new Error(`ArrayView.Entries() returned an unexpected pair at index ${unExpectedIndex}.`);
		}
	}
} catch (OperationError) {
	vecArrayEntryErrors.push(OperationError);
} finally {
	try {
		if ((typeof unStorageAddress === "bigint") && (unStorageAddress > 0n) && !Deallocate(unStorageAddress)) {
			throw new Error("ArrayView.Entries() example allocation cleanup failed.");
		}
	} catch (CleanupError) {
		vecArrayEntryErrors.push(CleanupError);
	}
}

if (vecArrayEntryErrors.length === 1) {
	throw vecArrayEntryErrors[0];
}

if (vecArrayEntryErrors.length > 1) {
	throw new AggregateError(vecArrayEntryErrors, "Memory helper example and allocation cleanup failed.");
}
```

### `ArrayView.ForEach`

`ArrayView.ForEach(Callback, ThisArgument = undefined)` calls `Callback` for each live element in ascending index order. The callback receives `(ElementValue, unArrayIndex, ArrayViewValue)` with `ThisArgument` supplied as its receiver. A non-function callback or unknown `Length` raises `TypeError`. The method ignores callback results and returns `undefined`. A read or callback exception ends iteration and propagates to the caller.

```js
const { Allocate, Deallocate } = require("memory");
const { ArrayView, Type } = require("memory/helpers");

const vecExpectedValues = [4, 6, 10];
const unArrayLength = vecExpectedValues.length;
const unExpectedValueTotal = 20;
const unIntegerByteCount = Type.GetDataTypeSize(Type.Int);

let unStorageAddress = 0n;
const vecArrayIterationErrors = [];

function IsUnexpectedIndex(unArrayIndex, unExpectedIndex) {
	return unArrayIndex !== unExpectedIndex;
}

try {
	unStorageAddress = Allocate(unIntegerByteCount * unArrayLength);
	if ((typeof unStorageAddress !== "bigint") || (unStorageAddress <= 0n)) {
		throw new Error("ArrayView.ForEach() example allocation failed.");
	}

	const IntegerArrayView = new ArrayView(null, false, Type.Int, unStorageAddress, unArrayLength);
	for (const [unArrayIndex, nElementValue] of vecExpectedValues.entries()) {
		if (IntegerArrayView.Set(unArrayIndex, nElementValue) !== IntegerArrayView) {
			throw new Error(`ArrayView.ForEach() setup failed at index ${unArrayIndex}.`);
		}
	}

	const IterationContext = {
		AllViewsMatch: true,
		Indexes: [],
		Total: 0,
	};

	function OnArrayViewValue(nElementValue, unArrayIndex, IteratedArrayView) {
		this.AllViewsMatch = this.AllViewsMatch && (IteratedArrayView === IntegerArrayView);
		this.Indexes.push(unArrayIndex);
		this.Total += nElementValue;
	}

	if (IntegerArrayView.ForEach(OnArrayViewValue, IterationContext) !== undefined) {
		throw new Error("ArrayView.ForEach() did not return undefined.");
	}

	if (!IterationContext.AllViewsMatch || (IterationContext.Total !== unExpectedValueTotal)) {
		throw new Error("ArrayView.ForEach() passed unexpected callback values.");
	}

	if ((IterationContext.Indexes.length !== unArrayLength) || IterationContext.Indexes.some(IsUnexpectedIndex)) {
		throw new Error("ArrayView.ForEach() did not visit every index in order.");
	}
} catch (OperationError) {
	vecArrayIterationErrors.push(OperationError);
} finally {
	try {
		if ((typeof unStorageAddress === "bigint") && (unStorageAddress > 0n) && !Deallocate(unStorageAddress)) {
			throw new Error("ArrayView.ForEach() example allocation cleanup failed.");
		}
	} catch (CleanupError) {
		vecArrayIterationErrors.push(CleanupError);
	}
}

if (vecArrayIterationErrors.length === 1) {
	throw vecArrayIterationErrors[0];
}

if (vecArrayIterationErrors.length > 1) {
	throw new AggregateError(vecArrayIterationErrors, "Memory helper example and allocation cleanup failed.");
}
```

### `ArrayView.GetOffset`

`ArrayView.GetOffset(unArrayIndex)` returns the zero-based element's offset in bytes as a `bigint`. The stride is `ADDRESS_SIZE` for an address array, the native type size for an inline native array, or the custom class's `TypeSize` for an inline custom array. A custom `TypeSize` must be a positive safe integer. The index must be a nonnegative safe integer and must be smaller than `Length` when it is known. Invalid indexes raise `RangeError`. The calculation uses the view's metadata alone.

```js
const { Allocate, Deallocate } = require("memory");
const { ArrayView, Type } = require("memory/helpers");

const unArrayLength = 3;
const unFirstArrayIndex = 0;
const unMiddleArrayIndex = 1;
const unLastArrayIndex = 2;
const unIntegerByteCount = Type.GetDataTypeSize(Type.Int);
const unExpectedFirstByteOffset = 0n;
const unExpectedMiddleByteOffset = BigInt(unIntegerByteCount * unMiddleArrayIndex);
const unExpectedLastByteOffset = BigInt(unIntegerByteCount * unLastArrayIndex);
let unStorageAddress = 0n;
const vecArrayOffsetErrors = [];

try {
	unStorageAddress = Allocate(unIntegerByteCount * unArrayLength);
	if ((typeof unStorageAddress !== "bigint") || (unStorageAddress <= 0n)) {
		throw new Error("ArrayView.GetOffset() example allocation failed.");
	}

	const IntegerArrayView = new ArrayView(null, false, Type.Int, unStorageAddress, unArrayLength);
	if (
		(IntegerArrayView.GetOffset(unFirstArrayIndex) !== unExpectedFirstByteOffset)
		|| (IntegerArrayView.GetOffset(unMiddleArrayIndex) !== unExpectedMiddleByteOffset)
		|| (IntegerArrayView.GetOffset(unLastArrayIndex) !== unExpectedLastByteOffset)
	) {
		throw new Error("ArrayView.GetOffset() returned an unexpected byte offset.");
	}
} catch (OperationError) {
	vecArrayOffsetErrors.push(OperationError);
} finally {
	try {
		if ((typeof unStorageAddress === "bigint") && (unStorageAddress > 0n) && !Deallocate(unStorageAddress)) {
			throw new Error("ArrayView.GetOffset() example allocation cleanup failed.");
		}
	} catch (CleanupError) {
		vecArrayOffsetErrors.push(CleanupError);
	}
}

if (vecArrayOffsetErrors.length === 1) {
	throw vecArrayOffsetErrors[0];
}

if (vecArrayOffsetErrors.length > 1) {
	throw new AggregateError(vecArrayOffsetErrors, "Memory helper example and allocation cleanup failed.");
}
```

### `ArrayView.Keys`

`ArrayView.Keys()` returns a lazy iterator of `number` indexes from `0` up to `Length - 1`. An unknown `Length` raises `TypeError`. Enumeration depends on the declared length alone, so the example can use freshly allocated storage. Once the iterator reaches the end, subsequent calls remain complete.

```js
const { Allocate, Deallocate } = require("memory");
const { ArrayView, Type } = require("memory/helpers");

const unArrayLength = 3;
const unIntegerByteCount = Type.GetDataTypeSize(Type.Int);

let unStorageAddress = 0n;
const vecArrayKeyErrors = [];

function IsUnexpectedIndex(unArrayIndex, unExpectedIndex) {
	return unArrayIndex !== unExpectedIndex;
}

try {
	unStorageAddress = Allocate(unIntegerByteCount * unArrayLength);
	if ((typeof unStorageAddress !== "bigint") || (unStorageAddress <= 0n)) {
		throw new Error("ArrayView.Keys() example allocation failed.");
	}

	const IntegerArrayView = new ArrayView(null, false, Type.Int, unStorageAddress, unArrayLength);
	const vecIndexes = [...IntegerArrayView.Keys()];
	if ((vecIndexes.length !== unArrayLength) || vecIndexes.some(IsUnexpectedIndex)) {
		throw new Error("ArrayView.Keys() did not return every valid index in order.");
	}
} catch (OperationError) {
	vecArrayKeyErrors.push(OperationError);
} finally {
	try {
		if ((typeof unStorageAddress === "bigint") && (unStorageAddress > 0n) && !Deallocate(unStorageAddress)) {
			throw new Error("ArrayView.Keys() example allocation cleanup failed.");
		}
	} catch (CleanupError) {
		vecArrayKeyErrors.push(CleanupError);
	}
}

if (vecArrayKeyErrors.length === 1) {
	throw vecArrayKeyErrors[0];
}

if (vecArrayKeyErrors.length > 1) {
	throw new AggregateError(vecArrayKeyErrors, "Memory helper example and allocation cleanup failed.");
}
```

### `ArrayView.Set`

`ArrayView.Set(unArrayIndex, ElementValue)` writes a live element and returns the same view on success. The index must be a nonnegative safe integer and must be smaller than `Length` when it is known. Invalid indexes raise `RangeError`.

For native arrays, an inline slot holds the value directly. An address-array slot holds the address of the value. Writing through an empty native address slot requires an owner-provided `AllocatedAddresses` set, which tracks the new allocation. Inline custom elements are copied into the slot through [`memory.CopyObjectToAddress()`](memory.md#registered-size-allocations-and-live-views) and require a registered type.

A custom address-array assignment normalizes the element's `Address`, stores it in the slot, and retains `ElementValue` in `AddressValues` under the slot's `bigint` address. If storing the address fails, the helper restores the previous retention entry. If that restoration also fails, `AggregateError` contains both errors.

```js
const { Allocate, Deallocate } = require("memory");
const { ArrayView, ReadInt, Type } = require("memory/helpers");

const unArrayLength = 3;
const unArrayIndex = 1;
const nExpectedIntegerValue = 100;
const unIntegerByteCount = Type.GetDataTypeSize(Type.Int);
const unExpectedByteOffset = BigInt(unIntegerByteCount * unArrayIndex);
let unStorageAddress = 0n;
const vecArrayWriteErrors = [];

try {
	unStorageAddress = Allocate(unIntegerByteCount * unArrayLength);
	if ((typeof unStorageAddress !== "bigint") || (unStorageAddress <= 0n)) {
		throw new Error("ArrayView.Set() example allocation failed.");
	}

	const IntegerArrayView = new ArrayView(null, false, Type.Int, unStorageAddress, unArrayLength);
	const ArrayViewSetResult = IntegerArrayView.Set(unArrayIndex, nExpectedIntegerValue);
	if ((ArrayViewSetResult !== IntegerArrayView) || (ReadInt(unStorageAddress, unExpectedByteOffset) !== nExpectedIntegerValue)) {
		throw new Error("ArrayView.Set() did not write through to native memory.");
	}
} catch (OperationError) {
	vecArrayWriteErrors.push(OperationError);
} finally {
	try {
		if ((typeof unStorageAddress === "bigint") && (unStorageAddress > 0n) && !Deallocate(unStorageAddress)) {
			throw new Error("ArrayView.Set() example allocation cleanup failed.");
		}
	} catch (CleanupError) {
		vecArrayWriteErrors.push(CleanupError);
	}
}

if (vecArrayWriteErrors.length === 1) {
	throw vecArrayWriteErrors[0];
}

if (vecArrayWriteErrors.length > 1) {
	throw new AggregateError(vecArrayWriteErrors, "Memory helper example and allocation cleanup failed.");
}
```

### `ArrayView.ToArray`

`ArrayView.ToArray()` captures `Length` and synchronously reads each element through `At()` in ascending index order. It returns a new JavaScript array. An unknown length raises `TypeError`, and read exceptions propagate. Primitive entries hold their values at the time of each read. Object entries may still reference live storage, and custom conversions can run during the reads.

```js
const { Allocate, Deallocate } = require("memory");
const { ArrayView, Type } = require("memory/helpers");

const vecExpectedValues = [2, 4, 8];
const unArrayLength = vecExpectedValues.length;
const unMiddleArrayIndex = 1;
const nUpdatedIntegerValue = 16;
const unIntegerByteCount = Type.GetDataTypeSize(Type.Int);
let unStorageAddress = 0n;
const vecArrayCopyErrors = [];

try {
	unStorageAddress = Allocate(unIntegerByteCount * unArrayLength);
	if ((typeof unStorageAddress !== "bigint") || (unStorageAddress <= 0n)) {
		throw new Error("ArrayView.ToArray() example allocation failed.");
	}

	function IsExpectedValue(nElementValue, unArrayIndex) {
		return nElementValue === vecExpectedValues[unArrayIndex];
	}

	const IntegerArrayView = new ArrayView(null, false, Type.Int, unStorageAddress, unArrayLength);
	for (const [unArrayIndex, nElementValue] of vecExpectedValues.entries()) {
		if (IntegerArrayView.Set(unArrayIndex, nElementValue) !== IntegerArrayView) {
			throw new Error(`ArrayView.ToArray() setup failed at index ${unArrayIndex}.`);
		}
	}

	const vecCopiedValues = IntegerArrayView.ToArray();

	if (IntegerArrayView.Set(unMiddleArrayIndex, nUpdatedIntegerValue) !== IntegerArrayView) {
		throw new Error("ArrayView.ToArray() follow-up write failed.");
	}

	if ((vecCopiedValues.length !== unArrayLength) || !vecCopiedValues.every(IsExpectedValue)) {
		throw new Error("ArrayView.ToArray() did not return an independent point-in-time copy.");
	}

	if (IntegerArrayView.At(unMiddleArrayIndex) !== nUpdatedIntegerValue) {
		throw new Error("ArrayView.ToArray() follow-up write was not visible through the live view.");
	}
} catch (OperationError) {
	vecArrayCopyErrors.push(OperationError);
} finally {
	try {
		if ((typeof unStorageAddress === "bigint") && (unStorageAddress > 0n) && !Deallocate(unStorageAddress)) {
			throw new Error("ArrayView.ToArray() example allocation cleanup failed.");
		}
	} catch (CleanupError) {
		vecArrayCopyErrors.push(CleanupError);
	}
}

if (vecArrayCopyErrors.length === 1) {
	throw vecArrayCopyErrors[0];
}

if (vecArrayCopyErrors.length > 1) {
	throw new AggregateError(vecArrayCopyErrors, "Memory helper example and allocation cleanup failed.");
}
```

### `ArrayView.Values`

`ArrayView.Values()` creates a fresh lazy value iterator through `[Symbol.iterator]()`, which also backs `for...of`. An unknown `Length` raises `TypeError`. Each `next()` reads the live element at the current index and advances after that read succeeds. After reaching `Length`, it keeps returning `{ done: true, value: undefined }`.

```js
const { Allocate, Deallocate } = require("memory");
const { ArrayView, Type } = require("memory/helpers");

const nUnchangedIntegerValue = 1;
const nUpdatedIntegerValue = 3;
const nFinalIntegerValue = 2;
const vecInitialValues = [nUnchangedIntegerValue, nUnchangedIntegerValue, nFinalIntegerValue];
const vecExpectedLiveValues = [nUnchangedIntegerValue, nUpdatedIntegerValue, nFinalIntegerValue];
const unArrayLength = vecInitialValues.length;
const unUpdatedArrayIndex = 1;
const unIntegerByteCount = Type.GetDataTypeSize(Type.Int);
let unStorageAddress = 0n;
const vecArrayValueErrors = [];

try {
	unStorageAddress = Allocate(unIntegerByteCount * unArrayLength);
	if ((typeof unStorageAddress !== "bigint") || (unStorageAddress <= 0n)) {
		throw new Error("ArrayView.Values() example allocation failed.");
	}

	function IsUnexpectedIteratorResult(IteratorResult, unArrayIndex) {
		return IteratorResult.done || (IteratorResult.value !== vecExpectedLiveValues[unArrayIndex]);
	}

	function IsExpectedLiveValue(nElementValue, unArrayIndex) {
		return nElementValue === vecExpectedLiveValues[unArrayIndex];
	}

	const IntegerArrayView = new ArrayView(null, false, Type.Int, unStorageAddress, unArrayLength);
	for (const [unArrayIndex, nElementValue] of vecInitialValues.entries()) {
		if (IntegerArrayView.Set(unArrayIndex, nElementValue) !== IntegerArrayView) {
			throw new Error(`ArrayView.Values() setup failed at index ${unArrayIndex}.`);
		}
	}

	const itArrayValues = IntegerArrayView.Values();
	const FirstIteratorResult = itArrayValues.next();

	if (IntegerArrayView.Set(unUpdatedArrayIndex, nUpdatedIntegerValue) !== IntegerArrayView) {
		throw new Error("ArrayView.Values() live-write setup failed.");
	}

	const SecondIteratorResult = itArrayValues.next();
	const ThirdIteratorResult = itArrayValues.next();
	const CompletedIteratorResult = itArrayValues.next();
	const vecYieldedIteratorResults = [FirstIteratorResult, SecondIteratorResult, ThirdIteratorResult];
	const vecIteratedValues = [...IntegerArrayView];

	if (
		vecYieldedIteratorResults.some(IsUnexpectedIteratorResult)
		|| !CompletedIteratorResult.done
		|| (CompletedIteratorResult.value !== undefined)
		|| !itArrayValues.next().done
	) {
		throw new Error("ArrayView.Values() did not read each element live.");
	}

	if ((vecIteratedValues.length !== vecExpectedLiveValues.length) || !vecIteratedValues.every(IsExpectedLiveValue)) {
		throw new Error("ArrayView[Symbol.iterator]() did not use the values iterator.");
	}
} catch (OperationError) {
	vecArrayValueErrors.push(OperationError);
} finally {
	try {
		if ((typeof unStorageAddress === "bigint") && (unStorageAddress > 0n) && !Deallocate(unStorageAddress)) {
			throw new Error("ArrayView.Values() example allocation cleanup failed.");
		}
	} catch (CleanupError) {
		vecArrayValueErrors.push(CleanupError);
	}
}

if (vecArrayValueErrors.length === 1) {
	throw vecArrayValueErrors[0];
}

if (vecArrayValueErrors.length > 1) {
	throw new AggregateError(vecArrayValueErrors, "Memory helper example and allocation cleanup failed.");
}
```

### `BaseAddress.Add`

`BaseAddress.Add(nAddressOffset?)` applies the signed byte offset using [`Add()`](#add) and passes the result to the receiver's constructor. It returns a new borrowed view. An omitted or nullish offset defaults to `0n`. Overflow or underflow throws. The inherited implementation requires a constructor that accepts the address as its sole argument.

```js
const { Allocate, Deallocate } = require("memory");
const { BaseAddress } = require("memory/helpers");

const unAllocationByteCount = 16;
const unAddressOffset = 0x0Cn;
let unStorageAddress = 0n;
const vecAddressAdditionErrors = [];

try {
	unStorageAddress = Allocate(unAllocationByteCount);
	if ((typeof unStorageAddress !== "bigint") || (unStorageAddress <= 0n)) {
		throw new Error("BaseAddress.Add() example allocation failed.");
	}

	const BaseAddressView = new BaseAddress(unStorageAddress);
	const OffsetAddressView = BaseAddressView.Add(unAddressOffset);
	if (!(OffsetAddressView instanceof BaseAddress) || (OffsetAddressView === BaseAddressView)) {
		throw new Error("BaseAddress.Add() did not return the expected non-owning address.");
	}

	if ((BaseAddressView.Address !== unStorageAddress) || (OffsetAddressView.Address !== (unStorageAddress + unAddressOffset))) {
		throw new Error("BaseAddress.Add() returned an incorrect bigint address.");
	}
} catch (OperationError) {
	vecAddressAdditionErrors.push(OperationError);
} finally {
	try {
		if ((typeof unStorageAddress === "bigint") && (unStorageAddress > 0n) && !Deallocate(unStorageAddress)) {
			throw new Error("BaseAddress.Add() example allocation cleanup failed.");
		}
	} catch (CleanupError) {
		vecAddressAdditionErrors.push(CleanupError);
	}
}

if (vecAddressAdditionErrors.length === 1) {
	throw vecAddressAdditionErrors[0];
}

if (vecAddressAdditionErrors.length > 1) {
	throw new AggregateError(vecAddressAdditionErrors, "Memory helper example and allocation cleanup failed.");
}
```

### `BaseAddress.Address`

`BaseAddress.Address` is a read-only getter for the currently stored nonnegative `bigint`. The value fits the native address width and is `0n` when the view is null. It is a borrowed address. Before accessing memory through it, the caller must establish the range's lifetime and permissions.

```js
const { Allocate, Deallocate } = require("memory");
const { BaseAddress } = require("memory/helpers");

let unStorageAddress = 0n;
const vecAddressPropertyErrors = [];

try {
	unStorageAddress = Allocate(1);
	if ((typeof unStorageAddress !== "bigint") || (unStorageAddress <= 0n)) {
		throw new Error("BaseAddress.Address example allocation failed.");
	}

	const BaseAddressView = new BaseAddress(unStorageAddress);
	const unWrappedAddress = BaseAddressView.Address;
	if ((typeof unWrappedAddress !== "bigint") || (unWrappedAddress !== unStorageAddress)) {
		throw new Error("BaseAddress.Address did not contain the wrapped bigint address.");
	}
} catch (OperationError) {
	vecAddressPropertyErrors.push(OperationError);
} finally {
	try {
		if ((typeof unStorageAddress === "bigint") && (unStorageAddress > 0n) && !Deallocate(unStorageAddress)) {
			throw new Error("BaseAddress.Address example allocation cleanup failed.");
		}
	} catch (CleanupError) {
		vecAddressPropertyErrors.push(CleanupError);
	}
}

if (vecAddressPropertyErrors.length === 1) {
	throw vecAddressPropertyErrors[0];
}

if (vecAddressPropertyErrors.length > 1) {
	throw new AggregateError(vecAddressPropertyErrors, "Memory helper example and allocation cleanup failed.");
}
```

### `BaseAddress.HasAddress`

`BaseAddress.HasAddress()` returns `true` for a nonzero stored address and `false` for `0n`. The read-only `Null` getter returns the inverse. Both check the numeric address alone. The caller must establish the memory's validity before access.

```js
const { Allocate, Deallocate } = require("memory");
const { BaseAddress } = require("memory/helpers");

let unStorageAddress = 0n;
const vecAddressStateErrors = [];

try {
	unStorageAddress = Allocate(1);
	if ((typeof unStorageAddress !== "bigint") || (unStorageAddress <= 0n)) {
		throw new Error("BaseAddress.HasAddress() example allocation failed.");
	}

	const NullAddress = new BaseAddress(0n);
	const StorageAddress = new BaseAddress(unStorageAddress);
	if (
		(NullAddress.HasAddress() !== false)
		|| (NullAddress.Null !== true)
		|| (StorageAddress.HasAddress() !== true)
		|| (StorageAddress.Null !== false)
	) {
		throw new Error("BaseAddress.HasAddress() did not reflect the wrapped address state.");
	}
} catch (OperationError) {
	vecAddressStateErrors.push(OperationError);
} finally {
	try {
		if ((typeof unStorageAddress === "bigint") && (unStorageAddress > 0n) && !Deallocate(unStorageAddress)) {
			throw new Error("BaseAddress.HasAddress() example allocation cleanup failed.");
		}
	} catch (CleanupError) {
		vecAddressStateErrors.push(CleanupError);
	}
}

if (vecAddressStateErrors.length === 1) {
	throw vecAddressStateErrors[0];
}

if (vecAddressStateErrors.length > 1) {
	throw new AggregateError(vecAddressStateErrors, "Memory helper example and allocation cleanup failed.");
}
```

### `BaseAddress.Read`

`BaseAddress.Read(strDataType = "address", nAddressOffset = 0n)` uses the stored address as the base for [`Read()`](#read). It returns the JavaScript value for the selected type. Omitting the type or passing a nullish value reads one native address slot and returns a `bigint`. The caller must keep the entire accessed range readable during the call.

```js
const { Allocate, Deallocate } = require("memory");
const { BaseAddress, Type, WriteInt } = require("memory/helpers");

const unIntegerValueCount = 2;
const nExpectedIntegerValue = -24;
const unIntegerByteCount = Type.GetDataTypeSize(Type.Int);
const unSecondIntegerOffset = BigInt(unIntegerByteCount);
let unStorageAddress = 0n;
const vecAddressReadErrors = [];

try {
	unStorageAddress = Allocate(unIntegerByteCount * unIntegerValueCount);
	if ((typeof unStorageAddress !== "bigint") || (unStorageAddress <= 0n)) {
		throw new Error("BaseAddress.Read() example allocation failed.");
	}

	const BaseAddressView = new BaseAddress(unStorageAddress);
	if (!WriteInt(unStorageAddress, nExpectedIntegerValue, unSecondIntegerOffset) || (BaseAddressView.Read(Type.Int, unSecondIntegerOffset) !== nExpectedIntegerValue)) {
		throw new Error("BaseAddress.Read() did not return the value at the requested offset.");
	}
} catch (OperationError) {
	vecAddressReadErrors.push(OperationError);
} finally {
	try {
		if ((typeof unStorageAddress === "bigint") && (unStorageAddress > 0n) && !Deallocate(unStorageAddress)) {
			throw new Error("BaseAddress.Read() example allocation cleanup failed.");
		}
	} catch (CleanupError) {
		vecAddressReadErrors.push(CleanupError);
	}
}

if (vecAddressReadErrors.length === 1) {
	throw vecAddressReadErrors[0];
}

if (vecAddressReadErrors.length > 1) {
	throw new AggregateError(vecAddressReadErrors, "Memory helper example and allocation cleanup failed.");
}
```

### `BaseAddress.ReadAddress`

`BaseAddress.ReadAddress(nAddressOffset = 0n)` uses the stored address as the base for [`ReadAddress()`](#readaddress). It returns the value in one `ADDRESS_SIZE`-byte slot as a `bigint`, with `0n` for a null slot. The caller must keep the entire slot readable. The returned address borrows the referenced storage.

```js
const { Allocate, Deallocate } = require("memory");
const { ADDRESS_SIZE, Add, BaseAddress, WriteAddress } = require("memory/helpers");

const unTargetStorageByteCount = 1;
const unAllocationByteCount = ADDRESS_SIZE + unTargetStorageByteCount;
const unTargetStorageOffset = BigInt(ADDRESS_SIZE);
let unSlotAddress = 0n;
const vecAddressSlotReadErrors = [];

try {
	unSlotAddress = Allocate(unAllocationByteCount);
	if ((typeof unSlotAddress !== "bigint") || (unSlotAddress <= 0n)) {
		throw new Error("BaseAddress.ReadAddress() example allocation failed.");
	}

	const unTargetAddress = Add(unSlotAddress, unTargetStorageOffset);
	const AddressSlotView = new BaseAddress(unSlotAddress);
	if (!WriteAddress(unSlotAddress, unTargetAddress) || (AddressSlotView.ReadAddress() !== unTargetAddress)) {
		throw new Error("BaseAddress.ReadAddress() did not return the stored bigint address.");
	}
} catch (OperationError) {
	vecAddressSlotReadErrors.push(OperationError);
} finally {
	try {
		if ((typeof unSlotAddress === "bigint") && (unSlotAddress > 0n) && !Deallocate(unSlotAddress)) {
			throw new Error("BaseAddress.ReadAddress() example allocation cleanup failed.");
		}
	} catch (CleanupError) {
		vecAddressSlotReadErrors.push(CleanupError);
	}
}

if (vecAddressSlotReadErrors.length === 1) {
	throw vecAddressSlotReadErrors[0];
}

if (vecAddressSlotReadErrors.length > 1) {
	throw new AggregateError(vecAddressSlotReadErrors, "Memory helper example and allocation cleanup failed.");
}
```

### `BaseAddress.Subtract`

`BaseAddress.Subtract(nAddressOffset?)` applies the signed byte offset using [`Subtract()`](#subtract) and passes the result to the receiver's constructor. It returns a new borrowed view. An omitted or nullish offset defaults to `0n`. A negative offset moves toward higher addresses. Overflow or underflow throws. The inherited implementation requires a constructor that accepts the address as its sole argument.

```js
const { Allocate, Deallocate } = require("memory");
const { Add, BaseAddress } = require("memory/helpers");

const unAllocationByteCount = 16;
const unAddressOffset = 0x0Cn;
let unStorageAddress = 0n;
const vecAddressSubtractionErrors = [];

try {
	unStorageAddress = Allocate(unAllocationByteCount);
	if ((typeof unStorageAddress !== "bigint") || (unStorageAddress <= 0n)) {
		throw new Error("BaseAddress.Subtract() example allocation failed.");
	}

	const TailAddressView = new BaseAddress(Add(unStorageAddress, unAddressOffset));
	const BaseAddressView = TailAddressView.Subtract(unAddressOffset);
	if (!(BaseAddressView instanceof BaseAddress) || (BaseAddressView === TailAddressView)) {
		throw new Error("BaseAddress.Subtract() did not return a new wrapper.");
	}

	if ((TailAddressView.Address !== (unStorageAddress + unAddressOffset)) || (BaseAddressView.Address !== unStorageAddress)) {
		throw new Error("BaseAddress.Subtract() returned an incorrect bigint address.");
	}
} catch (OperationError) {
	vecAddressSubtractionErrors.push(OperationError);
} finally {
	try {
		if ((typeof unStorageAddress === "bigint") && (unStorageAddress > 0n) && !Deallocate(unStorageAddress)) {
			throw new Error("BaseAddress.Subtract() example allocation cleanup failed.");
		}
	} catch (CleanupError) {
		vecAddressSubtractionErrors.push(CleanupError);
	}
}

if (vecAddressSubtractionErrors.length === 1) {
	throw vecAddressSubtractionErrors[0];
}

if (vecAddressSubtractionErrors.length > 1) {
	throw new AggregateError(vecAddressSubtractionErrors, "Memory helper example and allocation cleanup failed.");
}
```

### `BaseAddress.toString`

`BaseAddress.toString()` returns a display string containing `0x` followed by the stored address in lowercase hexadecimal, without zero padding. A null view returns `"0x0"`. Use the `Address` getter when a native helper expects a `bigint`.

```js
const { Allocate, Deallocate } = require("memory");
const { BaseAddress } = require("memory/helpers");

let unStorageAddress = 0n;
const vecAddressTextErrors = [];

try {
	unStorageAddress = Allocate(1);
	if ((typeof unStorageAddress !== "bigint") || (unStorageAddress <= 0n)) {
		throw new Error("BaseAddress.toString() example allocation failed.");
	}

	const BaseAddressView = new BaseAddress(unStorageAddress);
	const strExpectedAddressText = `0x${unStorageAddress.toString(16)}`;
	if (BaseAddressView.toString() !== strExpectedAddressText) {
		throw new Error("BaseAddress.toString() returned an unexpected diagnostic string.");
	}
} catch (OperationError) {
	vecAddressTextErrors.push(OperationError);
} finally {
	try {
		if ((typeof unStorageAddress === "bigint") && (unStorageAddress > 0n) && !Deallocate(unStorageAddress)) {
			throw new Error("BaseAddress.toString() example allocation cleanup failed.");
		}
	} catch (CleanupError) {
		vecAddressTextErrors.push(CleanupError);
	}
}

if (vecAddressTextErrors.length === 1) {
	throw vecAddressTextErrors[0];
}

if (vecAddressTextErrors.length > 1) {
	throw new AggregateError(vecAddressTextErrors, "Memory helper example and allocation cleanup failed.");
}
```

### `BaseAddress.valueOf`

`BaseAddress.valueOf()` returns the stored `bigint`, including `0n` for a null view. JavaScript uses this method during numeric primitive conversion. For arithmetic that must stay within the native address width, use the view's `Add()` or `Subtract()` method.

```js
const { Allocate, Deallocate } = require("memory");
const { BaseAddress } = require("memory/helpers");

let unStorageAddress = 0n;
const vecAddressValueErrors = [];

try {
	unStorageAddress = Allocate(1);
	if ((typeof unStorageAddress !== "bigint") || (unStorageAddress <= 0n)) {
		throw new Error("BaseAddress.valueOf() example allocation failed.");
	}

	const BaseAddressView = new BaseAddress(unStorageAddress);
	const unPrimitiveAddress = BaseAddressView.valueOf();
	if ((typeof unPrimitiveAddress !== "bigint") || (unPrimitiveAddress !== unStorageAddress)) {
		throw new Error("BaseAddress.valueOf() did not expose the wrapped bigint address.");
	}
} catch (OperationError) {
	vecAddressValueErrors.push(OperationError);
} finally {
	try {
		if ((typeof unStorageAddress === "bigint") && (unStorageAddress > 0n) && !Deallocate(unStorageAddress)) {
			throw new Error("BaseAddress.valueOf() example allocation cleanup failed.");
		}
	} catch (CleanupError) {
		vecAddressValueErrors.push(CleanupError);
	}
}

if (vecAddressValueErrors.length === 1) {
	throw vecAddressValueErrors[0];
}

if (vecAddressValueErrors.length > 1) {
	throw new AggregateError(vecAddressValueErrors, "Memory helper example and allocation cleanup failed.");
}
```

### `BaseAddress.Write`

`BaseAddress.Write(strDataType, DataValue, nAddressOffset = 0n)` uses the stored address as the base for [`Write()`](#write). It returns `true` after storing the value. The selected type determines the accepted value and slot size. Invalid inputs or overflowing address arithmetic throw. The caller must keep the entire destination writable throughout the call.

```js
const { Allocate, Deallocate } = require("memory");
const { BaseAddress, ReadInt, Type } = require("memory/helpers");

const nExpectedIntegerValue = -42;
let unStorageAddress = 0n;
const vecAddressWriteErrors = [];

try {
	unStorageAddress = Allocate(Type.GetDataTypeSize(Type.Int));
	if ((typeof unStorageAddress !== "bigint") || (unStorageAddress <= 0n)) {
		throw new Error("BaseAddress.Write() example allocation failed.");
	}

	const BaseAddressView = new BaseAddress(unStorageAddress);
	if (!BaseAddressView.Write(Type.Int, nExpectedIntegerValue) || (ReadInt(unStorageAddress) !== nExpectedIntegerValue)) {
		throw new Error("BaseAddress.Write() did not store the supplied value.");
	}
} catch (OperationError) {
	vecAddressWriteErrors.push(OperationError);
} finally {
	try {
		if ((typeof unStorageAddress === "bigint") && (unStorageAddress > 0n) && !Deallocate(unStorageAddress)) {
			throw new Error("BaseAddress.Write() example allocation cleanup failed.");
		}
	} catch (CleanupError) {
		vecAddressWriteErrors.push(CleanupError);
	}
}

if (vecAddressWriteErrors.length === 1) {
	throw vecAddressWriteErrors[0];
}

if (vecAddressWriteErrors.length > 1) {
	throw new AggregateError(vecAddressWriteErrors, "Memory helper example and allocation cleanup failed.");
}
```

### `BaseAddress.WriteAddress`

`BaseAddress.WriteAddress(unStoredAddress, nAddressOffset = 0n)` uses the stored address as the base for [`WriteAddress()`](#writeaddress). It stores a nonnegative `bigint` in one `ADDRESS_SIZE`-byte slot and returns `true` on success. Use `0n` for a null stored address. The caller must keep the entire slot writable. Ownership of the target remains with the original owner.

```js
const { Allocate, Deallocate } = require("memory");
const { ADDRESS_SIZE, Add, BaseAddress, ReadAddress } = require("memory/helpers");

const unTargetStorageOffset = BigInt(ADDRESS_SIZE);
const unAllocationByteCount = ADDRESS_SIZE + 1;
let unSlotAddress = 0n;
const vecAddressSlotWriteErrors = [];

try {
	unSlotAddress = Allocate(unAllocationByteCount);
	if ((typeof unSlotAddress !== "bigint") || (unSlotAddress <= 0n)) {
		throw new Error("BaseAddress.WriteAddress() example allocation failed.");
	}

	const unTargetAddress = Add(unSlotAddress, unTargetStorageOffset);
	const AddressSlotView = new BaseAddress(unSlotAddress);
	if (!AddressSlotView.WriteAddress(unTargetAddress) || (ReadAddress(unSlotAddress) !== unTargetAddress)) {
		throw new Error("BaseAddress.WriteAddress() did not store the bigint target address.");
	}
} catch (OperationError) {
	vecAddressSlotWriteErrors.push(OperationError);
} finally {
	try {
		if ((typeof unSlotAddress === "bigint") && (unSlotAddress > 0n) && !Deallocate(unSlotAddress)) {
			throw new Error("BaseAddress.WriteAddress() example allocation cleanup failed.");
		}
	} catch (CleanupError) {
		vecAddressSlotWriteErrors.push(CleanupError);
	}
}

if (vecAddressSlotWriteErrors.length === 1) {
	throw vecAddressSlotWriteErrors[0];
}

if (vecAddressSlotWriteErrors.length > 1) {
	throw new AggregateError(vecAddressSlotWriteErrors, "Memory helper example and allocation cleanup failed.");
}
```

### `DataKey.AsArguments`

`DataKey.AsArguments(TypeManager, vecArgumentTypes)` validates each array entry using `Type.NormalizeDataType()` and returns a fresh `string[]` in the same order. A non-array input or an invalid native storage type raises `TypeError`. Pass `null` for `TypeManager` when calling this converter directly.

```js
const { DataKey, Type } = require("memory/helpers");

const vecDeclaredTypes = [Type.Address, Type.Int, Type.Float];
const vecReturnedTypes = DataKey.AsArguments(null, vecDeclaredTypes);

function IsExpectedType(strArgumentTypeName, unArgumentIndex) {
	return strArgumentTypeName === vecDeclaredTypes[unArgumentIndex];
}

if ((vecReturnedTypes === vecDeclaredTypes) || (vecReturnedTypes.length !== vecDeclaredTypes.length)) {
	throw new Error("DataKey.AsArguments() did not return a new argument list.");
}

if (!vecReturnedTypes.every(IsExpectedType)) {
	throw new Error("DataKey.AsArguments() did not preserve argument type names and order.");
}
```

### `DataKey.AsAttributeType`

`DataKey.AsAttributeType(TypeManager, strAttributeTypeName)` returns the original nonempty string. Known native storage types pass through `Type.NormalizeDataType()`. Other names are kept for custom type resolution. An empty string or a non-string value raises `TypeError`.

```js
const { DataKey, Type } = require("memory/helpers");

const strCustomTypeName = "PlayerInformation";
const strNativeType = DataKey.AsAttributeType(null, Type.UInt);
const strCustomType = DataKey.AsAttributeType(null, strCustomTypeName);
if ((strNativeType !== Type.UInt) || (strCustomType !== strCustomTypeName)) {
	throw new Error("DataKey.AsAttributeType() did not preserve the declared type semantics.");
}
```

### `DataKey.AsBoolean`

`DataKey.AsBoolean(TypeManager, BooleanValue)` returns a `boolean`. Boolean values pass through. The strings `"true"` and `"false"` are matched case-insensitively, with whitespace significant. Other values raise `TypeError`.

```js
const { DataKey } = require("memory/helpers");

const bEnabled = DataKey.AsBoolean(null, "TRUE");
const bDisabled = DataKey.AsBoolean(null, "false");
if ((bEnabled !== true) || (bDisabled !== false)) {
	throw new Error("DataKey.AsBoolean() did not parse case-insensitive boolean text.");
}
```

### `DataKey.AsConvention`

`DataKey.AsConvention(TypeManager, strCallingConvention)` uses [`NormalizeConvention()`](#normalizeconvention) to validate an exact `CALLING_CONVENTIONS` entry and return the original string. Other values raise `TypeError`.

```js
const { CALLING_CONVENTIONS, DataKey } = require("memory/helpers");

const strCallingConvention = "cdecl";
if (!CALLING_CONVENTIONS.includes(strCallingConvention)) {
	throw new Error("The current runtime does not expose the mandatory cdecl convention.");
}

if (DataKey.AsConvention(null, strCallingConvention) !== strCallingConvention) {
	throw new Error("DataKey.AsConvention() did not return the validated convention.");
}
```

### `DataKey.AsIdentifier`

`DataKey.AsIdentifier(TypeManager, FunctionIdentifier)` accepts a nonempty string or a nonnegative `bigint`. A string containing a literal space is converted to `\xNN` escapes if removing all whitespace leaves complete hexadecimal byte pairs. The conversion retains the spelling of each pair. Other strings and accepted `bigint` values pass through unchanged. Invalid inputs raise `TypeError`.

```js
const { DataKey } = require("memory/helpers");

const strSymbolName = "ExampleSymbol";
const strSignature = DataKey.AsIdentifier(null, "10 2A 30");
const strSymbol = DataKey.AsIdentifier(null, strSymbolName);
const unAddressIdentifier = 0x1000n;
const unReturnedAddressIdentifier = DataKey.AsIdentifier(null, unAddressIdentifier);

if (
	(strSignature !== "\\x10\\x2A\\x30")
	|| (strSymbol !== strSymbolName)
	|| (unReturnedAddressIdentifier !== unAddressIdentifier)
) {
	throw new Error("DataKey.AsIdentifier() did not preserve the identifier semantics.");
}
```

### `DataKey.AsInt64`

`DataKey.AsInt64(TypeManager, IntegerValue)` returns configuration metadata as a signed 64-bit `bigint`. It accepts a `bigint`, a safe-integer `number`, or a decimal or hexadecimal integer string. String input may have surrounding whitespace and an optional leading `+` or `-`. Malformed strings and unsupported input types raise `TypeError`. Unsafe or fractional numbers and results outside the signed 64-bit range raise `RangeError`. Pass the returned `bigint` to a native helper that expects a signed 64-bit value.

```js
const { DataKey } = require("memory/helpers");

const unInt64MagnitudeBitCount = 63n;
const unInt64SignBitValue = 1n << unInt64MagnitudeBitCount;
const nMinimumInt64Value = DataKey.AsInt64(null, "-0x8000000000000000");
const nMaximumInt64Value = DataKey.AsInt64(null, "0x7FFFFFFFFFFFFFFF");
const nNegativeOffset = DataKey.AsInt64(null, " -0x20 ");

if (
	(nMinimumInt64Value !== -unInt64SignBitValue)
	|| (nMaximumInt64Value !== (unInt64SignBitValue - 1n))
	|| (nNegativeOffset !== -0x20n)
) {
	throw new Error("DataKey.AsInt64() did not preserve signed 64-bit metadata.");
}
```

### `DataKey.AsInteger`

`DataKey.AsInteger(TypeManager, IntegerValue)` returns a safe-integer `number`. It truncates `number` inputs toward zero and converts in-range `bigint` values. It accepts decimal and hexadecimal strings with surrounding whitespace and an optional leading `+` or `-`. Invalid types or strings raise `TypeError`. A value that cannot be represented as a safe integer raises `RangeError`.

```js
const { DataKey } = require("memory/helpers");

const nHexadecimalValue = DataKey.AsInteger(null, "0x20");
const nDecimalValue = DataKey.AsInteger(null, "12");
const nTruncatedValue = DataKey.AsInteger(null, -7.75);
if ((nHexadecimalValue !== 32) || (nDecimalValue !== 12) || (nTruncatedValue !== -7)) {
	throw new Error("DataKey.AsInteger() did not convert external integer metadata.");
}
```

### `DataKey.AsReturnType`

`DataKey.AsReturnType(TypeManager, strReturnTypeName)` returns `"void"` when the name is omitted or `undefined`. For a nonempty string, it returns the original spelling, validating known native storage types through `Type.NormalizeDataType()`. An empty string or any other value raises `TypeError`.

```js
const { DataKey, Type } = require("memory/helpers");

const strCustomTypeName = "PlayerInformation";
const strNativeType = DataKey.AsReturnType(null, Type.Address);
const strCustomType = DataKey.AsReturnType(null, strCustomTypeName);
const strNoReturnType = DataKey.AsReturnType(null, undefined);
if ((strNativeType !== Type.Address) || (strCustomType !== strCustomTypeName) || (strNoReturnType !== "void")) {
	throw new Error("DataKey.AsReturnType() did not preserve the return-type semantics.");
}
```

### `DataKey.AsString`

`DataKey.AsString(TypeManager, ExternalValue)` returns `String(ExternalValue)`. For example, `64` becomes `"64"` and `null` becomes `"null"`. An object may run its own conversion code, and any exception from that conversion propagates.

```js
const { DataKey } = require("memory/helpers");

const strClassName = DataKey.AsString(null, "CBaseEntity");
const strConfiguredSize = DataKey.AsString(null, 64);
if ((strClassName !== "CBaseEntity") || (strConfiguredSize !== "64")) {
	throw new Error("DataKey.AsString() did not return the external string representation.");
}
```

### `MemberFunction.Call`

`MemberFunction.Call(...vecArgumentValues)` reads the current ABI metadata and invokes the native function synchronously. Supply exactly one value for each entry in `ArgumentTypes`. A count mismatch raises `RangeError`. Known native type names are canonicalized and passed in `{ Type, Value }` descriptors. Signed and unsigned 64-bit values retain their `bigint` representation. String-like argument types are marshaled as temporary native strings. Custom argument values pass through to the native call helper.

For native return types, `Call()` returns the JavaScript result of the native call. For a custom return type, it requires `TypeManager.Convert()` and uses it to convert the returned native address. The caller must keep native addresses valid during the call. In the example, the `CreateInterface` export takes a string and a return-code address under `cdecl`. Passing `0n` as the second value omits the return-code output.

```js
const { GetAllInterfaceNames, GetInterfaceRecord } = require("interfaces");
const { Convention } = require("memory");
const { MemberFunction, Type } = require("memory/helpers");
const { GetBinarySymbol } = require("memory/manager");

const strInterfaceName = GetAllInterfaceNames().find((strCandidateInterfaceName) => strCandidateInterfaceName.startsWith("ServerGameDLL"));
if (typeof strInterfaceName !== "string") {
	throw new Error("The current SDK does not expose a ServerGameDLL interface.");
}

const unCreateInterfaceAddress = GetBinarySymbol("server", "CreateInterface");
const InterfaceRecord = GetInterfaceRecord(strInterfaceName);

if ((typeof unCreateInterfaceAddress !== "bigint") || (unCreateInterfaceAddress <= 0n)) {
	throw new Error("CreateInterface could not be resolved in the server binary.");
}

if (
	(InterfaceRecord === null)
	|| !InterfaceRecord.Available
	|| (InterfaceRecord.Name !== strInterfaceName)
	|| (typeof InterfaceRecord.Address !== "bigint")
	|| (InterfaceRecord.Address <= 0n)
) {
	throw new Error(`The ${strInterfaceName} registry record is invalid.`);
}

const unRegisteredInterfaceAddress = InterfaceRecord.Address;
const CreateInterfaceFunction = new MemberFunction(null, Type.Address, unCreateInterfaceAddress, null, [Type.StringAddress, Type.Address], Convention.Cdecl);
const unInterfaceAddress = CreateInterfaceFunction.Call(strInterfaceName, 0n);
if (unInterfaceAddress !== unRegisteredInterfaceAddress) {
	throw new Error("MemberFunction.Call() returned the wrong ServerGameDLL address.");
}
```

### `Type.IsNativeDataType`

`Type.IsNativeDataType(strTypeName)` returns `true` for an exact own key of `TYPE_SIZES` and `false` for any other string. Non-string inputs raise `TypeError`.

```js
const { Type } = require("memory/helpers");

if ((Type.IsNativeDataType(Type.Address) !== true) || (Type.IsNativeDataType("PlayerInformation") !== false)) {
	throw new Error("Type.IsNativeDataType() did not distinguish native and custom types.");
}
```

### `Type.NormalizeDataType`

`Type.NormalizeDataType(strTypeName)` uses [`NormalizeDataType()`](#normalizedatatype) to validate an exact native storage type name and return it unchanged. Invalid inputs raise `TypeError`.

```js
const { Type } = require("memory/helpers");

if (Type.NormalizeDataType(Type.UInt) !== Type.UInt) {
	throw new Error("Type.NormalizeDataType() did not preserve the supported native type name.");
}
```

### `Type.GetDataTypeSize`

`Type.GetDataTypeSize(strTypeName)` returns the positive byte size of a native storage type for the running build. It uses [`GetDataTypeSize()`](#getdatatypesize), which raises `TypeError` for an invalid type name.

```js
const { Type } = require("memory/helpers");

const unIntegerByteCount = Type.GetDataTypeSize(Type.Int);
const unAddressByteCount = Type.GetDataTypeSize(Type.Address);
if ((unIntegerByteCount !== 4) || ![4, 8].includes(unAddressByteCount)) {
	throw new Error("Type.GetDataTypeSize() returned an unsupported native width.");
}
```
