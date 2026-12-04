"use strict";

const { BLOCK, CONTINUE, Command } = require("commands");
const { RegisterCommand, UnregisterCommand } = require("commands/say");
const { LogError } = require("core/logger");
const { PrecacheModel } = require("engines/precache");
const { ContentMasks, TraceRay } = require("engines/trace");
const { GetNativeEntityByIndex } = require("entities/entity");
const { CreateEntityByClassName, DispatchEntitySpawn, SetEntityKeyValue } = require("entities/factories");
const { DoesFileExist } = require("filesystem");
const { RegisterClientDisconnectListener, RegisterLevelShutdownListener } = require("listeners");
const { Delay } = require("listeners/tick");
const { HintText } = require("messages");
const { GetEyeLocation, GetViewVector, Player } = require("players");
const { GetEntityPhysicsObject } = require("physics");

const g_strModelPath = "models/props_junk/gnome.mdl";
const g_strEntityClassName = "prop_physics";
const g_vecTriggers = Object.freeze(["!gnome", "/gnome"]);
const g_flTraceDistance = 1200;
const g_flHoverHeight = 48;
const g_flPhysicsRetryDelaySeconds = 0.05;
const g_unPhysicsLookupAttempts = 8;
const g_RotationImpulse = Object.freeze({ X: 0, Y: 0, Z: 12 });
const g_Minimums = Object.freeze({ X: -16, Y: -16, Z: -4 });
const g_Maximums = Object.freeze({ X: 16, Y: 16, Z: 40 });

const g_mapGnomes = new Map();
const g_setRegisteredTriggers = new Set();
const g_vecSubscriptions = [];
let g_bModelPrecached = false;

function SendHint(unClientIndex, strMessage) {
	new HintText(strMessage).SendUserMessage(unClientIndex);
}

function FindAnchor(CurrentPlayer) {
	const flSurfaceBackoff = 12;
	const flGroundProbeAboveSurface = 40;
	const flGroundProbeBelowSurface = 128;
	const flMinimumGroundNormalZ = 0.55;

	const EyePosition = GetEyeLocation(CurrentPlayer);
	const Forward = GetViewVector(CurrentPlayer);
	const AimEnd = EyePosition.AddVector(Forward.MultiplyScalar(g_flTraceDistance));
	const vecIgnoredPlayers = [CurrentPlayer];
	const AimTrace = TraceRay({ Start: EyePosition, End: AimEnd }, ContentMasks.Solid, vecIgnoredPlayers);
	if (!AimTrace?.Hit || AimTrace.StartSolid) {
		return null;
	}

	const Surface = {
		X: AimTrace.EndPosition.X - (Forward.X * flSurfaceBackoff),
		Y: AimTrace.EndPosition.Y - (Forward.Y * flSurfaceBackoff),
		Z: AimTrace.EndPosition.Z,
	};
	const GroundStart = { ...Surface, Z: Surface.Z + flGroundProbeAboveSurface };
	const GroundEnd = { ...Surface, Z: Surface.Z - flGroundProbeBelowSurface };
	const GroundTrace = TraceRay({ Start: GroundStart, End: GroundEnd }, ContentMasks.Solid, vecIgnoredPlayers);
	if (!GroundTrace?.Hit || GroundTrace.StartSolid || (GroundTrace.Plane.Normal.Z < flMinimumGroundNormalZ)) {
		return null;
	}

	const Anchor = { X: GroundTrace.EndPosition.X, Y: GroundTrace.EndPosition.Y, Z: GroundTrace.EndPosition.Z + g_flHoverHeight };
	const ClearanceTrace = TraceRay({ Start: Anchor, End: Anchor, Minimums: g_Minimums, Maximums: g_Maximums }, ContentMasks.Solid, vecIgnoredPlayers);
	if (!ClearanceTrace || ClearanceTrace.StartSolid || ClearanceTrace.AllSolid) {
		return null;
	}

	return Anchor;
}

function FindOwnedEntity(Gnome) {
	const Entity = GetNativeEntityByIndex(Gnome.Index);
	if (!Entity?.Valid || (Entity.HandleValue !== Gnome.HandleValue)) {
		return null;
	}

	return Entity;
}

function CollectCleanupFailure(vecCleanupErrors, Cleanup) {
	try {
		Cleanup();
	} catch (Failure) {
		vecCleanupErrors.push(Failure);
	}
}

function ThrowCleanupFailures(vecCleanupErrors, strMessage) {
	if (vecCleanupErrors.length === 1) {
		throw vecCleanupErrors[0];
	}

	if (vecCleanupErrors.length > 1) {
		throw new AggregateError(vecCleanupErrors, strMessage);
	}
}

function RemoveGnome(unClientIndex) {
	const Gnome = g_mapGnomes.get(unClientIndex);
	if (!Gnome) {
		return;
	}

	g_mapGnomes.delete(unClientIndex);

	const vecCleanupErrors = [];
	CollectCleanupFailure(vecCleanupErrors, () => Gnome.InitializationDelay?.DisposeDelay());
	CollectCleanupFailure(vecCleanupErrors, () => FindOwnedEntity(Gnome)?.RemoveEntity());

	ThrowCleanupFailures(vecCleanupErrors, "Hover Gnome cleanup failed.");
}

function InitializeGnomePhysics(Physics) {
	if (!Physics.EnableGravity(false)) {
		throw new Error("VPhysics rejected disabling gravity.");
	}

	if (!Physics.SetAngularDamping(0) || !Physics.SetAngularDrag(0)) {
		throw new Error("VPhysics rejected disabling angular resistance.");
	}

	if (!Physics.SetAsleep(false)) {
		throw new Error("VPhysics could not wake the gnome.");
	}

	if (!Physics.ApplyTorqueCenter(g_RotationImpulse)) {
		throw new Error("VPhysics rejected the gnome's angular impulse.");
	}
}

