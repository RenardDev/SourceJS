"use strict";

const { Delay } = require("listeners/tick");
const { MenuText } = require("menus");
const { GetPlayerMenuQueue } = require("menus/queue");
const { PagedRadioMenu, PagedRadioOption, SimpleRadioMenu } = require("menus/radio");

const g_vecSpinnerFrames = Object.freeze(["|", "/", "-", "\\"]);
const g_unMaximumAnimationFrames = 120;
const g_unDisplaySeconds = 5;

function RequireOptions(Options) {
	if ((Options === null) || (typeof Options !== "object") || Array.isArray(Options)) {
		throw new TypeError("UI options must be an object.");
	}

	return Options;
}

function RequireInteger(nValue, nMinimum, nMaximum, strName) {
	if (!Number.isSafeInteger(nValue) || (nValue < nMinimum) || (nValue > nMaximum)) {
		throw new RangeError(`${strName} must be an integer between ${nMinimum} and ${nMaximum}.`);
	}

	return nValue;
}

function CreatePageMenu(Options) {
	const { Items, ...MenuOptions } = RequireOptions(Options);
	if (!Array.isArray(Items)) {
		throw new TypeError("CreatePageMenu Items must be an array.");
	}

	const vecOptions = Array.from(Items, (Item) => {
		RequireOptions(Item);
		if (!Object.hasOwn(Item, "Text")) {
			throw new TypeError("CreatePageMenu items require Text.");
		}

		return new PagedRadioOption(Item.Text, Item.Value, { Selectable: Item.Selectable, Highlighted: Item.Highlighted });
	});

	const Menu = new PagedRadioMenu({ Fill: false, ...MenuOptions, Items: vecOptions });
	Menu.UseTextDialogFallback = false;

	return Menu;
}

function CreatePanel(Options) {
	const { Lines, ...MenuOptions } = RequireOptions(Options);
	if (!Array.isArray(Lines)) {
		throw new TypeError("CreatePanel Lines must be an array.");
	}

	const Menu = new SimpleRadioMenu({ ...MenuOptions, Items: Array.from(Lines, (strLine) => new MenuText(strLine)) });
	Menu.UseTextDialogFallback = false;

	return Menu;
}

function RenderSpinner(unFrameIndex) {
	RequireInteger(unFrameIndex, 0, Number.MAX_SAFE_INTEGER, "Spinner FrameIndex");

	return g_vecSpinnerFrames[unFrameIndex % g_vecSpinnerFrames.length];
}

function RenderProgressBar(dblFraction, unWidth = 20) {
	const unMaximumWidth = 40;
	const unPercentPerUnit = 100;

	RequireInteger(unWidth, 1, unMaximumWidth, "Progress bar Width");

	if (!Number.isFinite(dblFraction) || (dblFraction < 0) || (dblFraction > 1)) {
		throw new RangeError("Progress bar fraction must be between 0 and 1.");
	}

	const unFilledWidth = Math.floor(dblFraction * unWidth);
	const unPercent = Math.floor(dblFraction * unPercentPerUnit);

	return `[${"#".repeat(unFilledWidth)}${"-".repeat(unWidth - unFilledWidth)}] ${unPercent}%`;
}

function RenderCarousel(vecLabels, unSelectedIndex, unRadius = 2) {
	const unMaximumRadius = 4;

	if (!Array.isArray(vecLabels) || (vecLabels.length === 0)) {
		throw new TypeError("Carousel labels must be a nonempty array.");
	}

	const unLabelCount = vecLabels.length;
	RequireInteger(unSelectedIndex, 0, unLabelCount - 1, "Carousel SelectedIndex");
	RequireInteger(unRadius, 0, unMaximumRadius, "Carousel Radius");

	const vecLines = [];
	for (let nLabelOffset = -unRadius; nLabelOffset <= unRadius; ++nLabelOffset) {
		const unLabelIndex = (((unSelectedIndex + nLabelOffset) % unLabelCount) + unLabelCount) % unLabelCount;
		const strLabel = vecLabels[unLabelIndex];
		if (typeof strLabel !== "string") {
			throw new TypeError("Carousel labels must be strings.");
		}

		const strPrefix = (nLabelOffset === 0) ? "> " : "  ";
		vecLines.push(`${strPrefix}${strLabel}`);
	}

	return vecLines;
}

