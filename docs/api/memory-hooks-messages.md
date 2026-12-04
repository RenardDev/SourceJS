# `require("memory/hooks/messages")`

> AI navigation: see Runtime model for backend selection, Callback contracts for
> packet lifetimes, and Examples for registration and cleanup.

`memory/hooks/messages` observes and edits outgoing Source user messages.
It exposes a raw bitbuffer or protobuf hook class for the selected SDK.
`UserMessageHook` decodes messages supported by `messages/implementation`
on either backend.

The module lives at `packages/sourcejs/memory/hooks/messages.js`.
`src/sourcejs/modules/ModuleBindings.cpp` supplies the native hook options
and buffer adapters. See [`messages`](messages.md),
[`messages/implementation`](messages-implementation.md),
[`bitbuffers`](bitbuffers.md) and [`filters/recipients`](filters-recipients.md).

## Contents

- [Import](#import)
- [Runtime model](#runtime-model)
- [Exports](#exports)
- [Callback contracts](#callback-contracts)
- [Class members](#class-members)
- [Examples](#examples)
- [Errors and lifecycle](#errors-and-lifecycle)

## Import

```js
const MessageHooks = require("memory/hooks/messages");
const {
	HOOK_STATUS,
	UserMessageHook,
	UserMessageHookBase,
	EnsureNativeHooks,
	Backend,
} = MessageHooks;

const strSelectedBackend = Backend();
if ((strSelectedBackend !== "bitbuffer") && (strSelectedBackend !== "protobuf")) {
	throw new Error("memory/hooks/messages returned an unsupported backend.");
}

if (
	(HOOK_STATUS.Backend !== strSelectedBackend)
	|| (typeof UserMessageHook !== "function")
	|| (typeof UserMessageHookBase !== "function")
	|| (typeof EnsureNativeHooks !== "function")
) {
	throw new Error("memory/hooks/messages did not expose its mandatory live API.");
}

const bUsesBitBuffer = strSelectedBackend === "bitbuffer";
const strRawClassName = bUsesBitBuffer ? "BitBufferUserMessageHook" : "ProtobufUserMessageHook";
const strUnavailableClassName = bUsesBitBuffer ? "ProtobufUserMessageHook" : "BitBufferUserMessageHook";

if ((typeof MessageHooks[strRawClassName] !== "function") || Object.hasOwn(MessageHooks, strUnavailableClassName)) {
	throw new Error("memory/hooks/messages did not match the selected raw backend.");
}
```

## Runtime model

- `Backend()` returns exactly `"bitbuffer"` or `"protobuf"` for the selected SDK.
- A bitbuffer SDK exports `BitBufferUserMessageHook`. A protobuf SDK exports
  `ProtobufUserMessageHook`.
- `UserMessageHook` uses the resolved message index to call
  `messages/implementation.GetUserMessageImplementation` on either backend.
  Construction accepts a non-empty engine name or a non-negative safe integer
  and resolves both `MessageName` and `MessageIndex`.
- The first registration installs the native hooks. Disposing the last
  callback attempts to remove them. A failed removal retains the handle and
  its installed flag. When no callbacks remain, another
  `DisposeUserMessageHook()` retries native cleanup and returns `false` if it
  removes no JavaScript callback.
- Registration reuses retained hooks when fully configured. It must release
  any incomplete installation before trying again.
- Bitbuffer cleanup attempts both native removals independently and clears
  pending message state even when removal throws. It rethrows one thrown
  value unchanged, including a primitive. If both removals throw, their
  values appear in begin/end order in `AggregateError.errors`.
- For either backend, a thrown installation failure precedes a thrown
  rollback failure in `AggregateError.errors`. The latter can itself be a
  bitbuffer cleanup aggregate. If a disposal throws, the JavaScript callback
  may already be gone. Inspect the live installed flags to find handles
  still owned by the module.
- Registrations belong to the plugin's isolated JavaScript context.
  SourceJS also removes native hook ownership when that context unloads.
- `HOOK_STATUS` exposes getters for this context's currently retained native
  handles. Read it again after each lifecycle operation. The installed flags
  describe retention even if dispatch callbacks are partly configured.
- `EnsureNativeHooks()` installs the selected backend's hooks and returns
  `undefined` on success. Use a matching registration and disposal when the
  hooks need to be released before plugin unload.
- The bridge creates hook option and snapshot fields, protobuf adapter
  methods and their internal binding fields as own writable, enumerable and
  configurable data properties. `Arguments` and recipient `Indices` are
  dense arrays with own indexed entries. Bitbuffer `Bytes` is a copied
  `Uint8Array`. A borrowed `ObjectAddress` is a `bigint` and stays valid only
  for the lifetime of the underlying object.
- Sending examples require an active map and at least one connected player.
  Examples that send `TextMsg` additionally require the SDK to export
  `messages.GetBaseMessageConstants`.

## Exports

| Export | Kind | Availability | Signature |
| --- | --- | --- | --- |
| [`HOOK_STATUS`](#hook_status-1) | Singleton | Always | Live backend and native-hook installation state. |
| [`BitBufferUserMessageHook`](#bitbufferusermessagehook) | Class | Bitbuffer backend | `new BitBufferUserMessageHook(UserMessage, Callback = null)` |
| [`ProtobufUserMessageHook`](#protobufusermessagehook) | Class | Protobuf backend | `new ProtobufUserMessageHook(UserMessage, Callback = null)` |
| [`UserMessageHook`](#usermessagehook-1) | Class | Always | `new UserMessageHook(UserMessage, Callback = null)` |
| [`UserMessageHookBase`](#usermessagehookbase-1) | Base class | Always | `new UserMessageHookBase(UserMessage, Callback = null)` |
| [`Backend`](#backend) | Function | Always | `Backend()` |
| [`EnsureNativeHooks`](#ensurenativehooks) | Function | Always | `EnsureNativeHooks()` |

## Callback contracts

### Bitbuffer callback

```js
function OnBitBufferMessage(Recipients, Reader, Writer) {
	// Recipients: RecipientFilter
	// Reader: BitBufferRead positioned at bit zero
	// Writer: BitBufferWrite positioned at bit zero
}
```

Each raw callback receives a fresh reader over the shared working writer.
Both cursors start at bit zero. If the writer is still at zero after raw
dispatch, SourceJS restores its original cursor before running decoded
callbacks. Successful dispatch commits the final bytes, bit count, cursor
and overflow state to the engine buffer.

### Protobuf callback

```js
function OnProtobufMessage(Recipients, Buffer) {
	// Recipients: RecipientFilter
	// Buffer: live native protobuf adapter for this message
}
```

Raw protobuf callbacks share an adapter to the current native message and run
before decoded callbacks. Use the adapter only during synchronous dispatch.
Edits through it take effect on the native message as they happen.

### Decoded callback

```js
function OnUserMessage(Recipients, Data) {
	// Data: message-specific UserMessageData from messages/implementation
}
```

Decoding observes edits made by raw callbacks. After decoded dispatch, SourceJS
serializes the data through the active backend if
`Data.HasUserMessageChanged()` returns `true`. For protobuf, it clears the
native message first and writes the fields represented by the implementation.
Use a raw protobuf callback when additional fields must survive.

`Recipients` is a JavaScript snapshot. Changing it does not change delivery of
the current native message. Callbacks execute synchronously, and their return
values are ignored, including Promises.

Each phase iterates a snapshot of its selected callback set. Removing a
callback that is already in the snapshot leaves that invocation scheduled for
the current phase. Protobuf selects both sets before running raw callbacks.
Bitbuffer looks up the decoded set after the raw phase.

## Class members

### `UserMessageHookBase`

Use `new UserMessageHookBase(UserMessage)` to resolve metadata. Register
callbacks through a concrete hook class because the base implementation of
`Store` throws. Treat `MessageIndex` and `MessageName` as read-only after
construction. The callback maps use the index, and diagnostics use the name.

| Member | Kind | Description |
| --- | --- | --- |
| `MessageIndex` | Field | Resolved safe non-negative engine message index. |
| `MessageName` | Field | Resolved non-empty engine message name. |
| `Callback` | Live field | Registered callback or `null`. Change it through registration and disposal. |
| `Store` | Getter | Owning callback map; abstract on the base class. |
| `RequiredBackend` | Getter | Required raw backend, or `null` for portable hooks. |
| [`RegisterUserMessageHook(Callback)`](#usermessagehookbaseregisterusermessagehook) | Method | Registers or replaces a callback and returns that function. |
| [`DisposeUserMessageHook()`](#usermessagehookbasedisposeusermessagehook) | Method | Removes the callback and releases unused native hooks. Returns whether a callback was removed if cleanup completes. |

Registration rejects duplicates and invalid callback ownership before
changing the current entry. Replacement appends the new callback before
disposing the old one so the native hooks remain in use. If disposal fails,
registration tries to restore the old callback and remove the new one. A
failed rollback throws an `AggregateError` with the replacement failure
first, followed by any restoration and removal failures. Custom subclasses
must preserve callback-map dispatch and native ownership, including when
overriding disposal.

### Raw hook classes

`BitBufferUserMessageHook` fixes `Store` to the bitbuffer callback map and `RequiredBackend` to `"bitbuffer"`. `ProtobufUserMessageHook` does the same for `"protobuf"`.

The native bitbuffer sender and hook metadata use the same `IVEngineServer::UserMessageBegin` signature from the selected SDK headers. Some SDKs take a message name in addition to its index; SourceJS passes the name only when that signature requires it. The JavaScript callback contract is the same in both cases.

### `UserMessageHook`

`UserMessageHook` uses the decoded callback map on either backend. Dispatch
looks up the serializer for `MessageIndex`. A message without a supported
serializer can still be resolved as metadata, but decoded dispatch throws.

### `HOOK_STATUS`

| Property | Description |
| --- | --- |
| `Backend` | Current backend string. |
| `BitBufferBeginInstalled` | Whether this context retains an `IVEngineServer::UserMessageBegin` hook handle. |
| `BitBufferEndInstalled` | Whether this context retains an `IVEngineServer::MessageEnd` hook handle. |
| `ProtobufSendInstalled` | Whether this context retains an `IVEngineServer::SendUserMessage` hook handle. |

## Examples

Run the raw sending examples independently in a plugin context with no other
message hooks. Construct the hook without a callback so you have an object
to dispose even when registration fails. Check the removal result for
JavaScript callback ownership and `HOOK_STATUS` for native handles. Each
example rethrows a single failure unchanged and aggregates multiple failures
in occurrence order. Examples check repeat disposal only after successful
cleanup.

### `BitBufferUserMessageHook`

Register a raw bitbuffer callback only when that class is present on the selected SDK.

```js
const { GetBaseMessageConstants, GetUserMessageIndex, SendUserMessage } = require("messages");
const MessageHooks = require("memory/hooks/messages");
const { GetAllPlayers } = require("players");
const { Backend, HOOK_STATUS } = MessageHooks;

if (Backend() !== "bitbuffer") {
	if (Object.hasOwn(MessageHooks, "BitBufferUserMessageHook")) {
		throw new Error("The protobuf build unexpectedly exported the bitbuffer hook class.");
	}

} else {
	const Recipient = GetAllPlayers()[0];
	const nMessageIndex = GetUserMessageIndex("TextMsg");
	const HUDDestination = GetBaseMessageConstants().HUDDestination;
	const vecErrors = [];
	let unCallbackCount = 0;

	if (
		(Recipient === null)
		|| (Recipient === undefined)
		|| !Number.isSafeInteger(Recipient.Index)
		|| !Number.isSafeInteger(nMessageIndex)
		|| (nMessageIndex < 0)
	) {
		throw new Error("The bitbuffer example requires a connected player and TextMsg.");
	}

	function RewriteTextMessage(Recipients, Reader, Writer) {
		if (!Recipients.RecipientIndexes.includes(Recipient.Index)) {
			throw new Error("The bitbuffer hook received the wrong recipient filter.");
		}

		const unDestination = Reader.ReadByte();
		const strOriginalMessage = Reader.ReadString();
		const strParameter1 = Reader.ReadString();
		const strParameter2 = Reader.ReadString();
		const strParameter3 = Reader.ReadString();
		const strParameter4 = Reader.ReadString();
		if ((unDestination !== HUDDestination.Console) || (strOriginalMessage !== "Original bitbuffer message")) {
			throw new Error("The bitbuffer hook decoded an unexpected TextMsg payload.");
		}

		Writer.WriteByte(unDestination);
		Writer.WriteString("[SourceJS] rewritten by the bitbuffer hook\n");
		Writer.WriteString(strParameter1);
		Writer.WriteString(strParameter2);
		Writer.WriteString(strParameter3);
		Writer.WriteString(strParameter4);

		unCallbackCount += 1;
	}

	if (HOOK_STATUS.BitBufferBeginInstalled || HOOK_STATUS.BitBufferEndInstalled || HOOK_STATUS.ProtobufSendInstalled) {
		throw new Error("The bitbuffer sending example requires an otherwise hook-free plugin context.");
	}

	const Hook = new MessageHooks.BitBufferUserMessageHook(nMessageIndex);

	try {
		if (Hook.RegisterUserMessageHook(RewriteTextMessage) !== RewriteTextMessage) {
			throw new Error("The bitbuffer hook did not retain its callback identity.");
		}

		if (
			(Hook.MessageIndex !== nMessageIndex)
			|| (Hook.MessageName !== "TextMsg")
			|| (Hook.RequiredBackend !== "bitbuffer")
			|| (Hook.Callback !== RewriteTextMessage)
		) {
			throw new Error("BitBufferUserMessageHook did not retain its resolved registration.");
		}

		const bSent = SendUserMessage("TextMsg", [Recipient.Index], [
			{ Type: "byte", Value: HUDDestination.Console },
			{ Type: "string", Value: "Original bitbuffer message" },
			{ Type: "string", Value: "" },
			{ Type: "string", Value: "" },
			{ Type: "string", Value: "" },
			{ Type: "string", Value: "" },
		], true);
		if ((bSent !== true) || (unCallbackCount !== 1)) {
			throw new Error("The outgoing bitbuffer TextMsg did not pass through the raw hook.");
		}
	} catch (CaughtError) {
		vecErrors.push(CaughtError);
	} finally {
		try {
			const bHadCallback = Hook.Callback !== null;
			if (Hook.DisposeUserMessageHook() !== bHadCallback) {
				throw new Error("The bitbuffer hook did not release its registration.");
			}
		} catch (CaughtError) {
			vecErrors.push(CaughtError);
		}

		try {
			if (
				(Hook.Callback !== null)
				|| HOOK_STATUS.BitBufferBeginInstalled
				|| HOOK_STATUS.BitBufferEndInstalled
				|| HOOK_STATUS.ProtobufSendInstalled
			) {
				throw new Error("The bitbuffer example did not finish releasing its hooks.");
			}
		} catch (CaughtError) {
			vecErrors.push(CaughtError);
		}
	}

	if (vecErrors.length === 1) {
		throw vecErrors[0];
	}

	if (vecErrors.length > 1) {
		throw new AggregateError(vecErrors, "Raw bitbuffer message dispatch and cleanup failed.");
	}

	if (Hook.DisposeUserMessageHook() !== false) {
		throw new Error("The bitbuffer hook reported duplicate disposal.");
	}
}
```

### `ProtobufUserMessageHook`

Check the selected backend before constructing a protobuf hook. The example
uses the native field names from the SDK's `TextMsg` schema.

```js
const { GetBaseMessageConstants, GetUserMessageIndex, SendUserMessage } = require("messages");
const MessageHooks = require("memory/hooks/messages");
const { GetAllPlayers } = require("players");
const { Backend, HOOK_STATUS } = MessageHooks;

if (Backend() !== "protobuf") {
	if (Object.hasOwn(MessageHooks, "ProtobufUserMessageHook")) {
		throw new Error("The bitbuffer build unexpectedly exported the protobuf hook class.");
	}

} else {
	const Recipient = GetAllPlayers()[0];
	const nMessageIndex = GetUserMessageIndex("TextMsg");
	const HUDDestination = GetBaseMessageConstants().HUDDestination;
	const vecErrors = [];
	let unCallbackCount = 0;

	if (
		(Recipient === null)
		|| (Recipient === undefined)
		|| !Number.isSafeInteger(Recipient.Index)
		|| !Number.isSafeInteger(nMessageIndex)
		|| (nMessageIndex < 0)
	) {
		throw new Error("The protobuf example requires a connected player and TextMsg.");
	}

	function RewriteTextMessage(Recipients, Buffer) {
		if (
			!Recipients.RecipientIndexes.includes(Recipient.Index)
			|| (Buffer.GetInt32("msg_dst") !== HUDDestination.Console)
			|| (Buffer.GetRepeatedString("params", 0) !== "Original protobuf message")
		) {
			throw new Error("The protobuf hook received an unexpected TextMsg payload.");
		}

		Buffer.SetRepeatedString("params", 0, "[SourceJS] rewritten by the protobuf hook\n");

		if (Buffer.GetRepeatedString("params", 0) !== "[SourceJS] rewritten by the protobuf hook\n") {
			throw new Error("The protobuf hook did not update the live native buffer.");
		}

		unCallbackCount += 1;
	}

	if (HOOK_STATUS.BitBufferBeginInstalled || HOOK_STATUS.BitBufferEndInstalled || HOOK_STATUS.ProtobufSendInstalled) {
		throw new Error("The protobuf sending example requires an otherwise hook-free plugin context.");
	}

	const Hook = new MessageHooks.ProtobufUserMessageHook(nMessageIndex);

	try {
		if (Hook.RegisterUserMessageHook(RewriteTextMessage) !== RewriteTextMessage) {
			throw new Error("The protobuf hook did not retain its callback identity.");
		}

		if (
			(Hook.MessageIndex !== nMessageIndex)
			|| (Hook.MessageName !== "TextMsg")
			|| (Hook.RequiredBackend !== "protobuf")
			|| (Hook.Callback !== RewriteTextMessage)
		) {
			throw new Error("ProtobufUserMessageHook did not retain its resolved registration.");
		}

		const bSent = SendUserMessage("TextMsg", [Recipient.Index], [
			{ Kind: "SET", Name: "msg_dst", Type: "int32", Value: HUDDestination.Console },
			{ Kind: "ADD", Name: "params", Type: "string", Value: "Original protobuf message" },
			{ Kind: "ADD", Name: "params", Type: "string", Value: "" },
			{ Kind: "ADD", Name: "params", Type: "string", Value: "" },
			{ Kind: "ADD", Name: "params", Type: "string", Value: "" },
			{ Kind: "ADD", Name: "params", Type: "string", Value: "" },
		], true);
		if ((bSent !== true) || (unCallbackCount !== 1)) {
			throw new Error("The outgoing protobuf TextMsg did not pass through the raw hook.");
		}
	} catch (CaughtError) {
		vecErrors.push(CaughtError);
	} finally {
		try {
			const bHadCallback = Hook.Callback !== null;
			if (Hook.DisposeUserMessageHook() !== bHadCallback) {
				throw new Error("The protobuf hook did not release its registration.");
			}
		} catch (CaughtError) {
			vecErrors.push(CaughtError);
		}

		try {
			if (
				(Hook.Callback !== null)
				|| HOOK_STATUS.BitBufferBeginInstalled
				|| HOOK_STATUS.BitBufferEndInstalled
				|| HOOK_STATUS.ProtobufSendInstalled
			) {
				throw new Error("The protobuf example did not finish releasing its hooks.");
			}
		} catch (CaughtError) {
			vecErrors.push(CaughtError);
		}
	}

	if (vecErrors.length === 1) {
		throw vecErrors[0];
	}

	if (vecErrors.length > 1) {
		throw new AggregateError(vecErrors, "Raw protobuf message dispatch and cleanup failed.");
	}

	if (Hook.DisposeUserMessageHook() !== false) {
		throw new Error("The protobuf hook reported duplicate disposal.");
	}
}
```

### `UserMessageHook`

Use the portable hook for messages with a serializer in
`messages/implementation`. Setting the decoded `TextMsg` text flags the
record for reserialization.

```js
const { GetBaseMessageConstants, GetUserMessageIndex, SendUserMessage } = require("messages");
const MessageHooks = require("memory/hooks/messages");
const { UserMessageHook, Backend } = MessageHooks;
const { GetAllPlayers } = require("players");

const Recipient = GetAllPlayers()[0];
const nMessageIndex = GetUserMessageIndex("TextMsg");
const strSelectedBackend = Backend();
const HUDDestination = GetBaseMessageConstants().HUDDestination;
const vecErrors = [];
let unCallbackCount = 0;

if (
	(Recipient === null)
	|| (Recipient === undefined)
	|| !Number.isSafeInteger(Recipient.Index)
	|| !Number.isSafeInteger(nMessageIndex)
	|| (nMessageIndex < 0)
) {
	throw new Error("The decoded-hook example requires a connected player and TextMsg.");
}

function RewriteDecodedMessage(Recipients, Data) {
	if (!Recipients.RecipientIndexes.includes(Recipient.Index) || (Data.Message !== "Original decoded message")) {
		throw new Error("The decoded hook received an unexpected TextMsg payload.");
	}

	Data.Message = "[SourceJS] rewritten by the decoded hook\n";

	if (Data.HasUserMessageChanged() !== true) {
		throw new Error("The decoded message did not record its live mutation.");
	}

	unCallbackCount += 1;
}

if (MessageHooks.HOOK_STATUS.BitBufferBeginInstalled || MessageHooks.HOOK_STATUS.BitBufferEndInstalled || MessageHooks.HOOK_STATUS.ProtobufSendInstalled) {
	throw new Error("The decoded sending example requires an otherwise hook-free plugin context.");
}

const Hook = new UserMessageHook(nMessageIndex);

try {
	if (Hook.RegisterUserMessageHook(RewriteDecodedMessage) !== RewriteDecodedMessage) {
		throw new Error("The decoded hook did not retain its callback identity.");
	}

	if (
		(Hook.MessageIndex !== nMessageIndex)
		|| (Hook.MessageName !== "TextMsg")
		|| (Hook.RequiredBackend !== null)
		|| (Hook.Callback !== RewriteDecodedMessage)
	) {
		throw new Error("UserMessageHook did not resolve the portable TextMsg implementation.");
	}

	const vecFields = (strSelectedBackend === "bitbuffer")
		? [
			{ Type: "byte", Value: HUDDestination.Console },
			{ Type: "string", Value: "Original decoded message" },
			{ Type: "string", Value: "" },
			{ Type: "string", Value: "" },
			{ Type: "string", Value: "" },
			{ Type: "string", Value: "" },
		]
		: [
			{ Kind: "SET", Name: "msg_dst", Type: "int32", Value: HUDDestination.Console },
			{ Kind: "ADD", Name: "params", Type: "string", Value: "Original decoded message" },
			{ Kind: "ADD", Name: "params", Type: "string", Value: "" },
			{ Kind: "ADD", Name: "params", Type: "string", Value: "" },
			{ Kind: "ADD", Name: "params", Type: "string", Value: "" },
			{ Kind: "ADD", Name: "params", Type: "string", Value: "" },
		];
	const bSent = SendUserMessage("TextMsg", [Recipient.Index], vecFields, true);
	if ((bSent !== true) || (unCallbackCount !== 1)) {
		throw new Error("The outgoing TextMsg did not pass through the decoded hook.");
	}
} catch (CaughtError) {
	vecErrors.push(CaughtError);
} finally {
	try {
		const bHadCallback = Hook.Callback !== null;
		if (Hook.DisposeUserMessageHook() !== bHadCallback) {
			throw new Error("The decoded hook did not release its registration.");
		}
	} catch (CaughtError) {
		vecErrors.push(CaughtError);
	}

	try {
		if (
			(Hook.Callback !== null)
			|| MessageHooks.HOOK_STATUS.BitBufferBeginInstalled
			|| MessageHooks.HOOK_STATUS.BitBufferEndInstalled
			|| MessageHooks.HOOK_STATUS.ProtobufSendInstalled
		) {
			throw new Error("The decoded example did not finish releasing its hooks.");
		}
	} catch (CaughtError) {
		vecErrors.push(CaughtError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Decoded message dispatch and cleanup failed.");
}
```

### `UserMessageHookBase`

Use the base class to inspect resolved metadata and a concrete class to
register a callback. Run this example in a context with no other hooks
because even an empty disposal can release unused handles.

```js
const { GetUserMessageIndex } = require("messages");
const { HOOK_STATUS, UserMessageHook, UserMessageHookBase } = require("memory/hooks/messages");

const nMessageIndex = GetUserMessageIndex("TextMsg");
if (!Number.isSafeInteger(nMessageIndex) || (nMessageIndex < 0)) {
	throw new Error("The selected SDK does not declare TextMsg.");
}

if (HOOK_STATUS.BitBufferBeginInstalled || HOOK_STATUS.BitBufferEndInstalled || HOOK_STATUS.ProtobufSendInstalled) {
	throw new Error("The base metadata example requires an otherwise hook-free plugin context.");
}

const BaseHook = new UserMessageHookBase(nMessageIndex);
const ConcreteHook = new UserMessageHook(nMessageIndex);
let StoreError = null;

try {
	BaseHook.Store;
} catch (CaughtError) {
	StoreError = CaughtError;
}

if (
	!(ConcreteHook instanceof UserMessageHookBase)
	|| (BaseHook.MessageIndex !== nMessageIndex)
	|| (BaseHook.MessageName !== "TextMsg")
	|| (BaseHook.Callback !== null)
	|| (BaseHook.RequiredBackend !== null)
) {
	throw new Error("UserMessageHookBase did not retain its resolved message state.");
}

if (!(StoreError instanceof TypeError)) {
	throw new Error("The base class did not reject Store access.");
}

if (BaseHook.DisposeUserMessageHook() !== false) {
	throw new Error("The base class reported removal despite having no registered callback.");
}
```

### `Backend()`

Use `Backend()` to select the raw hook class. It returns `"bitbuffer"` or
`"protobuf"` for the current SDK. A decoded hook can use either backend.

```js
const MessageHooks = require("memory/hooks/messages");
const { Backend, HOOK_STATUS } = MessageHooks;

const strSelectedBackend = Backend();
if ((strSelectedBackend !== "bitbuffer") && (strSelectedBackend !== "protobuf")) {
	throw new Error(`Unsupported user-message backend: ${strSelectedBackend}.`);
}

const bUsesBitBuffer = strSelectedBackend === "bitbuffer";
const strRawClassName = bUsesBitBuffer ? "BitBufferUserMessageHook" : "ProtobufUserMessageHook";
const strUnavailableClassName = bUsesBitBuffer ? "ProtobufUserMessageHook" : "BitBufferUserMessageHook";

if (
	(HOOK_STATUS.Backend !== strSelectedBackend)
	|| (typeof MessageHooks[strRawClassName] !== "function")
	|| Object.hasOwn(MessageHooks, strUnavailableClassName)
) {
	throw new Error("The raw hook class does not match the selected backend.");
}
```

### `EnsureNativeHooks`

This example calls `EnsureNativeHooks()` twice while a registration owns
cleanup. Each call returns `undefined` on success and reuses the configured
hooks. Disposing the registration attempts native removal.

```js
const { GetUserMessageIndex } = require("messages");
const { HOOK_STATUS, UserMessageHook, EnsureNativeHooks } = require("memory/hooks/messages");

const nMessageIndex = GetUserMessageIndex("TextMsg");
if (!Number.isSafeInteger(nMessageIndex) || (nMessageIndex < 0)) {
	throw new Error("The selected SDK does not declare TextMsg.");
}

const vecErrors = [];
const HookStatusBefore = {
	BitBufferBeginInstalled: HOOK_STATUS.BitBufferBeginInstalled,
	BitBufferEndInstalled: HOOK_STATUS.BitBufferEndInstalled,
	ProtobufSendInstalled: HOOK_STATUS.ProtobufSendInstalled,
};
if (HookStatusBefore.BitBufferBeginInstalled || HookStatusBefore.BitBufferEndInstalled || HookStatusBefore.ProtobufSendInstalled) {
	throw new Error("The installation example requires an otherwise hook-free plugin context.");
}

function ObserveTextMessage() {
}

const CleanupHook = new UserMessageHook(nMessageIndex);

try {
	if (CleanupHook.RegisterUserMessageHook(ObserveTextMessage) !== ObserveTextMessage) {
		throw new Error("The installation example did not retain its callback identity.");
	}

	if ((EnsureNativeHooks() !== undefined) || (EnsureNativeHooks() !== undefined)) {
		throw new Error("EnsureNativeHooks() returned an unexpected value.");
	}

	const strSelectedBackend = HOOK_STATUS.Backend;
	const bUsesBitBuffer = strSelectedBackend === "bitbuffer";
	const bUsesProtobuf = strSelectedBackend === "protobuf";
	if (
		(HOOK_STATUS.BitBufferBeginInstalled !== bUsesBitBuffer)
		|| (HOOK_STATUS.BitBufferEndInstalled !== bUsesBitBuffer)
		|| (HOOK_STATUS.ProtobufSendInstalled !== bUsesProtobuf)
	) {
		throw new Error("EnsureNativeHooks() did not preserve the selected backend hooks.");
	}
} catch (CaughtError) {
	vecErrors.push(CaughtError);
} finally {
	try {
		const bHadCallback = CleanupHook.Callback !== null;
		if (CleanupHook.DisposeUserMessageHook() !== bHadCallback) {
			throw new Error("The cleanup registration did not release its callback.");
		}
	} catch (CaughtError) {
		vecErrors.push(CaughtError);
	}

	try {
		if (
			(CleanupHook.Callback !== null)
			|| (HOOK_STATUS.BitBufferBeginInstalled !== HookStatusBefore.BitBufferBeginInstalled)
			|| (HOOK_STATUS.BitBufferEndInstalled !== HookStatusBefore.BitBufferEndInstalled)
			|| (HOOK_STATUS.ProtobufSendInstalled !== HookStatusBefore.ProtobufSendInstalled)
		) {
			throw new Error("Reported hook status did not return to its starting values.");
		}
	} catch (CaughtError) {
		vecErrors.push(CaughtError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Native hook installation and cleanup failed.");
}
```

### `HOOK_STATUS`

Keep the `HOOK_STATUS` object and read its getters after each lifecycle
operation. The example uses a copy of the initial flags for comparison.

```js
const { GetUserMessageIndex } = require("messages");
const MessageHooks = require("memory/hooks/messages");
const { HOOK_STATUS, UserMessageHook } = MessageHooks;

const nMessageIndex = GetUserMessageIndex("TextMsg");
const vecErrors = [];
const HookStatusBefore = {
	BitBufferBeginInstalled: HOOK_STATUS.BitBufferBeginInstalled,
	BitBufferEndInstalled: HOOK_STATUS.BitBufferEndInstalled,
	ProtobufSendInstalled: HOOK_STATUS.ProtobufSendInstalled,
};
if (HookStatusBefore.BitBufferBeginInstalled || HookStatusBefore.BitBufferEndInstalled || HookStatusBefore.ProtobufSendInstalled) {
	throw new Error("The status example requires an otherwise hook-free plugin context.");
}

if (!Number.isSafeInteger(nMessageIndex) || (nMessageIndex < 0)) {
	throw new Error("The selected SDK does not declare TextMsg.");
}

function ObserveTextMessage() {
}

const Hook = new UserMessageHook(nMessageIndex);

try {
	if (Hook.RegisterUserMessageHook(ObserveTextMessage) !== ObserveTextMessage) {
		throw new Error("The status example did not retain its callback identity.");
	}

	const bUsesBitBuffer = HOOK_STATUS.Backend === "bitbuffer";
	if (
		(HOOK_STATUS !== MessageHooks.HOOK_STATUS)
		|| (HOOK_STATUS.BitBufferBeginInstalled !== bUsesBitBuffer)
		|| (HOOK_STATUS.BitBufferEndInstalled !== bUsesBitBuffer)
		|| (HOOK_STATUS.ProtobufSendInstalled === bUsesBitBuffer)
	) {
		throw new Error("HOOK_STATUS did not update after callback registration.");
	}
} catch (CaughtError) {
	vecErrors.push(CaughtError);
} finally {
	try {
		const bHadCallback = Hook.Callback !== null;
		if (Hook.DisposeUserMessageHook() !== bHadCallback) {
			throw new Error("The status example did not remove its callback.");
		}
	} catch (CaughtError) {
		vecErrors.push(CaughtError);
	}

	try {
		if (
			(Hook.Callback !== null)
			|| (HOOK_STATUS.BitBufferBeginInstalled !== HookStatusBefore.BitBufferBeginInstalled)
			|| (HOOK_STATUS.BitBufferEndInstalled !== HookStatusBefore.BitBufferEndInstalled)
			|| (HOOK_STATUS.ProtobufSendInstalled !== HookStatusBefore.ProtobufSendInstalled)
		) {
			throw new Error("HOOK_STATUS did not return to its starting values after callback disposal.");
		}
	} catch (CaughtError) {
		vecErrors.push(CaughtError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Hook status verification and cleanup failed.");
}
```

### `UserMessageHookBase.DisposeUserMessageHook`

`DisposeUserMessageHook()` returns `true` when it removes its callback and
`false` when it removes none. A native cleanup failure can throw after
callback removal. This example verifies that the pre-existing callbacks
remain and checks repeat disposal only after successful cleanup in a
context that started with no native handles.

```js
const { GetUserMessageIndex } = require("messages");
const { HOOK_STATUS, UserMessageHook } = require("memory/hooks/messages");

const nMessageIndex = GetUserMessageIndex("TextMsg");
if (!Number.isSafeInteger(nMessageIndex) || (nMessageIndex < 0)) {
	throw new Error("The selected SDK does not declare TextMsg.");
}

const vecErrors = [];
const bNativeHooksWereInstalled = HOOK_STATUS.BitBufferBeginInstalled || HOOK_STATUS.BitBufferEndInstalled || HOOK_STATUS.ProtobufSendInstalled;
const Hook = new UserMessageHook(nMessageIndex);
const vecPreviousCallbacks = Array.from(Hook.Store.get(nMessageIndex) ?? []);
let bDisposalAttempted = false;

function ObserveTextMessage() {
}

try {
	if (Hook.RegisterUserMessageHook(ObserveTextMessage) !== ObserveTextMessage) {
		throw new Error("The disposal example did not retain its callback identity.");
	}

	bDisposalAttempted = true;

	const bRemoved = Hook.DisposeUserMessageHook();
	if ((bRemoved !== true) || (Hook.Callback !== null)) {
		throw new Error("DisposeUserMessageHook() did not release exactly one owned registration.");
	}
} catch (CaughtError) {
	vecErrors.push(CaughtError);
} finally {
	if (!bDisposalAttempted) {
		try {
			const bHadCallback = Hook.Callback !== null;
			if (Hook.DisposeUserMessageHook() !== bHadCallback) {
				throw new Error("The disposal example did not remove its remaining callback.");
			}
		} catch (CaughtError) {
			vecErrors.push(CaughtError);
		}
	}

	try {
		const vecRemainingCallbacks = Array.from(Hook.Store.get(nMessageIndex) ?? []);
		if (
			(Hook.Callback !== null)
			|| (vecRemainingCallbacks.length !== vecPreviousCallbacks.length)
			|| vecPreviousCallbacks.some((Callback) => !vecRemainingCallbacks.includes(Callback))
		) {
			throw new Error("The disposal example did not restore its callback ownership.");
		}

		if (!bNativeHooksWereInstalled && (HOOK_STATUS.BitBufferBeginInstalled || HOOK_STATUS.BitBufferEndInstalled || HOOK_STATUS.ProtobufSendInstalled)) {
			throw new Error("The disposal example left its native hooks installed.");
		}
	} catch (CaughtError) {
		vecErrors.push(CaughtError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Callback disposal and cleanup verification failed.");
}

if (!bNativeHooksWereInstalled && (Hook.DisposeUserMessageHook() !== false)) {
	throw new Error("The disposal example reported duplicate callback removal.");
}
```

### `UserMessageHookBase.RegisterUserMessageHook`

`RegisterUserMessageHook(Callback)` returns the function it registers for the
resolved message. The example verifies that the new registration replaces
only the callback owned by this hook. Keep the shared callback map stable
during the example. The saved array is used to verify ownership after
cleanup.

```js
const { GetUserMessageIndex } = require("messages");
const { HOOK_STATUS, UserMessageHook } = require("memory/hooks/messages");

const nMessageIndex = GetUserMessageIndex("TextMsg");
if (!Number.isSafeInteger(nMessageIndex) || (nMessageIndex < 0)) {
	throw new Error("The selected SDK does not declare TextMsg.");
}

const vecErrors = [];
const bNativeHooksWereInstalled = HOOK_STATUS.BitBufferBeginInstalled || HOOK_STATUS.BitBufferEndInstalled || HOOK_STATUS.ProtobufSendInstalled;
const Hook = new UserMessageHook(nMessageIndex);
const vecPreviousCallbacks = Array.from(Hook.Store.get(nMessageIndex) ?? []);

function RewriteConnectionMessage(Recipients, Data) {
	Data.Message = "Player connected";
}

function RewriteDisconnectionMessage(Recipients, Data) {
	Data.Message = "Player disconnected";
}

try {
	if (Hook.RegisterUserMessageHook(RewriteConnectionMessage) !== RewriteConnectionMessage) {
		throw new Error("RegisterUserMessageHook() did not return the first callback.");
	}

	const RegisteredCallback = Hook.RegisterUserMessageHook(RewriteDisconnectionMessage);
	const setCallbacks = Hook.Store.get(nMessageIndex);
	if (
		(RegisteredCallback !== RewriteDisconnectionMessage)
		|| (Hook.Callback !== RewriteDisconnectionMessage)
		|| (setCallbacks === undefined)
		|| setCallbacks.has(RewriteConnectionMessage)
		|| !setCallbacks.has(RewriteDisconnectionMessage)
	) {
		throw new Error("RegisterUserMessageHook() did not replace the owned callback exactly.");
	}
} catch (CaughtError) {
	vecErrors.push(CaughtError);
} finally {
	try {
		const bHadCallback = Hook.Callback !== null;
		if (Hook.DisposeUserMessageHook() !== bHadCallback) {
			throw new Error("The replacement hook did not release its callback.");
		}
	} catch (CaughtError) {
		vecErrors.push(CaughtError);
	}

	try {
		const vecRemainingCallbacks = Array.from(Hook.Store.get(nMessageIndex) ?? []);
		if (
			(Hook.Callback !== null)
			|| (vecRemainingCallbacks.length !== vecPreviousCallbacks.length)
			|| vecPreviousCallbacks.some((Callback) => !vecRemainingCallbacks.includes(Callback))
		) {
			throw new Error("The replacement example did not restore its callback ownership.");
		}

		if (!bNativeHooksWereInstalled && (HOOK_STATUS.BitBufferBeginInstalled || HOOK_STATUS.BitBufferEndInstalled || HOOK_STATUS.ProtobufSendInstalled)) {
			throw new Error("The replacement example left its native hooks installed.");
		}
	} catch (CaughtError) {
		vecErrors.push(CaughtError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Callback replacement and cleanup failed.");
}
```

## Errors and lifecycle

### Registration failures

Construction throws if the message name or index has no registry entry.
Registration requires a function and rejects duplicate identity within the same
message and store. A raw hook also verifies its required backend at registration.

`EnsureNativeHooks()` can acquire hooks without a callback and returns no
public release handle. The disposal and replacement examples preserve other
callback owners. A pre-existing installation without an owner can be released
when the last callback is disposed.

Both backends resolve the virtual member through the SDK member-address
decoder. GNU-compatible Linux x86/x64 requires a tagged, aligned virtual offset
without a `this` adjustment. Windows MSVC x86/x64 requires a supported
single-inheritance thunk. Unsupported representations fail resolution. On
Windows the decoder validates the full instruction read range and copies
only complete reads.

### Native adapters

The bridge translates C++ exceptions during hook option creation, recipient
filter access, bitbuffer state access, and protobuf adapter creation and
dispatch. Record and adapter installation, protobuf binding reads, and record
creation during C++ unwinding preserve pending JavaScript exceptions or
execution termination. Side effects can already have occurred when an error
reaches the caller.

Protobuf adapter creation rejects a null message address before writing binding
metadata. Repeated-field operations check index bounds before committing the
index. `SetRepeatedInt32()`, `SetRepeatedUInt32()`, `SetRepeatedFloat()`,
`SetRepeatedDouble()` and `SetRepeatedEnum()` recheck the saved index after
successful value coercion. Enum writes also complete the declared-value
lookup before that recheck. The bridge converts index and value once and
preserves conversion and undeclared-enum errors.

`Parse()` preserves JavaScript byte-conversion exceptions and execution
termination, including an exception caught before C++ unwinding. The SDK
parser is reached only after byte conversion succeeds. Invalid conversion
results, lengths beyond the SDK's signed `int` range and SDK parse failures
produce the existing parse diagnostic. A parse failure can leave the native
message changed.

### Dispatch lifetime

Use `Reader`, `Writer` and `Buffer` within the callback. Nested protobuf
adapters also borrow native storage. Keep the owner valid through each
operation, including JavaScript coercion. Native filter and buffer addresses
must remain valid throughout dispatch on the game thread.

Recipient snapshots copy indices and flags before JavaScript property
operations. Bitbuffer snapshots likewise copy bytes, cursor, capacity and
overflow before those operations, so later reentrant changes cannot affect
the snapshot. When applying the bitbuffer state, SourceJS copies bytes up to
native capacity, leaves the remaining bytes unchanged, clamps the cursor
and sets overflow if requested. The SDK's `SeekToBit` returns `void`.

A thrown callback stops the current JavaScript dispatch, including later
callbacks and bitbuffer commit. Previous raw protobuf edits remain in place.
The native hook may still invoke the original engine function. Dispose
registrations in `finally` so they are released even if dispatch throws.
