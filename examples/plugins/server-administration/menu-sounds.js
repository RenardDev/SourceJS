"use strict";

const { CreateConVar } = require("cvars");
const { EmitSound, IsSoundPrecached, PrecacheSound, SOUND_FROM_LOCAL_PLAYER } = require("engines/sound");
const { GetModule } = require("internal/runtime");
const { TryFunEffect } = require("./fun-effects");

const { GetPlayer } = GetModule("players");

const g_strMenuSample = "ui/menu_focus.wav";

let g_MenuSoundsConVar = null;
let g_bMenuSoundPrepared = false;

function EnsureMenuSoundPrepared() {
	if (!g_bMenuSoundPrepared) {
		// The client can have stock UI audio that its dedicated server does not ship.
		g_bMenuSoundPrepared = IsSoundPrecached(g_strMenuSample) || PrecacheSound(g_strMenuSample, false, true);
	}

	return g_bMenuSoundPrepared;
}

function PrepareMenuSounds() {
	TryFunEffect("menu sound precache", EnsureMenuSoundPrepared);
}

function ResetMenuSounds() {
	g_bMenuSoundPrepared = false;
}

function RegisterMenuSounds() {
	g_MenuSoundsConVar = CreateConVar("sjs_menu_sounds", "1", "Play feedback sounds in bundled administration menus.", 0, 0, 1);
}

function TryPlayMenuSound(unClientIndex) {
	if (Number(g_MenuSoundsConVar.Value) === 0) {
		return true;
	}

	const Player = GetPlayer(unClientIndex);
	if (!Player?.Connected || Player.FakeClient) {
		return true;
	}

	if (!EnsureMenuSoundPrepared()) {
		return false;
	}

	return EmitSound({
		Sample: g_strMenuSample,
		Entity: SOUND_FROM_LOCAL_PLAYER,
		Recipients: [unClientIndex],
		Reliable: true,
	});
}

function PlayMenuSound(unClientIndex) {
	TryFunEffect("menu sound", () => TryPlayMenuSound(unClientIndex));
}

module.exports = { PrepareMenuSounds, ResetMenuSounds, RegisterMenuSounds, PlayMenuSound };
