# `require("players/baseclient")`

> AI navigation: read Profile discovery, Wrapping a live client, and Lifecycle
> together before using this ABI-backed type.

The `players/baseclient` module builds a `CBaseClient` memory type from
branch-specific GameData. Packaged profiles describe the internal engine method
`SetName` where its vtable index is known. On a live instance, access the
`MemberFunction` object and invoke it with `BaseClient.SetName.Call(strName)`.
The CSGO profile omits `ReturnType`, so the manager uses `void` and the call
returns `undefined`. Profile overrides must match the native return ABI.

The facade uses [`memory/gamedata`](memory-gamedata.md) to select and merge
`client/CBaseClient.ini`, [`memory/manager`](memory-manager.md) to compile the
type, and [`memory.MakeObject`](memory.md) to wrap an existing `bigint` address.
The implementation is in
[`packages/sourcejs/players/baseclient.js`](../../packages/sourcejs/players/baseclient.js).

Check `HasBaseClientGameData()` first when a plugin supports several SDK
branches. A profile still needs to match the running binary. The functions
`CreateBaseClientType()`, `GetBaseClientType()`, and
`CreateBaseClientFromAddress()` throw `ReferenceError` when the selected branch
lacks a `CBaseClient` profile.

## Contents

- [Import](#import)
- [API](#api)
- [Profile discovery](#profile-discovery)
- [Type creation](#type-creation)
- [Wrapping a live client](#wrapping-a-live-client)
- [Cache lifecycle](#cache-lifecycle)
- [Errors](#errors)
- [Lifecycle](#lifecycle)
- [Related modules](#related-modules)

## Import

```js
const {
	ClearBaseClientCache,
	CreateBaseClientType,
	CreateBaseClientFromAddress,
	GetBaseClientGameDataPaths,
	GetBaseClientType,
	HasBaseClientGameData,
	LoadBaseClientGameData,
} = require("players/baseclient");

const g_vecBaseClientFunctions = [
	ClearBaseClientCache,
	CreateBaseClientType,
	CreateBaseClientFromAddress,
	GetBaseClientGameDataPaths,
	GetBaseClientType,
	HasBaseClientGameData,
	LoadBaseClientGameData,
];
for (const BaseClientFunction of g_vecBaseClientFunctions) {
	if (typeof BaseClientFunction !== "function") {
		throw new Error("players/baseclient does not expose its complete API.");
	}
}
```

## API

| Export | Result | Purpose |
| --- | --- | --- |
| `ClearBaseClientCache()` | `true` | Clear the type and shared GameData caches. |
| `CreateBaseClientType(strSDKBranch = undefined, BaseType = CustomType)` | constructor | Compile the selected profile and replace the cached type. |
| `CreateBaseClientFromAddress(unBaseClientAddress, strSDKBranch = undefined)` | `BaseClient` | Wrap the native client address using the selected type. |
| `GetBaseClientGameDataPaths(strSDKBranch = undefined)` | string array | Return candidate profile paths. |
| `GetBaseClientType(strSDKBranch = undefined)` | constructor | Reuse the cached type for the requested branch or compile a new one. |
| `HasBaseClientGameData(strSDKBranch = undefined)` | boolean | Test whether a profile exists. |
| `LoadBaseClientGameData(strSDKBranch = undefined)` | object | Return the shared, mutable profile object. An absent profile produces an empty object. |

An omitted `strSDKBranch` selects the running SDK branch. Candidate paths
appear in merge order and may include absent files.

`CreateBaseClientFromAddress()` borrows an existing native client. Supply its
positive `bigint` address and keep the client alive throughout use. The
underlying `memory.MakeObject()` also accepts an address-backed object.

## Profile discovery

List the candidate files and check whether the running SDK branch has a
profile. When one exists, inspect its virtual-function section before creating
the client type.

```js
const { BRANCH } = require("memory/manager");
const {
	GetBaseClientGameDataPaths,
	HasBaseClientGameData,
	LoadBaseClientGameData,
} = require("players/baseclient");

const g_vecBaseClientGameDataPaths = GetBaseClientGameDataPaths();
const g_bBaseClientGameDataAvailable = HasBaseClientGameData();

if ((typeof BRANCH !== "string") || (BRANCH.length === 0)) {
	throw new Error("The selected SDK branch is invalid.");
}

if (!Array.isArray(g_vecBaseClientGameDataPaths) || (typeof g_bBaseClientGameDataAvailable !== "boolean")) {
	throw new Error("The selected CBaseClient profile metadata is invalid.");
}

for (const strGameDataPath of g_vecBaseClientGameDataPaths) {
	if ((typeof strGameDataPath !== "string") || (strGameDataPath.length === 0)) {
		throw new Error("A CBaseClient GameData path is invalid.");
	}
}

if (g_bBaseClientGameDataAvailable) {
	const BaseClientGameData = LoadBaseClientGameData();
	if ((BaseClientGameData === null) || (typeof BaseClientGameData !== "object") || Array.isArray(BaseClientGameData)) {
		throw new Error(`The ${BRANCH} CBaseClient profile is invalid.`);
	}

	if ((BaseClientGameData.VirtualFunction === null) || (typeof BaseClientGameData.VirtualFunction !== "object") || Array.isArray(BaseClientGameData.VirtualFunction)) {
		throw new Error(`The ${BRANCH} CBaseClient profile has no virtual-function definition.`);
	}
}
```

Pass a branch explicitly when inspecting profiles for tooling. The example
returns candidate paths and the profile object or `null` if it is absent.
For live use, a constructor must match the running server's ABI.

```js
const { BRANCH } = require("memory/manager");
const {
	GetBaseClientGameDataPaths,
	HasBaseClientGameData,
	LoadBaseClientGameData,
} = require("players/baseclient");

function InspectBaseClientSDKBranch(strSDKBranch) {
	const vecBaseClientGameDataPaths = GetBaseClientGameDataPaths(strSDKBranch);
	const BaseClientGameData = HasBaseClientGameData(strSDKBranch) ? LoadBaseClientGameData(strSDKBranch) : null;

	if (!Array.isArray(vecBaseClientGameDataPaths)) {
		throw new Error(`Invalid CBaseClient profile paths for ${strSDKBranch}.`);
	}

	if ((BaseClientGameData !== null) && ((typeof BaseClientGameData !== "object") || Array.isArray(BaseClientGameData))) {
		throw new Error(`Invalid CBaseClient profile data for ${strSDKBranch}.`);
	}

	return { BaseClientGameData, BaseClientGameDataPaths: vecBaseClientGameDataPaths };
}

InspectBaseClientSDKBranch(BRANCH);

module.exports = { InspectBaseClientSDKBranch };
```

## Type creation

`GetBaseClientType()` reuses the most recently cached constructor when the
branch argument matches. Requesting another branch or calling
`CreateBaseClientType()` replaces it. `ClearBaseClientCache()` clears it.

```js
const { GetBaseClientType, HasBaseClientGameData } = require("players/baseclient");

if (HasBaseClientGameData()) {
	const BaseClientType = GetBaseClientType();
	const CachedBaseClientType = GetBaseClientType();
	if ((BaseClientType !== CachedBaseClientType) || (typeof BaseClientType !== "function")) {
		throw new Error("GetBaseClientType() did not retain the generated CBaseClient type.");
	}

	const SetNameDescriptor = Object.getOwnPropertyDescriptor(BaseClientType.prototype, "SetName");
	if (!SetNameDescriptor || (typeof SetNameDescriptor.get !== "function")) {
		throw new Error("The generated CBaseClient type does not expose its SetName accessor.");
	}
}
```

Pass a `CustomType` subclass to add JavaScript methods to the generated type.
Here `Rename()` forwards the client name to the native `SetName` method.

```js
const { CustomType } = require("memory/manager");
const { CreateBaseClientType, HasBaseClientGameData } = require("players/baseclient");

class NamedClient extends CustomType {
	Rename(strClientName) {
		return this.SetName.Call(strClientName);
	}
}

const g_NamedBaseClientType = HasBaseClientGameData() ? CreateBaseClientType(undefined, NamedClient) : null;
if (g_NamedBaseClientType !== null) {
	if (!(g_NamedBaseClientType.prototype instanceof NamedClient)) {
		throw new Error("CreateBaseClientType() did not preserve the custom base class.");
	}

	const SetNameDescriptor = Object.getOwnPropertyDescriptor(g_NamedBaseClientType.prototype, "SetName");
	if ((typeof g_NamedBaseClientType.prototype.Rename !== "function") || !SetNameDescriptor || (typeof SetNameDescriptor.get !== "function")) {
		throw new Error("The generated custom CBaseClient type is incomplete.");
	}
}
```

On success, `CreateBaseClientType()` replaces the shared `BaseClient`
registration and the module's cached constructor. Use the own property
descriptor to inspect `SetName`. Invoking the getter resolves the native
vtable and requires a live instance address.

## Wrapping a live client

`IServer.GetClient(nClientIndex)` takes a zero-based slot. Subtract one from
the one-based player entity index to get the corresponding slot. On a test
server where you control the selected client's name and lifetime, the example
renames the first connected client, checks the name, and restores it.

```js
const { GetServer } = require("engines/server");
const { GetAllPlayers } = require("players");
const { CreateBaseClientFromAddress, HasBaseClientGameData } = require("players/baseclient");

let g_ConnectedPlayer = null;
for (const CandidatePlayer of GetAllPlayers()) {
	if (CandidatePlayer.IsConnected()) {
		g_ConnectedPlayer = CandidatePlayer;
		break;
	}
}

if (g_ConnectedPlayer && HasBaseClientGameData()) {
	const Server = GetServer();
	if (!Server || (typeof Server.GetClient !== "function")) {
		throw new Error("The live server interface is unavailable.");
	}

	const nClientIndex = g_ConnectedPlayer.Index - 1;
	const ServerClient = Server.GetClient(nClientIndex);
	if (!ServerClient || (typeof ServerClient.Address !== "bigint") || (ServerClient.Address <= 0n) || (ServerClient.Index !== nClientIndex)) {
		throw new Error("The live server client has an invalid identity.");
	}

	const strPreviousClientName = ServerClient.Name;
	if (typeof strPreviousClientName !== "string") {
		throw new Error("The previous client name is not a string.");
	}

	const BaseClient = CreateBaseClientFromAddress(ServerClient.Address);
	if (!BaseClient || (BaseClient.Address !== ServerClient.Address)) {
		throw new Error("The live client view has an inconsistent address.");
	}

	const SetNameMember = BaseClient.SetName;
	if (!SetNameMember || (typeof SetNameMember.Call !== "function")) {
		throw new Error("The live client was wrapped without a valid SetName member.");
	}

	const strNewClientName = "SourceJS Guest";
	let bRenameFailed = false;
	let RenameErrorValue = null;

	try {
		SetNameMember.Call(strNewClientName);

		if (ServerClient.Name !== strNewClientName) {
			throw new Error("The generated CBaseClient.SetName call did not apply the requested name.");
		}
	} catch (RenameError) {
		bRenameFailed = true;
		RenameErrorValue = RenameError;
		throw RenameError;
	} finally {
		try {
			SetNameMember.Call(strPreviousClientName);

			if (ServerClient.Name !== strPreviousClientName) {
				throw new Error("The original client name could not be restored.");
			}
		} catch (RenameRestorationError) {
			if (bRenameFailed) {
				throw new AggregateError([RenameErrorValue, RenameRestorationError], "Client rename and name restoration failed.");
			}

			throw RenameRestorationError;
		}
	}
}
```

The view borrows the engine-owned client. Use an `IClient` address only when
the selected profile matches that binary's `IClient` and `CBaseClient` layout
and vtable. The facade uses the supplied address as-is. Capture the address,
invoke the method, and restore the name synchronously on the game thread.

## Cache lifecycle

After editing profile files, clear both caches and rebuild the generated type.

```js
const {
	ClearBaseClientCache,
	GetBaseClientType,
	HasBaseClientGameData,
} = require("players/baseclient");

if (HasBaseClientGameData()) {
	const PreviousBaseClientType = GetBaseClientType();

	if (!ClearBaseClientCache()) {
		throw new Error("The CBaseClient caches could not be cleared.");
	}

	const ReloadedBaseClientType = GetBaseClientType();
	if (ReloadedBaseClientType === PreviousBaseClientType) {
		throw new Error("GetBaseClientType() reused the constructor after ClearBaseClientCache().");
	}
}
```

A plugin that owns profile reloads can clear the caches from the runtime's
case-sensitive `Unload` handler.

```js
const { ClearBaseClientCache } = require("players/baseclient");

function Unload() {
	if (!ClearBaseClientCache()) {
		throw new Error("The CBaseClient caches could not be cleared during unload.");
	}
}

module.exports = { Unload };
```

`ClearBaseClientCache()` also clears `memory/gamedata` for modules sharing
that package instance. They reload profile data on their next lookup. The
next type build replaces the registered `BaseClient` constructor. Client
views already held by plugins retain their original type and borrowed address.

## Errors

- Profile discovery and loading throw `RangeError` for unsupported SDK
  branches.
- `CreateBaseClientType()`, `GetBaseClientType()`, and
  `CreateBaseClientFromAddress()` throw `ReferenceError` when no profile exists.
  Invalid definitions or custom base classes can throw from
  `Manager.CreateTypeFromObject()`.
- `memory.MakeObject()` normalizes a `bigint` address or an address-backed
  object. Nullish values normalize to `0n`, outside live-client use. The
  caller must supply a live, aligned address with the matching native layout.
- Read a virtual member on a live instance. Use its own property descriptor
  when inspecting the prototype.
- Reported virtual-call failures throw. The default `void` result is
  `undefined`. Read the name back to detect a rejected or normalized value.
  If renaming and restoration both throw, the sample keeps both errors in
  `AggregateError.errors`, including a thrown `null`.

## Lifecycle

- Match the internal `CBaseClient` ABI profile to the running binary. Resolve
  and call members on the game thread while the client remains connected.
  Drop wrappers at disconnect, map shutdown, plugin unload, or engine
  shutdown. Restoration requires the same live owner.
- `GetBaseClientType()` keys its single cached constructor by the exact
  `strSDKBranch` argument. Switching between an omitted and explicit argument
  rebuilds even if both select the same profile. Clear the cache and rebuild
  after changing `SOURCE_DATA_ROOT` or editing profile files. Changes to a
  loaded profile object take effect on the next compilation that uses it.
- `TypeManager` replaces its registered `BaseClient` at the next successful
  build. Discard earlier constructors and views when switching profiles.
- Derive custom classes from `CustomType` and let the type manager install
  native fields and methods.

## Related modules

- [`memory/gamedata`](memory-gamedata.md) resolves and merges the branch-specific `CBaseClient.ini` profile.
- [`memory/manager`](memory-manager.md) compiles the profile into a registered `CustomType` constructor.
- [`memory`](memory.md) attaches that constructor to a bigint address through `MakeObject()`.
- [`engines/server`](engines-server.md) provides the live `IClient` address and zero-based server slot.
- [`players`](players.md) resolves the corresponding one-based player entity and public player operations.
