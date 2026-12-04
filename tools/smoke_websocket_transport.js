"use strict";

const g_Assert = require("node:assert/strict");
const g_ChildProcess = require("node:child_process");
const g_Crypto = require("node:crypto");
const g_Events = require("node:events");
const g_HTTP = require("node:http");

const g_unChildTimeoutMilliseconds = 10_000;
const g_unCloseFrameFirstByte = 0x88;
const g_unClientMaskBit = 0x80;
const g_unMaskKeyByteCount = 4;
const g_unMaximumPayloadByteCount = 125;
const g_unPayloadLengthMask = 0x7F;
const g_unWebSocketBaseHeaderByteCount = 2;
const g_unMaskedHeaderByteCount = g_unWebSocketBaseHeaderByteCount + g_unMaskKeyByteCount;
const g_strWebSocketAcceptGUID = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";

function StartEchoServer() {
	const Server = g_HTTP.createServer();
	Server.on("upgrade", (Request, Socket, Head) => {
		const strAccept = g_Crypto.createHash("sha1").update(Request.headers["sec-websocket-key"] + g_strWebSocketAcceptGUID).digest("base64");
		const vecUpgradeHeaders = [
			"HTTP/1.1 101 Switching Protocols",
			"Upgrade: websocket",
			"Connection: Upgrade",
			`Sec-WebSocket-Accept: ${strAccept}`,
		];
		Socket.write(`${vecUpgradeHeaders.join("\r\n")}\r\n\r\n`);

		let PendingBytes = Head;
		// The child exit status reports transport failures, including a peer disconnect.
		Socket.on("error", () => {});
		Socket.on("data", (Chunk) => {
			PendingBytes = Buffer.concat([PendingBytes, Chunk]);
			while (PendingBytes.length >= g_unMaskedHeaderByteCount) {
				const unPayloadByteCount = PendingBytes[1] & g_unPayloadLengthMask;
				g_Assert.ok((unPayloadByteCount <= g_unMaximumPayloadByteCount) && ((PendingBytes[1] & g_unClientMaskBit) !== 0));

				const unFrameByteCount = g_unMaskedHeaderByteCount + unPayloadByteCount;
				if (PendingBytes.length < unFrameByteCount) {
					return;
				}

				const unFrameFirstByte = PendingBytes[0];
				const EchoFrame = Buffer.alloc(unPayloadByteCount + g_unWebSocketBaseHeaderByteCount);
				EchoFrame[0] = unFrameFirstByte;
				EchoFrame[1] = unPayloadByteCount;
				for (let unPayloadIndex = 0; unPayloadIndex < unPayloadByteCount; ++unPayloadIndex) {
					const unPayloadByte = PendingBytes[g_unMaskedHeaderByteCount + unPayloadIndex];
					const unMaskByte = PendingBytes[g_unWebSocketBaseHeaderByteCount + (unPayloadIndex % g_unMaskKeyByteCount)];
					EchoFrame[g_unWebSocketBaseHeaderByteCount + unPayloadIndex] = unPayloadByte ^ unMaskByte;
				}

				PendingBytes = PendingBytes.subarray(unFrameByteCount);
				if (unFrameFirstByte === g_unCloseFrameFirstByte) {
					Socket.end(EchoFrame);
					return;
				}

				Socket.write(EchoFrame);
			}
		});
	});

	return Server.listen(0, "127.0.0.1");
}

async function Main() {
	if (process.argv.length !== 3) {
		throw new Error("Usage: node tools/smoke_websocket_transport.js <native-contract-executable>");
	}

	const Server = StartEchoServer();
	await g_Events.once(Server, "listening");

	try {
		const strURL = `ws://127.0.0.1:${Server.address().port}`;
		const Child = g_ChildProcess.spawn(process.argv[2], [strURL], { stdio: "inherit", windowsHide: true });
		const ChildTimeout = setTimeout(() => Child.kill(), g_unChildTimeoutMilliseconds);

		try {
			const [nExitCode] = await g_Events.once(Child, "exit");
			g_Assert.equal(nExitCode, 0);
		} finally {
			clearTimeout(ChildTimeout);
		}
	} finally {
		Server.close();
	}
}

Main().catch((Failure) => {
	console.error(Failure);
	process.exitCode = 1;
});
