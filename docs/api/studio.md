# `require("studio")`

Use the contents to find cache ownership, header fields or a nested record
workflow. `studio` exports the installed native module for `MDLHandle_t`,
`IMDLCache` references and live `studiohdr_t` records.

`Address` values are exact JavaScript `bigint` values. Writable accessors
update the shared SDK cache immediately. Keep a confirmed model reference
while using borrowed views. Restore temporary edits and discard those views
before release, cache invalidation or a map transition.

## Contents

- [Import](#import)
- [SDK Capabilities](#sdk-capabilities)
- [Exports](#exports)
- [Constant Namespaces](#constant-namespaces)
- [Handles And Reference Ownership](#handles-and-reference-ownership)
- [Model Records](#model-records)
- [Model Headers](#model-headers)
- [Live Native Views](#live-native-views)
- [Bones](#bones)
- [Bone Controllers](#bone-controllers)
- [Hitbox Sets And Hitboxes](#hitbox-sets-and-hitboxes)
- [Local Sequences](#local-sequences)
- [Attachments](#attachments)
- [Errors And Safety](#errors-and-safety)
- [Related Modules](#related-modules)

## Import

```js
const {
	INVALID_ATTACHMENT_INDEX,
	INVALID_BONE_INDEX,
	INVALID_MODEL_HANDLE,
	ModelCacheDataType,
	ModelType,
	StudioFlags,
	AddReference,
	FindModel,
	FindModelHandle,
	GetModelHeader,
	GetModelHeaderAddress,
	GetModelName,
	GetReferenceCount,
	Release,
	RequireModelHeader,
} = require("studio");
```

## SDK Capabilities

Builds with `SOURCEJS_OLD_CONSOLE_API` omit the following members.

- Module function `GetReferenceCount(hModelHandle)`
- Model record method `GetReferenceCount()`
- `ModelCacheDataType.DecodedAnimationBlock`
- `StudioFlags.WireframePhysicsCollision`
- `StudioFlags.ShadowDepthTexture`

A bone has `SurfacePropertyLookup` only when the selected SDK's
`mstudiobone_t` declares `surfacepropLookup`. Check a function with `typeof`
or a property with `Object.hasOwn()` before relying on an SDK-dependent member.

## Exports

Pass a non-empty `strModelPath` without embedded NUL to lookup functions.
A supplied `hModelHandle` must be a uint32 JavaScript `number` within the
selected `MDLHandle_t` range and distinct from `INVALID_MODEL_HANDLE`.

| Export | Result |
| --- | --- |
| `INVALID_MODEL_HANDLE` | Selected SDK's numeric `MDLHANDLE_INVALID`. |
| `INVALID_BONE_INDEX` | Bone lookup sentinel, `-1`. |
| `INVALID_ATTACHMENT_INDEX` | Attachment lookup sentinel, `-1`. |
| [`ModelCacheDataType`](#modelcachedatatype) | Available native `MDLCacheDataType_t` values. |
| [`ModelType`](#modeltype) | Native `modtype_t` values. |
| [`StudioFlags`](#studioflags) | Exposed native `STUDIO_*` masks. |
| `FindModel(strModelPath)` | Returns a new record containing the result of `IMDLCache::FindMDL`. A valid result transfers one cache reference. |
| `FindModelHandle(strModelPath)` | Returns the numeric handle from `IMDLCache::FindMDL`. A valid result transfers one cache reference. |
| `AddReference(hModelHandle)` | Adds one cache reference and returns the signed native `AddRef` result. |
| `Release(hModelHandle)` | Releases one cache reference and returns the signed native `Release` result. |
| `GetReferenceCount(hModelHandle)` | Returns the signed count from `IMDLCache::GetRef` without changing ownership. Available outside `SOURCEJS_OLD_CONSOLE_API` builds. |
| `GetModelName(hModelHandle)` | Copies the current cache-owned name into a JavaScript string. Throws if the cache returns no name. |
| `GetModelHeaderAddress(hModelHandle)` | Returns the borrowed `studiohdr_t` address as a `bigint`, or `0n` if absent. |
| `GetModelHeader(hModelHandle)` | Returns a new borrowed header view or `null` if absent. Throws for a misaligned header. |
| `RequireModelHeader(hModelHandle)` | Returns a new borrowed header view. Throws if absent or misaligned. |

## Constant Namespaces

The root module installs these namespaces and their members as checked own
data properties. `studio/constants` uses the same installer for model types,
studio flags and index sentinels. An installation failure preserves any
pending V8 exception or termination.

### `ModelCacheDataType`

| Member | Native enum value |
| --- | --- |
| `StudioHeader` | Numeric `MDLCACHE_STUDIOHDR` (`0`). |
| `StudioHardwareData` | Numeric `MDLCACHE_STUDIOHWDATA` (`1`). |
| `PhysicsCollision` | Numeric `MDLCACHE_VCOLLIDE` (`2`). |
| `AnimationBlock` | Numeric `MDLCACHE_ANIMBLOCK` (`3`). |
| `VirtualModel` | Numeric `MDLCACHE_VIRTUALMODEL` (`4`). |
| `Vertices` | Numeric `MDLCACHE_VERTEXES` (`5`). |
| `DecodedAnimationBlock` | Numeric `MDLCACHE_DECODEDANIMBLOCK` (`6`). Omitted with `SOURCEJS_OLD_CONSOLE_API`. |

### `ModelType`

| Member | Native enum value |
| --- | --- |
| `Bad` | Numeric `mod_bad` (`0`). |
| `Brush` | Numeric `mod_brush` (`1`). |
| `Sprite` | Numeric `mod_sprite` (`2`). |
| `Studio` | Numeric `mod_studio` (`3`). |

### `StudioFlags`

| Member | Native numeric value | Availability |
| --- | --- | --- |
| `None` | `STUDIO_NONE` (`0x00000000`) | Always. |
| `Render` | `STUDIO_RENDER` (`0x00000001`) | Always. |
| `ViewTransformAttachments` | `STUDIO_VIEWXFORMATTACHMENTS` (`0x00000002`) | Always. |
| `DrawTranslucentSubmodels` | `STUDIO_DRAWTRANSLUCENTSUBMODELS` (`0x00000004`) | Always. |
| `TwoPass` | `STUDIO_TWOPASS` (`0x00000008`) | Always. |
| `StaticLighting` | `STUDIO_STATIC_LIGHTING` (`0x00000010`) | Always. |
| `Wireframe` | `STUDIO_WIREFRAME` (`0x00000020`) | Always. |
| `ItemBlink` | `STUDIO_ITEM_BLINK` (`0x00000040`) | Always. |
| `NoShadows` | `STUDIO_NOSHADOWS` (`0x00000080`) | Always. |
| `WireframePhysicsCollision` | `STUDIO_WIREFRAME_VCOLLIDE` (`0x00000100`) | Omitted when `SOURCEJS_OLD_CONSOLE_API` is defined. |
| `Transparency` | `STUDIO_TRANSPARENCY` (`0x80000000`) | Always. |
| `ShadowDepthTexture` | `STUDIO_SHADOWDEPTHTEXTURE` (`0x40000000`) | Omitted when `SOURCEJS_OLD_CONSOLE_API` is defined. |

`WithRenderFlag(nFlags)` accepts a signed 32-bit render mask and sets the
`Render` bit. To pass an unsigned high-bit constant, first convert it to the
signed representation, for example with `StudioFlags.Transparency | 0`.
Use the result with an API that accepts `STUDIO_*` masks. `Header.Flags`
uses the separate `STUDIOHDR_FLAGS_*` metadata family.

```js
const {
	ModelCacheDataType,
	ModelType,
	StudioFlags,
} = require("studio");

const g_nMinimumStudioFlagMask = -0x80000000;
const g_nMaximumStudioFlagMask = 0x7FFFFFFF;

function CreateStudioClassifier() {
	const setWatchedCacheTypes = new Set([
		ModelCacheDataType.StudioHeader,
		ModelCacheDataType.PhysicsCollision,
	]);

	return {
		Capabilities: {
			HasDecodedAnimationBlock: Object.hasOwn(ModelCacheDataType, "DecodedAnimationBlock"),
			HasShadowDepthTexture: Object.hasOwn(StudioFlags, "ShadowDepthTexture"),
			HasWireframePhysicsCollision: Object.hasOwn(StudioFlags, "WireframePhysicsCollision"),
		},
		AcceptsCacheNotification(nCacheDataType) {
			return setWatchedCacheTypes.has(nCacheDataType);
		},
		GetModelTypeName(nModelType) {
			switch (nModelType) {
				case ModelType.Brush:
					return "brush";

				case ModelType.Sprite:
					return "sprite";

				case ModelType.Studio:
					return "studio";

				default:
					return "invalid";
			}
		},
		WithRenderFlag(nFlags) {
			if (!Number.isInteger(nFlags) || (nFlags < g_nMinimumStudioFlagMask) || (nFlags > g_nMaximumStudioFlagMask)) {
				throw new TypeError("nFlags must be a signed 32-bit integer mask.");
			}

			return nFlags | StudioFlags.Render;
		},
	};
}

module.exports = { CreateStudioClassifier };
```

## Handles And Reference Ownership

`FindModel(strModelPath)` and `FindModelHandle(strModelPath)` each transfer one
reference for a valid result. Calling both for the same path requires two
matching `Release()` calls. An invalid result transfers no reference.

`AddReference(hModelHandle)` acquires another reference for the caller to
release. JavaScript objects carry the handle without managing its lifetime.

```js
const {
	INVALID_MODEL_HANDLE,
	AddReference,
	FindModelHandle,
	GetReferenceCount,
	Release,
} = require("studio");

function WithAdditionalModelReference(strModelPath, Callback) {
	if (typeof Callback !== "function") {
		throw new TypeError("Callback must be a function.");
	}

	const hModelHandle = FindModelHandle(strModelPath);
	if (hModelHandle === INVALID_MODEL_HANDLE) {
		throw new Error(`Model is unavailable: ${strModelPath}`);
	}

	let bAddedReference = false;
	let bAddReferenceOutcomeUnknown = false;
	let bOperationFailed = false;
	let OperationError;
	let Result;

	try {
		bAddReferenceOutcomeUnknown = true;
		const nReferenceCountAfterAdd = AddReference(hModelHandle);
		bAddReferenceOutcomeUnknown = false;
		bAddedReference = true;

		const ReferenceInformation = { Handle: hModelHandle, CountAfterAdd: nReferenceCountAfterAdd };
		if (typeof GetReferenceCount === "function") {
			ReferenceInformation.CurrentReferenceCount = GetReferenceCount(hModelHandle);
		}

		Result = Callback(ReferenceInformation);
	} catch (CaughtError) {
		bOperationFailed = true;
		OperationError = CaughtError;
	}

	const vecCleanupErrors = [];
	const unReleaseCount = bAddedReference ? 2 : 1;
	for (let unReferenceIndex = 0; unReferenceIndex < unReleaseCount; unReferenceIndex += 1) {
		try {
			Release(hModelHandle);
		} catch (CleanupError) {
			vecCleanupErrors.push(CleanupError);
		}
	}

	if ((vecCleanupErrors.length > 0) || bAddReferenceOutcomeUnknown) {
		const vecErrors = bOperationFailed ? [OperationError, ...vecCleanupErrors] : vecCleanupErrors;
		const Failure = new AggregateError(vecErrors, "Model reference cleanup requires investigation.");
		Failure.ModelHandle = hModelHandle;
		Failure.UnconfirmedReleaseCount = vecCleanupErrors.length;
		Failure.AddReferenceOutcomeUnknown = bAddReferenceOutcomeUnknown;
		throw Failure;
	}

	if (bOperationFailed) {
		throw OperationError;
	}

	return Result;
}

module.exports = { WithAdditionalModelReference };
```

Once `AddReference()` returns, the helper attempts both releases even if one
fails. If acquisition throws, it attempts one release for the confirmed
lookup and reports `AddReferenceOutcomeUnknown`. An SDK operation can change the
count before throwing. Treat that flag and `UnconfirmedReleaseCount` as
unknown outcomes that require investigation before recovery.

`AggregateError.errors` preserves the original operation error when present,
including a falsy thrown value, followed by cleanup errors in attempt order.
After confirmed cleanup, the helper preserves the original exception or
returns the callback value unchanged.

Use the borrowed handle within the synchronous callback and leave release to
the helper. It attempts cleanup before returning, without awaiting a Promise
or thenable.
Run cache operations on the game thread while the SDK cache remains live.
Discard borrowed records and addresses before cache invalidation, model
reload, a map transition or plugin unload.

## Model Records

`FindModel(strModelPath)` returns a model record.

| Member | Result |
| --- | --- |
| `Handle` | Numeric `MDLHandle_t`, possibly `INVALID_MODEL_HANDLE`. |
| `IsValid()` | Returns `false` for `INVALID_MODEL_HANDLE` and `true` for a structurally valid handle. Throws if the receiver's handle has the wrong type or range, or if the cache is unavailable. |
| `GetName()` | Current name for a valid cache handle. Throws if the cache returns no name. |
| `GetReferenceCount()` | Current count for a valid cache handle. Omitted with `SOURCEJS_OLD_CONSOLE_API`. |

The native bridge defines `Handle` and the methods as own data properties.
Methods read the receiver's current `Handle`. Preserve the original value and
capture it for cleanup. Copying the record acquires no reference. `IsValid()`
checks the handle representation during a live cache session. The caller must
track native ownership and lifetime.

The controller acquires two references, guards partial acquisition and
attempts each release independently.

```js
const {
	INVALID_MODEL_HANDLE,
	FindModel,
	FindModelHandle,
	GetModelName,
	Release,
} = require("studio");

function CreateModelInspection(strModelPath) {
	const vecOwnedModelHandles = [];
	const ReleaseReferences = () => {
		const vecModelHandles = vecOwnedModelHandles.splice(0);
		const vecCleanupErrors = [];
		const vecUnconfirmedModelHandles = [];
		for (const hOwnedModelHandle of vecModelHandles) {
			try {
				Release(hOwnedModelHandle);
			} catch (CleanupError) {
				vecCleanupErrors.push(CleanupError);
				vecUnconfirmedModelHandles.push(hOwnedModelHandle);
			}
		}

		return { Errors: vecCleanupErrors, UnconfirmedModelHandles: vecUnconfirmedModelHandles };
	};

	let bDisposed = false;

	try {
		const Model = FindModel(strModelPath);
		const hModelRecordHandle = Model.Handle;
		if (hModelRecordHandle !== INVALID_MODEL_HANDLE) {
			vecOwnedModelHandles.push(hModelRecordHandle);
		}

		const hModelHandle = FindModelHandle(strModelPath);
		if (hModelHandle !== INVALID_MODEL_HANDLE) {
			vecOwnedModelHandles.push(hModelHandle);
		}

		if (!Model.IsValid() || (hModelRecordHandle === INVALID_MODEL_HANDLE) || (hModelHandle === INVALID_MODEL_HANDLE)) {
			throw new Error(`Model is unavailable: ${strModelPath}`);
		}

		return {
			Model,
			Handle: hModelHandle,
			Inspect() {
				if (bDisposed) {
					throw new Error("Model inspection is disposed");
				}

				const Inspection = {
					HandleMatches: Model.Handle === hModelHandle,
					Valid: Model.IsValid(),
					DirectName: GetModelName(hModelHandle),
					ModelName: Model.GetName(),
				};
				if (typeof Model.GetReferenceCount === "function") {
					Inspection.ReferenceCount = Model.GetReferenceCount();
				}

				return Inspection;
			},
			Dispose() {
				if (bDisposed) {
					return false;
				}

				bDisposed = true;
				const Cleanup = ReleaseReferences();
				if (Cleanup.Errors.length > 0) {
					const Failure = new AggregateError(Cleanup.Errors, "Model inspection release outcomes are unknown.");
					Failure.UnconfirmedModelHandles = Cleanup.UnconfirmedModelHandles;
					throw Failure;
				}

				return true;
			},
		};
	} catch (OperationError) {
		const Cleanup = ReleaseReferences();
		if (Cleanup.Errors.length > 0) {
			const Failure = new AggregateError([OperationError, ...Cleanup.Errors], "Model inspection setup and cleanup failed.");
			Failure.UnconfirmedModelHandles = Cleanup.UnconfirmedModelHandles;
			throw Failure;
		}

		throw OperationError;
	}
}

module.exports = { CreateModelInspection };
```

Discard the returned model record before `Dispose()`. The controller captures
both acquired handles and clears its ownership list before attempting release
once for each confirmed acquisition. Later `Inspect()` calls throw, and
repeated `Dispose()` calls return `false`.

A setup failure triggers cleanup of every confirmed acquisition. If cleanup
also fails, `AggregateError.errors` lists the setup error first, followed by
the release errors. `UnconfirmedModelHandles` identifies releases whose
outcomes require investigation.

## Model Headers

For a valid handle with no current header, `GetModelHeader(hModelHandle)`
returns `null`, `RequireModelHeader(hModelHandle)` throws, and
`GetModelHeaderAddress(hModelHandle)` returns `0n`. A nonzero address refers to
the borrowed header resolved by that call.

Header fields read live SDK storage. The table accessors below take
nonnegative signed 32-bit indexes, with the documented default for
`GetHitbox()`.

| Member | Type |
| --- | --- |
| `Address` | Exact borrowed `studiohdr_t` address as `bigint`. |
| `ID`, `Version`, `Length`, `Flags` | Writable native signed 32-bit integer fields. |
| `Checksum` | Writable native signed integer. Up to 32 bits uses an integral `number` in the SDK field's range. A 64-bit field uses `bigint`. |
| `Name` | Read-only string sourced from studio-cache data. |
| `EyePosition`, `IlluminationCenter` | Live vector views. |
| `HullMinimums`, `HullMaximums`, `ViewMinimums`, `ViewMaximums` | Live bound vectors. |
| `BoneCount`, `BoneOffset` | Writable native bone-table metadata. |
| `BoneControllerCount`, `BoneControllerOffset` | Writable native controller-table metadata. |
| `HitboxSetCount`, `HitboxSetOffset` | Writable native hitbox-set metadata. |
| `LocalAnimationCount`, `LocalAnimationOffset` | Writable native local-animation metadata. |
| `AttachmentCount`, `AttachmentOffset` | Writable native attachment metadata. |
| `LocalSequenceCount`, `LocalSequenceOffset` | Writable native local-sequence metadata. |
| `Mass` | Native float. The setter accepts only finite numbers in its range. |
| [`Contents`](#contents) | Writable native contents mask. |
| `GetBone(nBoneIndex)` | Requires a non-negative Int32 index; returns a live bone record or `null` when outside the bone table. |
| `GetBoneController(nBoneControllerIndex)` | Requires a non-negative Int32 index; returns a live controller record or `null` when outside the controller table. |
| `GetHitboxSet(nHitboxSetIndex)` | Requires a non-negative Int32 index; returns a live hitbox-set record or `null` when outside the hitbox-set table. |
| `GetHitbox(nHitboxIndex, nHitboxSetIndex = 0)` | Live hitbox record or `null` for an out-of-range index. Supply the hitbox index. An omitted or `undefined` set index uses zero. |
| `GetLocalSequence(nLocalSequenceIndex)` | Requires a non-negative Int32 index; returns a live sequence record or `null` when outside the local-sequence table. |
| `GetAttachment(nAttachmentIndex)` | Requires a non-negative Int32 index; returns a live attachment record or `null` when outside the attachment table. |
| `Bones()`, `BoneControllers()`, `HitboxSets()` | Fresh arrays of live records; throw if the corresponding native count is negative. |
| `LocalSequences()`, `Attachments()` | Fresh arrays of live records; throw if the corresponding native count is negative. |

Writable header fields update the shared SDK record immediately. Preserve
the loaded model's length, counts and offsets. Changing this metadata can
invalidate nested views. It does not resize the loaded studio buffer.

```js
const {
	INVALID_MODEL_HANDLE,
	FindModelHandle,
	GetModelHeader,
	GetModelHeaderAddress,
	Release,
	RequireModelHeader,
} = require("studio");

function CreateModelHeaderInspection(strModelPath) {
	const hModelHandle = FindModelHandle(strModelPath);
	if (hModelHandle === INVALID_MODEL_HANDLE) {
		throw new Error(`Model is unavailable: ${strModelPath}`);
	}

	let Header;
	let NullableHeader;
	let unHeaderAddress;

	try {
		NullableHeader = GetModelHeader(hModelHandle);
		unHeaderAddress = GetModelHeaderAddress(hModelHandle);
		Header = RequireModelHeader(hModelHandle);

		if ((NullableHeader === null) || (unHeaderAddress === 0n)) {
			throw new Error(`Model header is not loaded: ${strModelPath}`);
		}
	} catch (OperationError) {
		try {
			Release(hModelHandle);
		} catch (CleanupError) {
			const Failure = new AggregateError([OperationError, CleanupError], "Model header setup and release failed.");
			Failure.ModelHandle = hModelHandle;
			Failure.ReferenceReleaseOutcomeUnknown = true;
			throw Failure;
		}

		throw OperationError;
	}

	let bDisposed = false;

	return {
		Header,
		Inspect() {
			if (bDisposed) {
				throw new Error("Model header inspection is disposed");
			}

			return {
				Attachment: Header.GetAttachment(0),
				Bone: Header.GetBone(0),
				BoneController: Header.GetBoneController(0),
				Header,
				Hitbox: Header.GetHitbox(0, 0),
				HitboxSet: Header.GetHitboxSet(0),
				LocalSequence: Header.GetLocalSequence(0),
				Address: unHeaderAddress,
				NullableHeaderAddress: NullableHeader.Address,
				Name: Header.Name,
				Scalar: {
					Mass: Header.Mass,
					Checksum: Header.Checksum,
					AttachmentCount: Header.AttachmentCount,
					AttachmentOffset: Header.AttachmentOffset,
					BoneControllerCount: Header.BoneControllerCount,
					BoneControllerOffset: Header.BoneControllerOffset,
					BoneCount: Header.BoneCount,
					BoneOffset: Header.BoneOffset,
					Contents: Header.Contents,
					Flags: Header.Flags,
					HitboxSetCount: Header.HitboxSetCount,
					HitboxSetOffset: Header.HitboxSetOffset,
					ID: Header.ID,
					Length: Header.Length,
					LocalAnimationCount: Header.LocalAnimationCount,
					LocalAnimationOffset: Header.LocalAnimationOffset,
					LocalSequenceCount: Header.LocalSequenceCount,
					LocalSequenceOffset: Header.LocalSequenceOffset,
					Version: Header.Version,
				},
				Vectors: {
					EyePosition: Header.EyePosition,
					HullMaximums: Header.HullMaximums,
					HullMinimums: Header.HullMinimums,
					IlluminationCenter: Header.IlluminationCenter,
					ViewMaximums: Header.ViewMaximums,
					ViewMinimums: Header.ViewMinimums,
				},
			};
		},
		Dispose() {
			if (bDisposed) {
				return false;
			}

			bDisposed = true;
			try {
				Release(hModelHandle);
			} catch (CleanupError) {
				const Failure = new AggregateError([CleanupError], "Model header release outcome is unknown.");
				Failure.ModelHandle = hModelHandle;
				Failure.ReferenceReleaseOutcomeUnknown = true;
				throw Failure;
			}

			return true;
		},
	};
}

module.exports = { CreateModelHeaderInspection };
```

Collection calls return new arrays of borrowed records. `Inspect()` also
returns borrowed records and vectors alongside copied scalar values. Save any
scalar values you need and discard the borrowed records and addresses before
`Dispose()`. All native access requires the original live cache on the game
thread.

The controller marks itself disposed before attempting release. A setup
exception is preserved. If release also throws, `AggregateError.errors`
contains the setup and release exceptions in order.
`ReferenceReleaseOutcomeUnknown` identifies an uncertain SDK result.

## Live Native Views

| View | Shape |
| --- | --- |
| Vector | `{ Address: bigint, X, Y, Z }` with numeric components. |
| RadianEuler | `{ Address: bigint, Pitch, Yaw, Roll }` with angles in radians. `Pitch` maps to SDK `y`, `Yaw` to `z`, and `Roll` to `x`, following the component order of `RadianEuler::ToQAngle()`. |
| Quaternion | `{ Address: bigint, X, Y, Z, W }` with numeric components. |
| `matrix3x4_t` | Three rows of four writable numbers and an `Address: bigint` on the outer array. |
| Integer array | Writable indexed numbers and an `Address: bigint` on the array. |

Float writes require finite numbers in native range. Signed fields up to
32 bits use integral `number` values in their native range. A signed 64-bit
field uses exact `bigint` values. Attachment `Flags` requires a uint32
`number`. String properties are read-only and return `null` for null native
strings. Invalid accessor metadata or conversion failures raise an error.

Scalar accessors check alignment and the complete representable address range
before reading or writing bytes. A failed conversion stops a write. Math and
fixed-record constructors also check alignment and the representable range
before accessing fields. Integer arrays check count-to-byte overflow and the
nonempty range. Even an empty integer array requires a nonnull address.

Header and hitbox-set collection calls reject negative counts, check
count-to-byte overflow and validate alignment and representable range for
nonempty tables. An empty table returns an empty array without resolving a
first record. Indexed lookups reject malformed indexes and return `null`
for indexes outside the table. The header's `GetHitbox(nHitboxIndex, nHitboxSetIndex = 0)`
also validates the selected set record before reading its hitbox count.

`Sequence.GetAnimationIndex(nAnimationXIndex?, nAnimationYIndex?)` defaults each
index to zero. It checks the grid, index bounds, address arithmetic and the
aligned representable range through the selected short. `Sequence.GetWeight(nBoneIndex?)`
defaults to zero and copies the selected float after validating aligned
header and scalar ranges. Resolving a sequence's model header checks relative
address arithmetic before validating the header record.

The bridge installs `Address`, array entries, nested views and methods as
checked own properties. A failed child or
property creation stops publication. Pending V8 exceptions are preserved, and
native exceptions get operation context at the JavaScript boundary.

These validations cover numeric bounds and alignment. The views still borrow
SDK storage. Use them only while the matching cache reference and record
remain valid, and preserve the original SDK-relative offsets.

## Bones

A bone record borrows a single `mstudiobone_t`.

| Member | Type |
| --- | --- |
| `Address` | Exact `mstudiobone_t` address as `bigint`. |
| `NameOffset`, `Parent`, `Flags` | Writable signed 32-bit integers. |
| `Name` | Read-only string or `null`. |
| `ProceduralType`, `ProcedureOffset` | Writable signed 32-bit procedural metadata. |
| `PhysicsBone`, `Contents` | Writable signed 32-bit physics metadata. |
| `SurfaceNameOffset`, `SurfacePropertyLookup` | Writable signed 32-bit surface metadata. The lookup field is SDK-dependent. |
| `SurfaceName` | Read-only string or `null`. |
| `BoneControllerIndexes` | Six-element live signed 32-bit integer array. |
| `Position`, `PositionScale`, `RadianEulerScale` | Live vectors. |
| `Quaternion`, `Alignment` | Live quaternions. |
| `RadianEuler` | Live Euler view. |
| `PositionToBone` | Live `matrix3x4_t`. |
| `GetProcedureAddress()` | Borrowed procedure address as a `bigint`, or `0n` if absent. |

The bridge installs nested views and `GetProcedureAddress()` as own
properties. This method checks the bone record before invoking the SDK and
publishes an exact `bigint` only on success. Use bone records and addresses
only with valid original SDK metadata and a live cache reference.

The temporary-bone workflow attempts each restoration independently before
releasing its reference. It preserves the operation and cleanup errors in
order, including falsy thrown values. Resolve failed restoration or release
against the native lifecycle before considering recovery.

```js
const {
	INVALID_BONE_INDEX,
	INVALID_MODEL_HANDLE,
	FindModelHandle,
	Release,
	RequireModelHeader,
} = require("studio");

function ReadBoneMatrixComponents(vecMatrixRows) {
	const vecCopiedMatrixRows = [];
	for (let unRowIndex = 0; unRowIndex < vecMatrixRows.length; unRowIndex += 1) {
		const vecMatrixRow = vecMatrixRows[unRowIndex];
		const vecCopiedComponents = [];
		for (let unComponentIndex = 0; unComponentIndex < vecMatrixRow.length; unComponentIndex += 1) {
			vecCopiedComponents.push(vecMatrixRow[unComponentIndex]);
		}

		vecCopiedMatrixRows.push(vecCopiedComponents);
	}

	return { Address: vecMatrixRows.Address, Rows: vecCopiedMatrixRows };
}

function ReadBoneQuaternionComponents(Quaternion) {
	return { W: Quaternion.W, X: Quaternion.X, Y: Quaternion.Y, Z: Quaternion.Z, Address: Quaternion.Address };
}

function ReadBoneVectorComponents(Vector) {
	return { X: Vector.X, Y: Vector.Y, Z: Vector.Z, Address: Vector.Address };
}

function ReadBoneRadianEulerComponents(RadianEuler) {
	return { Pitch: RadianEuler.Pitch, Yaw: RadianEuler.Yaw, Roll: RadianEuler.Roll, Address: RadianEuler.Address };
}

function TemporarilyOffsetRootBone(strModelPath, flOffset = 0.125) {
	if ((typeof flOffset !== "number") || !Number.isFinite(flOffset)) {
		throw new TypeError("flOffset must be a finite number.");
	}

	const hModelHandle = FindModelHandle(strModelPath);
	if (hModelHandle === INVALID_MODEL_HANDLE) {
		throw new Error(`Model is unavailable: ${strModelPath}`);
	}

	const unTranslationComponentIndex = 3;

	let Position;
	let vecMatrixRows;
	let vecMatrixRow;
	let flOriginalPositionX;
	let flOriginalMatrixX;
	let bPositionWriteAttempted = false;
	let bMatrixWriteAttempted = false;
	let bOperationFailed = false;
	let OperationError;
	let Inspection;

	try {
		const Header = RequireModelHeader(hModelHandle);
		const vecBones = Header.Bones();
		let nRootBoneIndex = INVALID_BONE_INDEX;
		for (let unBoneIndex = 0; unBoneIndex < vecBones.length; unBoneIndex += 1) {
			if (vecBones[unBoneIndex].Parent === INVALID_BONE_INDEX) {
				nRootBoneIndex = unBoneIndex;
				break;
			}
		}

		if (nRootBoneIndex === INVALID_BONE_INDEX) {
			throw new Error("Model has no root bone");
		}

		const Bone = Header.GetBone(nRootBoneIndex);
		if (Bone === null) {
			throw new Error(`Root bone is unavailable: ${nRootBoneIndex}`);
		}

		Position = Bone.Position;
		vecMatrixRows = Bone.PositionToBone;
		vecMatrixRow = vecMatrixRows[0];
		flOriginalPositionX = Position.X;
		flOriginalMatrixX = vecMatrixRow[unTranslationComponentIndex];

		bPositionWriteAttempted = true;
		Position.X = flOriginalPositionX + flOffset;

		bMatrixWriteAttempted = true;
		vecMatrixRow[unTranslationComponentIndex] = flOriginalMatrixX + flOffset;

		const vecBoneControllerIndexes = [];
		for (const nBoneControllerIndex of Bone.BoneControllerIndexes) {
			vecBoneControllerIndexes.push(nBoneControllerIndex);
		}

		Inspection = {
			BoneControllerIndexes: vecBoneControllerIndexes,
			PositionToBone: ReadBoneMatrixComponents(vecMatrixRows),
			Alignment: ReadBoneQuaternionComponents(Bone.Alignment),
			Quaternion: ReadBoneQuaternionComponents(Bone.Quaternion),
			RadianEuler: ReadBoneRadianEulerComponents(Bone.RadianEuler),
			Address: Bone.Address,
			ProcedureAddress: Bone.GetProcedureAddress(),
			Name: Bone.Name,
			SurfaceName: Bone.SurfaceName,
			Contents: Bone.Contents,
			Flags: Bone.Flags,
			NameOffset: Bone.NameOffset,
			ProceduralType: Bone.ProceduralType,
			ProcedureOffset: Bone.ProcedureOffset,
			SurfaceNameOffset: Bone.SurfaceNameOffset,
			Position: ReadBoneVectorComponents(Position),
			PositionScale: ReadBoneVectorComponents(Bone.PositionScale),
			RadianEulerScale: ReadBoneVectorComponents(Bone.RadianEulerScale),
			Parent: Bone.Parent,
			PhysicsBone: Bone.PhysicsBone,
		};

		if (Object.hasOwn(Bone, "SurfacePropertyLookup")) {
			Inspection.SurfacePropertyLookup = Bone.SurfacePropertyLookup;
		}
	} catch (CaughtError) {
		bOperationFailed = true;
		OperationError = CaughtError;
	}

	const vecCleanupErrors = [];
	let bPositionRestorationOutcomeUnknown = false;
	let bMatrixRestorationOutcomeUnknown = false;
	let bReferenceReleaseOutcomeUnknown = false;

	if (bPositionWriteAttempted) {
		try {
			Position.X = flOriginalPositionX;
		} catch (CleanupError) {
			bPositionRestorationOutcomeUnknown = true;
			vecCleanupErrors.push(CleanupError);
		}
	}

	if (bMatrixWriteAttempted) {
		try {
			vecMatrixRow[unTranslationComponentIndex] = flOriginalMatrixX;
		} catch (CleanupError) {
			bMatrixRestorationOutcomeUnknown = true;
			vecCleanupErrors.push(CleanupError);
		}
	}

	try {
		Release(hModelHandle);
	} catch (CleanupError) {
		bReferenceReleaseOutcomeUnknown = true;
		vecCleanupErrors.push(CleanupError);
	}

	if (vecCleanupErrors.length > 0) {
		const vecErrors = bOperationFailed ? [OperationError, ...vecCleanupErrors] : vecCleanupErrors;
		const Failure = new AggregateError(vecErrors, "Bone inspection cleanup requires investigation.");
		Failure.ModelHandle = hModelHandle;
		Failure.PositionRestorationOutcomeUnknown = bPositionRestorationOutcomeUnknown;
		Failure.MatrixRestorationOutcomeUnknown = bMatrixRestorationOutcomeUnknown;
		Failure.ReferenceReleaseOutcomeUnknown = bReferenceReleaseOutcomeUnknown;
		throw Failure;
	}

	if (bOperationFailed) {
		throw OperationError;
	}

	return Inspection;
}

module.exports = { TemporarilyOffsetRootBone };
```

## Bone Controllers

A controller record borrows one `mstudiobonecontroller_t`. `GetBoneController(nBoneControllerIndex)`
returns `null` when the index is outside the controller table.

| Member | Type |
| --- | --- |
| `Address` | Exact borrowed `mstudiobonecontroller_t` address as `bigint`. |
| `Bone`, `Type`, `Rest`, `InputField` | Writable signed 32-bit native integers. |
| `Start`, `End` | Writable finite values in native float range. |

```js
const {
	INVALID_MODEL_HANDLE,
	FindModelHandle,
	Release,
	RequireModelHeader,
} = require("studio");

function TemporarilyAdjustFirstBoneController(strModelPath, flDelta = 1) {
	if ((typeof flDelta !== "number") || !Number.isFinite(flDelta)) {
		throw new TypeError("flDelta must be a finite number.");
	}

	const hModelHandle = FindModelHandle(strModelPath);
	if (hModelHandle === INVALID_MODEL_HANDLE) {
		throw new Error(`Model is unavailable: ${strModelPath}`);
	}

	const vecRestorations = [];
	const ApplyTemporaryEdits = () => {
		const Header = RequireModelHeader(hModelHandle);
		const vecBoneControllers = Header.BoneControllers();
		if (vecBoneControllers.length === 0) {
			return null;
		}

		const Controller = Header.GetBoneController(0);
		if (Controller === null) {
			return null;
		}

		const flOriginalStart = Controller.Start;
		vecRestorations.push({
			PropertyName: "Start",
			Apply() {
				Controller.Start = flOriginalStart;
			},
		});

		Controller.Start = flOriginalStart + flDelta;

		return {
			End: Controller.End,
			Start: Controller.Start,
			Bone: Controller.Bone,
			Rest: Controller.Rest,
			Address: Controller.Address,
			InputField: Controller.InputField,
			Type: Controller.Type,
		};
	};

	let bOperationFailed = false;
	let OperationError;
	let Result = null;

	try {
		Result = ApplyTemporaryEdits();
	} catch (CaughtError) {
		bOperationFailed = true;
		OperationError = CaughtError;
	}

	const vecCleanupErrors = [];
	const vecUnconfirmedRestorations = [];
	for (const Restoration of vecRestorations) {
		try {
			Restoration.Apply();
		} catch (CleanupError) {
			vecCleanupErrors.push(CleanupError);
			vecUnconfirmedRestorations.push(Restoration.PropertyName);
		}
	}

	let bReferenceReleaseOutcomeUnknown = false;
	try {
		Release(hModelHandle);
	} catch (CleanupError) {
		bReferenceReleaseOutcomeUnknown = true;
		vecCleanupErrors.push(CleanupError);
	}

	if (vecCleanupErrors.length > 0) {
		const vecErrors = bOperationFailed ? [OperationError, ...vecCleanupErrors] : vecCleanupErrors;
		const Failure = new AggregateError(vecErrors, "Temporary studio edit cleanup requires investigation.");
		Failure.ModelHandle = hModelHandle;
		Failure.UnconfirmedRestorations = vecUnconfirmedRestorations;
		Failure.ReferenceReleaseOutcomeUnknown = bReferenceReleaseOutcomeUnknown;
		throw Failure;
	}

	if (bOperationFailed) {
		throw OperationError;
	}

	return Result;
}

module.exports = { TemporarilyAdjustFirstBoneController };
```

The helper returns `null` when the first controller is unavailable. On
success it returns copied scalar values, including the temporary `Start`,
after restoring that field and releasing the cache reference. Treat the
copied address as inspection metadata once the reference has ended.

## Hitbox Sets And Hitboxes

World-space hitboxes for an entity's current pose are documented in
[entities/animation](entities-animation.md). Model-local clips, frames and
pose parameters are covered in [studio/animation](studio-animation.md).

A hitbox-set record borrows a single `mstudiohitboxset_t`.

| Member | Type |
| --- | --- |
| `Address` | Exact borrowed `mstudiohitboxset_t` address as `bigint`. |
| `NameOffset`, `HitboxCount`, `HitboxOffset` | Writable native signed 32-bit integers. |
| `Name` | Read-only string sourced from studio-cache data. |
| `GetHitbox(nHitboxIndex)` | Requires a non-negative Int32 index; returns a live hitbox view or `null` when outside the current set. |
| `Hitboxes()` | New array of live hitbox views. Throws if the native count is negative. |

Preserve the loaded set's count and offsets. These fields describe shared SDK
storage. A write does not reallocate the underlying array.

A hitbox record borrows a single `mstudiobbox_t`.

| Member | Type |
| --- | --- |
| `Address` | Exact borrowed `mstudiobbox_t` address as `bigint`. |
| `NameOffset`, `Bone`, `Group` | Writable native signed 32-bit integers. |
| `Name` | Read-only string or `null`. |
| `Mins`, `Maxs` | Live bound vectors. |

Header and hitbox-set lookups return views of the same cache memory.

```js
const {
	INVALID_MODEL_HANDLE,
	FindModelHandle,
	Release,
	RequireModelHeader,
} = require("studio");

const g_nMaximumStudioIndex = 0x7FFFFFFF;

function ReadHitboxVectorComponents(Vector) {
	return { X: Vector.X, Y: Vector.Y, Z: Vector.Z, Address: Vector.Address };
}

function TemporarilyExpandHitbox(strModelPath, flAmount = 2, nHitboxSetIndex = 0, nHitboxIndex = 0) {
	if ((typeof flAmount !== "number") || !Number.isFinite(flAmount)) {
		throw new TypeError("flAmount must be a finite number.");
	}

	if (!Number.isInteger(nHitboxSetIndex) || (nHitboxSetIndex < 0) || (nHitboxSetIndex > g_nMaximumStudioIndex)
		|| !Number.isInteger(nHitboxIndex) || (nHitboxIndex < 0) || (nHitboxIndex > g_nMaximumStudioIndex)) {
		throw new TypeError("nHitboxSetIndex and nHitboxIndex must be non-negative Int32 values.");
	}

	const hModelHandle = FindModelHandle(strModelPath);
	if (hModelHandle === INVALID_MODEL_HANDLE) {
		throw new Error(`Model is unavailable: ${strModelPath}`);
	}

	const vecRestorations = [];
	const ApplyTemporaryEdits = () => {
		const Header = RequireModelHeader(hModelHandle);
		const HitboxSet = Header.GetHitboxSet(nHitboxSetIndex);
		if (HitboxSet === null) {
			return null;
		}

		const Hitbox = HitboxSet.GetHitbox(nHitboxIndex);
		const HeaderHitbox = Header.GetHitbox(nHitboxIndex, nHitboxSetIndex);
		if ((Hitbox === null) || (HeaderHitbox === null)) {
			return null;
		}

		const Minimums = Hitbox.Mins;
		const Maximums = Hitbox.Maxs;
		const flOriginalMinimumX = Minimums.X;
		const flOriginalMaximumX = Maximums.X;

		vecRestorations.push({
			PropertyName: "Mins.X",
			Apply() {
				Minimums.X = flOriginalMinimumX;
			},
		});
		Minimums.X = flOriginalMinimumX - flAmount;

		vecRestorations.push({
			PropertyName: "Maxs.X",
			Apply() {
				Maximums.X = flOriginalMaximumX;
			},
		});
		Maximums.X = flOriginalMaximumX + flAmount;

		const vecHitboxInspections = [];
		for (const HitboxRecord of HitboxSet.Hitboxes()) {
			vecHitboxInspections.push({ Bone: HitboxRecord.Bone, Group: HitboxRecord.Group, Address: HitboxRecord.Address, Name: HitboxRecord.Name });
		}

		return {
			SameAddress: Hitbox.Address === HeaderHitbox.Address,
			Bone: Hitbox.Bone,
			Group: Hitbox.Group,
			Address: Hitbox.Address,
			Name: Hitbox.Name,
			HitboxCount: HitboxSet.HitboxCount,
			HitboxOffset: HitboxSet.HitboxOffset,
			Maximums: ReadHitboxVectorComponents(Maximums),
			Minimums: ReadHitboxVectorComponents(Minimums),
			SetName: HitboxSet.Name,
			SetNameOffset: HitboxSet.NameOffset,
			SetAddress: HitboxSet.Address,
			HitboxNameOffset: Hitbox.NameOffset,
			Hitboxes: vecHitboxInspections,
		};
	};

	let bOperationFailed = false;
	let OperationError;
	let Result = null;

	try {
		Result = ApplyTemporaryEdits();
	} catch (CaughtError) {
		bOperationFailed = true;
		OperationError = CaughtError;
	}

	const vecCleanupErrors = [];
	const vecUnconfirmedRestorations = [];
	for (const Restoration of vecRestorations) {
		try {
			Restoration.Apply();
		} catch (CleanupError) {
			vecCleanupErrors.push(CleanupError);
			vecUnconfirmedRestorations.push(Restoration.PropertyName);
		}
	}

	let bReferenceReleaseOutcomeUnknown = false;
	try {
		Release(hModelHandle);
	} catch (CleanupError) {
		bReferenceReleaseOutcomeUnknown = true;
		vecCleanupErrors.push(CleanupError);
	}

	if (vecCleanupErrors.length > 0) {
		const vecErrors = bOperationFailed ? [OperationError, ...vecCleanupErrors] : vecCleanupErrors;
		const Failure = new AggregateError(vecErrors, "Temporary studio edit cleanup requires investigation.");
		Failure.ModelHandle = hModelHandle;
		Failure.UnconfirmedRestorations = vecUnconfirmedRestorations;
		Failure.ReferenceReleaseOutcomeUnknown = bReferenceReleaseOutcomeUnknown;
		throw Failure;
	}

	if (bOperationFailed) {
		throw OperationError;
	}

	return Result;
}

module.exports = { TemporarilyExpandHitbox };
```

The edit affects the shared cached model and every entity that uses it. The
helper returns `null` when the selected set or hitbox is absent. Otherwise it
copies the inspected values before attempting restoration and release. A
copied address is inspection metadata after the reference ends.

## Local Sequences

A sequence record borrows one live `mstudioseqdesc_t`.

| Member | Contract |
| --- | --- |
| `Address` | Exact borrowed native sequence-record address as `bigint`. The wrapper does not own or extend the record's lifetime. |
| `ModelHeaderOffset`, `LabelOffset`, `ActivityOffset` | Writable native relative offsets. |
| `Label`, `Activity` | Read-only strings. Each getter uses the string address resolved when the record was created. |
| `Flags`, `ActivityIndex`, `ActivityWeight`, `EventCount`, `EventOffset`, `BlendCount`, `AnimationOffset`, `MovementOffset` | Writable native integer fields. |
| `LocalEntryNode`, `LocalExitNode`, `NodeFlags`, `NextSequence`, `DeltaAnimationIndex` | Writable native integer fields. |
| `FadeInTime`, `FadeOutTime`, `EntryPhase`, `ExitPhase`, `LastFrame` | Writable native floats. Setters require a finite number within the native `float` range. |
| `Minimums`, `Maximums` | Live `Vector` views of the native bounding-box fields. |
| `GetModelHeader()` | Returns a new borrowed header view resolved from the current model-header offset. Throws if the header is absent or misaligned. |
| `GetAnimationIndex(nAnimationXIndex = 0, nAnimationYIndex = 0)` | Returns the signed animation index. Throws for nonpositive dimensions, out-of-grid coordinates or a linear index beyond the native `int` range. |
| `GetWeight(nBoneIndex = 0)` | Returns the native float weight. Throws when the owning header or weight storage is unavailable or misaligned, or the bone is out of range. |

The index arguments are nonnegative signed 32-bit numbers. Omission or
`undefined` selects zero. Writes update the shared SDK record. Preserve its
original counts and offsets so methods can resolve the model's native data.

```js
const {
	INVALID_MODEL_HANDLE,
	FindModelHandle,
	Release,
	RequireModelHeader,
} = require("studio");

function ReadSequenceVectorComponents(Vector) {
	return { X: Vector.X, Y: Vector.Y, Z: Vector.Z, Address: Vector.Address };
}

function TemporarilyAdjustFirstSequence(strModelPath, flScale = 0.5) {
	if ((typeof flScale !== "number") || !Number.isFinite(flScale)) {
		throw new TypeError("flScale must be a finite number.");
	}

	const hModelHandle = FindModelHandle(strModelPath);
	if (hModelHandle === INVALID_MODEL_HANDLE) {
		throw new Error(`Model is unavailable: ${strModelPath}`);
	}

	const vecRestorations = [];
	const ApplyTemporaryEdits = () => {
		const Header = RequireModelHeader(hModelHandle);
		const vecLocalSequences = Header.LocalSequences();
		if (vecLocalSequences.length === 0) {
			return null;
		}

		const Sequence = Header.GetLocalSequence(0);
		if (Sequence === null) {
			return null;
		}

		const flOriginalFadeInTime = Sequence.FadeInTime;
		const flOriginalFadeOutTime = Sequence.FadeOutTime;

		vecRestorations.push({
			PropertyName: "FadeInTime",
			Apply() {
				Sequence.FadeInTime = flOriginalFadeInTime;
			},
		});
		Sequence.FadeInTime = flOriginalFadeInTime * flScale;

		vecRestorations.push({
			PropertyName: "FadeOutTime",
			Apply() {
				Sequence.FadeOutTime = flOriginalFadeOutTime;
			},
		});
		Sequence.FadeOutTime = flOriginalFadeOutTime * flScale;

		return {
			LocalEntryNode: Sequence.LocalEntryNode,
			LocalExitNode: Sequence.LocalExitNode,
			ModelHeaderOffset: Sequence.ModelHeaderOffset,
			NextSequence: Sequence.NextSequence,
			Address: Sequence.Address,
			Activity: Sequence.Activity,
			Label: Sequence.Label,
			ActivityOffset: Sequence.ActivityOffset,
			ActivityWeight: Sequence.ActivityWeight,
			AnimationOffset: Sequence.AnimationOffset,
			BlendCount: Sequence.BlendCount,
			EventCount: Sequence.EventCount,
			EventOffset: Sequence.EventOffset,
			Flags: Sequence.Flags,
			LabelOffset: Sequence.LabelOffset,
			MovementOffset: Sequence.MovementOffset,
			NodeFlags: Sequence.NodeFlags,
			AnimationIndex: Sequence.GetAnimationIndex(),
			HeaderAddress: Sequence.GetModelHeader().Address,
			Maximums: ReadSequenceVectorComponents(Sequence.Maximums),
			Minimums: ReadSequenceVectorComponents(Sequence.Minimums),
		};
	};

	let bOperationFailed = false;
	let OperationError;
	let Result = null;

	try {
		Result = ApplyTemporaryEdits();
	} catch (CaughtError) {
		bOperationFailed = true;
		OperationError = CaughtError;
	}

	const vecCleanupErrors = [];
	const vecUnconfirmedRestorations = [];
	for (const Restoration of vecRestorations) {
		try {
			Restoration.Apply();
		} catch (CleanupError) {
			vecCleanupErrors.push(CleanupError);
			vecUnconfirmedRestorations.push(Restoration.PropertyName);
		}
	}

	let bReferenceReleaseOutcomeUnknown = false;
	try {
		Release(hModelHandle);
	} catch (CleanupError) {
		bReferenceReleaseOutcomeUnknown = true;
		vecCleanupErrors.push(CleanupError);
	}

	if (vecCleanupErrors.length > 0) {
		const vecErrors = bOperationFailed ? [OperationError, ...vecCleanupErrors] : vecCleanupErrors;
		const Failure = new AggregateError(vecErrors, "Temporary studio edit cleanup requires investigation.");
		Failure.ModelHandle = hModelHandle;
		Failure.UnconfirmedRestorations = vecUnconfirmedRestorations;
		Failure.ReferenceReleaseOutcomeUnknown = bReferenceReleaseOutcomeUnknown;
		throw Failure;
	}

	if (bOperationFailed) {
		throw OperationError;
	}

	return Result;
}

module.exports = { TemporarilyAdjustFirstSequence };
```

The helper returns `null` when the first local sequence is absent. Otherwise
it copies sequence fields while the reference is held, then restores the fade
times and attempts release. The returned addresses are inspection values.

## Attachments

An attachment record borrows one `mstudioattachment_t`.

| Member | Type |
| --- | --- |
| `Address` | Exact borrowed `mstudioattachment_t` address as `bigint`. |
| `NameOffset`, `LocalBone` | Writable native signed 32-bit integers. |
| `Name` | Read-only string or `null`. |
| `Flags` | Writable unsigned 32-bit integer. |
| `LocalTransform` | Live `matrix3x4_t`. |

```js
const {
	INVALID_ATTACHMENT_INDEX,
	INVALID_MODEL_HANDLE,
	FindModelHandle,
	Release,
	RequireModelHeader,
} = require("studio");

function ReadAttachmentMatrixComponents(vecMatrixRows) {
	const vecCopiedMatrixRows = [];
	for (let unRowIndex = 0; unRowIndex < vecMatrixRows.length; unRowIndex += 1) {
		const vecMatrixRow = vecMatrixRows[unRowIndex];
		const vecCopiedComponents = [];
		for (let unComponentIndex = 0; unComponentIndex < vecMatrixRow.length; unComponentIndex += 1) {
			vecCopiedComponents.push(vecMatrixRow[unComponentIndex]);
		}

		vecCopiedMatrixRows.push(vecCopiedComponents);
	}

	return { Address: vecMatrixRows.Address, Rows: vecCopiedMatrixRows };
}

function TemporarilyOffsetNamedAttachment(strModelPath, flOffset = 0.5) {
	if ((typeof flOffset !== "number") || !Number.isFinite(flOffset)) {
		throw new TypeError("flOffset must be a finite number.");
	}

	const hModelHandle = FindModelHandle(strModelPath);
	if (hModelHandle === INVALID_MODEL_HANDLE) {
		throw new Error(`Model is unavailable: ${strModelPath}`);
	}

	const unTranslationComponentIndex = 3;

	const vecRestorations = [];
	const ApplyTemporaryEdits = () => {
		const Header = RequireModelHeader(hModelHandle);
		const vecAttachments = Header.Attachments();
		let nAttachmentIndex = INVALID_ATTACHMENT_INDEX;
		for (let unAttachmentScanIndex = 0; unAttachmentScanIndex < vecAttachments.length; unAttachmentScanIndex += 1) {
			const strAttachmentName = vecAttachments[unAttachmentScanIndex].Name;
			if ((typeof strAttachmentName === "string") && (strAttachmentName.length > 0)) {
				nAttachmentIndex = unAttachmentScanIndex;
				break;
			}
		}

		if (nAttachmentIndex === INVALID_ATTACHMENT_INDEX) {
			return null;
		}

		const Attachment = Header.GetAttachment(nAttachmentIndex);
		if (Attachment === null) {
			return null;
		}

		const vecMatrixRows = Attachment.LocalTransform;
		const vecMatrixRow = vecMatrixRows[0];
		const flOriginalTranslationX = vecMatrixRow[unTranslationComponentIndex];
		vecRestorations.push({
			PropertyName: "LocalTransform[0][3]",
			Apply() {
				vecMatrixRow[unTranslationComponentIndex] = flOriginalTranslationX;
			},
		});

		vecMatrixRow[unTranslationComponentIndex] = flOriginalTranslationX + flOffset;

		return {
			LocalTransform: ReadAttachmentMatrixComponents(vecMatrixRows),
			LocalBone: Attachment.LocalBone,
			Address: Attachment.Address,
			Name: Attachment.Name,
			Flags: Attachment.Flags,
			NameOffset: Attachment.NameOffset,
		};
	};

	let bOperationFailed = false;
	let OperationError;
	let Result = null;

	try {
		Result = ApplyTemporaryEdits();
	} catch (CaughtError) {
		bOperationFailed = true;
		OperationError = CaughtError;
	}

	const vecCleanupErrors = [];
	const vecUnconfirmedRestorations = [];
	for (const Restoration of vecRestorations) {
		try {
			Restoration.Apply();
		} catch (CleanupError) {
			vecCleanupErrors.push(CleanupError);
			vecUnconfirmedRestorations.push(Restoration.PropertyName);
		}
	}

	let bReferenceReleaseOutcomeUnknown = false;
	try {
		Release(hModelHandle);
	} catch (CleanupError) {
		bReferenceReleaseOutcomeUnknown = true;
		vecCleanupErrors.push(CleanupError);
	}

	if (vecCleanupErrors.length > 0) {
		const vecErrors = bOperationFailed ? [OperationError, ...vecCleanupErrors] : vecCleanupErrors;
		const Failure = new AggregateError(vecErrors, "Temporary studio edit cleanup requires investigation.");
		Failure.ModelHandle = hModelHandle;
		Failure.UnconfirmedRestorations = vecUnconfirmedRestorations;
		Failure.ReferenceReleaseOutcomeUnknown = bReferenceReleaseOutcomeUnknown;
		throw Failure;
	}

	if (bOperationFailed) {
		throw OperationError;
	}

	return Result;
}

module.exports = { TemporarilyOffsetNamedAttachment };
```

The helper selects the first attachment with a non-empty name and returns
`null` if it cannot resolve one. On success it returns a copy of the
adjusted transform and scalar fields after restoring the native value.

## Errors And Safety

Lookups validate model paths and handle representations before using the
cache. Keep a confirmed reference while accessing nested records. Each
successful acquisition requires one release. When a lookup fails to publish
its result, the native owner attempts release and logs any cleanup failure
while preserving the original exception.

Use live views on the game thread while the SDK cache remains available.
Discard views before cache invalidation, model reload, a map transition or
plugin unload even if a reference remains outstanding. Preserve the loaded
model's counts, offsets and indexes. Treat `Address` as read-only identity
metadata for the lifetime of the borrowed record.

Temporary edits affect the shared model. Attempt every applicable restoration
before releasing the reference. The examples report the original error,
including a falsy thrown value, followed by cleanup errors in attempt order.
`UnconfirmedRestorations` and `ReferenceReleaseOutcomeUnknown` identify native
effects that require investigation before recovery.

## Related Modules

- Model-cache handles, reference management and header lookup are documented in
  [`studio/cache`](studio-cache.md).
- Model types, studio flags and index sentinels are documented in
  [`studio/constants`](studio-constants.md).
- Owned and address-backed general-purpose math types are available through
  [`mathlib`](mathlib.md).
