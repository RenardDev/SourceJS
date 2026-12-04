# `require("studio/constants")`

Use the contents to find model types, flag masks or invalid index values.

`studio/constants` exposes the selected HL2SDK branch's values for model
types, studio flags and missing indexes. Use the exports when interpreting
`model_t`, building a mask or checking for a missing bone or attachment.

The package exports the plugin context's native `sourcejs["studio/constants"]`
object directly. Loading it acquires no model references.

## Contents

- [Import](#import)
- [Exports](#exports)
- [Model Types](#model-types)
- [Studio Flags](#studio-flags)
- [Editing Header Flags](#editing-header-flags)
- [Invalid Indexes](#invalid-indexes)
- [Errors and Lifetime](#errors-and-lifetime)
- [Common Mistakes](#common-mistakes)
- [Related Modules](#related-modules)

## Import

Use named imports for the constant families your plugin reads.

```js
const {
	INVALID_ATTACHMENT_INDEX,
	INVALID_BONE_INDEX,
	ModelType,
	StudioFlags,
} = require("studio/constants");
```

Each isolated plugin context gets its own exports and namespace objects.
SourceJS installs them and their members as own data properties without
invoking inherited setters. Leave their values unchanged so other consumers
in the same context continue to see the SDK constants.

## Exports

| Export | Type | Result |
| --- | --- | --- |
| `INVALID_ATTACHMENT_INDEX` | `number` | `-1`, the no-match result for an attachment index. |
| `INVALID_BONE_INDEX` | `number` | `-1`, the no-match result for a bone index. |
| `ModelType` | `object` | Exact selected-SDK `modtype_t` values. |
| `StudioFlags` | `object` | Exact selected-SDK `STUDIO_*` values exposed by SourceJS. |

SDK-dependent constants appear only on branches that define them.

## Model Types

`ModelType` has the same four members on every supported SDK:

| Member | Value | SDK value | Meaning |
| --- | ---: | --- | --- |
| `Bad` | `0` | `mod_bad` | Invalid, unknown or unresolved model. |
| `Brush` | `1` | `mod_brush` | BSP brush model. |
| `Sprite` | `2` | `mod_sprite` | Sprite model. |
| `Studio` | `3` | `mod_studio` | Studio `.mdl` model. |

Use the namespace when an extension or native record supplies a model type.
The classifier distinguishes `ModelType.Bad` from unexpected values.

```js
const { ModelType } = require("studio/constants");

function DescribeModelType(nModelType) {
	switch (nModelType) {
		case ModelType.Bad:
			return "bad";

		case ModelType.Brush:
			return "brush";

		case ModelType.Sprite:
			return "sprite";

		case ModelType.Studio:
			return "studio";

		default:
			throw new RangeError(`Unknown model type: ${nModelType}`);
	}
}
```

`DescribeModelType(ModelType.Studio)` returns `"studio"`. Passing `27` throws
`RangeError`.

## Studio Flags

`StudioFlags` maps the SDK's `STUDIO_*` model and render macros to JavaScript
`number` values. `Header.Flags` uses the separate `STUDIOHDR_FLAGS_*` family
from `studiohdr_t.flags`.

| Member | Value | SDK value | Availability |
| --- | ---: | --- | --- |
| `None` | `0x00000000` | `STUDIO_NONE` | Every supported SDK. |
| `Render` | `0x00000001` | `STUDIO_RENDER` | Every supported SDK. |
| `ViewTransformAttachments` | `0x00000002` | `STUDIO_VIEWXFORMATTACHMENTS` | Every supported SDK. |
| `DrawTranslucentSubmodels` | `0x00000004` | `STUDIO_DRAWTRANSLUCENTSUBMODELS` | Every supported SDK. |
| `TwoPass` | `0x00000008` | `STUDIO_TWOPASS` | Every supported SDK. |
| `StaticLighting` | `0x00000010` | `STUDIO_STATIC_LIGHTING` | Every supported SDK. |
| `Wireframe` | `0x00000020` | `STUDIO_WIREFRAME` | Every supported SDK. |
| `ItemBlink` | `0x00000040` | `STUDIO_ITEM_BLINK` | Every supported SDK. |
| `NoShadows` | `0x00000080` | `STUDIO_NOSHADOWS` | Every supported SDK. |
| `WireframePhysicsCollision` | `0x00000100` | `STUDIO_WIREFRAME_VCOLLIDE` | Omitted with `SOURCEJS_OLD_CONSOLE_API`. |
| `ShadowDepthTexture` | `0x40000000` | `STUDIO_SHADOWDEPTHTEXTURE` | Omitted with `SOURCEJS_OLD_CONSOLE_API`. |
| `Transparency` | `0x80000000` | `STUDIO_TRANSPARENCY` | Every supported SDK. |

JavaScript's `|` and `&` yield signed 32-bit results. Use `>>> 0` to express a
combined mask as an unsigned `number` when it includes the high bit, such as
`StudioFlags.Transparency` (`2147483648`).

```js
const { StudioFlags } = require("studio/constants");

const g_unMaximumStudioFlagMask = 0xFFFFFFFF;

function CreateStudioFlagSet(...vecFlags) {
	let unCombinedFlags = StudioFlags.None;
	for (const unFlag of vecFlags) {
		if (!Number.isInteger(unFlag) || (unFlag < 0) || (unFlag > g_unMaximumStudioFlagMask)) {
			throw new TypeError("Flags must be unsigned 32-bit integer masks.");
		}

		unCombinedFlags = (unCombinedFlags | unFlag) >>> 0;
	}

	return unCombinedFlags;
}

function HasStudioFlag(unFlags, unFlag) {
	if (!Number.isInteger(unFlags) || (unFlags < 0) || (unFlags > g_unMaximumStudioFlagMask)
		|| !Number.isInteger(unFlag) || (unFlag < 0) || (unFlag > g_unMaximumStudioFlagMask)) {
		throw new TypeError("Flags must be unsigned 32-bit integer masks.");
	}

	return ((unFlags >>> 0) & (unFlag >>> 0)) !== 0;
}

function GetStudioFlagCapabilities() {
	return { HasShadowDepthTexture: Object.hasOwn(StudioFlags, "ShadowDepthTexture"), HasWireframePhysicsCollision: Object.hasOwn(StudioFlags, "WireframePhysicsCollision") };
}
```

`CreateStudioFlagSet(StudioFlags.Render, StudioFlags.Transparency)` returns
`2147483649`. `HasStudioFlag(unFlags, unFlag)` tests for any shared bit. A zero
`unFlag` always returns `false`. Both helpers require unsigned 32-bit integer
masks. Check SDK-dependent members with `Object.hasOwn()` before combining
flags.

## Editing Header Flags

`Header.Flags` holds signed 32-bit model metadata. Use `STUDIOHDR_FLAGS_*`
masks from an integration that matches the selected SDK. Bit zero, for
example, means `STUDIOHDR_FLAGS_AUTOGENERATED_HITBOX` in a header and
`StudioFlags.Render` in a render mask.

Use this helper only when the selected SDK and model permit the metadata edit
and the caller can restore the original value safely. The write affects the
shared cached header. `FindModelHandle(strModelPath)` transfers one native
reference for a valid result. The helper validates the signed mask, then
attempts both restoration and release even if the callback or a setter
throws.

```js
const {
	INVALID_MODEL_HANDLE,
	FindModelHandle,
	Release,
	RequireModelHeader,
} = require("studio/cache");

const g_nMinimumHeaderFlagMask = -0x80000000;
const g_nMaximumHeaderFlagMask = 0x7FFFFFFF;

function WithTemporaryHeaderFlags(strModelPath, nAdditionalHeaderFlags, Callback) {
	if (typeof Callback !== "function") {
		throw new TypeError("Callback must be a function.");
	}

	if (!Number.isInteger(nAdditionalHeaderFlags) || (nAdditionalHeaderFlags < g_nMinimumHeaderFlagMask) || (nAdditionalHeaderFlags > g_nMaximumHeaderFlagMask)) {
		throw new TypeError("nAdditionalHeaderFlags must be a signed 32-bit header mask.");
	}

	const hModelHandle = FindModelHandle(strModelPath);
	if (hModelHandle === INVALID_MODEL_HANDLE) {
		throw new Error(`Model is unavailable: ${strModelPath}`);
	}

	let Header;
	let nOriginalFlags = 0;
	let bOriginalFlagsRead = false;
	let bOperationFailed = false;
	let OperationError;
	let Result;

	try {
		Header = RequireModelHeader(hModelHandle);
		nOriginalFlags = Header.Flags;
		bOriginalFlagsRead = true;
		Header.Flags = nOriginalFlags | nAdditionalHeaderFlags;

		Result = Callback(Header);
	} catch (CaughtError) {
		bOperationFailed = true;
		OperationError = CaughtError;
	}

	const vecCleanupErrors = [];
	let bFlagsRestoreOutcomeUnknown = false;

	if (bOriginalFlagsRead) {
		try {
			Header.Flags = nOriginalFlags;
		} catch (CleanupError) {
			bFlagsRestoreOutcomeUnknown = true;
			vecCleanupErrors.push(CleanupError);
		}
	}

	let bReleaseOutcomeUnknown = false;
	try {
		Release(hModelHandle);
	} catch (CleanupError) {
		bReleaseOutcomeUnknown = true;
		vecCleanupErrors.push(CleanupError);
	}

	if (vecCleanupErrors.length > 0) {
		const vecErrors = bOperationFailed ? [OperationError, ...vecCleanupErrors] : vecCleanupErrors;
		const Failure = new AggregateError(vecErrors, "Temporary header flag cleanup requires investigation.");
		Failure.ModelHandle = hModelHandle;
		Failure.FlagsRestoreOutcomeUnknown = bFlagsRestoreOutcomeUnknown;
		Failure.UnconfirmedReleaseCount = bReleaseOutcomeUnknown ? 1 : 0;
		throw Failure;
	}

	if (bOperationFailed) {
		throw OperationError;
	}

	return Result;
}
```

`WithTemporaryHeaderFlags(strModelPath, nAdditionalHeaderFlags, Header => Header.Flags)`
returns a detached signed `number`. The callback borrows `Header` only for
its synchronous invocation. Finish all reads in the callback and leave
reference management to the helper. The helper returns the callback value
as-is and completes cleanup before any asynchronous continuation.

On cleanup failure, `AggregateError.errors` lists the original operation
exception, when present, followed by restore and release failures in attempt
order. The error also carries `ModelHandle`, `FlagsRestoreOutcomeUnknown` and
`UnconfirmedReleaseCount`. A failed setter or release can already have changed
native state. Resolve that outcome before attempting further native calls.
After successful cleanup, the original thrown value or callback result is
preserved unchanged.

## Invalid Indexes

Both exported sentinels equal `-1`. Check the appropriate sentinel before
passing a search result to a native method that requires a valid index.

This workflow acquires one model reference, searches the live bone and
attachment records, then releases the reference. The result holds only
copied numbers and booleans.

```js
const {
	INVALID_ATTACHMENT_INDEX,
	INVALID_BONE_INDEX,
} = require("studio/constants");
const {
	INVALID_MODEL_HANDLE,
	FindModelHandle,
	Release,
	RequireModelHeader,
} = require("studio/cache");

function InspectStudioIndexes(strModelPath, strAttachmentName) {
	const hModelHandle = FindModelHandle(strModelPath);
	if (hModelHandle === INVALID_MODEL_HANDLE) {
		throw new Error(`Model is unavailable: ${strModelPath}`);
	}

	let bOperationFailed = false;
	let OperationError;
	let Result;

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

		const vecAttachments = Header.Attachments();
		let nAttachmentIndex = INVALID_ATTACHMENT_INDEX;
		for (let unAttachmentIndex = 0; unAttachmentIndex < vecAttachments.length; unAttachmentIndex += 1) {
			if (vecAttachments[unAttachmentIndex].Name === strAttachmentName) {
				nAttachmentIndex = unAttachmentIndex;
				break;
			}
		}

		Result = {
			HasAttachment: nAttachmentIndex !== INVALID_ATTACHMENT_INDEX,
			HasRootBone: nRootBoneIndex !== INVALID_BONE_INDEX,
			AttachmentIndex: nAttachmentIndex,
			RootBoneIndex: nRootBoneIndex,
		};
	} catch (CaughtError) {
		bOperationFailed = true;
		OperationError = CaughtError;
	}

	try {
		Release(hModelHandle);
	} catch (CleanupError) {
		const vecErrors = bOperationFailed ? [OperationError, CleanupError] : [CleanupError];
		const Failure = new AggregateError(vecErrors, "Studio index cleanup requires investigation.");
		Failure.ModelHandle = hModelHandle;
		Failure.UnconfirmedReleaseCount = 1;
		throw Failure;
	}

	if (bOperationFailed) {
		throw OperationError;
	}

	return Result;
}
```

For a model with a root bone and an `eyes` attachment both at index `0`,
`InspectStudioIndexes(strModelPath, "eyes")` returns both zero indexes and
sets both presence fields to `true`. A missing attachment produces
`AttachmentIndex: INVALID_ATTACHMENT_INDEX` and `HasAttachment: false`.
On release failure, `AggregateError.errors` includes any operation failure
first, followed by the release error. The helper flags the unconfirmed
release and leaves further recovery to the caller.

## Errors and Lifetime

Loading the module requires the SourceJS native runtime. Installation checks
each property definition, preserves pending V8 exceptions or termination
and translates C++ exceptions at the JavaScript boundary.

Run cache operations synchronously on the game thread while the SDK cache is
available. Release only confirmed references. For example, a valid handle
from `FindModelHandle()` still needs cleanup if `RequireModelHeader()` throws.
A borrowed header, bone or attachment remains subject to cache invalidation
even while the caller owns a reference. Discard these records before release,
cache invalidation, model reload, a map transition or plugin unload.

Restore temporary metadata before release. If a native setter or release
throws, record the error and establish which effects occurred before
attempting recovery. A possibly freed handle is unsafe to query.

## Common Mistakes

- Prefer named SDK constants to numeric literals in plugin source.
- Test availability with `Object.hasOwn()`. A truthiness check treats a valid
  zero-valued constant as absent.
- Convert a signed bitwise result with `>>> 0` before comparing it to the
  unsigned `Transparency` value.
- Check the search sentinel before calling `GetBone()` or `GetAttachment()`.

## Related Modules

- [`studio`](studio.md) documents complete live model, header, bone, hitbox, sequence and attachment records.
- [`studio/cache`](studio-cache.md) documents model handles, reference ownership and live header lookup.
