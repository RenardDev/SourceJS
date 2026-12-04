"use strict";

const g_Assert = require("node:assert/strict");
const g_FileSystem = require("node:fs");
const g_Path = require("node:path");
const g_VM = require("node:vm");

const g_strPackageRoot = g_Path.join(__dirname, "../packages/sourcejs");
const g_unAddressSize = 8;
const g_unElementSize = BigInt(g_unAddressSize);
const g_unSourceAddress = 0x1000n;
const g_unArrayAddress = 0x2000n;
const g_unNativeArrayAddress = 0x3000n;

function VerifyArrayWriteImportOrder(bImportMemoryFirst) {
	const mapContents = new Map([[g_unSourceAddress, 0x4000n]]);
	const vecCopies = [];
	const RawMemory = {};
	const NativeModules = {
		memory: RawMemory,
		"memory/manager": {},
		"memory/hooks": {},
		"memory/helpers": {
			ADDRESS_SIZE: g_unAddressSize,
			DATA_TYPES: ["address", "int"],
			CALLING_CONVENTIONS: [],
			DATA_TYPE_SIZES: { address: g_unAddressSize, int: 4 },
			GetAddress(unAddress) {
				return BigInt(unAddress);
			},
			Add(unAddress, nAddressOffset) {
				return unAddress + BigInt(nAddressOffset);
			},
			Copy(unSourceAddress, unDestinationAddress, unByteCount) {
				vecCopies.push([unSourceAddress, unDestinationAddress, unByteCount]);
				mapContents.set(unDestinationAddress, mapContents.get(unSourceAddress));

				return true;
			},
			Write(unAddress, strType, nValue, nAddressOffset) {
				g_Assert.equal(strType, "int");
				mapContents.set(unAddress + BigInt(nAddressOffset), nValue);

				return true;
			},
		},
	};
	const mapModules = new Map([
		["internal/runtime", { exports: { GetRawModule: (strName) => NativeModules[strName] } }],
		["memory/gamedata", { exports: {} }],
		["memory/hooks", { exports: {} }],
	]);

	function RequireModule(strName) {
		if (!mapModules.has(strName)) {
			g_Assert.equal((strName === "memory") || (strName === "memory/helpers"), true, `Unexpected dependency: ${strName}`);
			const strFileName = g_Path.join(g_strPackageRoot, `${strName}.js`);
			const Module = { exports: {} };
			mapModules.set(strName, Module);
			g_VM.runInNewContext(g_FileSystem.readFileSync(strFileName, "utf8"), { module: Module, require: RequireModule }, { filename: strFileName });
		}

		return mapModules.get(strName).exports;
	}

	if (bImportMemoryFirst) {
		RequireModule("memory");
	}

	const { ArrayView } = RequireModule("memory/helpers");
	const NativeView = new ArrayView(null, false, "int", g_unNativeArrayAddress, 1);
		g_Assert.strictEqual(NativeView.Set(0, 23), NativeView);
	g_Assert.equal(mapContents.get(g_unNativeArrayAddress), 23);
	g_Assert.equal(mapModules.has("memory"), bImportMemoryFirst);
	g_Assert.equal(Object.hasOwn(RawMemory, "CopyObjectToAddress"), bImportMemoryFirst);

	class AddressElement {
		static get TypeSize() {
			return g_unAddressSize;
		}
	}

	const Manager = {
		GetClass(strName) {
			g_Assert.equal(strName, "Address");

			return AddressElement;
		},
	};
	const CustomView = new ArrayView(Manager, false, "Address", g_unArrayAddress, 2);
	const Source = { Address: g_unSourceAddress };
	g_Assert.throws(() => CustomView.Set(2, Source), /out of range/);
	g_Assert.equal(mapModules.has("memory"), bImportMemoryFirst);

	g_Assert.strictEqual(CustomView.Set(1, Source), CustomView);
	g_Assert.equal(mapModules.has("memory"), true);
	g_Assert.deepStrictEqual(vecCopies, [[g_unSourceAddress, g_unArrayAddress + g_unElementSize, g_unAddressSize]]);
	g_Assert.equal(mapContents.get(g_unArrayAddress + g_unElementSize), 0x4000n);
}

VerifyArrayWriteImportOrder(false);
VerifyArrayWriteImportOrder(true);
console.log("[smoke] ArrayView inline custom writes pass in both import orders with actual JS modules and native memory doubles");
