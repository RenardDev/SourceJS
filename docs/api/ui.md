# `require("ui")`

The UI module builds numbered radio menus on top of [`menus/radio`](menus-radio.md). It does not open a second VGUI dialog. Layout is text-based and uses the selected SDK's radio-menu controls and message transport. Keep window text short; render changing values in a small number of lines.

| Export | Contract |
| --- | --- |
| `CreatePageMenu(Options)` | Creates a `PagedRadioMenu` from `Items: [{ Text, Value, Selectable?, Highlighted? }]`. Other options, including `SelectCallback`, belong to the radio menu. |
| `CreatePanel(Options)` | Creates a `SimpleRadioMenu` from `Lines` and regular menu options. Lines are nonselectable; the normal close key remains available. |
| `RenderSpinner(unFrameIndex)` | Returns a cyclic ASCII spinner frame for a nonnegative integer. |
| `RenderProgressBar(dblFraction, unWidth = 20)` | Formats a fraction in `[0, 1]` as a bar and percentage. Width is 1–40 characters, excluding the brackets and percentage. |
| `RenderCarousel(vecLabels, unSelectedIndex, unRadius = 2)` | Returns circular neighboring rows; `> ` marks the selected row. Radius is 0–4, and indices are zero-based. |
| `StartMenuAnimation(unPlayerIndex, Options)` | Opens and refreshes one radio panel using game-thread tick delays. Returns a controller with `Cancel()`, or `null` if the first frame cannot open or another menu is active. |

```js
const { CreatePageMenu, CreatePanel } = require("ui");

function ShowStatusChoices(unPlayerIndex) {
	const Menu = CreatePageMenu({
		Title: "Server status",
		Items: [{ Text: "Rules", Value: "Rules" }, { Text: "Maps", Value: "Maps" }],
	});

	return Menu.SendMenu(unPlayerIndex);
}

function ShowSummary(unPlayerIndex) {
	return CreatePanel({ Title: "Server status", Lines: ["Match in progress"] }).SendMenu(unPlayerIndex);
}

module.exports = { ShowStatusChoices, ShowSummary };
```

## Animated Panels

Pass `Title`, `FrameCount` (1–120), `RenderFrame(unFrameIndex, unFrameCount)`, and `GetDelay(unFrameIndex, unFrameCount)`. Render callbacks return up to eight single-line strings. Delays are 0.025–2 seconds and are sampled on the game thread, so actual timing is limited by server ticks.

`BeforeFrame(unFrameIndex, unFrameCount)` runs immediately before sending each frame after the first; it can play a short sound. `CanContinue()` can reject a stale recipient or stop the animation. `OnComplete(unFrameIndex)` runs once after the final frame is sent; cancellation never calls it. `OnClose()` runs once after dismissal or cancellation. The completed frame remains open for up to five seconds. The owner should cancel active controllers on disconnect, level shutdown, and unload.
`OnClose()` is attempted even if disposing the pending timer fails. When the
frame or menu operation and cleanup both throw, the animation throws an
`AggregateError` with the original operation failure first.

```js
const { RenderSpinner, RenderProgressBar, RenderCarousel, StartMenuAnimation } = require("ui");

function ShowLoading(unPlayerIndex) {
	const vecStages = ["Prepare", "Load", "Done"];

	return StartMenuAnimation(unPlayerIndex, {
		Title: "Loading",
		FrameCount: vecStages.length,
		RenderFrame(unFrameIndex, unFrameCount) {
			return [RenderSpinner(unFrameIndex), ...RenderCarousel(vecStages, unFrameIndex, 1), RenderProgressBar((unFrameCount > 1) ? (unFrameIndex / (unFrameCount - 1)) : 1)];
		},
		GetDelay: () => 0.5,
	});
}

module.exports = { ShowLoading };
```

## Health Roulette Example

The [disabled example](../../examples/plugins/disabled/health-roulette/index.js) draws one equally likely result between −100% and +200% in steps of 10 percentage points. The change is relative to current health when the wheel stops: +100% doubles it; −100% invokes the player's slay method. The sample is `ui/menu_focus.wav` and is emitted before each change if supported by the game.

Run `sjs plugins load disabled/health-roulette` from the server console or RCON; the directory stays under `plugins/disabled`. A living player can enter `!rollhealth` (public) or `/rollhealth` (hidden). Closing the menu before the last frame cancels the roll.
