"use strict";

// Based on Matthew Kwan's public-domain ICE reference implementation:
// https://www.darkside.com.au/ice/
const BLOCK_SIZE = 8;
const g_unRoundsPerHalf = 8;
const g_unWordsPerSubkey = 3;
const g_unSBoxSize = 1024;

const g_vecSBoxModuli = [
	[333, 313, 505, 369],
	[379, 375, 319, 391],
	[361, 445, 451, 397],
	[397, 425, 395, 505],
];

const g_vecSBoxXor = [
	[0x83, 0x85, 0x9B, 0xCD],
	[0xCC, 0xA7, 0xAD, 0x41],
	[0x4B, 0x2E, 0xD4, 0x33],
	[0xEA, 0xCB, 0x2E, 0x04],
];

const g_vecPermutation = [
	0x00000001, 0x00000080, 0x00000400, 0x00002000,
	0x00080000, 0x00200000, 0x01000000, 0x40000000,
	0x00000008, 0x00000020, 0x00000100, 0x00004000,
	0x00010000, 0x00800000, 0x04000000, 0x20000000,
	0x00000004, 0x00000010, 0x00000200, 0x00008000,
	0x00020000, 0x00400000, 0x08000000, 0x10000000,
	0x00000002, 0x00000040, 0x00000800, 0x00001000,
	0x00040000, 0x00100000, 0x02000000, 0x80000000,
];

const g_vecKeyRotations = [0, 1, 2, 3, 2, 1, 3, 0, 1, 3, 2, 0, 3, 1, 0, 2];
const g_GetArrayBufferByteLength = Object.getOwnPropertyDescriptor(ArrayBuffer.prototype, "byteLength").get;
const g_TypedArrayPrototype = Object.getPrototypeOf(Uint8Array.prototype);
const g_GetTypedArrayTag = Object.getOwnPropertyDescriptor(g_TypedArrayPrototype, Symbol.toStringTag).get;
let g_vecSBoxes;

function ReadByteView(Value, strArgument) {
	let Buffer = Value;
	let unByteOffset = 0;
	let unByteLength;
	if (ArrayBuffer.isView(Value)) {
		// Read the actual view bounds, even if a subclass shadows a getter.
		const Prototype = g_GetTypedArrayTag.call(Value) === undefined ? DataView.prototype : g_TypedArrayPrototype;
		Buffer = Object.getOwnPropertyDescriptor(Prototype, "buffer").get.call(Value);
		unByteOffset = Object.getOwnPropertyDescriptor(Prototype, "byteOffset").get.call(Value);
		unByteLength = Object.getOwnPropertyDescriptor(Prototype, "byteLength").get.call(Value);
	}

	try {
		// Check the buffer's internal type, including across realms.
		g_GetArrayBufferByteLength.call(Buffer);
	} catch {
		throw new TypeError(`ice ${strArgument} must be an ArrayBuffer or a view over one.`);
	}

	return new DataView(Buffer, unByteOffset, unByteLength);
}

function MultiplyInField(unLeft, unRight, unModulus) {
	let unProduct = 0;
	while (unRight !== 0) {
		if ((unRight & 1) !== 0) {
			unProduct ^= unLeft;
		}

		unRight >>>= 1;
		unLeft <<= 1;
		if (unLeft >= 256) {
			unLeft ^= unModulus;
		}
	}

	return unProduct;
}

function PermuteWord(unWord) {
	let unResult = 0;
	for (let unBit = 0; unWord !== 0; unBit += 1) {
		if ((unWord & 1) !== 0) {
			unResult |= g_vecPermutation[unBit];
		}
		unWord >>>= 1;
	}

	return unResult;
}

function BuildSBoxes() {
	return g_vecSBoxModuli.map((vecModuli, unBoxIndex) => {
		const arrBox = new Uint32Array(g_unSBoxSize);
		const unShift = (3 - unBoxIndex) * 8;
		for (let unIndex = 0; unIndex < arrBox.length; unIndex += 1) {
			const unRow = (unIndex & 1) | ((unIndex >>> 8) & 2);
			const unColumn = (unIndex >>> 1) & 0xFF;
			const unBase = unColumn ^ g_vecSBoxXor[unBoxIndex][unRow];
			const unModulus = vecModuli[unRow];

			// Compute x^7 in GF(2^8), then apply the 32-bit P-box.
			const unSquare = MultiplyInField(unBase, unBase, unModulus);
			const unCube = MultiplyInField(unSquare, unBase, unModulus);
			const unSixth = MultiplyInField(unCube, unCube, unModulus);
			const unSeventh = MultiplyInField(unSixth, unBase, unModulus);
			arrBox[unIndex] = PermuteWord(unSeventh << unShift);
		}

		return arrBox;
	});
}

function FillSubkeys(arrSubkeys, arrKeyWords, unFirstRound, unRotationOffset) {
	for (let unRound = 0; unRound < g_unRoundsPerHalf; unRound += 1) {
		const unSubkeyOffset = (unFirstRound + unRound) * g_unWordsPerSubkey;
		const unRotation = g_vecKeyRotations[unRotationOffset + unRound];
		for (let unStep = 0; unStep < 15; unStep += 1) {
			const unSubkeyWord = unSubkeyOffset + (unStep % g_unWordsPerSubkey);
			for (let unWord = 0; unWord < arrKeyWords.length; unWord += 1) {
				const unKeyIndex = (unRotation + unWord) & 3;
				const unKeyWord = arrKeyWords[unKeyIndex];
				const unBit = unKeyWord & 1;
				arrSubkeys[unSubkeyWord] = (arrSubkeys[unSubkeyWord] << 1) | unBit;
				arrKeyWords[unKeyIndex] = (unKeyWord >>> 1) | ((unBit ^ 1) << 15);
			}
		}
	}
}

