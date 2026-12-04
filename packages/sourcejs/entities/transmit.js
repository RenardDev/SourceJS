"use strict";

const { GetModule } = require("internal/runtime");

const g_strTransmitHookEvent = "EntityTransmitHook";
const g_unTransmitArgumentCount = 4;

const g_NativeTransmit = GetModule("entities/transmit");
const g_ListenersRuntime = GetModule("listeners");

function DecodeTransmitPayload(strPayload) {
	if (typeof strPayload !== "string") {
		return null;
	}

	let Payload = null;
	try {
		Payload = JSON.parse(strPayload);
	} catch {
		return null;
	}

	if ((Payload === null) || (typeof Payload !== "object") || Array.isArray(Payload)
		|| !Array.isArray(Payload.Arguments) || (Payload.Arguments.length !== g_unTransmitArgumentCount)
		|| !Payload.Arguments.every(Number.isInteger)) {
		return null;
	}

	const [nPlayerIndex, nEncodedPlayerHandle, nEntityIndex, nEncodedEntityHandle] = Payload.Arguments;
	if ((nPlayerIndex <= 0) || (nEntityIndex <= 0)) {
		return null;
	}

	return [
		Object.freeze({ Index: nPlayerIndex, Handle: nEncodedPlayerHandle >>> 0, Networked: true }),
		Object.freeze({ Index: nEntityIndex, Handle: nEncodedEntityHandle >>> 0, Networked: true }),
	];
}

function AddTransmitHook(Callback) {
	if (typeof Callback !== "function") {
		throw new TypeError("AddTransmitHook(Callback) expects a function.");
	}

	const RuntimeCallback = (strEventName, strPayload) => {
		if (strEventName !== g_strTransmitHookEvent) {
			return true;
		}

		const vecEntities = DecodeTransmitPayload(strPayload);
		if (vecEntities === null) {
			return true;
		}

		return Callback(...vecEntities) !== false;
	};

	if (!g_ListenersRuntime.AddListener(g_strTransmitHookEvent, RuntimeCallback)) {
		throw new Error("Could not register the transmit hook.");
	}

	let bRemoved = false;

	return {
		Remove() {
			if (bRemoved) {
				return false;
			}

			bRemoved = g_ListenersRuntime.RemoveListener(g_strTransmitHookEvent, RuntimeCallback);

			return bRemoved;
		},
	};
}

module.exports = { ...g_NativeTransmit, AddTransmitHook };
