"use strict";

const { command, get, set } = require("redis");

const g_unMaximumPayloadCodeUnitCount = 262_144;
const g_unMaximumReadCount = 100;
const g_unMaximumWaitMilliseconds = 30_000;

const g_StreamIDPattern = /^\d+-\d+$/;

function RequireName(strValue, strRole) {
	if ((typeof strValue !== "string") || !/^[A-Za-z0-9_.:-]{1,128}$/.test(strValue)) {
		throw new TypeError(`Invalid fleet ${strRole}.`);
	}

	return strValue;
}

function RequireStreamID(strStreamID) {
	if ((typeof strStreamID !== "string") || !g_StreamIDPattern.test(strStreamID)) {
		throw new TypeError("Invalid fleet stream ID.");
	}

	return strStreamID;
}

function RequireRequest(Options, Callback) {
	if ((Options === null) || (typeof Options !== "object") || Array.isArray(Options) || (typeof Callback !== "function")) {
		throw new TypeError("Fleet requests require Options and Callback.");
	}
}

function EncodePayload(Value) {
	const strPayload = JSON.stringify(Value);
	if ((typeof strPayload !== "string") || (strPayload.length > g_unMaximumPayloadCodeUnitCount)) {
		throw new RangeError("Fleet payload exceeds the JSON size limit or cannot be serialized.");
	}

	return strPayload;
}

function DecodeEntries(vecEntries) {
	if (!Array.isArray(vecEntries)) {
		throw new TypeError("Invalid fleet stream entries returned by Redis.");
	}

	return vecEntries.map((vecEntry) => {
		if (!Array.isArray(vecEntry) || (vecEntry.length !== 2) || !Array.isArray(vecEntry[1]) || ((vecEntry[1].length % 2) !== 0)) {
			throw new TypeError("Invalid fleet stream entry returned by Redis.");
		}

		const strID = RequireStreamID(vecEntry[0]);
		const vecFields = vecEntry[1];
		let strType = null;
		let strPayload = null;

		for (let unFieldIndex = 0; unFieldIndex < vecFields.length; unFieldIndex += 2) {
			if (vecFields[unFieldIndex] === "Type") {
				strType = RequireName(vecFields[unFieldIndex + 1], "event type");
			} else if (vecFields[unFieldIndex] === "Payload") {
				strPayload = vecFields[unFieldIndex + 1];
			}
		}

		if ((strType === null) || (typeof strPayload !== "string") || (strPayload.length > g_unMaximumPayloadCodeUnitCount)) {
			throw new TypeError("Fleet stream entry is missing valid event fields.");
		}

		return { ID: strID, Type: strType, Payload: JSON.parse(strPayload) };
	});
}

function DecodeRead(vecReply) {
	if (vecReply === null) {
		return [];
	}

	if (!Array.isArray(vecReply) || (vecReply.length !== 1) || !Array.isArray(vecReply[0]) || (vecReply[0].length !== 2)) {
		throw new TypeError("Invalid fleet read reply returned by Redis.");
	}

	return DecodeEntries(vecReply[0][1]);
}

function DecodeClaim(vecReply) {
	if (!Array.isArray(vecReply) || (vecReply.length < 2)) {
		throw new TypeError("Invalid fleet claim reply returned by Redis.");
	}

	return { NextID: RequireStreamID(vecReply[0]), Entries: DecodeEntries(vecReply[1]) };
}

function ConvertReply(Callback, ConvertResult) {
	return (RequestError, Reply) => {
		if (RequestError) {
			Callback(RequestError);
			return;
		}

		let Result;
		try {
			Result = ConvertResult(Reply);
		} catch (Failure) {
			Callback(Failure);
			return;
		}

		Callback(null, Result);
	};
}