function InitializeSpawnedGnome(unClientIndex, Gnome, unRetriesRemaining) {
	if (g_mapGnomes.get(unClientIndex) !== Gnome) {
		return;
	}

	Gnome.InitializationDelay = null;

	try {
		const Entity = FindOwnedEntity(Gnome);
		if (!Entity) {
			if (g_mapGnomes.get(unClientIndex) === Gnome) {
				RemoveGnome(unClientIndex);
			}

			return;
		}

		const Physics = GetEntityPhysicsObject(Entity);
		if (Physics) {
			InitializeGnomePhysics(Physics);
			return;
		}

		if (unRetriesRemaining === 0) {
			throw new Error("The spawned prop did not expose a VPhysics object.");
		}

		Gnome.InitializationDelay = new Delay(g_flPhysicsRetryDelaySeconds, InitializeSpawnedGnome, [unClientIndex, Gnome, unRetriesRemaining - 1], true);
	} catch (Failure) {
		// Engine callbacks may already have replaced this client's prop.
		if (g_mapGnomes.get(unClientIndex) === Gnome) {
			try {
				RemoveGnome(unClientIndex);
			} catch (CleanupFailure) {
				throw new AggregateError([Failure, CleanupFailure], "Hover Gnome initialization and cleanup failed.");
			}
		}

		LogError(`Hover gnome initialization failed for client ${unClientIndex}: ${Failure}`);
	}
}

function ClearGnomes() {
	const vecCleanupErrors = [];
	for (const unClientIndex of g_mapGnomes.keys()) {
		CollectCleanupFailure(vecCleanupErrors, () => RemoveGnome(unClientIndex));
	}

	g_bModelPrecached = false;

	ThrowCleanupFailures(vecCleanupErrors, "Hover Gnome map cleanup failed.");
}

function SpawnGnome(CurrentPlayer) {
	const unClientIndex = CurrentPlayer.Index;
	const Anchor = FindAnchor(CurrentPlayer);
	if (Anchor === null) {
		SendHint(unClientIndex, "Aim at open ground to place the gnome.");
		return;
	}

	if (!g_bModelPrecached) {
		if (!DoesFileExist(g_strModelPath) || !(PrecacheModel(g_strModelPath, true) > 0)) {
			SendHint(unClientIndex, "This server does not have the gnome model.");
			return;
		}

		g_bModelPrecached = true;
	}

	const Entity = CreateEntityByClassName(g_strEntityClassName);
	if (!Entity?.Valid) {
		throw new Error("Could not create prop_physics.");
	}

	let Gnome;

	try {
		if (!SetEntityKeyValue(Entity, "model", g_strModelPath) || !SetEntityKeyValue(Entity, "origin", Anchor)
			|| !DispatchEntitySpawn(Entity) || !Entity.Valid || (Entity.HandleValue === -1)) {
			throw new Error("Could not spawn the gnome at the selected position.");
		}

		RemoveGnome(unClientIndex);

		Gnome = { Index: Entity.Index, HandleValue: Entity.HandleValue, InitializationDelay: null };
		g_mapGnomes.set(unClientIndex, Gnome);
	} catch (Failure) {
		try {
			if (Entity.Valid) {
				Entity.RemoveEntity();
			}
		} catch (CleanupFailure) {
			throw new AggregateError([Failure, CleanupFailure], "Hover Gnome spawn and cleanup failed.");
		}

		throw Failure;
	}

	// The registered gnome now owns cleanup if physics initialization fails.
	InitializeSpawnedGnome(unClientIndex, Gnome, g_unPhysicsLookupAttempts);
}

function HandleGnomeCommand(Payload) {
	const Invocation = new Command(Payload);
	try {
		const CurrentPlayer = Player(Invocation.Index);
		if (CurrentPlayer.Connected && !CurrentPlayer.Dead) {
			SpawnGnome(CurrentPlayer);
		}
	} catch (Failure) {
		LogError(`Hover gnome failed for client ${Invocation.Index}: ${Failure}`);
	}

	return Invocation.Name.startsWith("/") ? BLOCK : CONTINUE;
}

function Load() {
	for (const strTrigger of g_vecTriggers) {
		if (!RegisterCommand(strTrigger, HandleGnomeCommand)) {
			throw new Error(`Could not register ${strTrigger}.`);
		}

		g_setRegisteredTriggers.add(strTrigger);
	}

	for (const [Register, Callback] of [
		[RegisterClientDisconnectListener, RemoveGnome],
		[RegisterLevelShutdownListener, ClearGnomes],
	]) {
		const Subscription = Register(Callback);
		if (!Subscription) {
			throw new Error("Could not register a gnome cleanup listener.");
		}

		g_vecSubscriptions.push(Subscription);
	}
}

function Unload() {
	const vecCleanupErrors = [];
	for (const strTrigger of g_setRegisteredTriggers) {
		CollectCleanupFailure(vecCleanupErrors, () => {
			UnregisterCommand(strTrigger, HandleGnomeCommand);
			g_setRegisteredTriggers.delete(strTrigger);
		});
	}

	for (const Subscription of g_vecSubscriptions.splice(0)) {
		CollectCleanupFailure(vecCleanupErrors, () => Subscription.DisposeListener());
	}

	CollectCleanupFailure(vecCleanupErrors, ClearGnomes);

	ThrowCleanupFailures(vecCleanupErrors, "Hover Gnome unload failed.");
}

module.exports = { Load, Unload };