function BuildKeySchedule(KeyView, unRounds, bThinIce) {
	const arrSubkeys = new Uint32Array(unRounds * g_unWordsPerSubkey);
	const arrKeyWords = new Uint16Array(4);
	for (let unOffset = 0; unOffset < KeyView.byteLength; unOffset += BLOCK_SIZE) {
		for (let unWord = 0; unWord < arrKeyWords.length; unWord += 1) {
			arrKeyWords[3 - unWord] = KeyView.getUint16(unOffset + (unWord * 2));
		}

		// Each eight-byte key segment supplies rounds at both ends of ICE's
		// schedule. Thin-ICE uses only the first eight rounds.
		const unFirstRound = (unOffset / BLOCK_SIZE) * g_unRoundsPerHalf;
		FillSubkeys(arrSubkeys, arrKeyWords, unFirstRound, 0);
		if (!bThinIce) {
			FillSubkeys(arrSubkeys, arrKeyWords, unRounds - g_unRoundsPerHalf - unFirstRound, g_unRoundsPerHalf);
		}
	}

	return arrSubkeys;
}

function ApplyRound(unWord, arrSubkeys, unRound) {
	const unSubkeyOffset = unRound * g_unWordsPerSubkey;
	const unLeft = ((unWord >>> 16) & 0x3FF) | (((unWord >>> 14) | (unWord << 18)) & 0xFFC00);
	const unRight = (unWord & 0x3FF) | ((unWord << 2) & 0xFFC00);
	const unSalt = arrSubkeys[unSubkeyOffset + 2] & (unLeft ^ unRight);
	const unLeftIndex = unLeft ^ unSalt ^ arrSubkeys[unSubkeyOffset];
	const unRightIndex = unRight ^ unSalt ^ arrSubkeys[unSubkeyOffset + 1];

	return g_vecSBoxes[0][unLeftIndex >>> 10] |
		g_vecSBoxes[1][unLeftIndex & 0x3FF] |
		g_vecSBoxes[2][unRightIndex >>> 10] |
		g_vecSBoxes[3][unRightIndex & 0x3FF];
}

function Transform(Data, Key, nLevel, nRoundStep, bSingleBlock = false) {
	if (!Number.isSafeInteger(nLevel) || (nLevel < 0)) {
		throw new RangeError("ice level must be a non-negative safe integer.");
	}

	const DataViewInput = ReadByteView(Data, "data");
	const KeyView = ReadByteView(Key, "key");
	const unKeySize = Math.max(1, nLevel) * BLOCK_SIZE;
	if (KeyView.byteLength !== unKeySize) {
		throw new RangeError(`ice level ${nLevel} requires exactly ${unKeySize} key bytes.`);
	}

	const unByteLength = DataViewInput.byteLength;
	if (bSingleBlock && (unByteLength !== BLOCK_SIZE)) {
		throw new RangeError(`ice block must contain exactly ${BLOCK_SIZE} bytes.`);
	}

	const unWholeBlockBytes = unByteLength - (unByteLength % BLOCK_SIZE);
	const arrOutput = new Uint8Array(unByteLength);
	for (let unOffset = unWholeBlockBytes; unOffset < unByteLength; unOffset += 1) {
		arrOutput[unOffset] = DataViewInput.getUint8(unOffset);
	}
	if (unWholeBlockBytes === 0) {
		return arrOutput;
	}

	g_vecSBoxes ??= BuildSBoxes();
	const bThinIce = nLevel === 0;
	const unRounds = bThinIce ? g_unRoundsPerHalf : nLevel * 2 * g_unRoundsPerHalf;
	const arrSubkeys = BuildKeySchedule(KeyView, unRounds, bThinIce);
	const OutputView = new DataView(arrOutput.buffer);
	const unStartRound = nRoundStep > 0 ? 0 : unRounds - 1;
	for (let unOffset = 0; unOffset < unWholeBlockBytes; unOffset += BLOCK_SIZE) {
		let unLeft = DataViewInput.getUint32(unOffset);
		let unRight = DataViewInput.getUint32(unOffset + 4);
		for (let unPair = 0; unPair < unRounds; unPair += 2) {
			const unRound = unStartRound + (unPair * nRoundStep);
			unLeft ^= ApplyRound(unRight, arrSubkeys, unRound);
			unRight ^= ApplyRound(unLeft, arrSubkeys, unRound + nRoundStep);
		}

		OutputView.setUint32(unOffset, unRight);
		OutputView.setUint32(unOffset + 4, unLeft);
	}

	return arrOutput;
}

function EncryptBlock(Block, Key, nLevel = 1) {
	return Transform(Block, Key, nLevel, 1, true);
}

function DecryptBlock(Block, Key, nLevel = 1) {
	return Transform(Block, Key, nLevel, -1, true);
}

function Encrypt(Data, Key, nLevel = 1) {
	return Transform(Data, Key, nLevel, 1);
}

function Decrypt(Data, Key, nLevel = 1) {
	return Transform(Data, Key, nLevel, -1);
}

module.exports = { BLOCK_SIZE, EncryptBlock, DecryptBlock, Encrypt, Decrypt };