function CreateFleet(hRedisClient, strNamespace) {
	const strKeyPrefix = `SourceJS:Fleet:${RequireName(strNamespace, "namespace")}:`;
	const GetStreamKey = (strStreamName) => `${strKeyPrefix}Stream:${RequireName(strStreamName, "stream")}`;
	const GetRecordKey = (strCollection, strRecordName) => `${strKeyPrefix}Record:${RequireName(strCollection, "collection")}:${RequireName(strRecordName, "record")}`;

	return Object.freeze({
		CreateGroup(strStreamName, strGroupName, Options, Callback) {
			RequireRequest(Options, Callback);
			const strGroup = RequireName(strGroupName, "group");

			return command(hRedisClient, ["XGROUP", "CREATE", GetStreamKey(strStreamName), strGroup, "0-0", "MKSTREAM"], Options, (RequestError) => {
				if (RequestError && !String(RequestError.message).includes("BUSYGROUP")) {
					Callback(RequestError);
					return;
				}

				Callback(null, true);
			});
		},

		PublishEvent(strStreamName, strType, Payload, Options, Callback) {
			RequireRequest(Options, Callback);
			const strEventType = RequireName(strType, "event type");

			return command(hRedisClient, [
				"XADD",
				GetStreamKey(strStreamName),
				"*",
				"Type", strEventType,
				"Payload", EncodePayload(Payload),
			], Options, ConvertReply(Callback, RequireStreamID));
		},

		ReadEvents(strStreamName, strGroupName, strConsumerName, Options, Callback) {
			RequireRequest(Options, Callback);
			const unCount = Options.Count ?? 10;
			const unWaitMilliseconds = Options.WaitMilliseconds ?? 0;
			if (!Number.isInteger(unCount) || (unCount < 1) || (unCount > g_unMaximumReadCount)
				|| !Number.isInteger(unWaitMilliseconds) || (unWaitMilliseconds < 0) || (unWaitMilliseconds > g_unMaximumWaitMilliseconds)
				|| (Options.Blocking && (unWaitMilliseconds > 0))) {
				throw new RangeError("Invalid fleet read count, wait, or blocking mode.");
			}

			const vecCommand = ["XREADGROUP", "GROUP", RequireName(strGroupName, "group"), RequireName(strConsumerName, "consumer"), "COUNT", String(unCount)];
			if (unWaitMilliseconds > 0) {
				vecCommand.push("BLOCK", String(unWaitMilliseconds));
			}

			vecCommand.push("STREAMS", GetStreamKey(strStreamName), ">");

			return command(hRedisClient, vecCommand, Options, ConvertReply(Callback, DecodeRead));
		},

		ClaimEvents(strStreamName, strGroupName, strConsumerName, unIdleMilliseconds, strStartID, Options, Callback) {
			RequireRequest(Options, Callback);
			if (!Number.isSafeInteger(unIdleMilliseconds) || (unIdleMilliseconds <= 0)) {
				throw new RangeError("Fleet claim requires a positive idle duration in milliseconds.");
			}

			const vecCommand = [
				"XAUTOCLAIM",
				GetStreamKey(strStreamName),
				RequireName(strGroupName, "group"),
				RequireName(strConsumerName, "consumer"),
				String(unIdleMilliseconds),
				RequireStreamID(strStartID),
				"COUNT", String(g_unMaximumReadCount),
			];

			return command(hRedisClient, vecCommand, Options, ConvertReply(Callback, DecodeClaim));
		},

		AcknowledgeEvent(strStreamName, strGroupName, strID, Options, Callback) {
			RequireRequest(Options, Callback);

			return command(hRedisClient, ["XACK", GetStreamKey(strStreamName), RequireName(strGroupName, "group"), RequireStreamID(strID)], Options, Callback);
		},

		SetRecord(strCollection, strRecordName, Value, Options, Callback) {
			RequireRequest(Options, Callback);

			return set(hRedisClient, GetRecordKey(strCollection, strRecordName), EncodePayload(Value), Options, Callback);
		},

		GetRecord(strCollection, strRecordName, Options, Callback) {
			RequireRequest(Options, Callback);

			return get(hRedisClient, GetRecordKey(strCollection, strRecordName), Options, ConvertReply(Callback, strPayload => (strPayload === null) ? null : JSON.parse(strPayload)));
		},
	});
}

module.exports = { CreateFleet };
