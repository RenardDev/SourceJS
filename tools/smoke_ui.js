"use strict";

const g_Assert = require("node:assert/strict");
const g_FileSystem = require("node:fs");
const g_Path = require("node:path");
const g_VM = require("node:vm");

const g_vecDelays = [];
const g_vecTrace = [];
const g_mapQueues = new Map();
const g_mapCommands = new Map();
const g_setSubscriptions = new Set();
let g_unUserID = 52;
let g_unHealth = 100;
let g_unSlays = 0;
let g_flRandomValue = 0.999;

function LoadJS(strPath, Modules, Globals = {}) {
	const Module = { exports: {} };
	const strSource = g_Path.join(__dirname, "..", strPath);
	g_VM.runInNewContext(g_FileSystem.readFileSync(strSource, "utf8"), {
		...Globals,
		module: Module,
		require(strName) {
			g_Assert.ok(Object.hasOwn(Modules, strName), `Unexpected dependency: ${strName}`);

			return Modules[strName];
		},
	}, { filename: strSource });

	return Module.exports;
}

class Delay {
	constructor(flSeconds, Callback, vecArguments, bCancelOnLevelEnd) {
		g_Assert.equal(bCancelOnLevelEnd, true);
		this.m_flDelaySeconds = flSeconds;
		this.m_Callback = Callback;
		this.m_vecArguments = vecArguments;
		this.m_bRunning = true;
		g_vecDelays.push(this);
	}

	DisposeDelay() {
		this.m_bRunning = false;
	}
}

function PumpDelay() {
	const Delay = g_vecDelays.shift();
	g_Assert.ok(Delay);
	if (Delay.m_bRunning) {
		Delay.m_bRunning = false;
		Delay.m_Callback(...Delay.m_vecArguments);
	}

	return Delay.m_flDelaySeconds;
}

function GetPlayerMenuQueue(unPlayerIndex) {
	if (!g_mapQueues.has(unPlayerIndex)) {
		const Queue = {
			ActiveMenu: null,
			SendMenu(Menu) {
				this.ActiveMenu = Menu;

				return Menu.RefreshMenu(unPlayerIndex);
			},
		};
		g_mapQueues.set(unPlayerIndex, Queue);
	}

	return g_mapQueues.get(unPlayerIndex);
}

class MenuText {
	constructor(Text) {
		this.Text = Text;
	}
}

class SimpleRadioMenu {
	constructor(Options) {
		this.Items = Options.Items;
		this.CloseCallback = Options.CloseCallback;
	}

	RefreshMenu(unPlayerIndex) {
		g_vecTrace.push({ Kind: "Frame", Index: unPlayerIndex, Lines: Array.from(this.Items, (Line) => Line.Text) });

		return true;
	}

	CloseMenu(unPlayerIndex) {
		const Queue = GetPlayerMenuQueue(unPlayerIndex);
		if (Queue.ActiveMenu === this) {
			Queue.ActiveMenu = null;
		}

		this.CloseCallback?.();
	}
}

class PagedRadioOption {
	constructor(Text, Value, Options) {
		this.Text = Text;
		this.Value = Value;
		this.Options = Options;
	}
}

const g_UI = LoadJS("packages/sourcejs/ui.js", {
	"listeners/tick": { Delay },
	menus: { MenuText },
	"menus/queue": { GetPlayerMenuQueue },
	"menus/radio": { SimpleRadioMenu, PagedRadioMenu: SimpleRadioMenu, PagedRadioOption },
});

function RegisterListener(Callback) {
	g_setSubscriptions.add(Callback);

	return { DisposeListener: () => g_setSubscriptions.delete(Callback) };
}

const g_HealthRoulette = LoadJS("examples/plugins/disabled/health-roulette/index.js", {
	commands: { BLOCK: 1, CONTINUE: 0, Command: class { constructor(Payload) { Object.assign(this, Payload); } } },
	"commands/say": {
		RegisterCommand: (strTrigger, Callback) => !!g_mapCommands.set(strTrigger, Callback),
		UnregisterCommand: (strTrigger) => g_mapCommands.delete(strTrigger),
	},
	"core/logger": { LogError: (strMessage) => g_Assert.fail(strMessage) },
	"engines/sound": {
		EmitSound(Options) {
			g_Assert.equal(Options.Sample, "ui/menu_focus.wav");
			g_Assert.deepStrictEqual(Array.from(Options.Recipients), [1]);
			g_vecTrace.push({ Kind: "Sound" });

			return true;
		},
		IsSoundPrecached: () => true,
		SOUND_FROM_LOCAL_PLAYER: -1,
	},
	listeners: { RegisterClientDisconnectListener: RegisterListener, RegisterLevelShutdownListener: RegisterListener },
	messages: { HintText: class { SendUserMessage() { return true; } } },
	players: {
		Player: () => ({
			Connected: true,
			Dead: false,
			FakeClient: false,
			UserID: g_unUserID,
			Health: g_unHealth,
			Slay() {
				++g_unSlays;

				return true;
			},
			SetEntityPropertyInteger(strName, nValue) {
				g_Assert.equal(strName, "m_iHealth");
				g_unHealth = nValue;

				return true;
			},
		}),
	},
	ui: g_UI,
}, { Math: Object.assign(Object.create(Math), { random: () => g_flRandomValue }) });

