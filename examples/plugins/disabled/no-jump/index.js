"use strict";

const { RegisterPlayerRunCommandListener } = require("listeners");
const { IN_JUMP } = require("players/constants");

let g_Subscription = null;

function RemoveJump(...[, , CommandEdit]) {
	CommandEdit.ClearButtons(IN_JUMP);
}

function Load() {
	if (!Number.isInteger(IN_JUMP) || (IN_JUMP === 0)) {
		throw new Error("The current SDK does not expose IN_JUMP.");
	}

	g_Subscription = RegisterPlayerRunCommandListener(RemoveJump);
	if (!g_Subscription) {
		throw new Error("Could not register the no-jump player command listener.");
	}
}

function Unload() {
	g_Subscription?.DisposeListener();
	g_Subscription = null;
}

module.exports = { Load, Unload };
