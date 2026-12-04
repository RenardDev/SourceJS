"use strict";

const g_Assert = require("node:assert/strict");
const g_FileSystem = require("node:fs");
const g_Path = require("node:path");
const g_VM = require("node:vm");

const g_strBindings = g_FileSystem.readFileSync(g_Path.join(__dirname, "../src/sourcejs/modules/ModuleBindings.cpp"), "utf8");
const g_strApplication = g_FileSystem.readFileSync(g_Path.join(__dirname, "../src/sourcejs/Application.cpp"), "utf8");

function ReadNativeSection(strStart, strEnd) {
	const nStart = g_strBindings.indexOf(strStart);
	const nEnd = g_strBindings.indexOf(strEnd, nStart);
	g_Assert.ok((nStart >= 0) && (nEnd > nStart), strStart);

	return g_strBindings.slice(nStart, nEnd);
}

function CheckNativePlayerCommandDispatch() {
	const strEmitter = ReadNativeSection("void EmitNativePlayerCommand(", "void ObserveNativePlayerCommand(");
	g_Assert.match(strEmitter, /GetBaseEntityFromIndex\(nPlayerIndex\) != pPlayer/);
	g_Assert.match(strEmitter, /if \(bBefore\) \{\s*PlayerCommandEditScope CommandEditScope\(pCommand\);[\s\S]*?CommandEditScope.GetToken\(\)[\s\S]*?Emit\(pszEventName, strPayload\);\s*return;/);
	g_Assert.strictEqual([...strEmitter.matchAll(/CommandEditScope.GetToken\(\)/g)].length, 1);

	const strObserver = ReadNativeSection("void ObserveNativePlayerCommand(", "void CreateFunctionHookCallback(");
	g_Assert.match(strObserver, /IsPlayerCommandAddressValid\(unCommandAddress\)/);
	g_Assert.match(strObserver, /EmitNativePlayerCommand\(pIsolate, LocalContext, pPlayer, pCommand, true\);\s*if \(!g_Application.GetRuntime\(\).HasEventCallbacks\("PlayerPostRunCommand"\)\) \{\s*return;/);
	g_Assert.match(strObserver, /CallbackInformation.GetReturnValue\(\).Set\(true\);[\s\S]*?CallOriginal\(pPlayer, pCommand, reinterpret_cast<IMoveHelper\*>\(unMoveHelperAddress\)\);\s*EmitNativePlayerCommand\(pIsolate, LocalContext, pPlayer, pCommand, false\);/);
	g_Assert.strictEqual([...strObserver.matchAll(/CallOriginal\(/g)].length, 1);
}

function CheckNativePlayerCommandLifecycle() {
	const strDefinition = ReadNativeSection("bool ReadPlayerCommandSlot(", "void AttachPlayerCommandHooks(");
	g_Assert.match(strDefinition, /ReadMemoryManagerTextFile\(PathEntities \/ "index.json", strIndex\)/);
	g_Assert.match(strDefinition, /FindMember\(SOURCEJS_SDK_BRANCH\)/);
	g_Assert.match(strDefinition, /ReadPlayerCommandGroup\(itGroups->value, "common", PathEntities, Definition\)/);
	g_Assert.match(strDefinition, /unSlot > kMaximumSlot/);

	const strAttach = ReadNativeSection("void AttachPlayerCommandHooks(", "void ResetPlayerCommandHooks(");
	g_Assert.match(strAttach, /pPlayerInformation->IsConnected\(\)/);
	g_Assert.match(strAttach, /IsNativeListenerAddressInBinary\(unTargetAddress, 1, Binary\)/);
	g_Assert.match(strAttach, /m_mapHookIDs.try_emplace\(unTargetAddress, 0\)/);
	g_Assert.match(strAttach, /InstallNativeListenerFunctionHook\(unTargetAddress, reinterpret_cast<std::uintptr_t>\(&DispatchPlayerCommandHook\), ObserveNativePlayerCommand,/);

	const strUpdate = ReadNativeSection("void UpdatePlayerCommandListeners(", "void ResetNativeGameListenersForLevel(");
	g_Assert.match(strUpdate, /!Runtime.HasEventCallbacks\("PlayerRunCommand"\) && !Runtime.HasEventCallbacks\("PlayerPostRunCommand"\)/);
	g_Assert.match(strUpdate, /ResetPlayerCommandHooks\(\);/);
	g_Assert.match(strUpdate, /if \(!Listeners.m_bTrackingPlayers \|\| Listeners.m_bRosterChanged\)/);

	for (const strEvent of ["ServerActivate", "ClientActive", "ClientDisconnect", "ClientPutInServer"]) {
		const nBegin = g_strApplication.indexOf("void Application::" + strEvent + "(");
		const nEnd = g_strApplication.indexOf("\n\t}", nBegin);
		g_Assert.ok((nBegin >= 0) && (nEnd > nBegin));
		g_Assert.match(g_strApplication.slice(nBegin, nEnd), /MarkPlayerCommandRosterChanged\(\);/);
	}

	g_Assert.match(g_strApplication, /UpdatePlayerCommandListeners\(\);[\s\S]*?m_HookManager.EmitTick\(\);/);
	g_Assert.match(g_strBindings, /void StopNativeGameListeners\(\) noexcept \{[\s\S]*?ResetPlayerCommandHooks\(\);/);
}

function TestCommandEditAPI() {
	const mapCallbacks = new Map();
	const vecEdits = [];
	const Player = { Connected: true };
	const Command = { Buttons: -2147483641, ViewAngles: { Pitch: 5, Yaw: 10, Roll: 0 }, CommandNumber: 21 };
	let SavedEditor = null;

	const NativeListeners = {
		AddListener(strEventName, Callback) {
			mapCallbacks.set(strEventName, Callback);

			return true;
		},
		RemoveListener(strEventName) {
			return mapCallbacks.delete(strEventName);
		},
		ApplyPlayerCommandEdit(unToken, nOperation, ...vecValues) {
			g_Assert.strictEqual(unToken, 23n);
			vecEdits.push([nOperation, ...vecValues]);
			if (nOperation === 2) {
				Command.Buttons &= ~vecValues[0];
			}
		},
		ReadPlayerCommandEdit(unToken) {
			g_Assert.strictEqual(unToken, 23n);

			return structuredClone(Command);
		},
	};
	const ListenerModule = { exports: {} };
	const strListenerPath = g_Path.join(__dirname, "../packages/sourcejs/listeners.js");
	g_VM.runInNewContext(g_FileSystem.readFileSync(strListenerPath, "utf8"), {
		module: ListenerModule,
		require(strName) {
			if (strName === "entities/outputs") {
				return {};
			}

			g_Assert.strictEqual(strName, "internal/runtime");

			return { GetModule: (strModule) => (strModule === "listeners") ? NativeListeners : { GetPlayer: () => Player } };
		},
	}, { filename: strListenerPath });
	const Listeners = ListenerModule.exports;
	const PluginModule = { exports: {} };
	const strExamplePath = g_Path.join(__dirname, "../examples/plugins/disabled/no-jump/index.js");
	g_VM.runInNewContext(g_FileSystem.readFileSync(strExamplePath, "utf8"), {
		module: PluginModule,
		require: (strName) => (strName === "listeners") ? Listeners : { IN_JUMP: 2 },
	}, { filename: strExamplePath });
	PluginModule.exports.Load();

	const EditSubscription = Listeners.RegisterPlayerRunCommandListener((CurrentPlayer, UserCommand, CommandEdit) => {
		g_Assert.strictEqual(CurrentPlayer, Player);
		g_Assert.strictEqual(Object.isFrozen(UserCommand), true);
		g_Assert.strictEqual(Object.isFrozen(UserCommand.ViewAngles), true);
		g_Assert.strictEqual(UserCommand.Buttons, -2147483641);
		g_Assert.strictEqual(CommandEdit.GetSnapshot().Buttons, -2147483643, "no-jump preserves every non-jump bit, including bit 31");
		g_Assert.strictEqual(Object.isFrozen(CommandEdit.GetSnapshot().ViewAngles), true);
		SavedEditor = CommandEdit;

		g_Assert.throws(() => CommandEdit.SetButtons(0x100000000), /32-bit/);
		CommandEdit.SetButtons(0xFFFFFFFF);
		CommandEdit.AddButtons(8);
		CommandEdit.ClearButtons(-0x80000000);
		CommandEdit.SetViewAngles({ Pitch: 1, Yaw: 2, Roll: 3 });
		CommandEdit.SetMove(4, 5, 6);
		CommandEdit.SetForwardMove(7);
		CommandEdit.SetSideMove(8);
		CommandEdit.SetUpMove(9);
		CommandEdit.SetImpulse(10);
		CommandEdit.SetWeaponSelection(11);
		CommandEdit.SetMouseDelta(-12, 13);
	});
	const ExpirySubscription = Listeners.RegisterPlayerRunCommandListener(() => {
		g_Assert.throws(() => SavedEditor.ClearButtons(1), /no longer active/);
	});
	const PostSubscription = Listeners.RegisterPlayerPostRunCommandListener((CurrentPlayer, UserCommand, CommandEdit) => {
		g_Assert.strictEqual(CurrentPlayer, Player);
		g_Assert.strictEqual(UserCommand.Buttons, 5);
		g_Assert.strictEqual(CommandEdit, undefined);
	});
	const strPreCommandEventName = "PlayerRunCommand";
	const strPostCommandEventName = "PlayerPostRunCommand";
	g_Assert.strictEqual(mapCallbacks.get(strPreCommandEventName)(strPreCommandEventName, JSON.stringify({ Arguments: [2, Command, { $SourceJSBigInt: "23" }] })), 3);
	g_Assert.strictEqual(mapCallbacks.get(strPostCommandEventName)(strPostCommandEventName, JSON.stringify({ Arguments: [2, Command] })), 1);
	g_Assert.deepStrictEqual(vecEdits, [[2, 2], [0, 0xFFFFFFFF], [1, 8], [2, 0x80000000], [3, 1, 2, 3], [4, 4, 5, 6], [5, 7], [6, 8], [7, 9], [8, 10], [9, 11, 0], [10, -12, 13]]);

	g_Assert.throws(() => SavedEditor.GetSnapshot(), /no longer active/);
	g_Assert.strictEqual(EditSubscription.DisposeListener(), true);
	g_Assert.strictEqual(ExpirySubscription.DisposeListener(), true);
	g_Assert.strictEqual(PostSubscription.DisposeListener(), true);
	PluginModule.exports.Unload();
	g_Assert.strictEqual(mapCallbacks.size, 0);
}

CheckNativePlayerCommandDispatch();
CheckNativePlayerCommandLifecycle();
TestCommandEditAPI();
console.log("Player command listener and CommandEdit checks passed (C++ source contracts and JavaScript with native doubles).");