function StartMenuAnimation(unPlayerIndex, Options) {
	const unMaximumFrameLineCount = 8;
	const flMinimumDelaySeconds = 0.025;
	const flMaximumDelaySeconds = 2;

	RequireInteger(unPlayerIndex, 1, Number.MAX_SAFE_INTEGER, "Animation PlayerIndex");

	const {
		Title,
		FrameCount: unFrameCount,
		RenderFrame,
		GetDelay,
		BeforeFrame,
		CanContinue,
		OnComplete,
		OnClose,
	} = RequireOptions(Options);
	RequireInteger(unFrameCount, 1, g_unMaximumAnimationFrames, "Animation FrameCount");
	if ((typeof RenderFrame !== "function") || (typeof GetDelay !== "function")) {
		throw new TypeError("Animation requires RenderFrame and GetDelay callbacks.");
	}

	for (const Callback of [BeforeFrame, CanContinue, OnComplete, OnClose]) {
		if ((Callback !== undefined) && (typeof Callback !== "function")) {
			throw new TypeError("Optional animation callbacks must be functions.");
		}
	}

	const Queue = GetPlayerMenuQueue(unPlayerIndex);
	if (Queue.ActiveMenu !== null) {
		return null;
	}

	let bClosed = false;
	let DelayTimer = null;
	let Menu = null;

	function Finish() {
		if (bClosed) {
			return false;
		}

		bClosed = true;
		const PendingDelay = DelayTimer;
		DelayTimer = null;

		const vecFailures = [];
		try {
			PendingDelay?.DisposeDelay();
		} catch (Failure) {
			vecFailures.push(Failure);
		}

		try {
			OnClose?.();
		} catch (Failure) {
			vecFailures.push(Failure);
		}

		if (vecFailures.length === 1) {
			throw vecFailures[0];
		}

		if (vecFailures.length > 1) {
			throw new AggregateError(vecFailures, "Animation timer disposal and close callback failed.");
		}

		return true;
	}

	function Cancel() {
		if (bClosed) {
			return false;
		}

		try {
			Menu?.CloseMenu(unPlayerIndex);
		} catch (CloseFailure) {
			try {
				Finish();
			} catch (CleanupFailure) {
				throw new AggregateError([CloseFailure, CleanupFailure], "Animation menu close and cleanup failed.");
			}

			throw CloseFailure;
		}

		Finish();

		return true;
	}

	function DrawFrame(unFrameIndex) {
		DelayTimer = null;
		if (bClosed) {
			return;
		}

		try {
			if ((CanContinue && !CanContinue()) || bClosed) {
				Cancel();
				return;
			}

			const vecLines = RenderFrame(unFrameIndex, unFrameCount);
			if (bClosed) {
				return;
			}

			if (!Array.isArray(vecLines) || (vecLines.length > unMaximumFrameLineCount) || !Array.from(vecLines).every((strLine) => (typeof strLine === "string") && !/[\r\n\0]/.test(strLine))) {
				throw new TypeError("Animation frames must return up to eight single-line strings.");
			}

			const bInitialFrame = Menu === null;
			if (bInitialFrame) {
				Menu = CreatePanel({ Title, Lines: vecLines, Timeout: g_unDisplaySeconds, CloseCallback: Finish });
			} else if (Queue.ActiveMenu !== Menu) {
				Cancel();
				return;
			} else {
				BeforeFrame?.(unFrameIndex, unFrameCount);
				if (bClosed || (Queue.ActiveMenu !== Menu)) {
					Cancel();
					return;
				}

				Menu.Items = vecLines.map((strLine) => new MenuText(strLine));
			}

			const bFrameSent = bInitialFrame ? Queue.SendMenu(Menu) : Menu.RefreshMenu(unPlayerIndex);
			if (!bFrameSent) {
				Cancel();
				return;
			}

			if (unFrameIndex === (unFrameCount - 1)) {
				OnComplete?.(unFrameIndex);
				if (!bClosed) {
					DelayTimer = new Delay(g_unDisplaySeconds, Cancel, [], true);
				}

				return;
			}

			const flDelaySeconds = GetDelay(unFrameIndex, unFrameCount);
			if (!Number.isFinite(flDelaySeconds) || (flDelaySeconds < flMinimumDelaySeconds) || (flDelaySeconds > flMaximumDelaySeconds)) {
				throw new RangeError("Animation delays must be between 0.025 and 2 seconds.");
			}

			if (!bClosed) {
				DelayTimer = new Delay(flDelaySeconds, DrawFrame, [unFrameIndex + 1], true);
			}
		} catch (Failure) {
			try {
				Cancel();
			} catch (CleanupFailure) {
				throw new AggregateError([Failure, CleanupFailure], "Animation frame and cleanup failed.");
			}

			throw Failure;
		}
	}

	DrawFrame(0);

	return bClosed ? null : Object.freeze({ Cancel });
}

module.exports = { CreatePageMenu, CreatePanel, RenderSpinner, RenderProgressBar, RenderCarousel, StartMenuAnimation };
