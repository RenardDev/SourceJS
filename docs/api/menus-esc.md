# `require("menus/esc")`

> Use [Menu classes](#menu-classes) for queued dialogs and [Direct transport](#direct-transport) for sends you close per player.

`menus/esc` builds interactive Source 1 Escape-key dialogs for players
connected to a running server. It sends `DIALOG_MENU` through the selected
SDK's `IServerPluginHelpers`, encodes buttons as nested KeyValues, and uses
the shared `menuselect` queue from [`menus`](menus-objects.md).

Close queued menus when the plugin unloads. `CloseMenu()` returns `false`
when it removes no queue entry. Pair each direct `SendMenuToPlayer()` with
`CloseMenuForPlayer()` to release the per-player state and request that the
client hide the dialog. Queue and player-map checks confirm server-side
cleanup. The examples attempt cleanup after partial setup and preserve
both the original error and any cleanup errors.

## Contents

- [Import](#import)
- [Exports](#exports)
- [Constants](#constants)
- [Menu classes](#menu-classes)
- [Option classes](#option-classes)
- [Direct transport](#direct-transport)
- [Selection](#selection)
- [`SendESCMenu`](#sendescmenu)
- [Errors](#errors)
- [Lifecycle](#lifecycle)
- [Related modules](#related-modules)

## Import

```js
const {
	BUTTON_BACK,
	BUTTON_CLOSE,
	BUTTON_NEXT,
	MAX_ITEM_COUNT,
	VALID_CHOICES,
	ListESCMenu,
	ListESCOption,
	PagedESCMenu,
	PagedESCOption,
	SimpleESCMenu,
	SimpleESCOption,
	SendESCMenu,
} = require("menus/esc");

const vecConstructors = [ListESCMenu, ListESCOption, PagedESCMenu, PagedESCOption, SimpleESCMenu, SimpleESCOption];
if (vecConstructors.some(Constructor => typeof Constructor !== "function") || (typeof SendESCMenu !== "function")) {
	throw new Error("The menus/esc module did not expose every documented callable.");
}

if ((BUTTON_BACK !== 6) || (BUTTON_CLOSE !== 0) || (BUTTON_NEXT !== 7) || (MAX_ITEM_COUNT !== 5)) {
	throw new Error("The menus/esc module exported an unexpected button layout.");
}

if (!Array.isArray(VALID_CHOICES) || !Object.isFrozen(VALID_CHOICES) || (VALID_CHOICES.join(",") !== "0,1,2,3,4,5,6,7")) {
	throw new Error("The menus/esc module exported an unexpected choice inventory.");
}
```

## Exports

| Export | Kind | Constructor or signature |
| --- | --- | --- |
| `BUTTON_BACK` | constant | `6` |
| `BUTTON_CLOSE` | constant | `0` |
| `BUTTON_NEXT` | constant | `7` |
| `MAX_ITEM_COUNT` | constant | `5` |
| `VALID_CHOICES` | frozen array | `[0, 1, 2, 3, 4, 5, 6, 7]` |
| [`ListESCMenu`](#listescmenu) | class | `new ListESCMenu(Options = {})` |
| [`ListESCOption`](#listescoption) | class | `new ListESCOption(TextValue = "", OptionOptions = {})` |
| [`PagedESCMenu`](#pagedescmenu) | class | `new PagedESCMenu(Options = {})` |
| [`PagedESCOption`](#pagedescoption) | class | `new PagedESCOption(TextValue = "", OptionValue = null, OptionOptions = {})` |
| [`SimpleESCMenu`](#simpleescmenu) | class | `new SimpleESCMenu(Options = {})` |
| [`SimpleESCOption`](#simpleescoption) | class | `new SimpleESCOption(unChoiceIndex, TextValue, OptionValue = null, OptionOptions = {})` |
| [`SendESCMenu`](#sendescmenu) | function | `SendESCMenu(TargetReferences, strMenuTitle, strMenuMessage, unDisplayTime = 10)` |

## Constants

`VALID_CHOICES` contains the dialog choices from `0` through `7`, including
the navigation buttons. Paged menus use up to `MAX_ITEM_COUNT` item slots
(`1` through `5`). Their navigation slots are `BUTTON_BACK` (`6`) and
`BUTTON_NEXT` (`7`). `BUTTON_CLOSE` (`0`) closes the menu. A `SimpleESCOption`
may use any choice from `1` through `7`.

```js
const {
	BUTTON_BACK,
	BUTTON_CLOSE,
	BUTTON_NEXT,
	MAX_ITEM_COUNT,
	VALID_CHOICES,
} = require("menus/esc");

function IsESCChoice(unChoiceIndex) {
	return Number.isSafeInteger(unChoiceIndex) && VALID_CHOICES.includes(unChoiceIndex);
}

if ((BUTTON_BACK !== 6) || (BUTTON_CLOSE !== 0) || (BUTTON_NEXT !== 7) || (MAX_ITEM_COUNT !== 5)) {
	throw new Error("ESC button constants do not match the Source dialog slots.");
}

if (!IsESCChoice(BUTTON_CLOSE) || !IsESCChoice(MAX_ITEM_COUNT) || !IsESCChoice(BUTTON_NEXT) || IsESCChoice(8)) {
	throw new Error("VALID_CHOICES did not contain the expected ESC selection indices.");
}
```

## Menu classes

### `SimpleESCMenu`

`SimpleESCMenu` extends `BaseMenu` and adds the optional `TitleColor`, which
defaults to `null`. The menu stores the value as `ValueTitleColor` and sends
the same object in the dialog's `Color` field. `messages.CreateDialog()`
uses that exact field name for color conversion.

| Method | Behavior |
| --- | --- |
| `CloseMenuForPlayer(PlayerReference)` | Clears per-player state and runs `CloseCallback` if set. If the menu was displayed, it then attempts an empty replacement dialog. Returns `undefined`. |
| `RenderMenuItem(MenuItem, PlayerReference, TokenRecord = {})` | Returns rendered text. Rows backed by `SimpleMenuOption` include the explicit choice number. |
| `SelectMenuOption(PlayerReference, unChoiceIndex, unPageIndex = 0)` | Choice `0` removes the queued menu and returns whether it was removed. Other choices use the base selection handler. |
| [`SendMenuToPlayer(PlayerReference, unPageIndex = 0, TokenRecord = {})`](#simpleescmenusendmenutoplayer) | Sends a raw `DIALOG_MENU` directly. |
| `ShouldCloseMenuAfterSelection(unChoiceIndex, unPageIndex = 0)` | Returns `false` for choice `0` because selection already closes the menu. Other choices use the base close policy. |

Run the example with player `1` connected and available to display a queued
menu immediately.

```js
const { SimpleESCMenu, SimpleESCOption } = require("menus/esc");

const g_unPlayerIndex = 1;
const g_PlayerTokenRecord = { PlayerName: "Ren" };
const g_TitleColor = { Alpha: 255, Blue: 80, Green: 220, Red: 80 };

const g_ActionMenu = new SimpleESCMenu({
	Description: "Choose an action for {PlayerName}",
	Title: "Action controls",
	TitleColor: g_TitleColor,
});
g_ActionMenu.AppendMenuItem(new SimpleESCOption(1, "Apply", "apply"));
g_ActionMenu.AppendMenuItem(new SimpleESCOption(2, "Continue", "continue"));

function CloseExampleMenu() {
	const vecErrors = [];
	try {
		const bMenuRemoved = g_ActionMenu.CloseMenu(g_unPlayerIndex);
		if (typeof bMenuRemoved !== "boolean") {
			throw new Error("CloseMenu() returned an undocumented value.");
		}
	} catch (QueueCloseError) {
		vecErrors.push(QueueCloseError);
	}

	try {
		if (g_ActionMenu.PlayerMenuPages.has(g_unPlayerIndex) || g_ActionMenu.PlayerTokenRecords.has(g_unPlayerIndex)) {
			const CloseResult = g_ActionMenu.CloseMenuForPlayer(g_unPlayerIndex);
			if (CloseResult !== undefined) {
				throw new Error("CloseMenuForPlayer() returned an undocumented value.");
			}
		}
	} catch (DirectCloseError) {
		vecErrors.push(DirectCloseError);
	}

	try {
		if (g_ActionMenu.IsActiveMenu(g_unPlayerIndex) || g_ActionMenu.PlayerMenuPages.has(g_unPlayerIndex) || g_ActionMenu.PlayerTokenRecords.has(g_unPlayerIndex)) {
			throw new Error("ESC menu cleanup left player state behind.");
		}
	} catch (VerificationError) {
		vecErrors.push(VerificationError);
	}

	if (vecErrors.length === 1) {
		throw vecErrors[0];
	}

	if (vecErrors.length > 1) {
		throw new AggregateError(vecErrors, "ESC menu cleanup failed.");
	}

	return true;
}

exports.Unload = CloseExampleMenu;

try {
	if ((g_ActionMenu.SendMenu(g_unPlayerIndex, 0, g_PlayerTokenRecord) !== true) || (g_ActionMenu.IsActiveMenu(g_unPlayerIndex) !== true)) {
		throw new Error("SimpleESCMenu could not activate its ESC dialog.");
	}

	if ((g_ActionMenu.PlayerTokenRecords.get(g_unPlayerIndex) !== g_PlayerTokenRecord) || (g_ActionMenu.ValueTitleColor !== g_TitleColor)) {
		throw new Error("SimpleESCMenu did not retain its tokens or title color.");
	}
} catch (SetupError) {
	try {
		CloseExampleMenu();
	} catch (CleanupError) {
		throw new AggregateError([SetupError, CleanupError], "ESC menu setup and cleanup failed.");
	}

	throw SetupError;
}
```

### `PagedESCMenu`

`PagedESCMenu` extends `PagedMenu` and fixes navigation to the ESC choice
constants. Set `ItemsPerPage` to an integer from `1` through `5`; it defaults
to `MAX_ITEM_COUNT`. `Fill` defaults to `true`. The optional `TitleColor`
is stored by reference as `ValueTitleColor` and forwarded as `Color`.
Rendering, sending, and closing use ESC dialogs. Selection and navigation
use the inherited `PagedMenu` behavior.

```js
const { MAX_ITEM_COUNT, PagedESCMenu, PagedESCOption } = require("menus/esc");

const g_unPlayerIndex = 1;
const g_DestinationMenu = new PagedESCMenu({
	Description: "Select a destination",
	ItemsPerPage: MAX_ITEM_COUNT,
	Title: "Destination vote",
});
for (const strDestinationName of ["Alpha", "Bravo", "Charlie", "Delta", "Echo", "Foxtrot"]) {
	g_DestinationMenu.AppendMenuItem(new PagedESCOption(strDestinationName, strDestinationName.toLowerCase()));
}

function CloseExampleMenu() {
	const vecErrors = [];
	try {
		const bMenuRemoved = g_DestinationMenu.CloseMenu(g_unPlayerIndex);
		if (typeof bMenuRemoved !== "boolean") {
			throw new Error("CloseMenu() returned an undocumented value.");
		}
	} catch (QueueCloseError) {
		vecErrors.push(QueueCloseError);
	}

	try {
		if (g_DestinationMenu.PlayerMenuPages.has(g_unPlayerIndex) || g_DestinationMenu.PlayerTokenRecords.has(g_unPlayerIndex)) {
			const CloseResult = g_DestinationMenu.CloseMenuForPlayer(g_unPlayerIndex);
			if (CloseResult !== undefined) {
				throw new Error("CloseMenuForPlayer() returned an undocumented value.");
			}
		}
	} catch (DirectCloseError) {
		vecErrors.push(DirectCloseError);
	}

	try {
		if (g_DestinationMenu.IsActiveMenu(g_unPlayerIndex) || g_DestinationMenu.PlayerMenuPages.has(g_unPlayerIndex) || g_DestinationMenu.PlayerTokenRecords.has(g_unPlayerIndex)) {
			throw new Error("ESC menu cleanup left player state behind.");
		}
	} catch (VerificationError) {
		vecErrors.push(VerificationError);
	}

	if (vecErrors.length === 1) {
		throw vecErrors[0];
	}

	if (vecErrors.length > 1) {
		throw new AggregateError(vecErrors, "ESC menu cleanup failed.");
	}

	return true;
}

exports.Unload = CloseExampleMenu;

try {
	if ((g_DestinationMenu.GetMenuPageCount() !== 2) || (g_DestinationMenu.SendMenu(g_unPlayerIndex) !== true) || (g_DestinationMenu.IsActiveMenu(g_unPlayerIndex) !== true)) {
		throw new Error("PagedESCMenu could not activate its two-page dialog.");
	}
} catch (SetupError) {
	try {
		CloseExampleMenu();
	} catch (CleanupError) {
		throw new AggregateError([SetupError, CleanupError], "ESC menu setup and cleanup failed.");
	}

	throw SetupError;
}
```

With `Fill` enabled, unused item slots are empty KeyValues buttons without
commands. Back, Next, and Close are visible on every page. Selecting an
unavailable Back or Next choice returns `false`.

With `Fill` disabled, Back appears when there is a previous page or a parent
menu, and Next appears when there is a following page. Close is always
present.

### `ListESCMenu`

`ListESCMenu` extends `PagedESCMenu` for displaying read-only rows. It accepts
`ItemsPerPage` from `1` through `5` and defaults to `5`. Use `ListESCOption`
for rows with `Value` set to `null` and `Selectable` set to `false`. Keep
those values on rows intended for display only. Set `Enumerated` to `false`
to omit a row's choice number from its rendered text.

```js
const { ListESCMenu, ListESCOption } = require("menus/esc");

const g_unPlayerIndex = 1;
const g_StatusMenu = new ListESCMenu({ Description: "Current session", ItemsPerPage: 3, Title: "Status" });
const g_ModeRow = g_StatusMenu.AppendMenuItem(new ListESCOption("Mode: cooperative"));
const g_PlayerCountRow = g_StatusMenu.AppendMenuItem(new ListESCOption("Players: 4", { Enumerated: false }));
if ((g_ModeRow.Selectable !== false) || (g_ModeRow.Value !== null) || (g_ModeRow.Enumerated !== true) || (g_PlayerCountRow.Enumerated !== false)) {
	throw new Error("ListESCOption did not retain its read-only row contract.");
}

function CloseExampleMenu() {
	const vecErrors = [];
	try {
		const bMenuRemoved = g_StatusMenu.CloseMenu(g_unPlayerIndex);
		if (typeof bMenuRemoved !== "boolean") {
			throw new Error("CloseMenu() returned an undocumented value.");
		}
	} catch (QueueCloseError) {
		vecErrors.push(QueueCloseError);
	}

	try {
		if (g_StatusMenu.PlayerMenuPages.has(g_unPlayerIndex) || g_StatusMenu.PlayerTokenRecords.has(g_unPlayerIndex)) {
			const CloseResult = g_StatusMenu.CloseMenuForPlayer(g_unPlayerIndex);
			if (CloseResult !== undefined) {
				throw new Error("CloseMenuForPlayer() returned an undocumented value.");
			}
		}
	} catch (DirectCloseError) {
		vecErrors.push(DirectCloseError);
	}

	try {
		if (g_StatusMenu.IsActiveMenu(g_unPlayerIndex) || g_StatusMenu.PlayerMenuPages.has(g_unPlayerIndex) || g_StatusMenu.PlayerTokenRecords.has(g_unPlayerIndex)) {
			throw new Error("ESC menu cleanup left player state behind.");
		}
	} catch (VerificationError) {
		vecErrors.push(VerificationError);
	}

	if (vecErrors.length === 1) {
		throw vecErrors[0];
	}

	if (vecErrors.length > 1) {
		throw new AggregateError(vecErrors, "ESC menu cleanup failed.");
	}

	return true;
}

exports.Unload = CloseExampleMenu;

try {
	if ((g_StatusMenu.SendMenu(g_unPlayerIndex) !== true) || (g_StatusMenu.IsActiveMenu(g_unPlayerIndex) !== true)) {
		throw new Error("ListESCMenu could not activate its read-only dialog.");
	}
} catch (SetupError) {
	try {
		CloseExampleMenu();
	} catch (CleanupError) {
		throw new AggregateError([SetupError, CleanupError], "ESC menu setup and cleanup failed.");
	}

	throw SetupError;
}
```

## Option classes

### `SimpleESCOption`

`SimpleESCOption` extends `SimpleMenuOption`. Pass an integer `unChoiceIndex`
from `1` through `7` and a `TextValue` to render. `OptionValue` defaults to
`null`. The `Selectable` and `Highlighted` flags default to `true`.
`Selectable` controls whether menu code accepts the choice. `Highlighted`
is available to menu code and the dialog draws each option with the same
style.

```js
const { SimpleESCMenu, SimpleESCOption } = require("menus/esc");

const g_unPlayerIndex = 1;
const g_unExpertChoiceIndex = 3;
const g_strExpertValue = "impossible";
const g_DifficultyMenu = new SimpleESCMenu({ Title: "Difficulty" });
const g_ExpertOption = new SimpleESCOption(g_unExpertChoiceIndex, "Expert", g_strExpertValue, { Selectable: true });
g_DifficultyMenu.AppendMenuItem(g_ExpertOption);

const g_bMatchingChoiceIndex = g_ExpertOption.ChoiceIndex === g_unExpertChoiceIndex;
const g_bMatchingOptionValue = g_ExpertOption.Value === g_strExpertValue;
if (!g_bMatchingChoiceIndex || !g_bMatchingOptionValue || (g_ExpertOption.Selectable !== true)) {
	throw new Error("SimpleESCOption did not retain its choice, value, or selectable state.");
}

function CloseExampleMenu() {
	const vecErrors = [];
	try {
		const bMenuRemoved = g_DifficultyMenu.CloseMenu(g_unPlayerIndex);
		if (typeof bMenuRemoved !== "boolean") {
			throw new Error("CloseMenu() returned an undocumented value.");
		}
	} catch (QueueCloseError) {
		vecErrors.push(QueueCloseError);
	}

	try {
		if (g_DifficultyMenu.PlayerMenuPages.has(g_unPlayerIndex) || g_DifficultyMenu.PlayerTokenRecords.has(g_unPlayerIndex)) {
			const CloseResult = g_DifficultyMenu.CloseMenuForPlayer(g_unPlayerIndex);
			if (CloseResult !== undefined) {
				throw new Error("CloseMenuForPlayer() returned an undocumented value.");
			}
		}
	} catch (DirectCloseError) {
		vecErrors.push(DirectCloseError);
	}

	try {
		if (g_DifficultyMenu.IsActiveMenu(g_unPlayerIndex) || g_DifficultyMenu.PlayerMenuPages.has(g_unPlayerIndex) || g_DifficultyMenu.PlayerTokenRecords.has(g_unPlayerIndex)) {
			throw new Error("ESC menu cleanup left player state behind.");
		}
	} catch (VerificationError) {
		vecErrors.push(VerificationError);
	}

	if (vecErrors.length === 1) {
		throw vecErrors[0];
	}

	if (vecErrors.length > 1) {
		throw new AggregateError(vecErrors, "ESC menu cleanup failed.");
	}

	return true;
}

exports.Unload = CloseExampleMenu;

try {
	if ((g_DifficultyMenu.SendMenu(g_unPlayerIndex) !== true) || (g_DifficultyMenu.IsActiveMenu(g_unPlayerIndex) !== true)) {
		throw new Error("SimpleESCOption could not be sent through SimpleESCMenu.");
	}
} catch (SetupError) {
	try {
		CloseExampleMenu();
	} catch (CleanupError) {
		throw new AggregateError([SetupError, CleanupError], "ESC menu setup and cleanup failed.");
	}

	throw SetupError;
}
```

### `PagedESCOption`

`PagedESCOption` extends `PagedMenuOption` and accepts the same text,
value, and option flags. It starts with `ChoiceIndex` set to `0`. When the
menu iterates the option for a page, it assigns a choice starting at `1`
for the first row of that page. Read that choice in the context of the
page being displayed.

```js
const { PagedESCMenu, PagedESCOption } = require("menus/esc");

const g_unPlayerIndex = 1;
const g_unSecondPageIndex = 1;
const g_unFirstChoiceIndex = 1;
const g_DestinationMenu = new PagedESCMenu({ ItemsPerPage: 2, Title: "Destinations" });
g_DestinationMenu.AppendMenuItem(new PagedESCOption("Alpha", "alpha"));
g_DestinationMenu.AppendMenuItem(new PagedESCOption("Bravo", "bravo"));
const g_CharlieOption = g_DestinationMenu.AppendMenuItem(new PagedESCOption("Charlie", "charlie"));

function CloseExampleMenu() {
	const vecErrors = [];
	try {
		const bMenuRemoved = g_DestinationMenu.CloseMenu(g_unPlayerIndex);
		if (typeof bMenuRemoved !== "boolean") {
			throw new Error("CloseMenu() returned an undocumented value.");
		}
	} catch (QueueCloseError) {
		vecErrors.push(QueueCloseError);
	}

	try {
		if (g_DestinationMenu.PlayerMenuPages.has(g_unPlayerIndex) || g_DestinationMenu.PlayerTokenRecords.has(g_unPlayerIndex)) {
			const CloseResult = g_DestinationMenu.CloseMenuForPlayer(g_unPlayerIndex);
			if (CloseResult !== undefined) {
				throw new Error("CloseMenuForPlayer() returned an undocumented value.");
			}
		}
	} catch (DirectCloseError) {
		vecErrors.push(DirectCloseError);
	}

	try {
		if (g_DestinationMenu.IsActiveMenu(g_unPlayerIndex) || g_DestinationMenu.PlayerMenuPages.has(g_unPlayerIndex) || g_DestinationMenu.PlayerTokenRecords.has(g_unPlayerIndex)) {
			throw new Error("ESC menu cleanup left player state behind.");
		}
	} catch (VerificationError) {
		vecErrors.push(VerificationError);
	}

	if (vecErrors.length === 1) {
		throw vecErrors[0];
	}

	if (vecErrors.length > 1) {
		throw new AggregateError(vecErrors, "ESC menu cleanup failed.");
	}

	return true;
}

exports.Unload = CloseExampleMenu;

try {
	const bMenuSent = g_DestinationMenu.SendMenu(g_unPlayerIndex, g_unSecondPageIndex) === true;
	const bMatchingPlayerMenuPage = g_DestinationMenu.GetPlayerMenuPage(g_unPlayerIndex) === g_unSecondPageIndex;
	const bMatchingChoiceIndex = g_CharlieOption.ChoiceIndex === g_unFirstChoiceIndex;
	if (!bMenuSent || !bMatchingPlayerMenuPage || !bMatchingChoiceIndex) {
		throw new Error("PagedESCOption did not receive its page-local choice.");
	}
} catch (SetupError) {
	try {
		CloseExampleMenu();
	} catch (CleanupError) {
		throw new AggregateError([SetupError, CleanupError], "ESC menu setup and cleanup failed.");
	}

	throw SetupError;
}
```

### `ListESCOption`

`ListESCOption` accepts boolean `Enumerated` and `Highlighted` options,
both defaulting to `true`. It initializes `Value` to `null` and
`Selectable` to `false`. With `Enumerated: false`, the rendered row omits
its visible numeric prefix and still occupies its assigned dialog slot.
The menu ignores selection of a row while `Selectable` is `false`.

```js
const { ListESCMenu, ListESCOption } = require("menus/esc");

const g_unPlayerIndex = 1;
const g_StatusMenu = new ListESCMenu({ Title: "Session status" });
const g_PlayerCountRow = g_StatusMenu.AppendMenuItem(new ListESCOption("Players: 8", { Enumerated: false }));
const g_ModeRow = g_StatusMenu.AppendMenuItem(new ListESCOption("Mode: expert", { Enumerated: false, Highlighted: false }));

const g_bInvalidPlayersOptionState = (g_PlayerCountRow.Enumerated !== false) || (g_PlayerCountRow.Selectable !== false) || (g_PlayerCountRow.Value !== null);
const g_bInvalidModeOptionState = (g_ModeRow.Enumerated !== false) || (g_ModeRow.Selectable !== false) || (g_ModeRow.Value !== null) || (g_ModeRow.Highlighted !== false);
if (g_bInvalidPlayersOptionState || g_bInvalidModeOptionState) {
	throw new Error("ListESCOption did not retain the display-only row options.");
}

function CloseExampleMenu() {
	const vecErrors = [];
	try {
		const bMenuRemoved = g_StatusMenu.CloseMenu(g_unPlayerIndex);
		if (typeof bMenuRemoved !== "boolean") {
			throw new Error("CloseMenu() returned an undocumented value.");
		}
	} catch (QueueCloseError) {
		vecErrors.push(QueueCloseError);
	}

	try {
		if (g_StatusMenu.PlayerMenuPages.has(g_unPlayerIndex) || g_StatusMenu.PlayerTokenRecords.has(g_unPlayerIndex)) {
			const CloseResult = g_StatusMenu.CloseMenuForPlayer(g_unPlayerIndex);
			if (CloseResult !== undefined) {
				throw new Error("CloseMenuForPlayer() returned an undocumented value.");
			}
		}
	} catch (DirectCloseError) {
		vecErrors.push(DirectCloseError);
	}

	try {
		if (g_StatusMenu.IsActiveMenu(g_unPlayerIndex) || g_StatusMenu.PlayerMenuPages.has(g_unPlayerIndex) || g_StatusMenu.PlayerTokenRecords.has(g_unPlayerIndex)) {
			throw new Error("ESC menu cleanup left player state behind.");
		}
	} catch (VerificationError) {
		vecErrors.push(VerificationError);
	}

	if (vecErrors.length === 1) {
		throw vecErrors[0];
	}

	if (vecErrors.length > 1) {
		throw new AggregateError(vecErrors, "ESC menu cleanup failed.");
	}

	return true;
}

exports.Unload = CloseExampleMenu;

try {
	if (g_StatusMenu.SendMenu(g_unPlayerIndex) !== true) {
		throw new Error("ListESCOption rows could not be sent through ListESCMenu.");
	}
} catch (SetupError) {
	try {
		CloseExampleMenu();
	} catch (CleanupError) {
		throw new AggregateError([SetupError, CleanupError], "ESC menu setup and cleanup failed.");
	}

	throw SetupError;
}
```

## Direct transport

### `SimpleESCMenu.SendMenuToPlayer`

`SendMenuToPlayer(PlayerReference, unPageIndex = 0, TokenRecord = {})` sends
one dialog directly and returns the boolean from `messages.CreateDialog()`.
Pass the connected player's positive integer index or an object with `Index`.
Use page `0` for a simple menu. The method records the page and tokens before
building and sending, so pair the attempt with `CloseMenuForPlayer()` even
when it throws or returns `false`. The example closes immediately to verify
the pairing. In a plugin, the caller owns the dialog lifetime.

```js
const { SimpleESCMenu, SimpleESCOption } = require("menus/esc");

const g_unPlayerIndex = 1;
const g_NoticeMenu = new SimpleESCMenu({ QueueEnabled: false, Title: "Private notice" });
const g_PlayerTokenRecord = { Source: "plugin" };
const g_vecErrors = [];

g_NoticeMenu.AppendMenuItem(new SimpleESCOption(1, "Acknowledge", true));

try {
	if (g_NoticeMenu.SendMenuToPlayer(g_unPlayerIndex, 0, g_PlayerTokenRecord) !== true) {
		throw new Error("SimpleESCMenu.SendMenuToPlayer() could not create the ESC dialog.");
	}

	const bMatchingPlayerMenuPage = g_NoticeMenu.PlayerMenuPages.get(g_unPlayerIndex) === 0;
	const bMatchingPlayerTokenRecord = g_NoticeMenu.PlayerTokenRecords.get(g_unPlayerIndex) === g_PlayerTokenRecord;
	if (!bMatchingPlayerMenuPage || !bMatchingPlayerTokenRecord) {
		throw new Error("SimpleESCMenu.SendMenuToPlayer() did not retain direct player state.");
	}
} catch (OperationError) {
	g_vecErrors.push(OperationError);
} finally {
	try {
		const CloseResult = g_NoticeMenu.CloseMenuForPlayer(g_unPlayerIndex);
		if (CloseResult !== undefined) {
			throw new Error("SimpleESCMenu.CloseMenuForPlayer() returned an undocumented value.");
		}
	} catch (CloseError) {
		g_vecErrors.push(CloseError);
	}

	try {
		const bPlayerMenuPageRetained = g_NoticeMenu.PlayerMenuPages.has(g_unPlayerIndex);
		const bPlayerTokenRecordRetained = g_NoticeMenu.PlayerTokenRecords.has(g_unPlayerIndex);
		if (bPlayerMenuPageRetained || bPlayerTokenRecordRetained) {
			throw new Error("SimpleESCMenu.CloseMenuForPlayer() left direct player state behind.");
		}
	} catch (VerificationError) {
		g_vecErrors.push(VerificationError);
	}
}

if (g_vecErrors.length === 1) {
	throw g_vecErrors[0];
}

if (g_vecErrors.length > 1) {
	throw new AggregateError(g_vecErrors, "ESC dialog operation and cleanup failed.");
}
```

### `PagedESCMenu.SendMenuToPlayer`

`SendMenuToPlayer(PlayerReference, unPageIndex = 0, TokenRecord = {})` sends
one paged dialog directly and returns the boolean from
`messages.CreateDialog()`. `unPageIndex` is a nonnegative, zero-based
integer. Rendering clamps an index beyond the end to the final page and
stores that page for the player. Choices are numbered within the page.
The menu retains the supplied `TokenRecord` by reference. Finish the direct
send lifecycle with `CloseMenuForPlayer()`.

```js
const { PagedESCMenu, PagedESCOption } = require("menus/esc");

const g_unPlayerIndex = 1;
const g_unRequestedPageIndex = 99;
const g_unExpectedPageIndex = 1;
const g_PlayerTokenRecord = { Mode: "current" };
const g_DestinationMenu = new PagedESCMenu({ QueueEnabled: false, Description: "Mode: {Mode}", ItemsPerPage: 1, Title: "Destinations" });
const g_vecErrors = [];

g_DestinationMenu.AppendMenuItem(new PagedESCOption("Alpha"));
const g_BravoOption = g_DestinationMenu.AppendMenuItem(new PagedESCOption("Bravo"));

try {
	if (g_DestinationMenu.SendMenuToPlayer(g_unPlayerIndex, g_unRequestedPageIndex, g_PlayerTokenRecord) !== true) {
		throw new Error("PagedESCMenu.SendMenuToPlayer() could not create the ESC dialog.");
	}

	const bMatchingPlayerMenuPage = g_DestinationMenu.GetPlayerMenuPage(g_unPlayerIndex) === g_unExpectedPageIndex;
	const bMatchingPlayerTokenRecord = g_DestinationMenu.GetPlayerTokenRecord(g_unPlayerIndex) === g_PlayerTokenRecord;
	if (!bMatchingPlayerMenuPage || !bMatchingPlayerTokenRecord || (g_BravoOption.ChoiceIndex !== 1)) {
		throw new Error("PagedESCMenu.SendMenuToPlayer() did not retain the expected page, choice, or player tokens.");
	}
} catch (OperationError) {
	g_vecErrors.push(OperationError);
} finally {
	try {
		const CloseResult = g_DestinationMenu.CloseMenuForPlayer(g_unPlayerIndex);
		if (CloseResult !== undefined) {
			throw new Error("PagedESCMenu.CloseMenuForPlayer() returned an undocumented value.");
		}
	} catch (CloseError) {
		g_vecErrors.push(CloseError);
	}

	try {
		const bPlayerMenuPageRetained = g_DestinationMenu.PlayerMenuPages.has(g_unPlayerIndex);
		const bPlayerTokenRecordRetained = g_DestinationMenu.PlayerTokenRecords.has(g_unPlayerIndex);
		if (bPlayerMenuPageRetained || bPlayerTokenRecordRetained) {
			throw new Error("PagedESCMenu.CloseMenuForPlayer() left direct player state behind.");
		}
	} catch (VerificationError) {
		g_vecErrors.push(VerificationError);
	}
}

if (g_vecErrors.length === 1) {
	throw g_vecErrors[0];
}

if (g_vecErrors.length > 1) {
	throw new AggregateError(g_vecErrors, "ESC dialog operation and cleanup failed.");
}
```

## Selection

The shared queue registers `menuselect` when it first sends a menu. Selecting
an ordinary selectable item calls
`SelectCallback(unPlayerIndex, OptionValue, SelectedItem, Menu)` if set.
The queue then applies `ShouldCloseMenuAfterSelection()`, which uses
`CloseOnSelection` for ordinary choices. Back and Next navigation use the
paged menu's navigation rules.

```js
const { BUTTON_NEXT, PagedESCMenu, PagedESCOption } = require("menus/esc");

const g_unTargetPlayerIndex = 1;
const g_unFirstPageIndex = 0;
const g_unSecondPageIndex = 1;
const g_unFirstChoiceIndex = 1;
const g_strSecondOptionValue = "second";
let g_strSelectedOption = null;

const g_NavigationMenu = new PagedESCMenu({
	ItemsPerPage: 1,
	SelectCallback(unPlayerIndex, OptionValue) {
		if (unPlayerIndex !== g_unTargetPlayerIndex) {
			throw new Error("PagedESCMenu.SelectMenuOption() received an unexpected player index.");
		}

		if (typeof OptionValue !== "string") {
			throw new Error("PagedESCMenu.SelectMenuOption() received an unexpected option value.");
		}

		g_strSelectedOption = OptionValue;
	},
	Title: "Navigation",
});
g_NavigationMenu.AppendMenuItem(new PagedESCOption("Page one", "first"));
g_NavigationMenu.AppendMenuItem(new PagedESCOption("Page two", g_strSecondOptionValue));

function CloseExampleMenu() {
	const vecErrors = [];
	try {
		const bMenuRemoved = g_NavigationMenu.CloseMenu(g_unTargetPlayerIndex);
		if (typeof bMenuRemoved !== "boolean") {
			throw new Error("CloseMenu() returned an undocumented value.");
		}
	} catch (QueueCloseError) {
		vecErrors.push(QueueCloseError);
	}

	try {
		if (g_NavigationMenu.PlayerMenuPages.has(g_unTargetPlayerIndex) || g_NavigationMenu.PlayerTokenRecords.has(g_unTargetPlayerIndex)) {
			const CloseResult = g_NavigationMenu.CloseMenuForPlayer(g_unTargetPlayerIndex);
			if (CloseResult !== undefined) {
				throw new Error("CloseMenuForPlayer() returned an undocumented value.");
			}
		}
	} catch (DirectCloseError) {
		vecErrors.push(DirectCloseError);
	}

	try {
		if (g_NavigationMenu.IsActiveMenu(g_unTargetPlayerIndex) || g_NavigationMenu.PlayerMenuPages.has(g_unTargetPlayerIndex) || g_NavigationMenu.PlayerTokenRecords.has(g_unTargetPlayerIndex)) {
			throw new Error("ESC menu cleanup left player state behind.");
		}
	} catch (VerificationError) {
		vecErrors.push(VerificationError);
	}

	if (vecErrors.length === 1) {
		throw vecErrors[0];
	}

	if (vecErrors.length > 1) {
		throw new AggregateError(vecErrors, "ESC menu cleanup failed.");
	}

	return true;
}

exports.Unload = CloseExampleMenu;

const g_vecErrors = [];
try {
	if (g_NavigationMenu.SendMenu(g_unTargetPlayerIndex, g_unFirstPageIndex) !== true) {
		throw new Error("PagedESCMenu could not activate the navigation example.");
	}

	if ((g_NavigationMenu.SelectMenuOption(g_unTargetPlayerIndex, BUTTON_NEXT, g_unFirstPageIndex) !== true) || (g_NavigationMenu.GetPlayerMenuPage(g_unTargetPlayerIndex) !== g_unSecondPageIndex)) {
		throw new Error("PagedESCMenu.SelectMenuOption() did not advance to the second page.");
	}

	if ((g_NavigationMenu.SelectMenuOption(g_unTargetPlayerIndex, g_unFirstChoiceIndex, g_unSecondPageIndex) !== true) || (g_strSelectedOption !== g_strSecondOptionValue)) {
		throw new Error("PagedESCMenu.SelectMenuOption() did not dispatch the page-local value.");
	}
} catch (OperationError) {
	g_vecErrors.push(OperationError);
} finally {
	try {
		CloseExampleMenu();
	} catch (CleanupError) {
		g_vecErrors.push(CleanupError);
	}
}

if (g_vecErrors.length === 1) {
	throw g_vecErrors[0];
}

if (g_vecErrors.length > 1) {
	throw new AggregateError(g_vecErrors, "ESC dialog operation and cleanup failed.");
}
```

Use the registered `menuselect` handler for player input and automatic
queue cleanup. A direct `SelectMenuOption()` call runs the menu's selection
logic. The caller handles any subsequent close policy.

## `SendESCMenu`

`SendESCMenu(TargetReferences, strMenuTitle, strMenuMessage, unDisplayTime = 10)`
sends a one-shot informational dialog. Pass a player index, an object with
`Index`, or a nonempty array of those references. The title and message go
to the native dialog fields. `unDisplayTime` is a nonnegative integer in
seconds. The helper uses a temporary `SimpleESCMenu` with queueing disabled.
It returns `true` when every native send reports success and `false` when a
send returns `false`. A thrown send error propagates to the caller.

```js
const { CommandReturn } = require("commands");
const { RegisterCommand, UnregisterCommand } = require("commands/client");
const { SendESCMenu } = require("menus/esc");

const g_strHelpCommandName = "sjs_help";
let g_bHelpCommandRegistered = false;

function ShowHelpCallback(CommandPayload) {
	if (SendESCMenu(CommandPayload.Index, "Session help", "Use the configured ready command when prepared.", 12) !== true) {
		throw new Error("SendESCMenu() could not create the help dialog.");
	}

	return CommandReturn.Handled;
}

function ReleaseHelpCommand() {
	if (!g_bHelpCommandRegistered) {
		return true;
	}

	if (UnregisterCommand(g_strHelpCommandName, ShowHelpCallback) !== true) {
		throw new Error("UnregisterCommand() could not unregister sjs_help.");
	}

	g_bHelpCommandRegistered = false;

	return true;
}

exports.Unload = ReleaseHelpCommand;

const g_bHelpCommandRegistrationSucceeded = RegisterCommand(g_strHelpCommandName, ShowHelpCallback);
if (g_bHelpCommandRegistrationSucceeded !== true) {
	throw new Error("RegisterCommand() could not register the help callback.");
}

g_bHelpCommandRegistered = true;
```

The result reports the server-side send status. The native client handles
timeout, replacement, and dismissal of a displayed dialog. Retain an explicit
menu object when the plugin needs to close the dialog programmatically.

## Errors

- `TypeError` covers invalid option and token records, a non-array `Items`
  value, and non-boolean flags such as `Enumerated` and `Highlighted`.
- `RangeError` covers invalid choices, page sizes, page indices, timeouts,
  player indices, and empty target arrays. The native binding also checks
  that the recipient is connected and that the SDK supports the transport.
- A transport `false` propagates through `SendMenu()`, `SendMenuToPlayer()`,
  and `SendESCMenu()`. With the native binding, `true` confirms that the
  server dispatched the dialog through the SDK.
- Native exceptions propagate to the caller. Exceptions from custom renderers
  and callbacks propagate through the operation that invokes them.

```js
const { ListESCOption, PagedESCMenu, SendESCMenu, SimpleESCMenu, SimpleESCOption } = require("menus/esc");

const g_vecInvalidCallRecords = [
	{ Call: () => new ListESCOption("Status", { Enumerated: "no" }), ErrorType: TypeError },
	{ Call: () => new SimpleESCMenu({ Items: "not-an-array" }), ErrorType: TypeError },
	{ Call: () => new PagedESCMenu({ ItemsPerPage: 0 }), ErrorType: RangeError },
	{ Call: () => new PagedESCMenu({ ItemsPerPage: 6 }), ErrorType: RangeError },
	{ Call: () => new SimpleESCOption(0, "Reserved"), ErrorType: RangeError },
	{ Call: () => new SimpleESCOption(8, "Outside range"), ErrorType: RangeError },
	{ Call: () => SendESCMenu([], "Title", "Message"), ErrorType: RangeError },
];
for (const { Call, ErrorType } of g_vecInvalidCallRecords) {
	try {
		Call();
	} catch (ThrownValue) {
		if (!(ThrownValue instanceof ErrorType)) {
			throw ThrownValue;
		}

		continue;
	}

	throw new Error(`The menus/esc operation did not throw ${ErrorType.name}.`);
}
```

## Lifecycle

- With the default `QueueEnabled: true`, `SendMenu()` uses the player queue.
  Call `CloseMenu(TargetReferences)` during unload to remove queued entries
  and release their player state.
- With `QueueEnabled: false`, `SendMenu()` uses the same direct transport as
  `SendMenuToPlayer()`. Call `CloseMenuForPlayer(PlayerReference)` for each
  target of a direct send attempt.
- Each module instance tracks dialog levels per player. Levels advance from
  `1` to `1024`, then wrap to `1`. The SDK uses the level for native display
  ordering.
- Use `SendESCMenu()` for an informational dialog with a client-managed
  lifetime.

## Related modules

- [`menus`](menus-objects.md) provides menu items, callbacks, pages, and player token records.
- [`menus/queue`](menus-queue.md) owns queued `menuselect` dispatch.
- [`messages/dialog`](messages-dialog.md) exposes the lower-level Source dialog transport.