function TestWidgets() {
	g_Assert.equal(g_UI.RenderSpinner(0), g_UI.RenderSpinner(4));
	g_Assert.equal(g_UI.RenderProgressBar(0.75, 8), "[######--] 75%");
	g_Assert.deepStrictEqual(Array.from(g_UI.RenderCarousel(["One", "Two", "Three"], 0, 1)), ["  Three", "> One", "  Two"]);
	g_Assert.throws(() => g_UI.RenderProgressBar(NaN), /fraction/);
	g_Assert.throws(() => g_UI.RenderCarousel(["Only"], 1), /SelectedIndex/);
	const Menu = g_UI.CreatePageMenu({ Items: [{ Text: "Next", Value: 2, Selectable: false }] });
	g_Assert.equal(Menu.Items[0].Value, 2);
	g_Assert.equal(Menu.Items[0].Options.Selectable, false);
	g_Assert.equal(Menu.UseTextDialogFallback, false);
	g_Assert.equal(g_UI.CreatePanel({ Lines: ["Only line"] }).Items[0].Text, "Only line");
}

function TestRoulette() {
	g_HealthRoulette.Load();
	const ShowPublic = g_mapCommands.get("!rollhealth");
	const ShowPrivate = g_mapCommands.get("/rollhealth");
	g_Assert.equal(ShowPublic({ Index: 1, Name: "!rollhealth", Message: "\"!rollhealth\"" }), 0);
	g_Assert.equal(g_unHealth, 100);
	g_Assert.equal(g_vecTrace.length, 1);
	g_Assert.equal(g_vecTrace[0].Kind, "Frame");
	const vecDelays = [];
	for (let unFrameIndex = 1; unFrameIndex < 24; ++unFrameIndex) {
		g_Assert.equal(g_unHealth, 100, "Health must not change until the result has been displayed.");
		vecDelays.push(PumpDelay());
		const [Sound, Frame] = g_vecTrace.slice(-2);
		g_Assert.equal(Sound.Kind, "Sound");
		g_Assert.equal(Frame.Kind, "Frame");
	}

	g_Assert.ok(vecDelays[0] < vecDelays.at(-1));
	g_Assert.ok(g_vecTrace.at(-1).Lines.includes("> +200%"));
	g_Assert.equal(g_unHealth, 300);
	g_Assert.equal(PumpDelay(), 5);
	g_Assert.equal(GetPlayerMenuQueue(1).ActiveMenu, null);

	g_flRandomValue = 0;
	g_Assert.equal(ShowPrivate({ Index: 1, Name: "/rollhealth", Message: "\"/rollhealth\"" }), 1);
	GetPlayerMenuQueue(1).ActiveMenu.CloseMenu(1);
	PumpDelay();
	g_Assert.equal(g_unSlays, 0, "Dismissal must cancel the outcome.");

	g_Assert.equal(ShowPrivate({ Index: 1, Name: "/rollhealth", Message: "\"/rollhealth\"" }), 1);
	g_unUserID += 1;
	PumpDelay();
	g_Assert.equal(GetPlayerMenuQueue(1).ActiveMenu, null);
	g_Assert.equal(g_unSlays, 0, "A reused client slot must not receive an old result.");

	g_Assert.equal(ShowPrivate({ Index: 1, Name: "/rollhealth", Message: "\"/rollhealth\"" }), 1);
	for (let unFrameIndex = 1; unFrameIndex < 24; ++unFrameIndex) {
		PumpDelay();
	}

	g_Assert.ok(g_vecTrace.at(-1).Lines.includes("> -100%"));
	g_Assert.equal(g_unSlays, 1);
	g_HealthRoulette.Unload();
	PumpDelay();
	g_Assert.equal(GetPlayerMenuQueue(1).ActiveMenu, null);
	g_Assert.equal(g_mapCommands.size, 0);
	g_Assert.equal(g_setSubscriptions.size, 0);
}

TestWidgets();
TestRoulette();
console.log("UI widgets and roulette contracts passed with game IO doubles.");
