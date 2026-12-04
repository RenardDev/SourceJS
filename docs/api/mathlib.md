# `require("mathlib")`

> AI navigation: the contents link to SDK availability, value storage, structure methods, and free functions.

The module exposes Source SDK math operations and JavaScript classes for vectors, angles, quaternions, planes, and matrices. Detached values store components in JavaScript. Address-backed values access the referenced native memory on component reads and writes. [JavaScript package](../../packages/sourcejs/mathlib.js) | [Native bindings](../../src/sourcejs/modules/ModuleBindings.cpp)

For the underlying memory contracts, see the related APIs. [Memory](memory.md) | [Memory helpers](memory-helpers.md) | [Memory manager](memory-manager.md)

## Contents

- [Import](#import)
- [Selected-SDK surface](#selected-sdk-surface)
- [Storage and ownership](#storage-and-ownership)
- [Shared structure API](#shared-structure-api)
- [Vector](#vector)
- [QAngle](#qangle)
- [Quaternion](#quaternion)
- [RadianEuler](#radianeuler)
- [Plane](#plane)
- [Matrix3x4](#matrix3x4)
- [VMatrix](#vmatrix)
- [Free vector functions](#free-vector-functions)
- [Free orientation functions](#free-orientation-functions)
- [Free matrix functions](#free-matrix-functions)
- [Strict inputs and errors](#strict-inputs-and-errors)

## Import

Import the required classes and functions from `mathlib`.

```js
const {
	Matrix3x4,
	Plane,
	QAngle,
	Quaternion,
	RadianEuler,
	Vector,
	VMatrix,
} = require("mathlib");
```

Each plugin context receives its own CommonJS module. An address-backed instance can refer to native memory shared by the engine.

## Selected-SDK surface

The package exposes the mandatory surface on every supported Source 1 SDK. Optional functions are present when the selected native binding supplies the corresponding operation. Check that the exported property is a function before calling an optional operation. The tables list the public and native names.

### Constants and classes

| Export | Meaning |
| --- | --- |
| `FLOAT_SIZE` | Native `sizeof(float)` in bytes. |
| `VECTOR_SIZE` | Native `sizeof(Vector)` in bytes. |
| `QANGLE_SIZE` | Native `sizeof(QAngle)` in bytes. |
| `QUATERNION_SIZE` | Native `sizeof(Quaternion)` in bytes. |
| `RADIAN_EULER_SIZE` | Native `sizeof(RadianEuler)` in bytes. |
| `PLANE_SIZE` | Native `sizeof(cplane_t)` in bytes. |
| `MATRIX3X4_SIZE` | Native `sizeof(matrix3x4_t)` in bytes. |
| `VMATRIX_SIZE` | Native `sizeof(VMatrix)` in bytes. |
| [`Vector`](#vector) | Three-component position, direction, or velocity value. |
| [`QAngle`](#qangle) | Pitch, yaw, and roll in degrees. |
| [`Quaternion`](#quaternion) | Four-component rotation quaternion. |
| [`RadianEuler`](#radianeuler) | Euler rotation in radians. |
| [`Plane`](#plane) | Live-compatible `cplane_t` normal, distance, type, and sign bits. |
| [`Matrix3x4`](#matrix3x4) | Three-row affine transform compatible with `matrix3x4_t`. |
| [`VMatrix`](#vmatrix) | Four-row Source matrix. |

All eight constants are positive safe integers from the native binding. At import, each class exposes its corresponding size as static `TYPE_SIZE` and registers that value with the memory module. Treat the writable, configurable `TYPE_SIZE` as metadata. The native layout and the registered size come from import-time values. [Registered object types](memory.md#registered-object-types)

### Mandatory operations

The package freezes its export object. Constructors and prototypes retain their own property attributes. The raw native module stays private to the package.

| Package export | Native binding | Contract |
| --- | --- | --- |
| `GetRandomVector(flMinimumComponent = 0, flMaximumComponent = 1)` | `CreateRandomVector` | Returns `{ X, Y, Z }` with independently randomized components. Bounds must be finite values representable as SDK floats. |
| `IsVectorZero(VectorValue, flTolerance = 0.01)` | `IsVectorZero` | Returns the boolean result of `Vector::IsZero` for the supplied tolerance. |
| `NegateVector(VectorValue)` | `NegateVector` | Returns a negated vector record. |
| `AddVector(FirstVector, SecondVector)` | `AddVectors` | Adds a vector-like or finite scalar right operand. |
| `SubtractVector(FirstVector, SecondVector)` | `SubtractVectors` | Subtracts a vector-like or finite scalar right operand. |
| `MultiplyVector(FirstVector, SecondVector)` | `MultiplyVectors` | Multiplies by a vector-like or finite scalar right operand. |
| `DivideVector(FirstVector, SecondVector)` | `DivideVectors` | Returns a vector record divided component-wise by a vector-like or scalar right operand. Supply divisors that remain nonzero as SDK floats. |
| `IsVectorLengthGreaterThan(VectorValue, flComparisonLength)` | `IsVectorLengthGreaterThan` | Uses the SDK's squared-length comparison. |
| `IsVectorLengthLessThan(VectorValue, flComparisonLength)` | `IsVectorLengthLessThan` | Uses the SDK's squared-length comparison. |

The following operations return records or scalar results from SDK geometry and transforms.

| Package export | Native binding | Contract |
| --- | --- | --- |
| `ConvertQAngleToVectors(QAngleValue)` | `GetDirectionVectorsFromAngle` | Returns separate vector records in `{ Forward, Right, Up }`. |
| `CalculateVectorCrossProduct(FirstVector, SecondVector)` | `ComputeVectorCrossProduct` | Returns the vector cross product. |
| `CalculateVectorDistance(FirstVector, SecondVector)` / `CalculateVectorDistanceSquared(FirstVector, SecondVector)` | `ComputeVectorDistance` / `ComputeVectorDistanceSquared` | Returns three-dimensional distance or its square. |
| `CalculateVectorDotProduct(FirstVector, SecondVector)` | `ComputeVectorDotProduct` | Returns the vector dot product. |
| `GetVectorLength(VectorValue)` / `GetVectorLengthSquared(VectorValue)` | `GetVectorLength` / `GetVectorLengthSquared` | Returns three-dimensional length or its square. |
| `GetVectorLength2D(VectorValue)` / `GetVectorLength2DSquared(VectorValue)` | `GetVectorLength2D` / `GetVectorLength2DSquared` | Returns horizontal length or its square. |
| `GetMaximumVector(FirstVector, SecondVector)` / `GetMinimumVector(FirstVector, SecondVector)` | `GetVectorMaximum` / `GetVectorMinimum` | Returns component-wise maximum or minimum values. |
| `MultiplyAndAddVector(FirstVector, SecondVector, flScalar)` | `MultiplyAddVectors` | Returns `FirstVector + SecondVector * flScalar`. |
| `NormalizeVector(VectorValue)` | `NormalizeVector` | Returns `{ X, Y, Z, Length }`, with normalized components and the original length. |
| `GetMatrix3x4Angles(Matrix3x4Value)` / `GetMatrix3x4Position(Matrix3x4Value)` | `GetMatrix3x4Angles` / `GetMatrix3x4Position` | Returns orientation or translation from a 3-by-4 matrix. |
| `CreateMatrix3x4FromAxes(XAxis, YAxis, ZAxis, Position)` | `CreateMatrix3x4FromAxes` | Builds a 3-by-4 matrix from its axes and position. |
| `ConvertVMatrixToMatrix3x4(VMatrixValue)` | `CreateMatrix3x4FromVMatrix` | Converts a 4-by-4 matrix to a 3-by-4 matrix. |
| `ConvertRadianEulerToQuaternion(RadianEulerValue)` | `ConvertRadianEulerToQuaternion` | Converts radians to a quaternion. |
| `ConvertQAngleToRadianEuler(QAngleValue)` / `ConvertQuaternionToRadianEuler(QuaternionValue)` | `ConvertQAngleToRadianEuler` / `ConvertQuaternionToRadianEuler` | Converts a QAngle or quaternion to radians. |
| `ConvertRadianEulerToQAngle(RadianEulerValue)` | `ConvertRadianEulerToQAngle` | Converts radians to a QAngle. |
| `GetVMatrixAngles(VMatrixValue)` / `GetVMatrixPosition(VMatrixValue)` | `GetVMatrixAngles` / `GetVMatrixPosition` | Returns orientation or translation from a 4-by-4 matrix. |
| `ConvertMatrix3x4ToVMatrix(Matrix3x4Value)` | `CreateVMatrixFromMatrix3x4` | Converts a 3-by-4 matrix to a 4-by-4 matrix. |
| `ConvertVectorToQAngle(VectorValue, PseudoUpVector = null)` | `GetAngleFromVector` | Converts a vector and optional pseudo-up vector to angles. |
| `GetVectorPerpendicularBasis(DirectionVector)` | `GetPerpendicularVectorsFromVector` | Returns the perpendicular vector records `{ Right, Up }`. |

The table below lists the documented public member names. Named component access reads or writes live native storage when attached; detached components hold local values.

| Class | Fields and members |
| --- | --- |
| [`Vector`](#vector) | `ComponentNames`, `Address`, `Values`, `X`, `Y`, `Z`. |
| [`QAngle`](#qangle) | `ComponentNames`, `Address`, `Values`, `X`, `Y`, `Z`. The components are pitch, yaw, and roll in degrees. |
| [`RadianEuler`](#radianeuler) | `ComponentNames`, `Address`, `Values`, `X`, `Y`, `Z`. The SDK order is roll, pitch, and yaw in radians. |
| [`Quaternion`](#quaternion) | `ComponentNames`, `Address`, `Values`, `X`, `Y`, `Z`, `W`. |
| [`Plane`](#plane) | `Address`, `Normal`, `Distance`, `Type`, `SignBits`. |
| [`Matrix3x4`](#matrix3x4), [`VMatrix`](#vmatrix) | `Address`, `RowCount`, `Values`. |
| `MatrixRow` | View returned by the matrix row accessors. Exposes `Matrix`, `RowIndex`, `GetMatrixRowComponent()`, `SetMatrixRowComponent()`, `ConvertMatrixRowToArray()`, and `[Symbol.iterator]()`. |

Check the native size metadata, then use the vector primitives to calculate and cancel a small velocity delta.

```js
const {
	FLOAT_SIZE,
	MATRIX3X4_SIZE,
	PLANE_SIZE,
	QANGLE_SIZE,
	QUATERNION_SIZE,
	RADIAN_EULER_SIZE,
	VECTOR_SIZE,
	VMATRIX_SIZE,
	AddVector,
	DivideVector,
	GetRandomVector,
	IsVectorLengthGreaterThan,
	IsVectorLengthLessThan,
	IsVectorZero,
	MultiplyVector,
	NegateVector,
	SubtractVector,
} = require("mathlib");

const vecNativeLayoutSizes = [
	["float", FLOAT_SIZE],
	["Vector", VECTOR_SIZE],
	["QAngle", QANGLE_SIZE],
	["Quaternion", QUATERNION_SIZE],
	["RadianEuler", RADIAN_EULER_SIZE],
	["cplane_t", PLANE_SIZE],
	["matrix3x4_t", MATRIX3X4_SIZE],
	["VMatrix", VMATRIX_SIZE],
];

for (const [strTypeName, unNativeSize] of vecNativeLayoutSizes) {
	if (!Number.isSafeInteger(unNativeSize) || (unNativeSize <= 0)) {
		throw new Error(`${strTypeName} has invalid native size ${unNativeSize}.`);
	}
}

const CurrentVelocity = { X: 120, Y: 40, Z: 0 };
const RandomSpread = GetRandomVector(-1, 1);
const AdjustedVelocity = AddVector(CurrentVelocity, RandomSpread);
const VelocityDelta = SubtractVector(AdjustedVelocity, CurrentVelocity);
const AmplifiedVelocityDelta = MultiplyVector(VelocityDelta, 2);
const RestoredVelocityDelta = DivideVector(AmplifiedVelocityDelta, 2);
const VelocityCancellation = AddVector(RestoredVelocityDelta, NegateVector(RestoredVelocityDelta));

if (!IsVectorZero(VelocityCancellation, 0.01)) {
	throw new Error("Native vector operations failed to cancel the velocity delta.");
}

if (!IsVectorLengthGreaterThan(CurrentVelocity, 100) || !IsVectorLengthLessThan(CurrentVelocity, 200)) {
	throw new Error("Current velocity is outside the expected movement range.");
}
```

### Remaining mandatory free functions

| Export | Result |
| --- | --- |
| `ConvertQAngleToVectors(QAngleValue)` | `{ Forward, Right, Up }` basis vectors. |
| `CalculateVectorCrossProduct(FirstVector, SecondVector)` | Cross-product vector record. |
| `CalculateVectorDistance(FirstVector, SecondVector)` | Three-dimensional distance. |
| `CalculateVectorDistanceSquared(FirstVector, SecondVector)` | Squared three-dimensional distance. |
| `CalculateVectorDotProduct(FirstVector, SecondVector)` | Dot product. |
| `GetVectorLength(VectorValue)` | Three-dimensional vector length. |
| `GetVectorLength2D(VectorValue)` | Horizontal vector length. |
| `GetVectorLength2DSquared(VectorValue)` | Squared horizontal length. |
| `GetVectorLengthSquared(VectorValue)` | Squared three-dimensional length. |
| `GetMaximumVector(FirstVector, SecondVector)` | Component-wise maximum vector record. |
| `GetMinimumVector(FirstVector, SecondVector)` | Component-wise minimum vector record. |
| `MultiplyAndAddVector(FirstVector, SecondVector, flScalar)` | `FirstVector + SecondVector * flScalar`. |
| `NormalizeVector(VectorValue)` | `{ X, Y, Z, Length }` with normalized components and original length. |
| `ConvertVectorToQAngle(VectorValue, PseudoUpVector = null)` | `{ X, Y, Z }` for a direction and optional pseudo-up vector, in pitch, yaw, and roll order. |
| `GetVectorPerpendicularBasis(DirectionVector)` | `{ Right, Up }` perpendicular basis. |
| `ConvertRadianEulerToQuaternion(RadianEulerValue)` | Quaternion record `{ X, Y, Z, W }`. |
| `ConvertQAngleToRadianEuler(QAngleValue)` | `{ X, Y, Z }` in roll, pitch, and yaw order in radians. |
| `ConvertQuaternionToRadianEuler(QuaternionValue)` | `{ X, Y, Z }` in roll, pitch, and yaw order in radians. |
| `ConvertRadianEulerToQAngle(RadianEulerValue)` | `{ X, Y, Z }` in pitch, yaw, and roll order in degrees. |
| `GetMatrix3x4Angles(Matrix3x4Value)` | `{ X, Y, Z }` with pitch, yaw, and roll from a 3-by-4 matrix. |
| `CreateMatrix3x4FromAxes(XAxis, YAxis, ZAxis, Position)` | Nested 3-by-4 matrix array. |
| `ConvertVMatrixToMatrix3x4(VMatrixValue)` | Nested 3-by-4 matrix array. |
| `GetMatrix3x4Position(Matrix3x4Value)` | Position vector record. |
| `GetVMatrixAngles(VMatrixValue)` | `{ X, Y, Z }` with pitch, yaw, and roll from a 4-by-4 matrix. |
| `ConvertMatrix3x4ToVMatrix(Matrix3x4Value)` | Nested 4-by-4 matrix array. |
| `GetVMatrixPosition(VMatrixValue)` | Position vector record. |

These free functions return plain records, arrays, or numbers. Use a class when you need structure methods, a reusable output object, or an address-backed view.

### Capability-conditioned operations

| Export or member | Capability behavior |
| --- | --- |
| `IsVectorWithinBox(VectorValue, MinimumCorner, MaximumCorner)` and `Vector.prototype.IsVectorWithinBox(FirstCorner, SecondCorner)` | Available with `Vector::WithinAABox`. Both return a boolean. |
| `InvalidateMatrix3x4(Matrix3x4Value)` and `Matrix3x4.prototype.InvalidateMatrix3x4()` | Available with `matrix3x4_t::Invalidate`. The free function returns the invalidated matrix array. The method updates the instance and returns `this`. |
| `CreateIdentityVMatrix()` and `VMatrix.prototype.SetIdentityVMatrix()` | Available with `VMatrix::Identity`. The free function returns a 4-by-4 identity array. The method writes identity into the instance and returns `this`. |

```js
const { CreateIdentityVMatrix, VMatrix } = require("mathlib");

if (typeof CreateIdentityVMatrix === "function") {
	const IdentityVMatrix = new VMatrix(CreateIdentityVMatrix());
	const vecIdentityMatrixRows = IdentityVMatrix.ConvertMatrixToArray();
	for (let unRowIndex = 0; unRowIndex < vecIdentityMatrixRows.length; ++unRowIndex) {
		const vecRow = vecIdentityMatrixRows[unRowIndex];
		for (let unColumnIndex = 0; unColumnIndex < vecRow.length; ++unColumnIndex) {
			const flExpectedComponentValue = (unRowIndex === unColumnIndex) ? 1 : 0;
			if (vecRow[unColumnIndex] !== flExpectedComponentValue) {
				throw new Error(`Identity mismatch at [${unRowIndex}][${unColumnIndex}].`);
			}
		}
	}
}
```

## Storage and ownership

### Detached values

Construction without a native address, `CopyMathStructure()`, and arithmetic methods that create a new value use JavaScript-owned component storage. These detached values have `Address` equal to `0n` and `HasMemoryAddress()` equal to `false`. A component write updates only their local storage.

```js
const { Vector } = require("mathlib");

const SpawnVector = new Vector(128, -64, 32);
const DestinationVector = SpawnVector.AddVector(new Vector(0, 0, 72));
if (SpawnVector.HasMemoryAddress() || DestinationVector.HasMemoryAddress()) {
	throw new Error("Detached vector unexpectedly uses native storage.");
}

if (!SpawnVector.IsMathStructureEqual([128, -64, 32]) || !DestinationVector.IsMathStructureEqual([128, -64, 104])) {
	throw new Error("Detached vector arithmetic produced incorrect components.");
}
```

### Address-backed values

`Type.CreateFromAddress(unAddress, unAddressOffset = 0)` borrows storage at a nonzero effective address. Pass a non-negative `bigint` address and a non-negative safe-integer byte offset. `CreateFromAddress(0n, 0)` returns a detached, zero-initialized value.

`memory.MakeObject(ObjectTypeValue, AddressLike, nAddressOffset = 0n)` invokes the registered constructor's address factory. Its address-like input and signed `bigint` offset follow the memory module's contract. [Memory API](memory.md)

Component access uses the memory helpers immediately. The caller must establish that the complete backing range is live, mapped, aligned, and accessible for the intended reads or writes.

```js
const { Allocate, Deallocate, MakeObject } = require("memory");
const { VECTOR_SIZE, Vector } = require("mathlib");

const unAllocatedMemoryAddress = Allocate(VECTOR_SIZE);
if ((typeof unAllocatedMemoryAddress !== "bigint") || (unAllocatedMemoryAddress <= 0n)) {
	throw new Error("Vector allocation returned an invalid address.");
}

const vecVectorErrors = [];
try {
	const PositionVector = Vector.CreateFromAddress(unAllocatedMemoryAddress);
	PositionVector.InitializeMathStructure(10, 20, 30);

	const SamePositionVector = MakeObject(Vector, unAllocatedMemoryAddress);
	SamePositionVector.Z += 18;
	if ((PositionVector.Address !== unAllocatedMemoryAddress) || (SamePositionVector.Address !== unAllocatedMemoryAddress) || !PositionVector.IsMathStructureEqual([10, 20, 48])) {
		throw new Error("Address-backed Vector views do not share live storage.");
	}
} catch (CaughtError) {
	vecVectorErrors.push(CaughtError);
} finally {
	try {
		if (!Deallocate(unAllocatedMemoryAddress)) {
			throw new Error("Vector allocation cleanup failed.");
		}
	} catch (CaughtError) {
		vecVectorErrors.push(CaughtError);
	}
}

if (vecVectorErrors.length === 1) {
	throw vecVectorErrors[0];
}

if (vecVectorErrors.length > 1) {
	throw new AggregateError(vecVectorErrors, "Vector initialization or allocation cleanup failed.");
}
```

The backing storage belongs to its entity, model, allocation, or SDK owner. Discard its views when that owner releases it, including after successful `Deallocate()`. The example attempts cleanup once. It preserves a single failure unchanged or aggregates the operation and cleanup failures in attempt order. A failed cleanup leaves the release result uncertain.

## Shared structure API

`Vector`, `QAngle`, `Quaternion`, and `RadianEuler` share scalar-structure operations. `Vector`, `QAngle`, and `RadianEuler` also share vector arithmetic. Named components and numeric indexes access the same components through the public members.

### Scalar structure members

| Member | Behavior |
| --- | --- |
| `constructor.TYPE_SIZE` | Writable, configurable byte-size metadata. Memory registration captures the initial size at import. |
| `Type.CreateMathStructureFromValue(...)` | Returns an existing instance unchanged or creates a detached value from the class's accepted inputs. An array-like input needs enough components. Named inputs require a recognized component, and missing named components default to zero. |
| `Type.CreateFromAddress(unAddress, unAddressOffset = 0)` | Creates a non-owning live view at a nonzero effective address, or a detached zero value at `0n`. |
| `Address` | Read-only `bigint` backing address, or `0n` for detached storage. |
| `ComponentNames` | Read-only getter returning the frozen component-name array. |
| `Values` | Read-only getter returning the mutable local array. Use the named components or `SetMathStructureComponent()` for validated writes to the active storage. Use `ConvertMathStructureToArray()` for a snapshot of the active components. |
| `GetMemoryAddress()` | Returns `Address`. |
| `HasMemoryAddress()` | Returns whether the object is address-backed. |
| `GetMathStructureComponent(unComponentIndex)` and `SetMathStructureComponent(unComponentIndex, flComponentValue)` | The getter returns a component number. The setter writes a finite component and returns `this`. |
| `ConvertMathStructureToArray()` | Returns the current components as a new array. |
| `CopyMathStructure()` | Returns a detached copy. Non-finite components fail constructor validation. |
| `CopyMathStructureFrom(StructureLike)` and `CopyMathStructureTo(TargetStructureOut)` | The former copies into the receiver and returns `this`. The latter requires a target instance of the receiver's type and returns that target. |
| `IsMathStructureValid()` | Returns whether every component is finite. |
| `InvalidateMathStructure()` | Writes `NaN` to every component and returns the receiver. |
| `IsMathStructureEqual(StructureLike)` | Compares every component exactly. |
| `[Symbol.iterator]()` | Iterates the current components in their declared order. |

Import checks that native float components match the host's `Float32Array` width. Detached components can retain JavaScript `number` precision. Native operations and address-backed floats use the SDK's single precision. Exact equality compares the resulting component values directly.

Address-backed component reads and writes pass signed BigInt byte offsets to the native memory API. `InvalidateMathStructure()` encodes native Float32 `NaN` bits and writes them as unsigned 32-bit storage, preserving the finite-only contract of ordinary `WriteFloat()` calls. Detached invalidation changes only the local component array.

Multi-component writes proceed in order. `CopyMathStructureFrom()` snapshots the source first. A later validation or memory-access failure can leave earlier destination components changed.

### Three-component arithmetic members

| Member | Behavior |
| --- | --- |
| `InitializeMathStructure(flX = 0, flY = 0, flZ = 0)` | Validates and replaces all components, then returns `this`. |
| `RandomizeMathStructure(flMinimumComponent = 0, flMaximumComponent = 1)` | Writes randomized SDK components and returns `this`. |
| `Length` | Live three-dimensional magnitude. Assignment scales components by the requested value divided by the current magnitude and throws for a zero-length value. |
| `LengthSquared` | Live squared magnitude. |
| `ClearMathStructure()` and `IsMathStructureZero(flTolerance = 0.01)` | Clear writes zeros and returns `this`. The test returns a boolean. |
| `NormalizeMathStructure()` and `GetNormalizedMathStructure()` | Normalizes in place and returns the old length, or returns a detached normalized copy. |
| `NegateMathStructure()` and `GetNegativeMathStructure()` | The first negates in place and returns `this`. The second returns a detached negated copy. |
| `AddVector(Operand)` / `AddScalar(flScalar)`, `SubtractVector(Operand)` / `SubtractScalar(flScalar)`, `MultiplyVector(Operand)` / `MultiplyScalar(flScalar)`, and `DivideVector(Operand)` / `DivideScalar(flScalar)` | Returns detached results for a vector-like or finite scalar operand. |
| `AddVectorInPlace(Operand)` / `AddScalarInPlace(flScalar)`, `SubtractVectorInPlace(Operand)` / `SubtractScalarInPlace(flScalar)`, `MultiplyVectorInPlace(Operand)` / `MultiplyScalarInPlace(flScalar)`, and `DivideVectorInPlace(Operand)` / `DivideScalarInPlace(flScalar)` | Applies a vector-like or finite scalar operation to the receiver and returns `this`. |

## Vector

### Construction and fields

| Member | Contract |
| --- | --- |
| [`new Vector(flX = 0, flY = 0, flZ = 0, unAddress = 0n)`](#vector) | Creates a detached value at `0n` or borrows storage at a nonzero `bigint` address. Use `Vector.CreateFromAddress()` to construct a view from an address and offset. |
| `Vector.TYPE_SIZE` | Initially equals `VECTOR_SIZE`. The memory registry captures that initial size. |
| `Vector.CreateMathStructureFromValue(VectorLike)` | Accepts a Vector, an array-like value with at least three elements, or an object exposing `X`, `Y`, or `Z`. Missing named components default to zero. |
| `Vector.CreateFromAddress(unAddress, unAddressOffset = 0)` | Creates a non-owning live view at a nonzero effective address, or a detached zero value at `0n`. |
| `X`, `Y`, `Z`, and `[0]`, `[1]`, `[2]` | Equivalent component accessors. Writes require finite numbers. Reads can expose invalidated or native non-finite values. |
| `CreateVector2DView()` | Returns a frozen object whose `X` and `Y` setters write through to this Vector. `ConvertVector2DToArray()` returns its current components. |
| `Length2D` and `Length2DSquared` | Live horizontal magnitude and squared magnitude. |

`Vector` includes every scalar-structure and three-component arithmetic member described above.

### Vector-specific methods

| Method | Result or mutation |
| --- | --- |
| `IsVectorLengthGreaterThan(flComparisonLength)` and `IsVectorLengthLessThan(flComparisonLength)` | Return the SDK's boolean squared-length comparison for a finite threshold. |
| `CalculateVectorDistance(OtherVector)` and `CalculateVectorDistanceSquared(OtherVector)` | Return the distance to another vector-like value or its square. |
| `SetVectorMultiplyAdd(FirstVector, SecondVector, flScalar)` | Replaces this Vector with `FirstVector + SecondVector * flScalar` and returns this Vector. |
| `CalculateVectorDotProduct(OtherVector)` | Returns the scalar dot product. |
| `CalculateVectorCrossProduct(OtherVector)` | Returns the cross product as a detached Vector. |
| `GetMinimumVector(OtherVector)` and `GetMaximumVector(OtherVector)` | Returns a detached component-wise minimum or maximum. |
| `ConvertVectorToQAngle(PseudoUpVector = null, AngleOut = null)` | Returns a new QAngle or fills and returns the supplied QAngle output. |
| `GetVectorPerpendicularBasis(RightVectorOut = null, UpVectorOut = null)` | Returns detached basis Vectors under `{ Right, Up }` and optionally copies them into output Vectors. |
| `IsVectorWithinBox(FirstCorner, SecondCorner)` | Optional SDK point-in-AABB test using this Vector as the point. The binding computes component-wise minima and maxima, so either corner order works. |

### Predict a moving position

Use detached arithmetic to predict a position while preserving both inputs. This example compares the result within a tolerance for Float32 rounding.

```js
const { Vector } = require("mathlib");

const CurrentPosition = new Vector(128, -64, 16);
const Velocity = new Vector(240, 0, 80);
const flFrameTimeSeconds = 1 / 30;
const flNativeMathTolerance = 0.0001;
const PredictedPosition = CurrentPosition.AddVector(Velocity.MultiplyScalar(flFrameTimeSeconds));
const vecExpectedPosition = [136, -64, 18.666666666666668];

if (!CurrentPosition.IsMathStructureEqual([128, -64, 16])) {
	throw new Error("Position prediction mutated its input.");
}

for (let unComponentIndex = 0; unComponentIndex < vecExpectedPosition.length; ++unComponentIndex) {
	if (Math.abs(PredictedPosition[unComponentIndex] - vecExpectedPosition[unComponentIndex]) > flNativeMathTolerance) {
		throw new Error(`Predicted component ${unComponentIndex} is incorrect.`);
	}
}

if ((Math.abs(Velocity.Length - Math.sqrt(64_000)) > flNativeMathTolerance) || (Velocity.Length2D !== 240)) {
	throw new Error("Velocity magnitude is incorrect.");
}
```

### Reuse output objects

Supply output objects when the results need to reach existing destinations, including address-backed views. Angle conversion returns the supplied QAngle. Basis generation returns separate detached vectors and copies their components into the supplied outputs.

```js
const { QAngle, Vector } = require("mathlib");

const flNativeMathTolerance = 0.0001;
const DirectionVector = new Vector(0, 1, 0);
const QAngleOutput = new QAngle();
const RightVectorOutput = new Vector();
const UpVectorOutput = new Vector();

const DirectionQAngle = DirectionVector.ConvertVectorToQAngle(null, QAngleOutput);
const PerpendicularBasis = DirectionVector.GetVectorPerpendicularBasis(RightVectorOutput, UpVectorOutput);

if ((DirectionQAngle !== QAngleOutput) || !PerpendicularBasis.Right.IsMathStructureEqual(RightVectorOutput) || !PerpendicularBasis.Up.IsMathStructureEqual(UpVectorOutput)) {
	throw new Error("Mathlib did not populate the requested output objects.");
}

if ((Math.abs(DirectionVector.CalculateVectorDotProduct(RightVectorOutput)) > flNativeMathTolerance) || (Math.abs(DirectionVector.CalculateVectorDotProduct(UpVectorOutput)) > flNativeMathTolerance)) {
	throw new Error("Generated basis vectors are not perpendicular to the direction.");
}
```

## QAngle

`QAngle` uses degrees in Source order: `X` is pitch, `Y` is yaw, and `Z` is roll. It includes every scalar-structure and three-component arithmetic member.

| Member | Contract |
| --- | --- |
| `new QAngle(flX = 0, flY = 0, flZ = 0, unAddress = 0n)` | Creates a detached angle at `0n` or borrows storage at a nonzero `bigint` address. |
| `QAngle.TYPE_SIZE` | Initially equals `QANGLE_SIZE`, which is captured by the memory registry at import. |
| `QAngle.CreateMathStructureFromValue(VectorLike)` | Inherited vector-like factory: accepts a QAngle, an array-like value with at least three elements, or an object exposing `X`, `Y`, or `Z`. Missing named components default to zero. |
| `QAngle.CreateFromAddress(unAddress, unAddressOffset = 0)` | Creates a non-owning live view at a nonzero effective address, or a detached zero value at `0n`. |
| `X`, `Y`, `Z`, and `[0]`, `[1]`, `[2]` | Equivalent writable pitch, yaw, and roll components. |
| `ConvertQAngleToVectors(ForwardVectorOut = null, RightVectorOut = null, UpVectorOut = null)` | Returns detached basis Vectors under `Forward`, `Right`, and `Up`, and optionally copies each one into a Vector output. |

```js
const { QAngle } = require("mathlib");

const flNativeMathTolerance = 0.0001;

const ViewAngles = new QAngle(-10, 90, 0);
const AngleBasis = ViewAngles.ConvertQAngleToVectors();
const ForwardVector = AngleBasis.Forward;
const RightVector = AngleBasis.Right;
const UpVector = AngleBasis.Up;

for (const DirectionVector of [ForwardVector, RightVector, UpVector]) {
	if (Math.abs(DirectionVector.Length - 1) > flNativeMathTolerance) {
		throw new Error("QAngle produced a non-unit basis vector.");
	}
}

if (
	(Math.abs(ForwardVector.CalculateVectorDotProduct(RightVector)) > flNativeMathTolerance) ||
	(Math.abs(ForwardVector.CalculateVectorDotProduct(UpVector)) > flNativeMathTolerance) ||
	(Math.abs(RightVector.CalculateVectorDotProduct(UpVector)) > flNativeMathTolerance)
) {
	throw new Error("QAngle basis vectors are not mutually perpendicular.");
}
```

## Quaternion

`Quaternion` uses the shared scalar-structure API for four components, with indexed and named access and iteration.

| Member | Contract |
| --- | --- |
| `new Quaternion(flX = 0, flY = 0, flZ = 0, flW = 0, unAddress = 0n)` | Creates a detached quaternion at `0n` or borrows storage at a nonzero `bigint` address. |
| `Quaternion.TYPE_SIZE` | Initially equals `QUATERNION_SIZE`, which is captured by the memory registry at import. |
| `Quaternion.CreateMathStructureFromValue(QuaternionLike)` | Accepts a Quaternion, RadianEuler, array-like value with at least four elements, or an object exposing at least one of `X`, `Y`, `Z`, or `W`. Missing named components default to zero. |
| `Quaternion.CreateFromAddress(unAddress, unAddressOffset = 0)` | Creates a non-owning live view at a nonzero effective address, or a detached zero value at `0n`. |
| `Quaternion.CreateQuaternionFromRadianEuler(RadianEulerLike)` | Creates a detached quaternion through the selected SDK conversion. |
| `X`, `Y`, `Z`, `W`, and `[0]` through `[3]` | Equivalent writable components. |

```js
const { QAngle, Quaternion, RadianEuler } = require("mathlib");

const flNativeMathTolerance = 0.0001;

const DegreeAngles = new QAngle(15, 45, 5);
const RadianAngles = new RadianEuler(DegreeAngles);
const RotationQuaternion = Quaternion.CreateQuaternionFromRadianEuler(RadianAngles);
const RestoredDegreeAngles = RadianEuler.CreateRadianEulerFromQuaternion(RotationQuaternion).ConvertRadianEulerToQAngle();

if (!RadianAngles.IsMathStructureValid() || !RotationQuaternion.IsMathStructureValid() || !RestoredDegreeAngles.IsMathStructureValid()) {
	throw new Error("Angle conversion produced non-finite components.");
}

for (let unComponentIndex = 0; unComponentIndex < DegreeAngles.ComponentNames.length; ++unComponentIndex) {
	if (Math.abs(RestoredDegreeAngles[unComponentIndex] - DegreeAngles[unComponentIndex]) > flNativeMathTolerance) {
		throw new Error(`Angle round trip changed component ${unComponentIndex}.`);
	}
}
```

## RadianEuler

`RadianEuler` uses roll, pitch, and yaw in radians for `X`, `Y`, and `Z`. The conversion methods handle both units and component order when converting a `QAngle`. The class includes the shared scalar and three-component arithmetic operations.

| Member | Contract |
| --- | --- |
| `new RadianEuler(Value = 0, flY = 0, flZ = 0, unAddress = 0n)` | Creates a detached value at `0n` or borrows storage at a nonzero `bigint` address. A QAngle or Quaternion first argument invokes the SDK conversion. |
| `RadianEuler.TYPE_SIZE` | Initially equals `RADIAN_EULER_SIZE`, which is captured by the memory registry at import. |
| `RadianEuler.CreateMathStructureFromValue(RadianEulerLike)` | Accepts a RadianEuler, QAngle, Quaternion, array-like value with at least three elements, or an object exposing `X`, `Y`, or `Z`. Missing named components default to zero. |
| `RadianEuler.CreateFromAddress(unAddress, unAddressOffset = 0)` | Creates a non-owning live view at a nonzero effective address, or a detached zero value at `0n`. |
| `RadianEuler.CreateRadianEulerFromQuaternion(QuaternionLike)` | Creates a detached RadianEuler through the selected SDK conversion. |
| `ConvertRadianEulerToQAngle()` | Returns a detached QAngle. |
| `X`, `Y`, `Z`, and `[0]`, `[1]`, `[2]` | Equivalent writable roll, pitch, and yaw components. |

Conversions use SDK rotation conventions. Equivalent angles can wrap or change representation, and Euler components can become non-unique at gimbal lock. This example compares one nonsingular orientation within a tolerance.

```js
const { QAngle, Quaternion, RadianEuler } = require("mathlib");

const flNativeMathTolerance = 0.0001;

const AimAngles = new QAngle(-5, 45, 0);
const RadianAngles = new RadianEuler(AimAngles);
const OrientationQuaternion = Quaternion.CreateQuaternionFromRadianEuler(RadianAngles);
const RestoredAngles = RadianEuler.CreateRadianEulerFromQuaternion(OrientationQuaternion).ConvertRadianEulerToQAngle();

if (!OrientationQuaternion.IsMathStructureValid()) {
	throw new Error("Quaternion conversion produced non-finite components.");
}

for (let unComponentIndex = 0; unComponentIndex < AimAngles.ComponentNames.length; ++unComponentIndex) {
	if (Math.abs(RestoredAngles[unComponentIndex] - AimAngles[unComponentIndex]) > flNativeMathTolerance) {
		throw new Error(`Quaternion pipeline changed angle component ${unComponentIndex}.`);
	}
}
```

## Plane

`Plane` models Source's `cplane_t` as a normal Vector, a plane equation offset, and two unsigned-byte classification fields. A point is in front when `Plane.Normal.CalculateVectorDotProduct(Point) - Plane.Distance` is positive. For a unit normal, `Distance` is the signed distance from the origin.

| Member | Contract |
| --- | --- |
| `new Plane(Normal = new Vector(), flDistance = 0, unType = 0, unSignBits = 0, unAddress = 0n)` | Creates a detached plane at `0n` or borrows storage at a nonzero `bigint` address. `flDistance` must be finite. `unType` and `unSignBits` must be integers from 0 through 255. |
| `Plane.TYPE_SIZE` | Initially equals `PLANE_SIZE`, which is captured by the memory registry at import. |
| `Plane.CreateMathStructureFromValue(PlaneLike)` | Returns an existing Plane or creates one from `{ Normal, Distance, Type, SignBits }`. |
| `Plane.CreateFromAddress(unAddress, unAddressOffset = 0)` | Borrows a `cplane_t` at a nonzero effective address or creates a detached zero value at `0n`. The caller owns backing-range safety and lifetime. |
| `Address` | Read-only `bigint` backing address, or `0n` for detached storage. |
| `GetMemoryAddress()` and `HasMemoryAddress()` | Exposes the BigInt backing address and whether the plane is memory-backed. |
| `Normal` | Local Vector for a detached plane, or a new wrapper over the same borrowed native Vector on each attached read. Assignment copies three components from a vector-like value. |
| `Distance` | Writable float at offset `VECTOR_SIZE` when attached. Writes require a finite number. Reads can expose invalidated or native non-finite values. |
| `Type` and `SignBits` | Detached or address-backed unsigned bytes after the SDK-sized Vector and distance fields. |
| `CopyPlane()` | Returns a detached Plane with the current values. Invalid fields fail constructor validation. |
| `CopyPlaneFrom(PlaneLike)` and `CopyPlaneTo(TargetPlaneOut)` | The former accepts a plane-like source, and the latter requires an existing Plane target. Both copy the four fields and return the destination. |
| `IsPlaneValid()` | Reports whether the normal and distance are finite and both byte fields are integers from 0 through 255. |
| `InvalidatePlane()` | Writes `NaN` into the normal and distance, clears both byte fields, and returns this Plane. |
| `IsPlaneEqual(PlaneLike)` | Performs exact component and scalar comparison. |

Use `Normal`, `Distance`, `Type`, and `SignBits` to access the active storage.

Native field access uses `bigint` byte offsets. `CopyPlaneFrom()` snapshots and validates the source before sequential writes. Address-backed invalidation writes native Float32 `NaN` bits through unsigned 32-bit storage and then clears the byte fields. A later write failure can leave earlier changes in place.

### Classify positions against a plane

This example classifies an origin relative to a horizontal plane at `z = 64`. The unit normal points upward, so the signed distance is the vertical displacement from the plane. An exact zero is classified as `"on"`.

```js
const { Plane, Vector } = require("mathlib");

const FloorPlane = new Plane(new Vector(0, 0, 1), 64, 2, 0);
const PlayerOrigin = new Vector(128, -32, 80);
const flSignedDistance = FloorPlane.Normal.CalculateVectorDotProduct(PlayerOrigin) - FloorPlane.Distance;

let strPlaneSide = "on";
if (flSignedDistance > 0) {
	strPlaneSide = "front";
} else if (flSignedDistance < 0) {
	strPlaneSide = "back";
}

if ((flSignedDistance !== 16) || (strPlaneSide !== "front")) {
	throw new Error("Plane classification produced an incorrect side or distance.");
}
```

### Edit a native plane in place

The caller owns the allocation returned by `Allocate()`. Both views borrow the same storage, so the second view observes each successful field write. Keep both views within the allocation's lifetime and release the storage with `Deallocate()`.

```js
const { Allocate, Deallocate } = require("memory");
const { PLANE_SIZE, Plane, Vector } = require("mathlib");

const unAllocatedPlaneAddress = Allocate(PLANE_SIZE);
if ((typeof unAllocatedPlaneAddress !== "bigint") || (unAllocatedPlaneAddress <= 0n)) {
	throw new Error("Plane allocation returned an invalid address.");
}

const vecPlaneErrors = [];
try {
	const CollisionPlane = Plane.CreateFromAddress(unAllocatedPlaneAddress);
	CollisionPlane.Normal = new Vector(0, 1, 0);
	CollisionPlane.Distance = 128;
	CollisionPlane.Type = 1;
	CollisionPlane.SignBits = 2;

	const ObservedPlane = Plane.CreateFromAddress(unAllocatedPlaneAddress);
	if (
		!ObservedPlane.IsPlaneEqual(new Plane(new Vector(0, 1, 0), 128, 1, 2))
		|| (ObservedPlane.Normal.GetMemoryAddress() !== unAllocatedPlaneAddress)
	) {
		throw new Error("Second Plane view did not observe the native writes.");
	}
} catch (CaughtError) {
	vecPlaneErrors.push(CaughtError);
} finally {
	try {
		if (!Deallocate(unAllocatedPlaneAddress)) {
			throw new Error("Plane allocation cleanup failed.");
		}
	} catch (CaughtError) {
		vecPlaneErrors.push(CaughtError);
	}
}

if (vecPlaneErrors.length === 1) {
	throw vecPlaneErrors[0];
}

if (vecPlaneErrors.length > 1) {
	throw new AggregateError(vecPlaneErrors, "Plane initialization or allocation cleanup failed.");
}
```

## Matrix3x4

`Matrix3x4` is Source's three-row affine transform. Each row has four float components. The fourth column carries translation. Constructors and component setters require finite numbers. Reads can expose non-finite values from native storage or invalidation. Detached matrices store their components in JavaScript. For an address-backed matrix, component getters and setters access native memory directly.

### Construction and fields

| Member | Contract |
| --- | --- |
| `new Matrix3x4(...vecArgumentsList)` | Accepts no arguments for a detached zero matrix, one matrix-like value, four axis and position objects in `XAxis`, `YAxis`, `ZAxis`, `Position` order, or at least 12 finite row-major components. A matrix-like value may supply exactly three rows of at least four components each, a flat array-like value of at least 12 components, or `ConvertMatrixToArray()` returning a supported value. Construction uses the first four components of each row or the first 12 flat components. |
| `Matrix3x4.TYPE_SIZE` | Initially equals `MATRIX3X4_SIZE`, which is captured by the memory registry at import. |
| `Matrix3x4.CreateMathStructureFromValue(MatrixLike)` | Returns a detached copy of a 3-by-4 matrix-like value. |
| `Matrix3x4.CreateFromAddress(unAddress, unAddressOffset = 0)` | Creates a non-owning `matrix3x4_t` view at a nonzero effective address, or a detached zero value at `0n`; backing-range safety and lifetime remain the caller's responsibility. |
| `Address` | Read-only `bigint` backing address, or `0n` for detached storage. |
| `RowCount` | Read-only number `3`. |
| `GetMemoryAddress()` and `HasMemoryAddress()` | Exposes the BigInt backing address and whether the matrix is memory-backed. |
| `Values` | Read-only getter returning the mutable JavaScript array of 12 row-major components. On an attached matrix this array is independent of native memory. Use `SetMatrixComponent()` for validated writes in either storage mode and `ConvertMatrixToArray()` to snapshot the active components. |
| `[0]`, `[1]`, `[2]` | Returns a live matrix-row view. |
| `Position` | Read-only getter returning a detached Vector extracted by the selected SDK; changing it does not write the matrix. |
| `Angles` | Read-only getter returning a detached QAngle extracted by the selected SDK; changing it does not write the matrix. |

### Matrix methods

| Method | Contract |
| --- | --- |
| `GetMatrixComponentOffset(unRowIndex, unColumnIndex)` | Validates the indexes and returns the row-major component index. Native reads and writes scale the index by the float size and use a `bigint` byte offset. |
| `GetMatrixComponent(unRowIndex, unColumnIndex)` | Reads one detached or native float component. |
| `SetMatrixComponent(unRowIndex, unColumnIndex, flComponentValue)` | Writes one finite component and returns this matrix. |
| `GetMatrix3x4Row(unRowIndex)` and inherited `GetMatrixRow(unRowIndex)` | Allocates and returns a new live row view on every call. |
| `ConvertMatrixToArray()` | Returns a detached nested 3-by-4 array. |
| `CopyMatrix3x4From(MatrixLike)` / `CopyMatrix3x4To(TargetMatrixOut)` and inherited `CopyMathStructureFrom(MatrixLike)` / `CopyMathStructureTo(TargetMatrixOut)` | Copies 12 components and returns the destination. `From` converts an accepted source. `CopyMatrix3x4To()` requires a `Matrix3x4` target; inherited `CopyMathStructureTo()` requires an instance of the receiver's constructor, which differs for subclasses. |
| `CopyMathStructure()` | Returns a detached Matrix3x4. |
| `IsMathStructureValid()` | Reports whether every component is finite. |
| `IsMatrixEqual(MatrixLike)` | Performs exact component comparison. |
| `[Symbol.iterator]()` | Iterates live matrix-row views. |
| `SetMatrix3x4Axes(XAxis, YAxis, ZAxis, Position)` | Rebuilds this matrix through the selected SDK and returns this matrix. |
| `InvalidateMatrix3x4()` | Optional selected-SDK method that invalidates all components in place and returns this matrix. Validates the SDK result before writing; attached matrices store its Float32 bit patterns through unsigned integer writes with BigInt byte offsets, preserving non-finite values rejected by ordinary float setters. |

Numeric matrix indexes and the two row getters each produce a new wrapper with writable `Matrix` and `RowIndex` properties. Changing either property retargets the wrapper. Numeric indexes `[0]` through `[3]` and `GetMatrixRowComponent(unColumnIndex)` read active components. Index assignment and `SetMatrixRowComponent(unColumnIndex, flComponentValue)` write to the referenced matrix. The setter method returns the row wrapper. Iteration reads components as it advances. `ConvertMatrixRowToArray()` takes a detached snapshot. An address-backed row borrows its matrix's allocation and must be used within that allocation's lifetime.

`CopyMathStructureFrom()` snapshots and validates all source components before writing the destination sequentially. Attached copying, axis replacement, and invalidation are not atomic; a later native write can fail after earlier components changed. The read-only matrix getters cannot be replaced by assignment, and mutating a detached `Position` or `Angles` result does not update matrix storage.

### Build and edit an affine transform

Construct a detached transform from the identity axes and a translation. Assigning to row `2`, column `3` replaces the Z translation through a live row view. The SDK extracts the updated position and zero angles from the result.

```js
const { Matrix3x4, Vector } = require("mathlib");

const flNativeMathTolerance = 0.0001;

const Transform = new Matrix3x4(new Vector(1, 0, 0), new Vector(0, 1, 0), new Vector(0, 0, 1), new Vector(128, -64, 32));
Transform[2][3] = 48;

const vecExpectedRow = [0, 0, 1, 48];
const vecTransformRow = Transform.GetMatrix3x4Row(2).ConvertMatrixRowToArray();

function IsExpectedRowComponent(flComponentValue, unComponentIndex) {
	return flComponentValue === vecExpectedRow[unComponentIndex];
}

if (!Transform.Position.IsMathStructureEqual([128, -64, 48]) || !vecTransformRow.every(IsExpectedRowComponent)) {
	throw new Error("Affine transform position or row mutation is incorrect.");
}

if (!Transform.Angles.IsMathStructureZero(flNativeMathTolerance)) {
	throw new Error("Identity axes produced nonzero angles.");
}
```

### Write through a native `matrix3x4_t`

Allocate `MATRIX3X4_SIZE` bytes and initialize the matrix through a borrowed view before reading any components. `SetMatrix3x4Axes()` fills the transform and `SetMatrixComponent()` replaces the X translation. The second view checks the result before the caller frees the shared allocation.

```js
const { Allocate, Deallocate } = require("memory");
const { MATRIX3X4_SIZE, Matrix3x4, Vector } = require("mathlib");

const unAllocatedMatrixAddress = Allocate(MATRIX3X4_SIZE);
if ((typeof unAllocatedMatrixAddress !== "bigint") || (unAllocatedMatrixAddress <= 0n)) {
	throw new Error("Matrix3x4 allocation returned an invalid address.");
}

const vecMatrixErrors = [];
try {
	const Transform = Matrix3x4.CreateFromAddress(unAllocatedMatrixAddress);
	const AxesResult = Transform.SetMatrix3x4Axes(new Vector(1, 0, 0), new Vector(0, 1, 0), new Vector(0, 0, 1), new Vector(16, 32, 64));
	const WriteResult = Transform.SetMatrixComponent(0, 3, 24);

	const ObservedTransform = Matrix3x4.CreateFromAddress(unAllocatedMatrixAddress);
	if (
		(AxesResult !== Transform)
		|| (WriteResult !== Transform)
		|| !ObservedTransform.Position.IsMathStructureEqual([24, 32, 64])
	) {
		throw new Error("Native Matrix3x4 write-through failed.");
	}
} catch (CaughtError) {
	vecMatrixErrors.push(CaughtError);
} finally {
	try {
		if (!Deallocate(unAllocatedMatrixAddress)) {
			throw new Error("Matrix3x4 allocation cleanup failed.");
		}
	} catch (CaughtError) {
		vecMatrixErrors.push(CaughtError);
	}
}

if (vecMatrixErrors.length === 1) {
	throw vecMatrixErrors[0];
}

if (vecMatrixErrors.length > 1) {
	throw new AggregateError(vecMatrixErrors, "Matrix3x4 initialization or allocation cleanup failed.");
}
```

When a plugin supports multiple SDKs, check for `InvalidateMatrix3x4()` before calling it. This example verifies in-place invalidation on a detached matrix.

```js
const { Matrix3x4 } = require("mathlib");

const Transform = new Matrix3x4();
if (typeof Transform.InvalidateMatrix3x4 === "function") {
	if ((Transform.InvalidateMatrix3x4() !== Transform) || Transform.IsMathStructureValid()) {
		throw new Error("Matrix3x4 invalidation did not update the receiver.");
	}
}
```

## VMatrix

`VMatrix` is a four-row, four-column Source transform. It shares the live component and row-view behavior of `Matrix3x4`, adding conversion between the two matrix formats.

### Construction and fields

| Member | Contract |
| --- | --- |
| `new VMatrix(...vecArgumentsList)` | Accepts no arguments for a detached zero matrix, one `Matrix3x4` for native conversion, one matrix-like value, or at least 16 finite row-major components. A matrix-like value can supply exactly four rows of at least four components each, a flat array-like value of at least 16 components, or `ConvertMatrixToArray()` returning a supported value. Construction uses the first four components of each row or the first 16 flat components. |
| `VMatrix.TYPE_SIZE` | Initially equals `VMATRIX_SIZE`, which is captured by the memory registry at import. |
| `VMatrix.CreateMathStructureFromValue(MatrixLike)` | Returns a detached 4-by-4 copy; a Matrix3x4 input is first converted through the selected SDK. |
| `VMatrix.CreateFromAddress(unAddress, unAddressOffset = 0)` | Creates a non-owning `VMatrix` view at a nonzero effective address, or a detached zero value at `0n`; backing-range safety and lifetime remain the caller's responsibility. |
| `Address` | Read-only `bigint` backing address, or `0n` for detached storage. |
| `RowCount` | Read-only number `4`. |
| `GetMemoryAddress()` and `HasMemoryAddress()` | Exposes the BigInt backing address and whether the matrix is memory-backed. |
| `Values` | Read-only getter returning the mutable JavaScript array of 16 row-major components. On an attached matrix this array is independent of native memory. Use `SetMatrixComponent()` for validated writes in either storage mode and `ConvertMatrixToArray()` to snapshot the active components. |
| `[0]` through `[3]` | Returns a live matrix-row view with four indexed components. |
| `Position` | Read-only getter returning a detached Vector extracted by the selected SDK; changing it does not write the matrix. |
| `Angles` | Read-only getter returning a detached QAngle extracted by the selected SDK; changing it does not write the matrix. |

### Matrix methods

| Method | Contract |
| --- | --- |
| `GetMatrixComponentOffset(unRowIndex, unColumnIndex)` | Validates the indexes and returns the row-major component index. Native reads and writes scale the index by the float size and use a `bigint` byte offset. |
| `GetMatrixComponent(unRowIndex, unColumnIndex)` | Reads one detached or native component. |
| `SetMatrixComponent(unRowIndex, unColumnIndex, flComponentValue)` | Writes one finite component and returns this matrix. |
| `GetVMatrixRow(unRowIndex)` and inherited `GetMatrixRow(unRowIndex)` | Allocates and returns a new live row view on every call. |
| `ConvertMatrixToArray()` | Returns a detached nested 4-by-4 array. |
| `CopyVMatrixFrom(MatrixLike)` / `CopyVMatrixTo(TargetMatrixOut)` and inherited `CopyMathStructureFrom(MatrixLike)` / `CopyMathStructureTo(TargetMatrixOut)` | Copies 16 components and returns the destination. `From` converts an accepted source. `CopyVMatrixTo()` requires a `VMatrix` target; inherited `CopyMathStructureTo()` requires an instance of the receiver's constructor, which differs for subclasses. |
| `CopyMathStructure()` | Returns a detached VMatrix. |
| `IsMathStructureValid()` | Reports whether every component is finite. |
| `IsMatrixEqual(MatrixLike)` | Performs exact component comparison. |
| `[Symbol.iterator]()` | Iterates live matrix-row views. |
| `SetVMatrixFromMatrix3x4(MatrixLike)` | Accepts a `Matrix3x4` or a compatible 3-by-4 matrix-like source. Converts through the selected SDK, copies the result into this matrix, and returns this matrix. |
| `ConvertVMatrixToMatrix3x4()` | Returns a detached `Matrix3x4` conversion. |
| `SetIdentityVMatrix()` | Available when the selected SDK exposes `CreateIdentityVMatrix()`. Copies the identity matrix into this matrix and returns this matrix. |

Rows expose the [same access and lifetime contract as `Matrix3x4` rows](#matrix-methods). A copy, conversion into an existing matrix, or identity reset validates the source and writes components sequentially. In native storage, a write failure can leave earlier component writes in place.

### Convert an affine transform

Convert an affine transform into a 4-by-4 matrix with homogeneous row `[0, 0, 0, 1]`. After editing the Z translation through a live row, convert back to obtain a detached `Matrix3x4` with the updated position.

```js
const { Matrix3x4, VMatrix, Vector } = require("mathlib");

const EntityTransform = new Matrix3x4(new Vector(1, 0, 0), new Vector(0, 1, 0), new Vector(0, 0, 1), new Vector(256, 128, 32));
const WorldTransform = new VMatrix(EntityTransform);
WorldTransform[2][3] = 48;

const UpdatedEntityTransform = WorldTransform.ConvertVMatrixToMatrix3x4();
const vecBottomRow = WorldTransform.GetVMatrixRow(3).ConvertMatrixRowToArray();
const vecExpectedBottomRow = [0, 0, 0, 1];

function IsExpectedBottomRowComponent(flComponentValue, unComponentIndex) {
	return flComponentValue === vecExpectedBottomRow[unComponentIndex];
}

if (!UpdatedEntityTransform.Position.IsMathStructureEqual([256, 128, 48])) {
	throw new Error("VMatrix conversion lost the edited translation.");
}

if (!vecBottomRow.every(IsExpectedBottomRowComponent)) {
	throw new Error("Affine VMatrix has an invalid homogeneous row.");
}
```

### Reuse native matrix storage

Allocate `VMATRIX_SIZE` bytes and initialize the borrowed view with an affine transform. Replace one translation component, then read the updated position through a second view before freeing the allocation.

```js
const { Allocate, Deallocate } = require("memory");
const { VMATRIX_SIZE, Matrix3x4, VMatrix, Vector } = require("mathlib");

const unAllocatedVMatrixAddress = Allocate(VMATRIX_SIZE);
if ((typeof unAllocatedVMatrixAddress !== "bigint") || (unAllocatedVMatrixAddress <= 0n)) {
	throw new Error("VMatrix allocation returned an invalid address.");
}

const vecVMatrixErrors = [];
try {
	const WorldTransform = VMatrix.CreateFromAddress(unAllocatedVMatrixAddress);
	const AffineTransform = new Matrix3x4(new Vector(1, 0, 0), new Vector(0, 1, 0), new Vector(0, 0, 1), new Vector(64, 96, 128));
	const ConversionResult = WorldTransform.SetVMatrixFromMatrix3x4(AffineTransform);
	const WriteResult = WorldTransform.SetMatrixComponent(2, 3, 144);

	const ObservedTransform = VMatrix.CreateFromAddress(unAllocatedVMatrixAddress);
	if (
		(ConversionResult !== WorldTransform)
		|| (WriteResult !== WorldTransform)
		|| !ObservedTransform.Position.IsMathStructureEqual([64, 96, 144])
	) {
		throw new Error("Native VMatrix storage did not preserve the affine transform.");
	}
} catch (CaughtError) {
	vecVMatrixErrors.push(CaughtError);
} finally {
	try {
		if (!Deallocate(unAllocatedVMatrixAddress)) {
			throw new Error("VMatrix allocation cleanup failed.");
		}
	} catch (CaughtError) {
		vecVMatrixErrors.push(CaughtError);
	}
}

if (vecVMatrixErrors.length === 1) {
	throw vecVMatrixErrors[0];
}

if (vecVMatrixErrors.length > 1) {
	throw new AggregateError(vecVMatrixErrors, "VMatrix initialization or allocation cleanup failed.");
}
```

When a plugin targets multiple SDK branches, check for `SetIdentityVMatrix()` before calling it. This example verifies all 16 components and the returned receiver.

```js
const { VMatrix } = require("mathlib");

const unMatrixColumnCount = 4;
const Transform = new VMatrix();
if (typeof Transform.SetIdentityVMatrix === "function") {
	if (Transform.SetIdentityVMatrix() !== Transform) {
		throw new Error("SetIdentityVMatrix() did not return its receiver.");
	}

	for (let unRowIndex = 0; unRowIndex < Transform.RowCount; ++unRowIndex) {
		for (let unColumnIndex = 0; unColumnIndex < unMatrixColumnCount; ++unColumnIndex) {
			const flExpectedComponentValue = (unRowIndex === unColumnIndex) ? 1 : 0;
			if (Transform.GetMatrixComponent(unRowIndex, unColumnIndex) !== flExpectedComponentValue) {
				throw new Error(`Identity mismatch at [${unRowIndex}][${unColumnIndex}].`);
			}
		}
	}
}
```

## Free vector functions

The free functions use the selected SDK. They return vector components in plain `{ X, Y, Z }` records. Pass a record to `Vector.CreateMathStructureFromValue(VectorLike)` to use `Vector` methods on the result.

The arithmetic functions accept a vector-like first operand. A finite numeric second operand applies the same operation to each component. A vector-like second operand supplies the corresponding component for each operation. Free functions that return angles use `{ X, Y, Z }` for pitch, yaw, and roll in degrees.

| Function | Contract |
| --- | --- |
| `AddVector(FirstVector, SecondVector)` | Returns the component-wise sum as a vector record. |
| `SubtractVector(FirstVector, SecondVector)` | Subtracts each right operand component from its left counterpart and returns a vector record. |
| `MultiplyVector(FirstVector, SecondVector)` | Returns the component-wise product as a vector record. |
| `DivideVector(FirstVector, SecondVector)` | Returns the component-wise quotient as a vector record. Supply nonzero divisor components and keep the result within the SDK's float range. |
| `GetRandomVector(flMinimumComponent = 0, flMaximumComponent = 1)` | Returns a vector record whose components are independently randomized between the supplied finite bounds. |
| `NegateVector(VectorValue)` | Returns a negated vector record. |
| `IsVectorZero(VectorValue, flTolerance = 0.01)` | Reports whether every component is within the requested tolerance of zero. |
| `IsVectorLengthGreaterThan(VectorValue, flComparisonLength)` | Compares the three-dimensional length with a finite threshold. |
| `IsVectorLengthLessThan(VectorValue, flComparisonLength)` | Compares the three-dimensional length with a finite threshold. |
| `GetVectorLength(VectorValue)` and `GetVectorLengthSquared(VectorValue)` | Returns the three-dimensional magnitude or squared magnitude. |
| `GetVectorLength2D(VectorValue)` and `GetVectorLength2DSquared(VectorValue)` | Returns the horizontal magnitude or squared magnitude. |
| `NormalizeVector(VectorValue)` | Returns normalized `X`, `Y`, and `Z` components plus the original magnitude under `Length`. |
| `CalculateVectorDotProduct(FirstVector, SecondVector)` | Returns the scalar dot product. |
| `CalculateVectorCrossProduct(FirstVector, SecondVector)` | Returns a perpendicular vector record. |
| `CalculateVectorDistance(FirstVector, SecondVector)` and `CalculateVectorDistanceSquared(FirstVector, SecondVector)` | Returns separation or squared separation. |
| `MultiplyAndAddVector(FirstVector, SecondVector, flScalar)` | Returns `FirstVector + SecondVector * flScalar`. |
| `GetMinimumVector(FirstVector, SecondVector)` and `GetMaximumVector(FirstVector, SecondVector)` | Returns the component-wise minimum or maximum record. |
| `ConvertQAngleToVectors(QAngleValue)` | Returns vector records under `Forward`, `Right`, and `Up` from a QAngle-like value. |
| `ConvertVectorToQAngle(VectorValue, PseudoUpVector = null)` | Returns the angle record for the direction. A vector-like `PseudoUpVector` resolves roll using that up reference. Passing `null` or omitting it uses the SDK's direction-only conversion. |
| `GetVectorPerpendicularBasis(DirectionVector)` | Returns perpendicular records under `Right` and `Up` for a forward direction. |
| `IsVectorWithinBox(VectorValue, MinimumCorner, MaximumCorner)` | Optional selected-SDK point-in-axis-aligned-box test. Each axis uses the lower and upper component values of the two supplied corners. |

### Inspect displacement and direction

Subtract the muzzle position from the target position to obtain displacement. The 2D functions measure only the X and Y components. Normalization returns the full original length alongside the normalized components.

```js
const {
	CalculateVectorCrossProduct,
	CalculateVectorDistance,
	CalculateVectorDistanceSquared,
	CalculateVectorDotProduct,
	GetVectorLength,
	GetVectorLength2D,
	GetVectorLength2DSquared,
	GetVectorLengthSquared,
	NormalizeVector,
	SubtractVector,
	Vector,
} = require("mathlib");

const flNativeMathTolerance = 0.0001;
const flExpectedLengthSquared = 47104;
const flExpectedHorizontalLengthSquared = 46080;

const MuzzlePosition = new Vector(128, 64, 48);
const TargetPosition = new Vector(320, 160, 80);
const DisplacementRecord = SubtractVector(TargetPosition, MuzzlePosition);
const NormalizedDirectionRecord = NormalizeVector(DisplacementRecord);
const DirectionVector = Vector.CreateMathStructureFromValue(NormalizedDirectionRecord);
const WorldUpVector = new Vector(0, 0, 1);

const flSeparation = CalculateVectorDistance(MuzzlePosition, TargetPosition);
const flSeparationSquared = CalculateVectorDistanceSquared(MuzzlePosition, TargetPosition);
const flDisplacementLength = GetVectorLength(DisplacementRecord);
const flDisplacementLengthSquared = GetVectorLengthSquared(DisplacementRecord);
const flHorizontalLength = GetVectorLength2D(DisplacementRecord);
const flHorizontalLengthSquared = GetVectorLength2DSquared(DisplacementRecord);
const RightVector = Vector.CreateMathStructureFromValue(CalculateVectorCrossProduct(DirectionVector, WorldUpVector));

if (
	(flSeparationSquared !== flExpectedLengthSquared)
	|| (flDisplacementLengthSquared !== flExpectedLengthSquared)
	|| (flHorizontalLengthSquared !== flExpectedHorizontalLengthSquared)
) {
	throw new Error("Squared displacement metrics are incorrect.");
}

if (
	(Math.abs(flSeparation - flDisplacementLength) > flNativeMathTolerance)
	|| (Math.abs(flDisplacementLength - NormalizedDirectionRecord.Length) > flNativeMathTolerance)
) {
	throw new Error("Distance, length, and normalization disagree.");
}

if (
	(Math.abs(flHorizontalLength - Math.sqrt(flExpectedHorizontalLengthSquared)) > flNativeMathTolerance)
	|| (Math.abs(DirectionVector.Length - 1) > flNativeMathTolerance)
) {
	throw new Error("Horizontal or normalized length is incorrect.");
}

if (
	(Math.abs(CalculateVectorDotProduct(RightVector, DirectionVector)) > flNativeMathTolerance)
	|| (Math.abs(CalculateVectorDotProduct(DirectionVector, WorldUpVector) - DirectionVector.Z) > flNativeMathTolerance)
) {
	throw new Error("Dot and cross products disagree with the normalized direction.");
}
```

### Interpolate and bound a position

Use the displacement and a fraction of `0.5` to find the midpoint. The component-wise minimum applies the upper bounds, and the component-wise maximum applies the lower bounds. The example clips X and Z down and Y up.

```js
const {
	GetMaximumVector,
	GetMinimumVector,
	MultiplyAndAddVector,
	SubtractVector,
	Vector,
} = require("mathlib");

const StartPosition = new Vector(-32, 16, 8);
const DestinationPosition = new Vector(96, 80, 72);
const DisplacementRecord = SubtractVector(DestinationPosition, StartPosition);
const HalfwayPosition = Vector.CreateMathStructureFromValue(MultiplyAndAddVector(StartPosition, DisplacementRecord, 0.5));

const MinimumCorner = new Vector(0, 50, 0);
const MaximumCorner = new Vector(24, 64, 32);
const UpperBoundedPosition = GetMinimumVector(HalfwayPosition, MaximumCorner);
const BoundedPosition = Vector.CreateMathStructureFromValue(GetMaximumVector(MinimumCorner, UpperBoundedPosition));

if (!HalfwayPosition.IsMathStructureEqual([32, 48, 40]) || !BoundedPosition.IsMathStructureEqual([24, 50, 32])) {
	throw new Error("MultiplyAndAddVector(), GetMinimumVector(), or GetMaximumVector() produced an incorrect bounded midpoint.");
}
```

### Convert between directions and angles

Extract the forward and up directions from the view angles, then pass both to the SDK's angle conversion. The up reference determines roll. Use `GetVectorPerpendicularBasis()` to build right and up directions from the forward vector alone when only perpendicular axes are needed.

```js
const {
	CalculateVectorDotProduct,
	ConvertQAngleToVectors,
	ConvertVectorToQAngle,
	GetVectorPerpendicularBasis,
	QAngle,
	Vector,
} = require("mathlib");

const flNativeMathTolerance = 0.0001;

const ViewAngles = new QAngle(-12, 135, 0);
const AngleBasis = ConvertQAngleToVectors(ViewAngles);
const ForwardVector = Vector.CreateMathStructureFromValue(AngleBasis.Forward);
const PerpendicularBasis = GetVectorPerpendicularBasis(ForwardVector);
const RestoredAngles = QAngle.CreateMathStructureFromValue(ConvertVectorToQAngle(ForwardVector, AngleBasis.Up));
const RightVector = Vector.CreateMathStructureFromValue(PerpendicularBasis.Right);
const UpVector = Vector.CreateMathStructureFromValue(PerpendicularBasis.Up);

if (
	(Math.abs(CalculateVectorDotProduct(ForwardVector, RightVector)) > flNativeMathTolerance)
	|| (Math.abs(CalculateVectorDotProduct(ForwardVector, UpVector)) > flNativeMathTolerance)
) {
	throw new Error("GetVectorPerpendicularBasis() returned a non-perpendicular basis.");
}

for (let unComponentIndex = 0; unComponentIndex < ViewAngles.ComponentNames.length; ++unComponentIndex) {
	if (Math.abs(RestoredAngles[unComponentIndex] - ViewAngles[unComponentIndex]) > flNativeMathTolerance) {
		throw new Error(`ConvertVectorToQAngle() changed component ${unComponentIndex}.`);
	}
}
```

### Check an SDK-dependent bounding box

`IsVectorWithinBox()` is absent on SDKs built with the legacy console API. When the function is available, both corner orders classify the same point as inside.

```js
const { IsVectorWithinBox, Vector } = require("mathlib");

if (typeof IsVectorWithinBox === "function") {
	const InsidePoint = new Vector(16, 24, 32);
	const OutsidePoint = new Vector(80, 24, 32);
	const MinimumCorner = new Vector(0, 0, 0);
	const MaximumCorner = new Vector(64, 64, 64);

	if (
		!IsVectorWithinBox(InsidePoint, MinimumCorner, MaximumCorner)
		|| !IsVectorWithinBox(InsidePoint, MaximumCorner, MinimumCorner)
		|| IsVectorWithinBox(OutsidePoint, MaximumCorner, MinimumCorner)
	) {
		throw new Error("SDK bounding-box test classified a point incorrectly.");
	}
}
```

## Free orientation functions

These functions use the selected SDK's orientation conversions and return plain component records. Use the corresponding class's `CreateMathStructureFromValue()` to turn a result into a detached value with instance methods. The same orientation can have multiple angle representations, so compare orientations or choose a range where the SDK's angle convention is known when validating round trips.

| Function | Contract |
| --- | --- |
| `ConvertQAngleToRadianEuler(QAngleValue)` | Returns an SDK-order radian record: `X` roll, `Y` pitch, `Z` yaw. |
| `ConvertRadianEulerToQuaternion(RadianEulerValue)` | Returns a quaternion record with vector components `X`, `Y`, `Z` and scalar component `W`. |
| `ConvertQuaternionToRadianEuler(QuaternionValue)` | Returns an SDK-order radian record: `X` roll, `Y` pitch, `Z` yaw. |
| `ConvertRadianEulerToQAngle(RadianEulerValue)` | Returns a degree record in QAngle order: `X` pitch, `Y` yaw, `Z` roll. |

### Round-trip an orientation through a quaternion

Convert pitch, yaw, and roll in degrees to the SDK's radian order, encode the orientation as a quaternion, then convert back. This example uses angles away from the singular pitch and compares the restored components within a floating-point tolerance.

```js
const {
	ConvertQAngleToRadianEuler,
	ConvertQuaternionToRadianEuler,
	ConvertRadianEulerToQAngle,
	ConvertRadianEulerToQuaternion,
	QAngle,
	Quaternion,
	RadianEuler,
} = require("mathlib");

const flNativeMathTolerance = 0.0001;

const SourceAngles = new QAngle(-15, 30, 8);
const RadianAngles = RadianEuler.CreateMathStructureFromValue(ConvertQAngleToRadianEuler(SourceAngles));
const QuaternionValue = Quaternion.CreateMathStructureFromValue(ConvertRadianEulerToQuaternion(RadianAngles));
const RestoredRadianAngles = RadianEuler.CreateMathStructureFromValue(ConvertQuaternionToRadianEuler(QuaternionValue));
const RestoredAngles = QAngle.CreateMathStructureFromValue(ConvertRadianEulerToQAngle(RestoredRadianAngles));

if (!RadianAngles.IsMathStructureValid() || !QuaternionValue.IsMathStructureValid() || !RestoredAngles.IsMathStructureValid()) {
	throw new Error("Free orientation conversion produced non-finite components.");
}

for (let unComponentIndex = 0; unComponentIndex < SourceAngles.ComponentNames.length; ++unComponentIndex) {
	if (Math.abs(RestoredAngles[unComponentIndex] - SourceAngles[unComponentIndex]) > flNativeMathTolerance) {
		throw new Error(`Free orientation round trip changed component ${unComponentIndex}.`);
	}
}
```

### Update an address-backed quaternion

Copy the detached conversion result into the borrowed output view. Both views in this example share one plugin-owned allocation. The caller frees it after checking the result. For a view over engine-owned storage, ownership and deallocation remain with the engine.

```js
const { Allocate, Deallocate } = require("memory");
const { QUATERNION_SIZE, QAngle, Quaternion, RadianEuler } = require("mathlib");

const flNativeMathTolerance = 0.0001;

const unAllocatedQuaternionAddress = Allocate(QUATERNION_SIZE);
if ((typeof unAllocatedQuaternionAddress !== "bigint") || (unAllocatedQuaternionAddress <= 0n)) {
	throw new Error("Quaternion allocation returned an invalid address.");
}

const vecQuaternionErrors = [];
try {
	const OutputQuaternion = Quaternion.CreateFromAddress(unAllocatedQuaternionAddress);
	const InputAngles = new QAngle(0, 90, 0);
	const RadianAngles = new RadianEuler(InputAngles);
	const ExpectedQuaternion = Quaternion.CreateQuaternionFromRadianEuler(RadianAngles);

	if (OutputQuaternion.CopyMathStructureFrom(ExpectedQuaternion) !== OutputQuaternion) {
		throw new Error("CopyMathStructureFrom() did not return its destination.");
	}

	const ObservedQuaternion = Quaternion.CreateFromAddress(unAllocatedQuaternionAddress);
	if (!ObservedQuaternion.IsMathStructureValid()) {
		throw new Error("Second Quaternion view returned non-finite components.");
	}

	for (let unComponentIndex = 0; unComponentIndex < ExpectedQuaternion.ComponentNames.length; ++unComponentIndex) {
		if (Math.abs(ObservedQuaternion[unComponentIndex] - ExpectedQuaternion[unComponentIndex]) > flNativeMathTolerance) {
			throw new Error(`Second Quaternion view changed component ${unComponentIndex}.`);
		}
	}
} catch (CaughtError) {
	vecQuaternionErrors.push(CaughtError);
} finally {
	try {
		if (!Deallocate(unAllocatedQuaternionAddress)) {
			throw new Error("Quaternion allocation cleanup failed.");
		}
	} catch (CaughtError) {
		vecQuaternionErrors.push(CaughtError);
	}
}

if (vecQuaternionErrors.length === 1) {
	throw vecQuaternionErrors[0];
}

if (vecQuaternionErrors.length > 1) {
	throw new AggregateError(vecQuaternionErrors, "Quaternion initialization or allocation cleanup failed.");
}
```

## Free matrix functions

For a matrix argument, pass a JavaScript array containing three or four row arrays of four finite components each, or a flat array containing 12 or 16 finite components in row-major order. Use the shape indicated by the function. Call `ConvertMatrixToArray()` on a `Matrix3x4` or `VMatrix` instance to obtain a nested snapshot for these functions. Matrix results are new nested arrays.

| Function | Contract |
| --- | --- |
| `CreateMatrix3x4FromAxes(XAxis, YAxis, ZAxis, Position)` | Accepts four vector-like values and returns a 3-by-4 array with the axes and translation in its four columns. |
| `GetMatrix3x4Position(Matrix3x4Value)` | Extracts a position record with `X`, `Y`, and `Z` from a 3-by-4 array. |
| `GetMatrix3x4Angles(Matrix3x4Value)` | Extracts pitch, yaw, and roll in degrees as `{ X, Y, Z }` from a 3-by-4 array. |
| `InvalidateMatrix3x4(Matrix3x4Value)` | Optional selected-SDK function. Takes a finite 3-by-4 matrix and returns an invalidated array that can contain non-finite components. |
| `ConvertMatrix3x4ToVMatrix(Matrix3x4Value)` | Converts a 3-by-4 array into a detached 4-by-4 array. |
| `ConvertVMatrixToMatrix3x4(VMatrixValue)` | Converts a 4-by-4 array into a detached 3-by-4 array. |
| `GetVMatrixPosition(VMatrixValue)` | Extracts a position record with `X`, `Y`, and `Z` from a 4-by-4 array. |
| `GetVMatrixAngles(VMatrixValue)` | Extracts pitch, yaw, and roll in degrees as `{ X, Y, Z }` from a 4-by-4 array. |
| `CreateIdentityVMatrix()` | Optional selected-SDK function returning a detached 4-by-4 identity array. |

### Build and inspect a raw affine matrix

Build the row array from identity axes and a translation. Extract the position and angles directly from the array, then wrap the records to use their comparison methods.

```js
const {
	CreateMatrix3x4FromAxes,
	GetMatrix3x4Angles,
	GetMatrix3x4Position,
	QAngle,
	Vector,
} = require("mathlib");

const flNativeMathTolerance = 0.0001;

const vecTransform = CreateMatrix3x4FromAxes(new Vector(1, 0, 0), new Vector(0, 1, 0), new Vector(0, 0, 1), new Vector(128, 256, 64));
const Position = Vector.CreateMathStructureFromValue(GetMatrix3x4Position(vecTransform));
const Angles = QAngle.CreateMathStructureFromValue(GetMatrix3x4Angles(vecTransform));

if (!Position.IsMathStructureEqual([128, 256, 64]) || !Angles.IsMathStructureZero(flNativeMathTolerance)) {
	throw new Error("Raw affine matrix has an incorrect position or orientation.");
}
```

### Convert between matrix formats

Expand a 3-by-4 affine transform to the 4-by-4 format and extract its position and angles. Convert back to verify that the original three rows were preserved.

```js
const {
	ConvertMatrix3x4ToVMatrix,
	ConvertVMatrixToMatrix3x4,
	CreateMatrix3x4FromAxes,
	GetVMatrixAngles,
	GetVMatrixPosition,
	Matrix3x4,
	QAngle,
	Vector,
} = require("mathlib");

const flNativeMathTolerance = 0.0001;

const vecAffineTransform = CreateMatrix3x4FromAxes(new Vector(1, 0, 0), new Vector(0, 1, 0), new Vector(0, 0, 1), new Vector(32, 48, 96));
const vecWorldTransform = ConvertMatrix3x4ToVMatrix(vecAffineTransform);
const RoundTripMatrix = Matrix3x4.CreateMathStructureFromValue(ConvertVMatrixToMatrix3x4(vecWorldTransform));
const AffineMatrix = Matrix3x4.CreateMathStructureFromValue(vecAffineTransform);
const Position = Vector.CreateMathStructureFromValue(GetVMatrixPosition(vecWorldTransform));
const Angles = QAngle.CreateMathStructureFromValue(GetVMatrixAngles(vecWorldTransform));

if (
	!Position.IsMathStructureEqual([32, 48, 96])
	|| !Angles.IsMathStructureZero(flNativeMathTolerance)
	|| !RoundTripMatrix.IsMatrixEqual(AffineMatrix)
) {
	throw new Error("Matrix format round trip changed the affine transform.");
}
```

### Use optional matrix capabilities

SDKs built with the legacy console API omit both functions. `CreateIdentityVMatrix()` takes no arguments and returns a 4-by-4 identity array. `InvalidateMatrix3x4()` takes a 3-by-4 matrix array and returns a separate invalidated array. Check each export before calling it.

```js
const { CreateIdentityVMatrix, InvalidateMatrix3x4, Matrix3x4, VMatrix } = require("mathlib");

function HasNaNMatrixRow(vecMatrixRow) {
	return vecMatrixRow.some(Number.isNaN);
}

if (typeof CreateIdentityVMatrix === "function") {
	const unMatrixColumnCount = 4;
	const IdentityVMatrix = VMatrix.CreateMathStructureFromValue(CreateIdentityVMatrix());

	for (let unRowIndex = 0; unRowIndex < IdentityVMatrix.RowCount; ++unRowIndex) {
		for (let unColumnIndex = 0; unColumnIndex < unMatrixColumnCount; ++unColumnIndex) {
			const flExpectedComponentValue = (unRowIndex === unColumnIndex) ? 1 : 0;
			if (IdentityVMatrix.GetMatrixComponent(unRowIndex, unColumnIndex) !== flExpectedComponentValue) {
				throw new Error(`Identity mismatch at [${unRowIndex}][${unColumnIndex}].`);
			}
		}
	}
}

if (typeof InvalidateMatrix3x4 === "function") {
	const EmptyMatrix = new Matrix3x4();
	const vecInvalidMatrix = InvalidateMatrix3x4(EmptyMatrix.ConvertMatrixToArray());
	if (!vecInvalidMatrix.some(HasNaNMatrixRow)) {
		throw new Error("InvalidateMatrix3x4() returned no NaN components.");
	}

	try {
		Matrix3x4.CreateMathStructureFromValue(vecInvalidMatrix);
		throw new Error("Matrix3x4 accepted invalidated components.");
	} catch (CaughtError) {
		if (!(CaughtError instanceof TypeError)) {
			throw CaughtError;
		}
	}
}
```

The invalidated raw array contains `NaN`, so the strict `Matrix3x4.CreateMathStructureFromValue()` factory rejects it. To invalidate a mutable class instance in place, call its optional `InvalidateMatrix3x4()` method.

## Strict inputs and errors

Class constructors, component setters, and package result validation require finite JavaScript numbers. Named-field value factories treat missing or `undefined` components as zero and reject `null` components. Array-like input must supply every required component. Free functions and some SDK-backed methods pass their arguments to native parsers with separate conversion rules.

| Input | Requirement |
| --- | --- |
| Class constructor/setter and package-result components | Finite JavaScript numbers. |
| Plane `Type` and `SignBits` | Integers from 0 through 255. |
| Class matrix values | Flat array-like values with at least 12 or 16 finite components, or nested array-like values with exactly the class's row count and at least four finite components per row. An object can supply either shape through `ConvertMatrixToArray()`. |
| Matrix and component indexes | Non-negative safe integers within the class's row/column bounds. |
| `Type.CreateFromAddress(unAddress, unAddressOffset = 0)` arguments | `unAddress` is a nonnegative `bigint`. `unAddressOffset` is a nonnegative safe JavaScript integer. Internal native-memory byte offsets use `bigint`. |
| `CopyMathStructureTo(TargetStructureOut)` for float structures / `CopyMathStructureTo(TargetMatrixOut)` for matrices | An instance compatible with the receiver's constructor. |
| Vector/QAngle output parameters | An instance of the required output class. |

Native vector, angle, and quaternion parsers use JavaScript numeric conversion. Converted values must be finite and fit the native `float` range. Vector and angle objects read `X`, `Y`, and `Z` first. A nullish field falls back to `Pitch`, `Yaw`, or `Roll`, respectively. Quaternion objects read `X`, `Y`, `Z`, and `W`. Nullish array entries and any remaining nullish fields default to zero. The parser commits the native value after all components succeed and preserves exceptions raised by property getters or numeric conversion.

Native matrix parsers require JavaScript `Array` objects. An outer length of at least 12 for `Matrix3x4` or 16 for `VMatrix` selects flat parsing, even if some entries are arrays. Below that threshold, the parser expects at least three or four array rows, respectively, and reads the first four entries in each required row. Converted components must be finite and fit the native `float` range. The parser stages the required components before committing the matrix and preserves exceptions from row getters, component getters, or numeric conversion.

Native Vector, QAngle, and quaternion value records have own data properties rather than invoking inherited setters: `X`/`Y`/`Z`, `Pitch`/`Yaw`/`Roll`, and `X`/`Y`/`Z`/`W`, respectively. Native normalization adds the original vector length as an own `Length` data property; direction/perpendicular results likewise define own `Forward`/`Right`/`Up` fields as applicable. Native matrix results are nested arrays with own row and component indexes, without invoking inherited index setters. These detached records do not acquire ownership of a native address.

Native callbacks for vector creation, zero checks, negation, binary operations, length/comparison, normalization, dot/cross products, distance, box tests, radian-Euler/quaternion/QAngle conversions, direction/perpendicular vectors, vector/angle conversions, and the matrix creation/conversion/position/angle/invalidation operations translate C++ exceptions into JavaScript errors. Random bounds default to 0 and 1; arithmetic retains the selected SDK's floating-point behavior. Native length comparisons compare squared values, so negative thresholds have the same magnitude semantics as positive thresholds.

Test `typeof` before calling optional SDK exports. Supported functions appear as `"function"`; an absent capability has an `undefined` export.

```js
const { Matrix3x4, Plane, Vector } = require("mathlib");

function CreateInvalidVectorAddress() {
	return Vector.CreateFromAddress("0x1234");
}

function CreateInvalidPlane() {
	return new Plane(new Vector(0, 0, 1), 64, 256, 0);
}

function SetInvalidMatrixComponent() {
	return new Matrix3x4().SetMatrixComponent(3, 0, 1);
}

function ValidateInvalidMathlibOperations() {
	const vecInvalidOperations = [
		{ ErrorType: TypeError, Operation: CreateInvalidVectorAddress },
		{ ErrorType: RangeError, Operation: CreateInvalidPlane },
		{ ErrorType: RangeError, Operation: SetInvalidMatrixComponent },
	];

	for (const { ErrorType, Operation } of vecInvalidOperations) {
		let CaughtError = null;

		try {
			Operation();
		} catch (CaughtErrorValue) {
			CaughtError = CaughtErrorValue;
		}

		if (!(CaughtError instanceof ErrorType)) {
			throw new Error(`Mathlib operation did not throw ${ErrorType.name}.`);
		}
	}
}

ValidateInvalidMathlibOperations();
```

Use address-backed objects only while their engine object or allocation is alive. Call `memory.Deallocate(unAddress)` only for allocations the plugin owns. The engine retains ownership of storage borrowed from engine objects.
