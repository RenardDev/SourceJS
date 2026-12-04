# `require("studio/cache")`

Use the contents to find the workflow for model lookup, headers or
reference management. A successful lookup acquires an `IMDLCache` reference.
Balance each confirmed acquisition and discard borrowed headers before
release. A release exception can leave the native reference count uncertain.

`studio/cache` returns the exact native object installed at
`sourcejs["studio/cache"]`. It exposes model handles, reference operations and
borrowed `studiohdr_t` records. Model and flag constants are available through
`studio/constants`.

## Contents

- [Import](#import)
- [SDK Capabilities](#sdk-capabilities)
- [Exports](#exports)
- [Cache Data Types](#cache-data-types)
- [Model Records](#model-records)
- [Model Headers](#model-headers)
- [Additional References](#additional-references)
- [Errors And Lifetime](#errors-and-lifetime)
- [Related Modules](#related-modules)

## Import

```js
const {
	INVALID_MODEL_HANDLE,
	ModelCacheDataType,
	AddReference,
	FindModel,
	FindModelHandle,
	GetModelHeader,
	GetModelHeaderAddress,
	GetModelName,
	GetReferenceCount,
	Release,
	RequireModelHeader,
} = require("studio/cache");
```

## SDK Capabilities

Builds with `SOURCEJS_OLD_CONSOLE_API` omit the module-level
`GetReferenceCount()` function, the model record's `GetReferenceCount()`
method and `ModelCacheDataType.DecodedAnimationBlock`. Check the relevant
object with `Object.hasOwn()` before using these SDK-dependent members.

## Exports

| Export | Result |
| --- | --- |
| `INVALID_MODEL_HANDLE` | Selected SDK's numeric `MDLHANDLE_INVALID`. |
| `ModelCacheDataType` | Available native `MDLCacheDataType_t` values. |
| `FindModel(strModelPath)` | Calls `IMDLCache::FindMDL` and returns a record containing the result handle. A valid handle transfers one native reference. |
| `FindModelHandle(strModelPath)` | Returns the result handle from `IMDLCache::FindMDL` as a `number`. A valid handle transfers one native reference. |
| `AddReference(hModelHandle)` | Adds one native reference and returns the native `AddRef` result as a signed `number`. |
| `Release(hModelHandle)` | Releases one native reference and returns the native `Release` result as a signed `number`. |
| `GetReferenceCount(hModelHandle)` | Returns the current native reference count on SDKs that expose it. |
| `GetModelName(hModelHandle)` | Current cache model name. |
| `GetModelHeaderAddress(hModelHandle)` | Exact `studiohdr_t` address as `bigint`, or `0n`. |
| `GetModelHeader(hModelHandle)` | Live borrowed header or `null`. |
| `RequireModelHeader(hModelHandle)` | Returns the live borrowed header. Throws if it cannot resolve one. |

## Cache Data Types

`ModelCacheDataType` exposes the SDK constants `StudioHeader`,
`StudioHardwareData`, `PhysicsCollision`, `AnimationBlock`, `VirtualModel` and
`Vertices`. Some SDKs also expose `DecodedAnimationBlock`.

An extension that forwards `IMDLCacheNotify` data types can use these values
to decide when to discard borrowed views. The example classifies two data
types. The native reference and the engine's lifetime rules still apply.

```js
const { ModelCacheDataType } = require("studio/cache");

function CreateCacheDataTypeClassifier() {
	const setInvalidatingTypes = new Set([
		ModelCacheDataType.StudioHeader,
		ModelCacheDataType.PhysicsCollision,
	]);

	return {
		HasDecodedAnimationBlock: Object.hasOwn(ModelCacheDataType, "DecodedAnimationBlock"),
		ShouldDiscardBorrowedViews(nCacheDataType) {
			return setInvalidatingTypes.has(nCacheDataType);
		},
	};
}

module.exports = { CreateCacheDataTypeClassifier };
```

## Model Records

`FindModel(strModelPath)` returns a record with `Handle`, `IsValid()` and
`GetName()`. On supported SDKs it also exposes `GetReferenceCount()`. A
successful lookup transfers one native reference. The caller must release it.
An invalid record has `Handle === INVALID_MODEL_HANDLE`, returns `false` from
`IsValid()` and transfers no reference.

```js
const {
	INVALID_MODEL_HANDLE,
	FindModel,
	Release,
} = require("studio/cache");

function CreateCachedModel(strModelPath) {
	const Model = FindModel(strModelPath);
	const hModelHandle = Model.Handle;
	if (hModelHandle === INVALID_MODEL_HANDLE) {
		throw new Error(`Model is unavailable: ${strModelPath}`);
	}

	let bDisposed = false;

	try {
		if (!Model.IsValid()) {
			throw new Error(`Model is unavailable: ${strModelPath}`);
		}

		return {
			Handle: hModelHandle,
			Inspect() {
				if (bDisposed) {
					throw new Error("Cached model is disposed");
				}

				const Inspection = { Name: Model.GetName(), Valid: Model.IsValid() };
				if (Object.hasOwn(Model, "GetReferenceCount")) {
					Inspection.ReferenceCount = Model.GetReferenceCount();
				}

				return Inspection;
			},
			Dispose() {
				if (bDisposed) {
					return false;
				}

				bDisposed = true;
				try {
					Release(hModelHandle);
				} catch (CleanupError) {
					const Failure = new AggregateError([CleanupError], "Model release outcome is unknown.");
					Failure.ModelHandle = hModelHandle;
					Failure.UnconfirmedReleaseCount = 1;
					throw Failure;
				}

				return true;
			},
		};
	} catch (OperationError) {
		try {
			Release(hModelHandle);
		} catch (CleanupError) {
			const Failure = new AggregateError([OperationError, CleanupError], "Model setup and release failed.");
			Failure.ModelHandle = hModelHandle;
			Failure.UnconfirmedReleaseCount = 1;
			throw Failure;
		}

		throw OperationError;
	}
}

module.exports = { CreateCachedModel };
```

`Handle` is a writable own data property. Methods read the receiver's
current handle, so preserve the original value and capture it for cleanup.
Copying the record transfers no reference. `IsValid()` checks the handle's
SDK range and invalid sentinel while the cache is available.

Stop using the model record before release. The controller sets its disposed
flag before calling native `Release()`, so reentrant inspection and repeated
disposal cannot use the reference after an uncertain release outcome.

## Model Headers

`FindModelHandle(strModelPath)` transfers one reference for a valid result.
`GetModelHeader(hModelHandle)` returns a borrowed record or `null` when the
cache returns no header. `RequireModelHeader(hModelHandle)` throws on absence.
`GetModelHeaderAddress(hModelHandle)` returns the borrowed `studiohdr_t`
address as a `bigint`, or `0n` when absent. These are separate cache queries.

```js
const {
	INVALID_MODEL_HANDLE,
	FindModelHandle,
	GetModelHeader,
	GetModelHeaderAddress,
	GetModelName,
	Release,
	RequireModelHeader,
} = require("studio/cache");

function CreateCachedModelHeader(strModelPath) {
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

		if ((NullableHeader === null) || (unHeaderAddress === 0n)) {
			throw new Error(`Model header is not loaded: ${strModelPath}`);
		}

		Header = RequireModelHeader(hModelHandle);
	} catch (OperationError) {
		try {
			Release(hModelHandle);
		} catch (CleanupError) {
			const Failure = new AggregateError([OperationError, CleanupError], "Model header setup and release failed.");
			Failure.ModelHandle = hModelHandle;
			Failure.UnconfirmedReleaseCount = 1;
			throw Failure;
		}

		throw OperationError;
	}

	let bDisposed = false;

	return {
		Header,
		Inspect() {
			if (bDisposed) {
				throw new Error("Cached model header is disposed");
			}

			return {
				Address: unHeaderAddress,
				NullableHeaderAddress: NullableHeader.Address,
				RequiredAddress: Header.Address,
				ModelName: GetModelName(hModelHandle),
				Name: Header.Name,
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
				Failure.UnconfirmedReleaseCount = 1;
				throw Failure;
			}

			return true;
		},
	};
}

module.exports = { CreateCachedModelHeader };
```

Discard `Header`, any children borrowed from it and cached addresses before
calling `Dispose()`. The controller owns one reference. It marks itself
disposed before attempting release, including when that attempt throws.
See the [studio module](studio.md) for header, bone, hitbox, sequence and
attachment fields.

## Additional References

Use `AddReference(hModelHandle)` when a component needs its own reference to
a valid handle. This workflow requires `GetReferenceCount()` on the selected
SDK. It invokes `Callback` synchronously while holding both references and
cleans them up before returning. It forwards the callback value unchanged,
including a Promise or thenable. If asynchronous work needs the model,
acquire a separately owned reference before the callback returns.

```js
const {
	INVALID_MODEL_HANDLE,
	AddReference,
	FindModelHandle,
	GetReferenceCount,
	Release,
} = require("studio/cache");

function WithAddedCacheReference(strModelPath, Callback) {
	if (typeof Callback !== "function") {
		throw new TypeError("Callback must be a function.");
	}

	if (typeof GetReferenceCount !== "function") {
		throw new Error("WithAddedCacheReference() requires GetReferenceCount support.");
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

		Result = Callback({ CountAfterAdd: nReferenceCountAfterAdd, CurrentReferenceCount: GetReferenceCount(hModelHandle), Handle: hModelHandle });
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
		const Failure = new AggregateError(vecErrors, "Cache reference outcome requires investigation.");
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

module.exports = { WithAddedCacheReference };
```

The callback borrows the handle. The helper manages both references and
attempts each cleanup even if the other release throws. If `AddReference()`
throws, the helper attempts only the confirmed lookup release and reports
`AddReferenceOutcomeUnknown`. The SDK may already have changed the count.

After confirmed cleanup, the helper preserves the original operation error.
For cleanup or uncertain acquisition, `AggregateError.errors` records the
operation error when present, including a falsy thrown value, followed by
cleanup errors in attempt order. `ModelHandle`, `UnconfirmedReleaseCount`
and `AddReferenceOutcomeUnknown` describe the uncertain outcome. Resolve it
against the native lifecycle before considering another release.

## Errors And Lifetime

- Use a non-empty model path without embedded NUL. Validation happens before
  the native lookup.
- Pass a nonnegative integer `number` within the selected SDK's
  `MDLHandle_t` range, excluding `INVALID_MODEL_HANDLE`.
- `GetModelName()` throws when the cache returns no name.
- Balance every valid lookup result and each successful `AddReference()`
  with one release.

Cache calls are synchronous game-thread operations and require a live SDK
cache. Keep a confirmed reference while using a borrowed record. Discard
records and addresses before cache invalidation, model reload, map transition
or plugin unload. `IsValid()` checks the handle representation only. Treat
`Address` as read-only identity for borrowed native storage, expressed as an
exact JavaScript `bigint`.

After an acquisition or release exception, resolve the native outcome before
retrying. A possibly freed handle is unsafe to query for recovery.

Native callbacks preserve pending V8 exceptions and translate C++ exceptions
at the JavaScript boundary. Lookup ownership transfers after result
publication. If publication fails, the native owner attempts one release and
logs a cleanup exception while preserving the original failure. Earlier
native effects can remain applied. Cache exports and data-type constants use
own properties. Installation stops on an error without invoking inherited
setters.

The [reference-owner test](../../tools/smoke_studio_cache_reference_contracts.js)
compiles the actual owner against a fake SDK cache for 32- and 64-bit targets
and rejects compiled cleanup regressions. Live V8 and engine-cache behavior
require separate runtime coverage.

## Related Modules

- [`studio`](studio.md) combines this cache API with constants and full nested-record documentation.
- [`studio/constants`](studio-constants.md) exposes only model types, studio flags and index sentinels.
