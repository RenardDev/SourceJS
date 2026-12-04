# `require("engines/sound")`

> Use the export and constants sections to check availability and values for the selected Source SDK.

[`engines/sound`](../../packages/sourcejs/engines/sound.js) prepares arguments
for the selected Source SDK's `IEngineSound` bindings in
[`ModuleBindings.cpp`](../../src/sourcejs/modules/ModuleBindings.cpp).
`Sound` and `StreamSound` manage higher-level playback state.

Use this module to inspect, precache, emit, route, or stop engine sounds.
Chat and HUD text use [messages](messages.md). Temporary entities use
[effects](effects.md).

Native sound calls dispatch synchronously on the game thread. Invoke them
from game-thread callbacks while the relevant interfaces, map, and clients
remain valid. For work initiated by Redis, HTTP, SQL or socket requests,
dispatch engine sound operations from the game thread.

## Table of contents

- [Import and capabilities](#import-and-capabilities)
- [Exports](#exports)
- [Constants](#constants)
- [Resource operations](#resource-operations)
- [Emission and routing](#emission-and-routing)
- [Recipients and vectors](#recipients-and-vectors)
- [`Sound`](#sound)
- [`StreamSound`](#streamsound)
- [Lifecycle and safety](#lifecycle-and-safety)
- [Practical workflows](#practical-workflows)
- [Common mistakes](#common-mistakes)
- [Related modules](#related-modules)

## Import and capabilities

Import the functions you need directly.

```js
const { EmitSound, PrecacheSound, StopSound } = require("engines/sound");
```

The package provides 19 unconditional exports after loading. Package
validation can fail before native dispatch. Calls that require
`IEngineSound` throw when its interface is unavailable. Two additional
functions depend on the selected SDK.

- `IsLoopingSound` exists only when `IEngineSound::IsLoopingSound` is declared by the selected SDK.
- `PrecacheSoundSentenceGroup` exists only when `IEngineSound::PrecacheSentenceGroup` is declared by the selected SDK.

Check the export with `typeof` before using a capability-dependent operation.

```js
const { IsLoopingSound } = require("engines/sound");
const { LogInfo } = require("loggers");

if (typeof IsLoopingSound !== "function") {
	throw new Error("This SDK does not expose IEngineSound::IsLoopingSound.");
}

const strSample = "ambient/alarms/klaxon1.wav";
const bLooping = IsLoopingSound(strSample);
LogInfo("%j", { Operation: "IsLoopingSound", Sample: strSample, Loops: bLooping });
```

## Exports

Rows marked **capability** require the corresponding SDK declaration.

| Export | Kind | Contract |
| --- | --- | --- |
| [`Attenuation`](#attenuation) | Namespace | Canonical attenuation constants. |
| [`Channel`](#channel) | Namespace | Engine sound-channel constants. |
| `MAX_ATTENUATION` | Number | Exported convention `3.98`. Native `EmitSound` accepts attenuation across the finite native float range. |
| [`Pitch`](#pitch) | Namespace | Normal, low, and high pitch constants. |
| `SOUND_FROM_LOCAL_PLAYER` | Number | Entity sentinel for recipient-local playback. |
| `SOUND_FROM_WORLD` | Number | World entity index used for non-entity sound. |
| [`SoundFlags`](#soundflags) | Namespace | Bit flags passed to sound emission. |
| `VOL_NORM` | Number | Normal volume, `1`. |
| [`Sound`](#sound) | Class | Mutable plugin-owned playback configuration. |
| [`StreamSound`](#streamsound) | Class | `Sound` variant whose precache method adds the `*/`-prefixed engine sample to `soundprecache`. |
| [`PrecacheSound(strSample, bPreload = false, bUISound = false)`](#precachesound) | Function | Calls `IEngineSound::PrecacheSound`; returns its boolean result. |
| `IsSoundPrecached(strSample)` | Function | Reads current engine precache state. |
| `PrefetchSound(strSample)` | Function | Calls `IEngineSound::PrefetchSound`, discards its SDK result, and returns `true` after dispatch. |
| [`IsLoopingSound(strSample)`](#isloopingsound) | Function, **capability** | Reads loop metadata and returns a boolean. |
| `GetSoundDuration(strSample)` | Function | Returns engine-reported duration in seconds. |
| `EmitSound(Options)` | Function | Copies the options and normalizes the sample before calling the native emission operation. `true` confirms dispatch. |
| [`StopSound(Options)`](#stopsound) | Function | Copies the options and normalizes the sample before calling the native stop operation. `true` confirms dispatch. |
| `SetSoundRoomType(Recipients, nRoomType, bReliable = false)` | Function | Routes an integer room type, discards the SDK result, and returns `true` after dispatch. |
| `SetPlayerDSP(Recipients, nDSPType, bFastReset = false)` | Function | Routes an integer DSP preset, discards the SDK result, and returns `true` after dispatch. |
| [`GetDistanceGainFromSoundLevel(nSoundLevel, flDistance)`](#getdistancegainfromsoundlevel) | Function | Requires a primitive signed 32-bit integer `nSoundLevel` from `0` through `255` and a distance converting to a finite native-range float. Returns `IEngineSound::GetDistGainFromSoundLevel` unchanged. |
| [`PrecacheSoundSentenceGroup(strGroupName)`](#precachesoundsentencegroup) | Function, **capability** | Requires and normalizes a nonempty group name. `true` confirms precache dispatch. An installed Dark Messiah callback throws an unsupported-operation error. |

Pass nonempty primitive strings for samples and sentence-group names. The
package normalizes backslashes to forward slashes. The native bindings require
a nonempty UTF-8 prefix before the first NUL. See each operation for numeric
conversion, defaults and null handling. Use the selected SDK's definitions
to interpret sound levels, room types and DSP presets.

## Constants

The scalar exports, the four constant records, and their entries are own
writable, enumerable, configurable data properties. `Channel`, `Attenuation`,
`SoundFlags`, and `Pitch` have ordinary object prototypes. Installation
bypasses inherited setters.

### `Channel`

| Member | Value | Typical use |
| --- | ---: | --- |
| `REPLACE` | `-1` | Replace an existing sound selected by the engine. |
| `AUTO` | `0` | Let the engine select the channel. |
| `WEAPON` | `1` | Weapon fire and weapon mechanisms. |
| `VOICE` | `2` | Character voice playback. |
| `ITEM` | `3` | Item and UI-like entity sounds. |
| `BODY` | `4` | Body and movement sounds. |
| `STREAM` | `5` | Streamed audio. |
| `STATIC` | `6` | Static or ambient world sound. |
| `VOICE_BASE` | `7` | The pinned L4D2 SDK starts network voice channels at `7`. The pinned TF2 SDK starts them at `8`. |
| `USER_BASE` | `135` | The pinned L4D2 SDK starts game-defined channels at `135`. The pinned TF2 SDK starts them at `136`. |

Use the selected SDK's channel boundaries when choosing numeric channels
outside the common entries.

### `Attenuation`

| Member | Value | Meaning |
| --- | ---: | --- |
| `NONE` | `0` | No distance attenuation. |
| `GUNFIRE` | `0.27` | Long-range gunfire attenuation. |
| `NORMAL` | `0.8` | Ordinary positional sound. |
| `STATIC` | `1.25` | Static world sound. |
| `RICOCHET` | `1.5` | Shorter-range impact sound. |
| `IDLE` | `2` | Short-range idle sound. |
| `MAXIMUM` | `3.98` | Largest published attenuation preset. |

`MAX_ATTENUATION` has the same value. Choose values supported by the selected
SDK. A plugin can apply the constant as its own cap after validating a
nonnegative setting.

| Use | Example |
| --- | --- |
| Cap an already validated setting. | `const { MAX_ATTENUATION } = require("engines/sound"); const flConfiguredAttenuation = 5; const flAttenuation = Math.min(flConfiguredAttenuation, MAX_ATTENUATION);` |

### `Pitch`

| Member | Value |
| --- | ---: |
| `NORMAL` | `100` |
| `LOW` | `95` |
| `HIGH` | `120` |

### `SoundFlags`

| Member | Value | Purpose |
| --- | ---: | --- |
| `NO_FLAGS` | `0x0000` | Ordinary emission. |
| `CHANGE_VOLUME` | `0x0001` | Change the volume of a matching active sound. |
| `CHANGE_PITCH` | `0x0002` | Change the pitch of a matching active sound. |
| `STOP` | `0x0004` | Stop a matching sound through the engine flag path. |
| `SPAWNING` | `0x0008` | Emission occurs during entity spawning. |
| `DELAY` | `0x0010` | Sound has an initial delay, as described by the selected SDK. |
| `STOP_LOOPING` | `0x0020` | Stop all looping sounds on the entity in the pinned L4D2 and TF2 SDKs. |
| `SPEAKER` | `0x0040` | Sound replayed by a microphone through a speaker in those SDKs. |
| `SHOULD_PAUSE` | `0x0080` | Sound should pause with the game. |
| `IGNORE_PHONEMES` | `0x0100` | Ignore phoneme processing. |
| `IGNORE_NAME` | `0x0200` | Change all sounds emitted by an entity regardless of script name in the pinned L4D2 and TF2 SDKs. |

Combine flags with `|` using the combinations supported by the selected SDK
for the operation.

```js
const { SoundFlags } = require("engines/sound");

const unUpdateFlags = SoundFlags.CHANGE_VOLUME | SoundFlags.CHANGE_PITCH;
```

`SOUND_FROM_LOCAL_PLAYER` is `-1`, `SOUND_FROM_WORLD` is `0`, and `VOL_NORM`
is `1`.

```js
const { SOUND_FROM_LOCAL_PLAYER, SOUND_FROM_WORLD, VOL_NORM } = require("engines/sound");
const { LogInfo } = require("loggers");

LogInfo("%j", { Operation: "SoundConstants", SoundFromLocalPlayer: SOUND_FROM_LOCAL_PLAYER, SoundFromWorld: SOUND_FROM_WORLD, VolumeNormal: VOL_NORM });
```

## Resource operations

### `PrecacheSound`

Call during the selected SDK's precache phase. `bPreload` requests preloading.
`bUISound` marks a UI sound on SDKs with that parameter. On older SDKs, the
binding validates the flag and calls the overload without it.
Omission and `undefined` default either flag to `false`. A supplied `null`
throws. Manage client downloads and playback separately.

```js
const { PrecacheSound } = require("engines/sound");

const strSample = "ui/buttonclick.wav";
const bPreload = true;
const bUISound = true;
if (!PrecacheSound(strSample, bPreload, bUISound)) {
	throw new Error(`The engine rejected ${strSample}.`);
}
```

### `IsSoundPrecached`, `PrefetchSound`, and `GetSoundDuration`

```js
const { GetSoundDuration, IsSoundPrecached, PrecacheSound, PrefetchSound } = require("engines/sound");

const strSample = "ambient/alarms/klaxon1.wav";
if (!IsSoundPrecached(strSample) && !PrecacheSound(strSample, false, false)) {
	throw new Error(`Unable to precache sound: ${strSample}.`);
}

PrefetchSound(strSample);

const flDurationSeconds = GetSoundDuration(strSample);
if (!Number.isFinite(flDurationSeconds) || (flDurationSeconds <= 0)) {
	throw new Error(`No usable positive duration metadata for ${strSample}.`);
}
```

Use the example during a permitted resource-loading phase. `PrefetchSound()`
returns `true` once the native call returns. Loading can continue after that.
`GetSoundDuration()` returns the engine-reported duration in seconds.
Check that it is finite and positive before using it for timing.

The sound bindings translate caught C++ exceptions during preparation or
dispatch into operation-specific JavaScript errors.

### `IsLoopingSound`

```js
const { IsLoopingSound } = require("engines/sound");
const { LogInfo } = require("loggers");

if (typeof IsLoopingSound !== "function") {
	throw new Error("This SDK does not expose IEngineSound::IsLoopingSound.");
}

const strSample = "ambient/alarms/klaxon1.wav";
const bLooping = IsLoopingSound(strSample);
LogInfo("%j", { Operation: "IsLoopingSound", Sample: strSample, Loops: bLooping });
```

## Emission and routing

### Options-object `EmitSound`

SourceJS selects a compatible attenuation-based `IEngineSound::EmitSound`
overload from the compiled SDK interface. For overloads that take sound-entry
metadata, it submits the path as a raw sample with the raw-entry hash.
A `true` result confirms native dispatch. Playback on a client depends on
the engine and the recipient.

Use a precached sample and an origin valid for the current map. The
`Recipients: null` option targets every connected human player.

```js
const {
	Attenuation,
	Channel,
	EmitSound,
	Pitch,
	SOUND_FROM_WORLD,
	SoundFlags,
} = require("engines/sound");

const vecOriginComponents = [512, -128, 96];
if (!EmitSound({
	Origins: [],
	Reliable: false,
	UpdatePositions: true,
	Attenuation: Attenuation.STATIC,
	SoundTime: 0,
	Volume: 0.8,
	Channel: Channel.STATIC,
	Pitch: Pitch.NORMAL,
	SpeakerEntity: -1,
	Sample: "ambient/alarms/klaxon1.wav",
	Flags: SoundFlags.NO_FLAGS,
	Direction: null,
	Entity: SOUND_FROM_WORLD,
	Origin: vecOriginComponents,
	Recipients: null,
})) {
	throw new Error("World klaxon emission call did not report success.");
}
```

| Property | Default | Accepted value |
| --- | --- | --- |
| `Sample` | Required | Nonempty primitive sample string; the package normalizes backslashes and the native UTF-8 string ends at the first NUL. A nonempty native prefix is required. |
| `Recipients` | `undefined` | `null`/`undefined` for every connected human player, positive player index, player object, array of either, or recipient-filter object with `RecipientIndexes`. |
| `Entity` | `SOUND_FROM_WORLD` | A primitive signed 32-bit integer or an entity object whose `Index` resolves to a nonnegative integer. Use an SDK-supported sentinel or a verified live entity index. Nullish selects the default. |
| [`Channel`](#channel) | `Channel.AUTO` | Primitive signed 32-bit integer. Nullish selects the default. |
| `Volume` | `VOL_NORM` | Value converting to a finite native-range float. Choose a volume supported by the selected SDK. Nullish selects the default. |
| [`Attenuation`](#attenuation) | `Attenuation.NONE` | Value converting to a finite native-range float. Choose a value supported by the selected SDK. Nullish selects the default. |
| `Flags` | `SoundFlags.NO_FLAGS` | Signed 32-bit bit mask. |
| [`Pitch`](#pitch) | `Pitch.NORMAL` | Signed 32-bit pitch. |
| `Origin` | Absent | `null`, `undefined`, or a component array or object. |
| `Direction` | Absent | `null`, `undefined`, or a component array or object. |
| `Origins` | Absent | `null`/`undefined` or array of component arrays/objects, each exposing at least one accepted component. |
| `UpdatePositions` | `true` | Boolean; nullish selects the default. |
| `SoundTime` | `0` | Value converting to a finite native-range float for engine sound time; nullish selects the default. |
| `SpeakerEntity` | `-1` | Primitive signed 32-bit entity index. Nullish selects the default. |
| `Reliable` | `false` | Boolean recipient-filter reliability; nullish selects the default. |

Before native parsing, `EmitSound()` and `StopSound()` copy all own enumerable
option properties in enumeration order. This invokes getters, including for
unused properties. The package then reads `Sample` from the original object
for normalization, so an enumerable `Sample` getter runs twice. The direct
lookup also allows an inherited or non-enumerable `Sample`. Nested objects
and arrays remain shared references. A getter exception stops native dispatch.

Native parsing stops at the first failed lookup. Exceptions from nested
recipient properties and an entity's `Index` getter propagate unchanged,
including during C++ unwinding. A caught C++ failure without a pending
JavaScript exception becomes an operation-specific error. Nullish defaults
apply after a successful lookup returns `null` or `undefined`.

`Channel`, `Flags`, `Pitch`, and `SpeakerEntity` accept primitive numbers
representing exact signed 32-bit integers, or nullish values for the defaults.

Vector arrays read indices `0`, `1`, and `2`. Objects read `X`, `Y`, and `Z`,
falling back to `Pitch`, `Yaw`, and `Roll` for nullish components. Present
components convert to finite native-range floats. Missing components become
zero, and at least one must be present to produce a vector. For `Origin`
and `Direction`, a primitive or component-free value is treated as absent.
Each `Origins` entry requires a vector.

Explicit recipient indexes, player objects, arrays, and filters can include
bots. Nullish recipients select connected human players.

### `StopSound`

`StopSound()` sends `Entity`, `Channel`, and `Sample` to the engine. Reuse
the values from emission to target the same sound. SDK overloads with a
sound-entry hash receive zero.

```js
const { Channel, SOUND_FROM_WORLD, StopSound } = require("engines/sound");

if (!StopSound({ Channel: Channel.STATIC, Sample: "ambient/alarms/klaxon1.wav", Entity: SOUND_FROM_WORLD })) {
	throw new Error("World klaxon stop call did not report success.");
}
```

Pass one options object. The package copies it, normalizes `Sample`, and
forwards that object to the native callback. `Sample` requires a nonempty
native UTF-8 prefix. Nullish `Entity` and `Channel` use `SOUND_FROM_WORLD`
and `Channel.AUTO`, respectively. Other values follow the emission rules.
`true` confirms native dispatch. The engine can receive the request when
no matching sound is playing.

### `SetSoundRoomType` and `SetPlayerDSP`

Room and DSP presets are primitive signed 32-bit integers. Use the selected
game's definitions, including for preset `0`. Both calls require recipients
and a preset. Omission or `undefined` defaults the third boolean argument
to `false`. A supplied `null` throws.

Run the example with client 1 connected when both preset changes are intended.

```js
const { SetPlayerDSP, SetSoundRoomType } = require("engines/sound");

const vecRecipientIndexes = [1];
const nRoomType = 0;
const bReliable = true;
if (!SetSoundRoomType(vecRecipientIndexes, nRoomType, bReliable)) {
	throw new Error("SetSoundRoomType() did not report dispatch for client 1.");
}

const nDSPType = 0;
const bFastReset = true;
if (!SetPlayerDSP(vecRecipientIndexes, nDSPType, bFastReset)) {
	throw new Error("SetPlayerDSP() did not report dispatch for client 1.");
}
```

Recipients follow the `EmitSound()` rules. Nullish selects all connected human
players. `SetSoundRoomType()` takes `bReliable`. `SetPlayerDSP()` takes
`bFastReset` and uses an unreliable recipient filter. Both return `true` after
native dispatch. The room change can remain in effect if the DSP call fails.

### `GetDistanceGainFromSoundLevel`

`GetDistanceGainFromSoundLevel(nSoundLevel, flDistance)` accepts a primitive
integer level from `0` through `255`, including unnamed values, and a distance
converting to a finite native float. It validates distance before checking
the level's range. Negative distances pass the float check. GoldSrc
attenuation encodings from `256` through `511` fail the range check before
conversion to `soundlevel_t`. Validate the engine's raw gain before using
it as a volume.

```js
const {
	Attenuation,
	Channel,
	EmitSound,
	GetDistanceGainFromSoundLevel,
	Pitch,
	SOUND_FROM_WORLD,
	SoundFlags,
	VOL_NORM,
} = require("engines/sound");

const nSoundLevel = 75;
const flDistance = 512;
const flGain = GetDistanceGainFromSoundLevel(nSoundLevel, flDistance);
if (!Number.isFinite(flGain)) {
	throw new Error("Distance gain is not finite.");
}

const flVolume = Math.max(0, Math.min(VOL_NORM, flGain));
if (!EmitSound({
	Attenuation: Attenuation.NORMAL,
	Volume: flVolume,
	Channel: Channel.STATIC,
	Pitch: Pitch.NORMAL,
	Sample: "ambient/alarms/klaxon1.wav",
	Flags: SoundFlags.NO_FLAGS,
	Entity: SOUND_FROM_WORLD,
	Origin: [0, 0, 64],
})) {
	throw new Error("Attenuated world sound emission call did not report success.");
}
```

Use a precached sample and an origin valid for the current map. The gain at
the chosen distance sets a shared volume for the connected human recipients.
`Attenuation.NORMAL` also applies the engine's per-recipient attenuation.

### `PrecacheSoundSentenceGroup`

`PrecacheSoundSentenceGroup()` requires `IEngineSound::PrecacheSentenceGroup`
in the selected SDK and an available sound interface. An installed Dark
Messiah callback rejects the operation. Verify a sentence-group name from
the active game and call the helper during its permitted precache phase.

```js
const { PrecacheSoundSentenceGroup } = require("engines/sound");

function PrecacheVerifiedSentenceGroup(strGroupName) {
	if (typeof PrecacheSoundSentenceGroup !== "function") {
		throw new Error("This SDK does not expose IEngineSound::PrecacheSentenceGroup.");
	}

	return PrecacheSoundSentenceGroup(strGroupName);
}
```

Pass a nonempty primitive group name with a nonempty UTF-8 prefix before the
first NUL. The package normalizes backslashes to forward slashes. `true`
confirms native dispatch.

## Recipients and vectors

The recipient argument accepts these forms.

- `null` or `undefined` for all currently connected human players.
- A primitive positive signed 32-bit player index.
- An object, usually a live player wrapper, with a positive signed 32-bit `Index`.
- An array of positive player indexes or player objects.
- A recipient-filter object with an array in `RecipientIndexes`.

Explicit recipients can include connected bots. The engine filter removes
duplicates and skips indexes without a connected player and a valid,
nonfree edict.

For a top-level recipient object, a non-nullish `RecipientIndexes` must be an
array and takes precedence over `Index`. A nullish `RecipientIndexes` selects
the index-bearing object form. The parser reads each selected property and
array entry once and resolves a numeric index for each occurrence before
eligibility filtering. Repeating an object can invoke its `Index` getter once
per occurrence. A getter exception propagates, and parsing commits the
numeric list only on success. A connection can end after its index is read.

An empty array submits an empty recipient filter. Use a sample already
precached for the current map.

```js
const { Channel, EmitSound, SOUND_FROM_WORLD } = require("engines/sound");

if (!EmitSound({
	Channel: Channel.AUTO,
	Sample: "ui/buttonclick.wav",
	Entity: SOUND_FROM_WORLD,
	Recipients: [],
})) {
	throw new Error("The empty-recipient sound request failed.");
}
```

An empty filter still goes through argument validation and native dispatch.

Use a reusable `RecipientFilter` with a precached sample and verified current
player indexes. The sound call reads its current `RecipientIndexes`. Set
`Reliable` explicitly to use the filter's reliability setting.

```js
const { RecipientFilter } = require("filters/recipients");
const { Channel, EmitSound, SOUND_FROM_WORLD } = require("engines/sound");

const VoiceRecipientFilter = new RecipientFilter([1, 2], { Reliable: true });
if (!EmitSound({
	Reliable: VoiceRecipientFilter.IsRecipientFilterReliable(),
	Channel: Channel.VOICE,
	Sample: "ui/buttonclick.wav",
	Entity: SOUND_FROM_WORLD,
	Recipients: VoiceRecipientFilter,
})) {
	throw new Error("Filtered voice sound emission call did not report success.");
}
```

`Origin`, `Direction`, and each `Origins` entry use the component conversion
described under [emission and routing](#emission-and-routing). A
`mathlib.Vector` works directly through its `X`, `Y`, and `Z` getters while
its backing storage is valid. Use `ConvertMathStructureToArray()` for an
explicit component snapshot. Getter errors propagate, and each component
must convert to a finite native float.

The `Origins` parser checks the length before allocating or reading elements.
The SDK can double capacity, and both its signed element count and the
platform's byte-size type must be able to represent the resulting storage.
Getter and validation failures before commit preserve the existing list.
Allocation still depends on available memory.

## `Sound`

`Sound` stores mutable JavaScript playback options. The engine owns
playback and channel state. Construction can register a download when
`Download` is enabled.

### Constructor

```js
const { Sound } = require("engines/sound");
const { LogInfo } = require("loggers");

const NotificationSound = new Sound("ui/buttonclick.wav");
LogInfo("%j", { Operation: "CreateSound", Sample: NotificationSound.EngineSample });
```

Pass a nonempty primitive sample string and an optional non-array options
object. The constructor normalizes backslashes to forward slashes.
Omission or `undefined` uses `{}`. A `null` options argument throws.
Nullish scalar properties select their defaults. `Origins` accepts an
array or `undefined`, which uses `[]`.

The constructor stores vector and recipient objects and arrays by reference.
Playback validates native float range, vector contents and recipient values.

With `Download: true`, construction calls `DOWNLOADABLES.Add(RelativePath)`
after validation. That method returns the active tracker. A new path requires
a valid native string-table index and throws if registration fails. An
already tracked path can reuse its registration. Client delivery is separate.

| Field | Default | Meaning |
| --- | --- | --- |
| `Sample` | Required | Non-empty normalized sample without an automatic `sound/` prefix. |
| `Entity` | `SOUND_FROM_WORLD` | Primitive signed 32-bit emitter index. |
| `Volume` | `VOL_NORM` | Finite JavaScript number for emission volume. |
| [`Attenuation`](#attenuation) | `Attenuation.NONE` | Finite JavaScript number for distance attenuation. |
| [`Channel`](#channel) | `Channel.AUTO` | Signed 32-bit engine channel. |
| `Flags` | `SoundFlags.NO_FLAGS` | Signed 32-bit sound flags. |
| [`Pitch`](#pitch) | `Pitch.NORMAL` | Signed 32-bit pitch. |
| `Origin` | `null` | Stored origin value, converted by the native binding when played; component-free values can become absent. |
| `Direction` | `null` | Stored direction value, converted by the native binding when played; component-free values can become absent. |
| `Origins` | `[]` | Shared additional-origin array; the constructor checks only array shape, and the native binding requires a present vector for each entry when played. |
| `UpdatePositions` | `true` | Boolean controlling emitter position updates. |
| `SoundTime` | `0` | Finite JavaScript number for engine sound time. |
| `SpeakerEntity` | `-1` | Signed 32-bit optional speaker entity index. |
| `Recipients` | `null` | Default recipients used by `PlaySound()`; nullish selects every connected human player. |
| `Reliable` | `false` | Boolean copied into the native recipient filter. |
| `Preload` | `false` | Boolean passed to `PrecacheSound()`. |
| `UISound` | `false` | Boolean passed to `PrecacheSound()`. |
| `Download` | `false` | Enables registration in `DOWNLOADABLES` during construction. |

### Getters

| Getter | Result |
| --- | --- |
| `EngineSample` | Sample passed to `IEngineSound`; equal to `Sample` for `Sound`. |
| `RelativePath` | Normalized sample unchanged when it already starts with `sound/`; otherwise the sample with `sound/` prepended. |
| `Duration` | Current native `GetSoundDuration(EngineSample)` result. |
| `Precached` | Current native `IsSoundPrecached(EngineSample)` result. |

The getters use current values. Reading `Duration` or `Precached` calls the
engine and can throw.

### Methods

| Method | Behavior |
| --- | --- |
| [`PrecacheSound()`](#precachesound) | Calls `PrecacheSound(EngineSample, Preload, UISound)`. |
| `PlaySound(Recipients = this.Recipients)` | Checks `Precached`, calls `PrecacheSound()` when false, then returns `EmitSound()` with current emission fields and selected recipients. Omitted/`undefined` uses the stored recipients; explicit `null` selects current human recipients instead. |
| [`StopSound(nEntityIndex = this.Entity, nChannel = this.Channel)`](#stopsound) | Returns `StopSound()` for `EngineSample` and the selected entity and channel. Omission or `undefined` uses each stored field. Explicit `null` selects the native default for that argument. |

`PlaySound()` proceeds to `EmitSound()` if its automatic `PrecacheSound()`
call returns normally, even if it returns `false`. Call `PrecacheSound()`
explicitly when playback depends on its boolean result. A `true` result
from `PlaySound()` confirms native dispatch.

### Managed playback

Run during a phase that permits string-table registration and precaching.
Verify that client 1 is connected and that the origin belongs to the current
map. Construction with `Download: true` registers the resource before playback.

```js
const {
	Attenuation,
	Channel,
	Pitch,
	SOUND_FROM_WORLD,
	Sound,
	SoundFlags,
} = require("engines/sound");
const { Vector } = require("mathlib");

const AlarmSound = new Sound("ambient/alarms/klaxon1.wav", {
	Origins: [],
	Download: true,
	Preload: true,
	Reliable: true,
	UISound: false,
	UpdatePositions: true,
	Attenuation: Attenuation.STATIC,
	SoundTime: 0,
	Volume: 0.65,
	Channel: Channel.STATIC,
	Entity: SOUND_FROM_WORLD,
	Pitch: Pitch.NORMAL,
	SpeakerEntity: -1,
	Flags: SoundFlags.NO_FLAGS,
	Direction: null,
	Origin: new Vector(256, 128, 72),
	Recipients: [1],
});
if (!AlarmSound.PrecacheSound()) {
	throw new Error(`Unable to precache ${AlarmSound.EngineSample}.`);
}

const flDurationSeconds = AlarmSound.Duration;
if (!Number.isFinite(flDurationSeconds) || (flDurationSeconds <= 0)) {
	throw new Error(`Engine did not report a usable positive duration for ${AlarmSound.EngineSample}.`);
}

const vecPlaybackErrors = [];
let bHasDispatchedSound = false;

try {
	bHasDispatchedSound = AlarmSound.PlaySound();
	if (!bHasDispatchedSound) {
		throw new Error(`Unable to dispatch ${AlarmSound.EngineSample}.`);
	}

	AlarmSound.Volume = 0.35;
	AlarmSound.Flags = SoundFlags.CHANGE_VOLUME;
	if (!AlarmSound.PlaySound()) {
		throw new Error(`Unable to update ${AlarmSound.EngineSample} volume.`);
	}
} catch (PlaybackError) {
	vecPlaybackErrors.push(PlaybackError);
} finally {
	if (bHasDispatchedSound) {
		try {
			if (!AlarmSound.StopSound()) {
				throw new Error(`Stop call did not report success for ${AlarmSound.EngineSample}.`);
			}
		} catch (StopError) {
			vecPlaybackErrors.push(StopError);
		}
	}
}

if (vecPlaybackErrors.length === 1) {
	throw vecPlaybackErrors[0];
}

if (vecPlaybackErrors.length > 1) {
	throw new AggregateError(vecPlaybackErrors, "Sound playback and stop both failed.");
}
```

`PlaySound()` reads the current fields. The example submits a volume change
with `SoundFlags.CHANGE_VOLUME` after the initial emission. Emission, update,
and stop run in one synchronous sequence. Keep the sample, entity, and
channel stable so the update and stop target the same sound.

The example attempts cleanup after the initial call reports successful
dispatch. A native side effect can precede an exception, leaving ownership
of that effect uncertain.

## `StreamSound`

`StreamSound` inherits the options and playback methods of `Sound`.
`EngineSample` prepends `*/` to `Sample`. With `Download: true`, download
registration uses `RelativePath` derived from `Sample`.

`PrecacheSound()` calls `AddString("soundprecache", EngineSample)` and returns
whether the engine's string-table index is nonnegative. Only the table name
and engine sample are sent to that call.

Run during the permitted string-table update phase for connected client 1.
Use a streaming sample available in your game, with a format and codec
supported by that engine.

```js
const { Channel, StreamSound } = require("engines/sound");

const MusicStream = new StreamSound("music/flu/jukebox/all_i_want_for_xmas.wav", {
	Download: true,
	Volume: 0.5,
	Channel: Channel.STREAM,
	Recipients: [1],
});
if (!MusicStream.PrecacheSound()) {
	throw new Error(`Could not register ${MusicStream.EngineSample}.`);
}

let bSoundDispatched = false;

try {
	bSoundDispatched = MusicStream.PlaySound();
	if (!bSoundDispatched) {
		throw new Error(`Could not dispatch ${MusicStream.EngineSample}.`);
	}
} finally {
	if (bSoundDispatched && !MusicStream.StopSound()) {
		throw new Error(`Could not stop ${MusicStream.EngineSample}.`);
	}
}
```

The example submits the stop immediately after successful native dispatch.
Client download and playback are separate engine operations.

## Lifecycle and safety

- Sound callbacks call the SDK synchronously. Precache resources during the
  active game's permitted phase and keep resource or playback work bounded
  in each tick. Check the engine phase even in a plugin initialization callback.
- `Sound` and `StreamSound` store configuration in the plugin context.
  Keep the entity, channel, and sample stable from emission to stop.
- With `Download: true`, the tracker can reuse an existing registration.
  Check resource availability and client delivery for the current map.
- `StreamSound.PrecacheSound()` needs the `soundprecache` table while updates
  are permitted.
- If you mutate an instance, use values accepted by its next method call.
  Resolve entities and recipients for the current map before dispatch.

## Practical workflows

### Prewarm a map sound once

Run once in the active game's permitted precache phase, with an available
sample. The log describes engine metadata. A `null` loop flag means the SDK
doesn't expose the looping query.

```js
const {
	GetSoundDuration,
	IsLoopingSound,
	IsSoundPrecached,
	PrecacheSound,
	PrefetchSound,
} = require("engines/sound");
const { LogInfo } = require("loggers");

const strSample = "ambient/alarms/klaxon1.wav";
if (!IsSoundPrecached(strSample) && !PrecacheSound(strSample, true, false)) {
	throw new Error(`Unable to precache sound: ${strSample}.`);
}

PrefetchSound(strSample);

const flDurationSeconds = GetSoundDuration(strSample);
if (!Number.isFinite(flDurationSeconds) || (flDurationSeconds <= 0)) {
	throw new Error(`No usable positive duration metadata for ${strSample}.`);
}

const bLooping = (typeof IsLoopingSound === "function") ? IsLoopingSound(strSample) : null;
LogInfo("%j", { Operation: "PrewarmSound", Sample: strSample, Looping: bLooping, DurationSeconds: flDurationSeconds });
```

### Play privately for one connected player

Use a precached sample. Resolve the intended player in the same game-thread
callback that emits the sound. Discard the wrapper after disconnect or a map
change.

```js
const { Player } = require("players/entity");
const {
	Attenuation,
	Channel,
	EmitSound,
	Pitch,
	SoundFlags,
	VOL_NORM,
} = require("engines/sound");

const nPlayerIndex = 1;
const PlayerEntity = Player(nPlayerIndex);
if (!PlayerEntity || !PlayerEntity.Connected) {
	throw new Error(`Player ${nPlayerIndex} is unavailable or disconnected.`);
}

if (!EmitSound({
	Reliable: true,
	Attenuation: Attenuation.NONE,
	Volume: VOL_NORM,
	Channel: Channel.ITEM,
	Pitch: Pitch.NORMAL,
	Sample: "ui/buttonclick.wav",
	Flags: SoundFlags.NO_FLAGS,
	Entity: PlayerEntity,
	Recipients: [PlayerEntity],
})) {
	throw new Error(`Private sound dispatch did not report success for player ${nPlayerIndex}.`);
}
```

### Apply game-verified acoustic state during cleanup

Supply cleanup presets verified for the selected game and server build.
The caller verifies the intended player's current connection and chooses
the desired state. The helper validates integer inputs and dispatches the
requested presets.

```js
const { SetPlayerDSP, SetSoundRoomType } = require("engines/sound");

const nMinimumInt32 = -2_147_483_648;
const nMaximumInt32 = 2_147_483_647;

function ApplyPlayerAcoustics(nPlayerIndex, nRoomType, nDSPType) {
	if (!Number.isInteger(nPlayerIndex) || (nPlayerIndex <= 0) || (nPlayerIndex > nMaximumInt32)) {
		throw new TypeError("nPlayerIndex must be a positive signed 32-bit integer.");
	}

	if (!Number.isInteger(nRoomType) || (nRoomType < nMinimumInt32) || (nRoomType > nMaximumInt32)) {
		throw new TypeError("nRoomType must be a signed 32-bit integer.");
	}

	if (!Number.isInteger(nDSPType) || (nDSPType < nMinimumInt32) || (nDSPType > nMaximumInt32)) {
		throw new TypeError("nDSPType must be a signed 32-bit integer.");
	}

	const bReliable = true;
	const bFastReset = true;
	const vecRecipientIndexes = [nPlayerIndex];
	if (!SetSoundRoomType(vecRecipientIndexes, nRoomType, bReliable)) {
		throw new Error(`SetSoundRoomType() did not report dispatch for player ${nPlayerIndex}.`);
	}

	if (!SetPlayerDSP(vecRecipientIndexes, nDSPType, bFastReset)) {
		throw new Error(`SetPlayerDSP() did not report dispatch for player ${nPlayerIndex}.`);
	}
}
```

The room call runs first. A room-call failure stops the sequence, and a
later DSP failure can leave the room change in effect.

## Common mistakes

- Pass an engine sample such as `"ui/buttonclick.wav"` to `EmitSound()`.
  The `sound/` prefix belongs to the downloadable path.
- Use an integer channel such as `Channel.VOICE`.
- Give the `Sound` constructor a signed 32-bit `Entity` index. Direct
  `EmitSound()` and `StopSound()` calls also accept objects with a nonnegative
  signed 32-bit `Index`. Verify that the entity is live before using it.
- If `IsLoopingSound` is `undefined`, the SDK capability is absent.
- Pass a verified sentence-group name to `PrecacheSoundSentenceGroup()`.
- Verify DSP and room presets, including `0`, for the selected game.
- Read `mathlib.Vector` components or call `ConvertMathStructureToArray()`
  while the backing storage remains valid.
- Use `[]` for zero recipients. Use `null` or omit `Recipients` for all
  connected human players.
- Match the original entity, channel, and sample when calling `StopSound()`.
- Set `Sound` fields before `PlaySound()`. To change a playing sound,
  submit the matching engine update flags or stop and re-emit.

## Related modules

- [engines](engines.md) for the smaller root engine sound subset.
- [engines/precache](engines-precache.md) for generic string-table-backed resources.
- [stringtables](stringtables.md) for direct network string-table access.
- [filters/recipients](filters-recipients.md) for reusable recipient filters.
- [mathlib](mathlib.md) for vector value/view types and `ConvertMathStructureToArray()` when adapting them to sound arguments.
