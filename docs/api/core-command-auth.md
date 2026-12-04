# `require("core/command/auth")`

> Warning: This API reference is large for AI-agent processing. Use the table of contents to navigate directly to the
> relevant section.

> This page is maintained by hand. Mutating examples pair each successful change with cleanup and report cleanup failures.

Player subjects use the identities accepted by `auth`; examples use explicit network-ID strings such as Steam2 IDs. Choose
non-empty parent-name and permission strings. A successful grant reports that authorization state was saved, not that the grant
was newly added, so success alone does not justify revoking it during cleanup.

## Table of contents

- [Location and purpose](#location-and-purpose)
- [Import](#import)
- [Exports](#exports)
- [Examples](#examples)
- [Safe use](#safe-use)
- [Related files](#related-files)

## Location and purpose

The implementation lives in [`packages/sourcejs/core/command/auth.js`](../../packages/sourcejs/core/command/auth.js). It wraps the
`auth` runtime with command-facing permission, parent-membership, state-printing, and permission-test helpers. Requiring the module
also registers 11 built-in authorization command paths on the shared `CORE_COMMAND` instance. Use these helpers when a command
plugin needs to inspect or temporarily change authorization state. Check every mutating result. For temporary changes, preserve
the prior state and undo only changes introduced by the operation; do not revoke an existing grant or remove an existing membership.

## Import

```js
const { GrantPlayerPermission, RevokePlayerPermission, TestPermission } = require("core/command/auth");
```

## Exports

| Export | Kind | Signature |
| --- | --- | --- |
| [`MODULE_NAME`](#module_name) | Constant | JavaScript module name, `"core/command/auth"`. |
| [`AddParentToParent`](#addparenttoparent) | Function | `AddParentToParent(strParentName, strInheritedParentName)` |
| [`AddPlayerToParent`](#addplayertoparent) | Function | `AddPlayerToParent(Subject, strParentName)` |
| `DispatchAuthenticationCommand` | Function | `DispatchAuthenticationCommand(vecArguments, PrintOutput?)` validates the tokenized `auth` command, shows help or dispatches the selected operation, and returns `undefined`. The optional `PrintOutput(strText)` callback receives routed output. Invalid arguments log a warning and stop dispatch. |
| [`GrantParentPermission`](#grantparentpermission) | Function | `GrantParentPermission(strParentName, strPermission)` |
| [`GrantPlayerPermission`](#grantplayerpermission) | Function | `GrantPlayerPermission(Subject, strPermission)` |
| [`PrintAuthParents`](#printauthparents) | Function | `PrintAuthParents(PrintOutput?)` prints the parent snapshot as JSON and returns it. The optional `PrintOutput(strText)` callback receives the JSON string. |
| [`PrintAuthPlayers`](#printauthplayers) | Function | `PrintAuthPlayers(PrintOutput?)` prints the player snapshot as JSON and returns it. The optional `PrintOutput(strText)` callback receives the JSON string. |
| [`RemoveParentFromParent`](#removeparentfromparent) | Function | `RemoveParentFromParent(strParentName, strInheritedParentName)` |
| [`RemovePlayerFromParent`](#removeplayerfromparent) | Function | `RemovePlayerFromParent(Subject, strParentName)` |
| [`RevokeParentPermission`](#revokeparentpermission) | Function | `RevokeParentPermission(strParentName, strPermission)` |
| [`RevokePlayerPermission`](#revokeplayerpermission) | Function | `RevokePlayerPermission(Subject, strPermission)` |
| [`TestPermission`](#testpermission) | Function | `TestPermission(Subject, strPermission)` logs the effective permission check and returns its boolean result. |

Each mutating helper logs the outcome and returns the boolean from the corresponding `auth` operation.

## Examples

The following statements use named imports from `core/command/auth` on the server console path. Neither example writes permissions.

| Use | Example |
| --- | --- |
| Show help for the authorization command. | `DispatchAuthenticationCommand(["auth"]);` |
| Confirm which module owns the command. | `const bIsAuthenticationCommandModule = (MODULE_NAME === "core/command/auth");` |

### `AddParentToParent`

```js
const { AddParentToParent, RemoveParentFromParent } = require("core/command/auth");
const { GetParent } = require("auth");

const g_strParentName = "match_admin";
const g_strInheritedParentName = "moderator";

let g_bAddedInheritance = false;

function UnloadPlugin() {
	if (!g_bAddedInheritance) {
		return true;
	}

	if (!RemoveParentFromParent(g_strParentName, g_strInheritedParentName)) {
		throw new Error("Unable to restore the parent inheritance; manual cleanup is required.");
	}

	g_bAddedInheritance = false;

	return true;
}

exports.Unload = UnloadPlugin;

// Use an existing parent in an isolated test configuration with no concurrent writers.
const ParentRecord = GetParent(g_strParentName);
if ((ParentRecord === null) || (typeof ParentRecord !== "object") || !Array.isArray(ParentRecord.Parents)) {
	throw new Error("An existing parent record is required for this example.");
}

if (!ParentRecord.Parents.includes(g_strInheritedParentName)) {
	if (!AddParentToParent(g_strParentName, g_strInheritedParentName)) {
		throw new Error(`Unable to make ${g_strParentName} inherit ${g_strInheritedParentName}.`);
	}

	g_bAddedInheritance = true;
}
```

### `AddPlayerToParent`

```js
const { AddPlayerToParent, RemovePlayerFromParent } = require("core/command/auth");
const { GetPlayer } = require("auth");

const g_strPlayerSubject = "STEAM_1:1:12345";
const g_strParentName = "match_admin";

let g_bAddedMembership = false;

function UnloadPlugin() {
	if (!g_bAddedMembership) {
		return true;
	}

	if (!RemovePlayerFromParent(g_strPlayerSubject, g_strParentName)) {
		throw new Error("Unable to restore the player membership; manual cleanup is required.");
	}

	g_bAddedMembership = false;

	return true;
}

exports.Unload = UnloadPlugin;

// Use an existing player record in an isolated configuration with no concurrent writers.
const PlayerRecord = GetPlayer(g_strPlayerSubject);
if ((PlayerRecord === null) || (typeof PlayerRecord !== "object") || !Array.isArray(PlayerRecord.Parents)) {
	throw new Error("An existing player record is required for this example.");
}

if (!PlayerRecord.Parents.includes(g_strParentName)) {
	if (!AddPlayerToParent(g_strPlayerSubject, g_strParentName)) {
		throw new Error(`Unable to assign ${g_strPlayerSubject} to ${g_strParentName}.`);
	}

	g_bAddedMembership = true;
}
```

### `GrantParentPermission`

```js
const { GrantParentPermission, RevokeParentPermission } = require("core/command/auth");
const { GetParent } = require("auth");

const strParentName = "match_admin";
const strPermission = "sourcejs.match.start";

// Use an existing parent in an isolated test configuration with no concurrent writers.
const ParentRecord = GetParent(strParentName);
if ((ParentRecord === null) || (typeof ParentRecord !== "object") || !Array.isArray(ParentRecord.Permissions)) {
	throw new Error("An existing parent record is required for this example.");
}

const bHadDirectPermission = ParentRecord.Permissions.includes(strPermission);
if (!bHadDirectPermission) {
	if (!GrantParentPermission(strParentName, strPermission)) {
		throw new Error(`Unable to grant ${strPermission} to ${strParentName}.`);
	}
}

try {
	console.log(`${strParentName} may now start matches.`);
} finally {
	if (!bHadDirectPermission && !RevokeParentPermission(strParentName, strPermission)) {
		throw new Error(`Unable to revoke ${strPermission} from ${strParentName} during cleanup.`);
	}
}
```

### `GrantPlayerPermission`

```js
const { GrantPlayerPermission, RevokePlayerPermission } = require("core/command/auth");
const { GetPlayer } = require("auth");

const strPlayerSubject = "STEAM_1:1:12345";
const strPermission = "sourcejs.match.pause";

// Use an existing player record in an isolated configuration with no concurrent writers.
const PlayerRecord = GetPlayer(strPlayerSubject);
if ((PlayerRecord === null) || (typeof PlayerRecord !== "object") || !Array.isArray(PlayerRecord.Permissions)) {
	throw new Error("An existing player record is required for this example.");
}

const bHadDirectPermission = PlayerRecord.Permissions.includes(strPermission);
if (!bHadDirectPermission) {
	if (!GrantPlayerPermission(strPlayerSubject, strPermission)) {
		throw new Error(`Unable to grant ${strPermission} to ${strPlayerSubject}.`);
	}
}

try {
	console.log(`${strPlayerSubject} may now pause matches.`);
} finally {
	if (!bHadDirectPermission && !RevokePlayerPermission(strPlayerSubject, strPermission)) {
		throw new Error(`Unable to revoke ${strPermission} from ${strPlayerSubject} during cleanup.`);
	}
}
```

### `MODULE_NAME`

```js
const { MODULE_NAME } = require("core/command/auth");

console.log(`Authorization command helpers: ${MODULE_NAME}`);
```

### `PrintAuthParents`

This call logs the complete returned parent-authorization records before returning them. Use it only in a trusted diagnostic context where those records may be disclosed.

```js
const { PrintAuthParents } = require("core/command/auth");

const ParentPermissions = PrintAuthParents();
console.log(`Configured parent groups: ${Object.keys(ParentPermissions).join(", ") || "none"}`);
```

### `PrintAuthPlayers`

This call logs the complete returned player-authorization records, including player identifiers; printing only a count afterward does not prevent that disclosure.

```js
const { PrintAuthPlayers } = require("core/command/auth");

const PlayerPermissions = PrintAuthPlayers();
console.log(`Players with explicit authorization: ${Object.keys(PlayerPermissions).length}`);
```

### `RemoveParentFromParent`

```js
const { AddParentToParent, RemoveParentFromParent } = require("core/command/auth");
const { GetParent } = require("auth");

const strParentName = "match_admin";
const strInheritedParentName = "moderator";

// Run only in an isolated configuration with no concurrent authorization changes.
const ParentRecord = GetParent(strParentName);
if ((ParentRecord === null) || (typeof ParentRecord !== "object") || !Array.isArray(ParentRecord.Parents)) {
	throw new Error("An existing parent record is required for this example.");
}

if (ParentRecord.Parents.includes(strInheritedParentName)) {
	throw new Error("Choose an inheritance that does not already exist; this example removes it.");
}

if (!AddParentToParent(strParentName, strInheritedParentName)) {
	throw new Error(`Unable to make ${strParentName} inherit ${strInheritedParentName}.`);
}

const bInheritanceRemoved = RemoveParentFromParent(strParentName, strInheritedParentName);
if (!bInheritanceRemoved) {
	throw new Error(`Unable to remove inherited parent ${strInheritedParentName} from ${strParentName}.`);
}

console.log(`Removed inherited parent: ${bInheritanceRemoved}`);
```

### `RemovePlayerFromParent`

```js
const { AddPlayerToParent, RemovePlayerFromParent } = require("core/command/auth");
const { GetPlayer } = require("auth");

const strPlayerSubject = "STEAM_1:1:12345";
const strParentName = "match_admin";

// Run only in an isolated configuration with no concurrent authorization changes.
const PlayerRecord = GetPlayer(strPlayerSubject);
if ((PlayerRecord === null) || (typeof PlayerRecord !== "object") || !Array.isArray(PlayerRecord.Parents)) {
	throw new Error("An existing player record is required for this example.");
}

if (PlayerRecord.Parents.includes(strParentName)) {
	throw new Error("Choose a membership that does not already exist; this example removes it.");
}

if (!AddPlayerToParent(strPlayerSubject, strParentName)) {
	throw new Error(`Unable to assign ${strPlayerSubject} to ${strParentName}.`);
}

const bMembershipRemoved = RemovePlayerFromParent(strPlayerSubject, strParentName);
if (!bMembershipRemoved) {
	throw new Error(`Unable to remove ${strPlayerSubject} from ${strParentName}.`);
}

console.log(`Removed player membership: ${bMembershipRemoved}`);
```

### `RevokeParentPermission`

```js
const { GrantParentPermission, RevokeParentPermission } = require("core/command/auth");
const { GetParent } = require("auth");

const strParentName = "match_admin";
const strPermission = "sourcejs.match.cancel";

// Run only in an isolated configuration with no concurrent authorization changes.
const ParentRecord = GetParent(strParentName);
if ((ParentRecord === null) || (typeof ParentRecord !== "object") || !Array.isArray(ParentRecord.Permissions)) {
	throw new Error("An existing parent record is required for this example.");
}

if (ParentRecord.Permissions.includes(strPermission)) {
	throw new Error("Choose a direct permission that does not already exist; this example revokes it.");
}

if (!GrantParentPermission(strParentName, strPermission)) {
	throw new Error(`Unable to grant ${strPermission} to ${strParentName}.`);
}

const bParentPermissionRevoked = RevokeParentPermission(strParentName, strPermission);
if (!bParentPermissionRevoked) {
	throw new Error(`Unable to revoke ${strPermission} from ${strParentName}.`);
}

console.log(`Revoked parent permission: ${bParentPermissionRevoked}`);
```

### `RevokePlayerPermission`

```js
const { GrantPlayerPermission, RevokePlayerPermission } = require("core/command/auth");
const { GetPlayer } = require("auth");

const strPlayerSubject = "STEAM_1:1:12345";
const strPermission = "sourcejs.match.cancel";

// Run only in an isolated configuration with no concurrent authorization changes.
const PlayerRecord = GetPlayer(strPlayerSubject);
if ((PlayerRecord === null) || (typeof PlayerRecord !== "object") || !Array.isArray(PlayerRecord.Permissions)) {
	throw new Error("An existing player record is required for this example.");
}

if (PlayerRecord.Permissions.includes(strPermission)) {
	throw new Error("Choose a direct permission that does not already exist; this example revokes it.");
}

if (!GrantPlayerPermission(strPlayerSubject, strPermission)) {
	throw new Error(`Unable to grant ${strPermission} to ${strPlayerSubject}.`);
}

const bPlayerPermissionRevoked = RevokePlayerPermission(strPlayerSubject, strPermission);
if (!bPlayerPermissionRevoked) {
	throw new Error(`Unable to revoke ${strPermission} from ${strPlayerSubject}.`);
}

console.log(`Revoked player permission: ${bPlayerPermissionRevoked}`);
```

### `TestPermission`

```js
const { GrantPlayerPermission, RevokePlayerPermission, TestPermission } = require("core/command/auth");
const { GetPlayer } = require("auth");

const strPlayerSubject = "STEAM_1:1:12345";
const strPermission = "sourcejs.match.status";

// Run only in an isolated configuration with no concurrent authorization changes.
const PlayerRecord = GetPlayer(strPlayerSubject);
if ((PlayerRecord === null) || (typeof PlayerRecord !== "object") || !Array.isArray(PlayerRecord.Permissions)) {
	throw new Error("An existing player record is required for this example.");
}

const bHadDirectPermission = PlayerRecord.Permissions.includes(strPermission);
if (!bHadDirectPermission) {
	if (!GrantPlayerPermission(strPlayerSubject, strPermission)) {
		throw new Error(`Unable to grant ${strPermission} to ${strPlayerSubject}.`);
	}
}

try {
	if (!TestPermission(strPlayerSubject, strPermission)) {
		throw new Error(`${strPlayerSubject} should have ${strPermission}.`);
	}
} finally {
	if (!bHadDirectPermission && !RevokePlayerPermission(strPlayerSubject, strPermission)) {
		throw new Error(`Unable to revoke ${strPermission} from ${strPlayerSubject} during cleanup.`);
	}
}
```

## Safe use

- Module evaluation registers 11 built-in paths on the shared `CORE_COMMAND`. This module exports no registration-cleanup helper;
  do not assume unloading a consuming plugin removes those paths.
- Player `Subject` arguments are forwarded unchanged to native [`auth`](auth.md): a network-ID string, a supported player index, or a supported subject object such as one with `NetworkID`. Command-line paths supply token strings.
- Treat player subjects, parent names, and permission strings as external identifiers; validate or choose them before calling these helpers.
- Check every boolean returned by a mutating helper. A failed cleanup means the authorization state may still contain the
  change.
- When `PrintOutput` is omitted, `PrintAuthParents()` and `PrintAuthPlayers()` send JSON to the core command logger.
- Use the boolean from `TestPermission()` for control flow.
- Run mutating examples only against existing records in an isolated test configuration without concurrent authorization writers.
  They inspect direct permissions or memberships before changing them; a successful add alone does not prove the entry was new.
- These helpers are not transactions. They log after calling the authorization API, so a logging exception can occur after a
  mutation has succeeded. After any mutation or cleanup error, inspect the actual state before retrying or performing manual cleanup.

## Related files

- [`packages/sourcejs/core/command/auth.js`](../../packages/sourcejs/core/command/auth.js) — implementation and command registrations.
- [`auth.md`](auth.md) — underlying authorization API.
- [`core-command.md`](core-command.md) — core command manager and logger used by this module.
