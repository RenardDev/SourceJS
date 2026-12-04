"use strict";

const { Emit, GetListenerCount, Off, On } = require("plugins/bus");

const g_unMaximumPayloadCodeUnitCount = 65_536;
const g_unMaximumServiceNameLength = 64;
const g_unMaximumReplySlotCount = 64;

let g_unNextReplySlotIndex = 0;

function GetRequestChannel(strServiceName, unVersion) {
	if ((typeof strServiceName !== "string") || (strServiceName.length > g_unMaximumServiceNameLength)
		|| !/^[A-Z][A-Za-z0-9]*(?:\.[A-Z][A-Za-z0-9]*)*$/.test(strServiceName)) {
		throw new TypeError("Service name must be at most 64 characters and use PascalCase components.");
	}

	if (!Number.isSafeInteger(unVersion) || (unVersion <= 0)) {
		throw new TypeError("Service version must be a positive safe integer.");
	}

	return `Services.Request.${strServiceName}.${unVersion}`;
}

function EncodePayload(Payload) {
	const strPayload = JSON.stringify(Payload);
	if ((typeof strPayload !== "string") || (strPayload.length > g_unMaximumPayloadCodeUnitCount)) {
		throw new RangeError("Service payload must be JSON within 65536 characters.");
	}

	return strPayload;
}

function DecodePayload(strPayload) {
	if ((typeof strPayload !== "string") || (strPayload.length > g_unMaximumPayloadCodeUnitCount)) {
		throw new RangeError("Invalid service message payload.");
	}

	return JSON.parse(strPayload);
}

function IsReplyChannel(strReplyChannel) {
	const vecReplyChannelMatch = (typeof strReplyChannel === "string") ? /^Services\.Reply\.(0|[1-9][0-9]*)$/.exec(strReplyChannel) : null;

	return (vecReplyChannelMatch !== null) && (Number(vecReplyChannelMatch[1]) < g_unMaximumReplySlotCount);
}

function FindReplyChannel() {
	for (let unAttemptIndex = 0; unAttemptIndex < g_unMaximumReplySlotCount; ++unAttemptIndex) {
		const strReplyChannel = `Services.Reply.${g_unNextReplySlotIndex}`;
		g_unNextReplySlotIndex = (g_unNextReplySlotIndex + 1) % g_unMaximumReplySlotCount;
		if (GetListenerCount(strReplyChannel) === 0) {
			return strReplyChannel;
		}
	}

	throw new Error("No free service reply slot.");
}

function HasService(strServiceName, unVersion) {
	return GetListenerCount(GetRequestChannel(strServiceName, unVersion)) === 1;
}

function RegisterService(strServiceName, unVersion, Handler) {
	const unMaximumErrorCodeUnitCount = 512;

	if (typeof Handler !== "function") {
		throw new TypeError("Service handler must be a function.");
	}

	const strRequestChannel = GetRequestChannel(strServiceName, unVersion);
	if (GetListenerCount(strRequestChannel) !== 0) {
		throw new Error("Service version is already registered.");
	}

	let bDispatching = false;
	const ReceiveRequest = (Request) => {
		if (!Request || !IsReplyChannel(Request.Reply)) {
			return;
		}

		if (bDispatching) {
			Emit(Request.Reply, { Error: "Cyclic service call." });
			return;
		}

		let Reply;
		bDispatching = true;
		try {
			const Result = Handler(DecodePayload(Request.Body));
			if (Result && (typeof Result.then === "function")) {
				throw new TypeError("Service handlers must return synchronously.");
			}

			Reply = { Body: EncodePayload(Result) };
		} catch (Failure) {
			Reply = { Error: String(Failure?.message ?? "Service handler failed.").slice(0, unMaximumErrorCodeUnitCount) };
		} finally {
			bDispatching = false;
		}

		Emit(Request.Reply, Reply);
	};

	if (!On(strRequestChannel, ReceiveRequest)) {
		throw new Error("Could not register service.");
	}

	return Object.freeze({ Remove: () => Off(strRequestChannel, ReceiveRequest) });
}

function CallService(strServiceName, unVersion, Payload) {
	const strRequestChannel = GetRequestChannel(strServiceName, unVersion);
	if (GetListenerCount(strRequestChannel) !== 1) {
		throw new Error("Exactly one provider of the requested service version is required.");
	}

	const strBody = EncodePayload(Payload);
	const strReplyChannel = FindReplyChannel();
	let Reply;
	let unReplyCount = 0;
	const ReceiveReply = (ReplyPayload) => {
		Reply = ReplyPayload;
		++unReplyCount;
	};

	if (!On(strReplyChannel, ReceiveReply)) {
		throw new Error("Could not register service reply listener.");
	}

	let bDispatchFailed = false;
	let DispatchFailure;
	try {
		Emit(strRequestChannel, { Reply: strReplyChannel, Body: strBody });
	} catch (Failure) {
		bDispatchFailed = true;
		DispatchFailure = Failure;
	}

	try {
		Off(strReplyChannel, ReceiveReply);
	} catch (CleanupFailure) {
		if (bDispatchFailed) {
			throw new AggregateError([DispatchFailure, CleanupFailure], "Service request and reply listener cleanup failed.");
		}

		throw CleanupFailure;
	}

	if (bDispatchFailed) {
		throw DispatchFailure;
	}

	if ((unReplyCount !== 1) || !Reply || (typeof Reply !== "object")) {
		throw new Error("Service must return exactly one reply.");
	}

	if (typeof Reply.Error === "string") {
		throw new Error(Reply.Error);
	}

	return DecodePayload(Reply.Body);
}

module.exports = { CallService, HasService, RegisterService };
