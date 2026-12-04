"use strict";

const { BLOCK, CONTINUE, Command } = require("commands");
const { RegisterCommand, UnregisterCommand } = require("commands/say");
const { LogError } = require("core/logger");
const { EmitSound, IsSoundPrecached, PrecacheSound, SOUND_FROM_LOCAL_PLAYER } = require("engines/sound");
const { RegisterClientDisconnectListener, RegisterLevelShutdownListener } = require("listeners");
const { HintText } = require("messages");
const { Player } = require("players");
const { RenderSpinner, RenderProgressBar, RenderCarousel, StartMenuAnimation } = require("ui");

const g_strMenuSample = "ui/menu_focus.wav";
const g_vecChatTriggers = Object.freeze(["!rollhealth", "/rollhealth"]);
const g_unFrameCount = 24;
const g_unMaximumSignedInteger = 2147483647;

const g_vecPercentages = [];
for (let unIndex = 0; unIndex < 31; unIndex++) {
	g_vecPercentages.push((unIndex * 10) - 100);
}

const g_vecSubscriptions = [];
const g_setRegisteredTriggers = new Set();
const g_mapAnimations = new Map();

function FormatPercent(nPercent) {
	return `${(nPercent > 0) ? "+" : ""}${nPercent}%`;
}

const g_vecLabels = g_vecPercentages.map(FormatPercent);

function FindLivePlayer(unClientIndex, nUserID = null) {
	try {
		const CurrentPlayer = Player(unClientIndex);
		if (CurrentPlayer.Connected && !CurrentPlayer.FakeClient && !CurrentPlayer.Dead
			&& ((nUserID === null) || (CurrentPlayer.UserID === nUserID))) {
			return CurrentPlayer;
		}
	} catch {
		// A delayed frame may run after the client slot ceases to resolve.
	}

	return null;
}

function ShowHint(unClientIndex, strMessage) {
	new HintText(strMessage).SendUserMessage(unClientIndex);
}

function PlayStepSound(unClientIndex) {
	if (IsSoundPrecached(g_strMenuSample) || PrecacheSound(g_strMenuSample, false, true)) {
		EmitSound({ Sample: g_strMenuSample, Entity: SOUND_FROM_LOCAL_PLAYER, Recipients: [unClientIndex], Reliable: true });
	}
}

function ApplyResult(CurrentPlayer, nPercent) {
	const nCurrentHealth = CurrentPlayer.Health;
	if (!Number.isSafeInteger(nCurrentHealth) || (nCurrentHealth <= 0)) {
		return false;
	}

	if (nPercent === -100) {
		return CurrentPlayer.Slay();
	}

	const flHealthScale = 1 + (nPercent / 100);
	const unNewHealth = Math.max(1, Math.min(g_unMaximumSignedInteger, Math.round(nCurrentHealth * flHealthScale)));

	return (unNewHealth === nCurrentHealth) || CurrentPlayer.SetEntityPropertyInteger("m_iHealth", unNewHealth);
}

function CancelRoll(unClientIndex) {
	g_mapAnimations.get(unClientIndex)?.Cancel();
}

function CancelAllRolls() {
	for (const Animation of g_mapAnimations.values()) {
		Animation.Cancel();
	}
}

function OpenRoulette(unClientIndex) {
	if (g_mapAnimations.has(unClientIndex)) {
		return;
	}

	const CurrentPlayer = FindLivePlayer(unClientIndex);
	if (CurrentPlayer === null) {
		ShowHint(unClientIndex, "You must be alive to roll for health.");
		return;
	}

	const nUserID = CurrentPlayer.UserID;
	const unOutcomeIndex = Math.floor(Math.random() * g_vecPercentages.length);
	const unFirstOutcomeIndex = (unOutcomeIndex + g_vecPercentages.length - (g_unFrameCount - 1)) % g_vecPercentages.length;
	let bSoundAvailable = true;

	const Animation = StartMenuAnimation(unClientIndex, {
		Title: "Health Roulette",
		FrameCount: g_unFrameCount,
		CanContinue: () => FindLivePlayer(unClientIndex, nUserID) !== null,
		RenderFrame(unFrameIndex, unFrameCount) {
			const unLastFrameIndex = unFrameCount - 1;
			const unCurrentOutcomeIndex = (unFirstOutcomeIndex + unFrameIndex) % g_vecPercentages.length;
			const strStatus = (unFrameIndex === unLastFrameIndex) ? "RESULT" : `Rolling ${RenderSpinner(unFrameIndex)}`;

			return [strStatus, ...RenderCarousel(g_vecLabels, unCurrentOutcomeIndex), RenderProgressBar(unFrameIndex / unLastFrameIndex, 12)];
		},
		GetDelay(unFrameIndex, unFrameCount) {
			const dblProgress = (unFrameIndex + 1) / (unFrameCount - 1);

			return 0.055 + (0.385 * (dblProgress ** 3));
		},
		BeforeFrame() {
			if (bSoundAvailable) {
				try {
					PlayStepSound(unClientIndex);
				} catch {
					// Unavailable stock audio must not interrupt the animation or change the result.
					bSoundAvailable = false;
				}
			}
		},
		OnComplete() {
			const ResultPlayer = FindLivePlayer(unClientIndex, nUserID);
			if ((ResultPlayer !== null) && !ApplyResult(ResultPlayer, g_vecPercentages[unOutcomeIndex])) {
				ShowHint(unClientIndex, "The health change could not be applied on this server.");
			}
		},
		OnClose() {
			g_mapAnimations.delete(unClientIndex);
		},
	});
	if (Animation === null) {
		ShowHint(unClientIndex, "Close the current menu before rolling for health.");
		return;
	}

	g_mapAnimations.set(unClientIndex, Animation);
}

function HandleRollCommand(Payload) {
	const Invocation = new Command(Payload);
	try {
		OpenRoulette(Invocation.Index);
	} catch (Failure) {
		LogError(`Health roulette could not open for client ${Invocation.Index}: ${Failure}`);
	}

	return Invocation.Name.startsWith("/") ? BLOCK : CONTINUE;
}

function Load() {
	for (const strTrigger of g_vecChatTriggers) {
		if (!RegisterCommand(strTrigger, HandleRollCommand)) {
			throw new Error(`Could not register ${strTrigger}.`);
		}

		g_setRegisteredTriggers.add(strTrigger);
	}

	for (const [Register, Callback] of [
		[RegisterClientDisconnectListener, CancelRoll],
		[RegisterLevelShutdownListener, CancelAllRolls],
	]) {
		const Subscription = Register(Callback);
		if (!Subscription) {
			throw new Error("Could not register a roulette cleanup listener.");
		}

		g_vecSubscriptions.push(Subscription);
	}
}

function Unload() {
	for (const strTrigger of g_setRegisteredTriggers) {
		UnregisterCommand(strTrigger, HandleRollCommand);
	}

	g_setRegisteredTriggers.clear();

	for (const Subscription of g_vecSubscriptions.splice(0)) {
		Subscription.DisposeListener();
	}

	CancelAllRolls();
}

module.exports = { Load, Unload };
