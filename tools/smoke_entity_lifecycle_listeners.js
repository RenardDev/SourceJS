"use strict";

const Assert = require("node:assert/strict");
const FileSystem = require("node:fs");
const Path = require("node:path");

const g_strSourcePath = Path.join(__dirname, "../packages/sourcejs/index.js");
const g_strSource = FileSystem.readFileSync(g_strSourcePath, "utf8");
const g_strBindings = FileSystem.readFileSync(Path.join(__dirname, "../src/sourcejs/modules/ModuleBindings.cpp"), "utf8");
const g_strApplication = FileSystem.readFileSync(Path.join(__dirname, "../src/sourcejs/Application.cpp"), "utf8");

function CheckNativeAttachmentOrder() {
	const nBegin = g_strBindings.indexOf("void EmitEntityLifecycle(");
	const nEnd = g_strBindings.indexOf("bool EntityLifecycleObserver::FindSpawnAddress(", nBegin);
	Assert.strictEqual((nBegin >= 0) && (nEnd > nBegin), true, "Could not locate native lifecycle dispatch.");

	const strEmission = g_strBindings.slice(nBegin, nEnd);
	const nSnapshot = strEmission.indexOf("std::string const strPayload = PayloadBuilder.Build();");
	const nAttachment = strEmission.indexOf("GetEntityLifecycleObserver().AttachSpawnHook(pEntity);");
	const nDelivery = strEmission.indexOf("Emit(pszEventName, strPayload);");
	Assert.strictEqual((nSnapshot >= 0) && (nAttachment > nSnapshot) && (nDelivery > nAttachment), true, "Capture the entity before attachment, and attach before delivering the creation event.");
	Assert.strictEqual(/GetLiveEntityHandle\(|GetEntityLifecycleClassName\(|pEntity->/.test(strEmission.slice(nAttachment + 1)), false, "Dispatch preserves the entity fields captured before attachment.");
}

function CheckNativeListenerStorage() {
	const nBegin = g_strBindings.indexOf("bool EntityListenerVectorStorage::ReserveEmpty(");
	const nEnd = g_strBindings.indexOf("\n\t\tbool RegisterEntityLifecycleObserver(", nBegin);
	Assert.strictEqual((nBegin >= 0) && (nEnd > nBegin), true, "Could not locate Windows listener storage.");

	const strReserve = g_strBindings.slice(nBegin, nEnd);
	const nGuard = strReserve.indexOf(".IsExternallyAllocated()");
	const nAllocate = strReserve.indexOf("AllocateEntityListenerStorage(**ppAllocator, kInitialByteCount)");
	const nTransfer = strReserve.indexOf(".AssumeMemory(ppListeners, kInitialCapacity)");
	Assert.strictEqual((nGuard >= 0) && (nAllocate > nGuard) && (nTransfer > nAllocate), true, "Reject external buffers before allocating or transferring engine memory.");
}

function CheckNativeObserverRegistration() {
	const nBegin = g_strBindings.indexOf("bool RegisterEntityLifecycleObserver(");
	const nEnd = g_strBindings.indexOf("DispatchEntitySpawnHook(", nBegin);
	Assert.strictEqual((nBegin >= 0) && (nEnd > nBegin), true, "Could not locate native observer registration.");

	const strRegistration = g_strBindings.slice(nBegin, nEnd);
	const nExisting = strRegistration.indexOf("if (vecListeners.HasElement(pObserver))");
	const nAdd = strRegistration.indexOf("vecListeners.AddToTail(pObserver);");
	const nNative = strRegistration.indexOf("reinterpret_cast<fnRegisterEntityListener>(unRegisterAddress)");
	const nVerify = strRegistration.indexOf("if (!IsEntityListenerVectorValid(vecListeners) || !vecListeners.HasElement(pObserver))");
	const nCommit = strRegistration.lastIndexOf("g_pEntityListenerVector = &vecListeners;");
	Assert.strictEqual((nExisting >= 0) && (nAdd > nExisting) && (nNative > nExisting), true, "Do not insert an observer already present in the SDK vector.");
	Assert.strictEqual((nVerify > nAdd) && (nVerify > nNative) && (nCommit > nVerify), true, "Do not publish registration until the SDK list contains the observer.");
}

function CheckNativeLifecycleEvents() {
	for (const strEvent of ["Created", "PreSpawned", "Spawned", "Deleted"]) {
		Assert.ok(g_strBindings.includes(`"Entity${strEvent}", "NetworkedEntity${strEvent}"`), `Native ${strEvent} event pair`);
	}

	Assert.match(g_strBindings, /void StartNativeGameListeners\(\) noexcept \{\s*try \{\s*#if defined\(SOURCEJS_HAS_ENTITY_LIFECYCLE\)\s*InitializeNativeEntityLifecycle\(\);/);
	Assert.match(g_strBindings, /ReadEntityLifecycleOffsets\(ListenerOffset, SpawnSlot\).*ResolveEntityLifecycleList\(ServerBinary, unEntityListAddress\)/);
	Assert.match(g_strBindings, /FindSpawnAddress\(static_cast<std::uintptr_t>\(unEntityAddress\), unSpawnAddress\) && \(unSpawnAddress == unExpectedAddress\)/);
	Assert.match(g_strBindings, /void ResetNativeGameListenersForLevel\(\) noexcept \{\s*#if defined\(SOURCEJS_HAS_ENTITY_LIFECYCLE\)\s*GetEntityLifecycleObserver\(\).ResetSpawnHooks\(\);/);
	Assert.match(g_strApplication, /void Application::LevelShutdown\(\)[\s\S]*?ResetNativeGameListenersForLevel\(\);[\s\S]*?m_HookManager.Emit\("LevelShutdown"/);
	Assert.match(g_strBindings, /GetEntityLifecycleObserver\(\).DisableSpawnHooks\(\);/);
	Assert.doesNotMatch(g_strSource, /InitializeEntityLifecycle|EntityLifecycleAttachSpawn/);
}

CheckNativeAttachmentOrder();
CheckNativeListenerStorage();
CheckNativeObserverRegistration();
CheckNativeLifecycleEvents();
console.log("Entity lifecycle listener source contracts passed (all event pairs, native initialization, dispatch and cleanup).");
