#!/usr/bin/env node

"use strict";

const g_Assert = require("node:assert/strict");
const { runInNewContext } = require("node:vm");
const { BLOCK_SIZE, EncryptBlock, DecryptBlock, Encrypt, Decrypt } = require("../packages/sourcejs/ice.js");

const vecArguments = process.argv.slice(2);
if (vecArguments.length !== 0) {
	const bHelp = (vecArguments.length === 1) && (vecArguments[0] === "--help");
	console.log("Usage: node tools/smoke_ice.js [--help]");
	process.exit(bHelp ? 0 : 2);
}

const arrPlaintext = Uint8Array.from(Buffer.from("00112233445566778899aabbccddeeff", "hex"));
// Known answers from the HL2SDK's IceKey implementation, on x86 and x64.
const vecCiphertext = [
	"ad5b62474c387e33a398ac5c49a83261",
	"175d5621f8de407464cdf858042f581e",
	"aa715ddd4c7896787f778798f04cc4a2",
	"d165e22f3aeea91b47601e58cd09ee0b",
].map(strHex => Uint8Array.from(Buffer.from(strHex, "hex")));

function MakeKey(nLevel) {
	return Uint8Array.from({ length: Math.max(1, nLevel) * BLOCK_SIZE }, (_, unIndex) => 0x81 + (29 * unIndex));
}

g_Assert.equal(BLOCK_SIZE, 8);
for (const [nLevel, arrExpected] of vecCiphertext.entries()) {
	const arrKey = MakeKey(nLevel);
	g_Assert.deepEqual(Encrypt(arrPlaintext, arrKey, nLevel), arrExpected, `encrypt ICE level ${nLevel}`);
	g_Assert.deepEqual(Decrypt(arrExpected, arrKey, nLevel), arrPlaintext, `decrypt ICE level ${nLevel}`);

	for (let unOffset = 0; unOffset < arrPlaintext.length; unOffset += BLOCK_SIZE) {
		const arrBlock = arrPlaintext.subarray(unOffset, unOffset + BLOCK_SIZE);
		const arrEncryptedBlock = arrExpected.subarray(unOffset, unOffset + BLOCK_SIZE);
		g_Assert.deepEqual(EncryptBlock(arrBlock, arrKey, nLevel), arrEncryptedBlock, `encrypt a block at ICE level ${nLevel}`);
		g_Assert.deepEqual(DecryptBlock(arrEncryptedBlock, arrKey, nLevel), arrBlock, `decrypt a block at ICE level ${nLevel}`);
	}
}

const arrKey = MakeKey(1);
g_Assert.deepEqual(Encrypt(arrPlaintext.buffer, arrKey.buffer), vecCiphertext[1], "default ICE level");
g_Assert.deepEqual(Decrypt(vecCiphertext[1], arrKey), arrPlaintext);

const arrTailBytes = Uint8Array.of(0xA1, 0xA2, 0xA3, 0xA4, 0xA5, 0xA6, 0xA7);
for (const unFullBlockLength of [0, BLOCK_SIZE, arrPlaintext.length]) {
	for (let unTailLength = 1; unTailLength < BLOCK_SIZE; unTailLength += 1) {
		const arrTail = arrTailBytes.subarray(0, unTailLength);
		const arrPartialPlaintext = Uint8Array.of(0, ...arrPlaintext.subarray(0, unFullBlockLength), ...arrTail).subarray(1);
		const arrExpected = Uint8Array.of(...vecCiphertext[1].subarray(0, unFullBlockLength), ...arrTail);
		const arrEncrypted = Encrypt(arrPartialPlaintext, arrKey);
		const arrDecrypted = Decrypt(arrExpected, arrKey);
		g_Assert.deepEqual(arrEncrypted, arrExpected, "encrypt only complete blocks");
		g_Assert.deepEqual(arrDecrypted, arrPartialPlaintext, "decrypt only complete blocks");
		g_Assert.notEqual(arrEncrypted.buffer, arrPartialPlaintext.buffer);
		g_Assert.notEqual(arrDecrypted.buffer, arrExpected.buffer);
	}
}

const arrStorage = new Uint8Array(arrPlaintext.length + 7).fill(0xA5);
arrStorage.set(arrPlaintext, 3);
const DataWindow = new DataView(arrStorage.buffer, 3, arrPlaintext.length);
const arrKeyStorage = Uint8Array.of(0x5A, ...arrKey, 0x5A);
const KeyWindow = arrKeyStorage.subarray(1, 1 + arrKey.length);
Object.defineProperty(KeyWindow, "byteOffset", { value: 0 });
const arrStorageBefore = arrStorage.slice();
const arrKeyBefore = arrKeyStorage.slice();
const arrEncrypted = Encrypt(DataWindow, KeyWindow);
g_Assert.deepEqual(arrEncrypted, vecCiphertext[1], "respect both input windows");
g_Assert.notEqual(arrEncrypted.buffer, arrStorage.buffer);
g_Assert.deepEqual(arrStorage, arrStorageBefore, "do not modify data");
g_Assert.deepEqual(arrKeyStorage, arrKeyBefore, "do not modify the key");

const OtherRealm = runInNewContext(`Uint8Array.of(${arrPlaintext.join(",")}).buffer`);
g_Assert.deepEqual(Encrypt(OtherRealm, KeyWindow), vecCiphertext[1], "accept a buffer from another realm");
g_Assert.deepEqual(Encrypt(new Uint8Array(0), arrKey), new Uint8Array(0));
g_Assert.deepEqual(Decrypt(new Uint8Array(0), arrKey), new Uint8Array(0));
g_Assert.throws(() => Encrypt(new Uint8Array(0), new Uint8Array(0)), /requires exactly 8 key bytes/);
g_Assert.throws(() => Encrypt([0, 1], arrKey), TypeError);
g_Assert.throws(() => Decrypt(vecCiphertext[1], "eightbytes"), TypeError);
g_Assert.throws(() => Encrypt(arrPlaintext, arrKey, -1), RangeError);
g_Assert.throws(() => Encrypt(arrPlaintext, arrKey, 1.5), RangeError);
g_Assert.throws(() => Encrypt(arrPlaintext, arrKey, "1"), RangeError);
g_Assert.throws(() => Decrypt(vecCiphertext[1], arrKey, 2), /requires exactly 16 key bytes/);
for (const unLength of [0, BLOCK_SIZE - 1, BLOCK_SIZE + 1, arrPlaintext.length]) {
	const arrInvalidBlock = new Uint8Array(unLength);
	g_Assert.throws(() => EncryptBlock(arrInvalidBlock, arrKey), /exactly 8 bytes/);
	g_Assert.throws(() => DecryptBlock(arrInvalidBlock, arrKey), /exactly 8 bytes/);
}
g_Assert.throws(() => Decrypt(new SharedArrayBuffer(BLOCK_SIZE), arrKey), TypeError);

const Detached = new ArrayBuffer(BLOCK_SIZE);
const DetachedView = new Uint8Array(Detached);
structuredClone(Detached, { transfer: [Detached] });
g_Assert.throws(() => Encrypt(Detached, arrKey), TypeError);
g_Assert.throws(() => Encrypt(DetachedView, arrKey), TypeError);

console.log("[  OK  ] ICE known answers, single blocks, trailing bytes, input windows, and validation");
