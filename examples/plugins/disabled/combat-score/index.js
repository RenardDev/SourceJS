"use strict";

const { LogWarning } = require("core/logger");
const { GetConVar } = require("cvars");
const { TemporaryEntity } = require("effects");
const { PrecacheModel } = require("engines/precache");
const { GetAttachment } = require("entities/animation");
const { CallEntityInputFunction } = require("entities/datamaps");
const { GetNativeEntityByIndex } = require("entities/entity");
const { CreateEntityByClassName, DispatchEntitySpawn, SetEntityKeyValue } = require("entities/factories");
const { RegisterEventListener, UnregisterEventListener } = require("events/listener");
const { DoesFileExist, MountVPK, UnmountVPK } = require("filesystem");
const { RegisterLevelShutdownListener, RegisterServerActivateListener, RegisterTickListener } = require("listeners");
const { Delay } = require("listeners/tick");
const { ConvertQAngleToVectors, ConvertVectorToQAngle } = require("mathlib");
const { FromUserID, GetViewVector } = require("players");
const { AddDownloadable, UntrackDownloadable } = require("stringtables");
const { BuildDigitLayout } = require("./score");

const g_strModelDirectory = "models/sourcejs/combat_score";
const g_strMaterialDirectory = "materials/models/sourcejs/combat_score";
const g_strArchive = "data/sourcejs_combat_score.vpk";
const g_vecModelExtensions = Object.freeze([".mdl", ".vvd", ".dx90.vtx", ".phy"]);
const g_strSpineAttachment = "spine";
const g_flRefreshSeconds = 0.10;
const g_flDisplaySeconds = 3;
const g_flDebrisSeconds = 4;
const g_DigitAngles = Object.freeze({ Pitch: 0, Yaw: 270, Roll: 0 });
const g_ZeroVector = Object.freeze({ X: 0, Y: 0, Z: 0 });

const g_vecModelNames = [];
for (let unDigit = 0; unDigit < 10; unDigit++) {
	g_vecModelNames.push(`${g_strModelDirectory}/digit_${unDigit}.mdl`);
}

const g_vecFiles = [
	...g_vecModelNames.flatMap((strModel) => g_vecModelExtensions.map((strExtension) => strModel.slice(0, -4) + strExtension)),
	`${g_strMaterialDirectory}/digit.vmt`,
	`${g_strMaterialDirectory}/digit.vtf`,
];

const g_mapDamageTotals = new Map();
const g_setPendingDisplayUserIDs = new Set();
const g_mapDisplays = new Map();
const g_mapEventListeners = new Map();
const g_setDownloads = new Set();
const g_vecSubscriptions = [];
let g_vecModelIndices = [];
let g_FlushDelay = null;
let g_bReportedDisplayFailure = false;
let g_bVPKMounted = false;

function RegisterFastDownloads() {
	// Without a FastDL URL, clients load these files from a locally installed VPK.
	const strDownloadURL = GetConVar("sv_downloadurl");
	if ((typeof strDownloadURL !== "string") || !/^https?:\/\/[^/\s]+/i.test(strDownloadURL.trim())) {
		return;
	}

	for (const strFilePath of g_vecFiles) {
		if (AddDownloadable(strFilePath) >= 0) {
			g_setDownloads.add(strFilePath);
		}
	}
}

function PrepareMap() {
	if (g_vecModelIndices.length > 0) {
		return;
	}

	const vecModelIndices = g_vecModelNames.map((strModel) => PrecacheModel(strModel, true));
	if (vecModelIndices.some((nModelIndex) => nModelIndex <= 0)) {
		throw new Error("Combat Score could not precache its digit models.");
	}

	RegisterFastDownloads();
	g_vecModelIndices = vecModelIndices;
}

function GetSpinePose(CurrentPlayer) {
	const Forward = GetViewVector(CurrentPlayer);
	const flYaw = (Math.atan2(Forward.Y, Forward.X) * 180) / Math.PI;
	const Attachment = GetAttachment(CurrentPlayer, g_strSpineAttachment);
	if (!Attachment?.Position) {
		throw new Error("Combat Score could not resolve the spine attachment.");
	}

	const PlayerEntity = GetNativeEntityByIndex(CurrentPlayer.Index);
	if (PlayerEntity === null) {
		throw new Error("Combat Score could not resolve the player entity for the spine pose.");
	}

	const ParentAngles = PlayerEntity.GetEntityDataMapPropertyVector("m_angAbsRotation");

	return { Position: Attachment.Position, Yaw: flYaw, Transform: Attachment.Transform, ParentAngles };
}

function RebaseWorldDirection(Direction, vecAttachmentMatrix, ParentBasis) {
	const ProjectColumn = (unColumn) => (vecAttachmentMatrix[0][unColumn] * Direction.X)
		+ (vecAttachmentMatrix[1][unColumn] * Direction.Y) + (vecAttachmentMatrix[2][unColumn] * Direction.Z);
	const flForward = ProjectColumn(0);
	const flLeft = ProjectColumn(1);
	const flUp = ProjectColumn(2);

	return {
		X: (ParentBasis.Forward.X * flForward) - (ParentBasis.Right.X * flLeft) + (ParentBasis.Up.X * flUp),
		Y: (ParentBasis.Forward.Y * flForward) - (ParentBasis.Right.Y * flLeft) + (ParentBasis.Up.Y * flUp),
		Z: (ParentBasis.Forward.Z * flForward) - (ParentBasis.Right.Z * flLeft) + (ParentBasis.Up.Z * flUp),
	};
}

function BuildDisplayPose(CurrentPlayer, unTotal) {
	const Spine = GetSpinePose(CurrentPlayer);
	const vecLayout = BuildDigitLayout(unTotal, Spine.Position, Spine.Yaw);
	const WorldAngles = { Pitch: g_DigitAngles.Pitch, Yaw: (vecLayout[0].Yaw + g_DigitAngles.Yaw) % 360, Roll: g_DigitAngles.Roll };

	// The server's angles key converts through the player root, but clients compose with the attachment.
	const vecAttachmentMatrix = Spine.Transform.ConvertMatrixToArray();
	const ParentBasis = ConvertQAngleToVectors(Spine.ParentAngles);
	const DesiredBasis = ConvertQAngleToVectors(WorldAngles);
	const Forward = RebaseWorldDirection(DesiredBasis.Forward, vecAttachmentMatrix, ParentBasis);
	const Up = RebaseWorldDirection(DesiredBasis.Up, vecAttachmentMatrix, ParentBasis);
	const KeyValueAngles = ConvertVectorToQAngle(Forward, Up);

	return { Layout: vecLayout, WorldAngles, KeyValueAngles: `${KeyValueAngles.X} ${KeyValueAngles.Y} ${KeyValueAngles.Z}` };
}

function ResolveDigit(Identity) {
	const Entity = GetNativeEntityByIndex(Identity.Index);

	return (Entity?.Valid && (Entity.HandleValue === Identity.HandleValue)) ? Entity : null;
}

function RemoveDisplay(nUserID) {
	const Display = g_mapDisplays.get(nUserID);
	if (!Display) {
		return;
	}

	g_mapDisplays.delete(nUserID);

	const vecCleanupErrors = [];
	try {
		Display.DropDelay?.DisposeDelay();
	} catch (Failure) {
		vecCleanupErrors.push(Failure);
	}

	for (const Identity of Display.Digits) {
		try {
			ResolveDigit(Identity)?.RemoveEntity();
		} catch (Failure) {
			vecCleanupErrors.push(Failure);
		}
	}

	if (vecCleanupErrors.length === 1) {
		throw vecCleanupErrors[0];
	}

	if (vecCleanupErrors.length > 1) {
		throw new AggregateError(vecCleanupErrors, "Combat Score display cleanup failed.");
	}
}

function SetDigitPose(Entity, Entry, strAngles) {
	if (!SetEntityKeyValue(Entity, "origin", Entry.Position) || !SetEntityKeyValue(Entity, "angles", strAngles)) {
		throw new Error("Combat Score could not set the digit pose.");
	}
}

function SpawnDigit(CurrentPlayer, Entry, Pose) {
	const strModelName = g_vecModelNames[Entry.Digit];
	const Entity = CreateEntityByClassName("prop_dynamic_override");
	if (!Entity?.Valid) {
		throw new Error("Combat Score could not create a display digit.");
	}

	try {
		if (!SetEntityKeyValue(Entity, "model", strModelName) || !SetEntityKeyValue(Entity, "solid", "0")) {
			throw new Error("Combat Score could not configure a display digit.");
		}

		SetDigitPose(Entity, Entry, `${Pose.WorldAngles.Pitch} ${Pose.WorldAngles.Yaw} ${Pose.WorldAngles.Roll}`);

		if (!DispatchEntitySpawn(Entity) || !Entity.Valid || (Entity.HandleValue === -1)) {
			throw new Error("Combat Score could not spawn a display digit.");
		}

		if (!CallEntityInputFunction(Entity, "SetParent", "!activator", CurrentPlayer)
			|| !CallEntityInputFunction(Entity, "SetParentAttachment", g_strSpineAttachment, CurrentPlayer)) {
			throw new Error("Combat Score could not attach a display digit to the spine.");
		}

		// The input snaps to spine before applying the offset and counter-rotation.
		SetDigitPose(Entity, Entry, Pose.KeyValueAngles);

		return { Index: Entity.Index, HandleValue: Entity.HandleValue, Digit: Entry.Digit };
	} catch (Failure) {
		try {
			if (Entity.Valid) {
				Entity.RemoveEntity();
			}
		} catch (CleanupFailure) {
			throw new AggregateError([Failure, CleanupFailure], "Combat Score digit creation and cleanup failed.");
		}

		throw Failure;
	}
}

function DropDigit(Identity, WorldAngles) {
	const Entity = ResolveDigit(Identity);
	if (!Entity) {
		return;
	}

	CallEntityInputFunction(Entity, "ClearParent");
	const Origin = Entity.GetEntityDataMapPropertyVector("m_vecAbsOrigin");
	const Drop = new TemporaryEntity("breakmodel", {
		LifeTime: g_flDebrisSeconds,
		Count: 1,
		ModelIndex: g_vecModelIndices[Identity.Digit],
		Origin,
		Size: g_ZeroVector,
		Velocity: g_ZeroVector,
	});
	for (const [unAxis, strAxis, flAngle] of [[0, "x", WorldAngles.Pitch], [1, "y", WorldAngles.Yaw], [2, "z", WorldAngles.Roll]]) {
		const Property = Drop.Template.FindTemporaryEntityProperty(`m_angRotation[${unAxis}]`)
			?? Drop.Template.FindTemporaryEntityProperty(`m_angRotation.${strAxis}`);
		if (Property) {
			Drop.SetTemporaryEntityProperty(Property.Path, flAngle);
		}
	}

	Drop.CreateTemporaryEntity();
}

function ReportDisplayFailure(Failure) {
	if (!g_bReportedDisplayFailure) {
		LogWarning(`Combat Score display failed: ${Failure}`);
		g_bReportedDisplayFailure = true;
	}
}

function DropDisplay(nUserID, Display) {
	if (g_mapDisplays.get(nUserID) !== Display) {
		return;
	}

	try {
		for (const Identity of Display.Digits) {
			DropDigit(Identity, Display.WorldAngles);
		}
	} catch (Failure) {
		ReportDisplayFailure(Failure);
	} finally {
		// Engine callbacks during a drop can replace this display.
		if (g_mapDisplays.get(nUserID) === Display) {
			RemoveDisplay(nUserID);
		}
	}
}

function UpdateDisplays() {
	if (g_mapDisplays.size === 0) {
		return;
	}

	for (const [nUserID, Display] of g_mapDisplays) {
		try {
			const CurrentPlayer = FromUserID(nUserID);
			if (!CurrentPlayer?.Connected) {
				RemoveDisplay(nUserID);
				continue;
			}

			if (CurrentPlayer.Dead) {
				continue;
			}

			const Pose = BuildDisplayPose(CurrentPlayer, Display.Total);
			for (const [unIndex, Identity] of Display.Digits.entries()) {
				const Entity = ResolveDigit(Identity);
				if (!Entity) {
					RemoveDisplay(nUserID);
					break;
				}

				SetDigitPose(Entity, Pose.Layout[unIndex], Pose.KeyValueAngles);
			}

			Display.WorldAngles = Pose.WorldAngles;
		} catch (Failure) {
			ReportDisplayFailure(Failure);
			RemoveDisplay(nUserID);
		}
	}
}

function ShowScore(nUserID, CurrentPlayer, unTotal) {
	PrepareMap();
	const Pose = BuildDisplayPose(CurrentPlayer, unTotal);
	RemoveDisplay(nUserID);

	const Display = { Digits: [], DropDelay: null, Total: unTotal, WorldAngles: Pose.WorldAngles };
	g_mapDisplays.set(nUserID, Display);

	try {
		for (const Entry of Pose.Layout) {
			Display.Digits.push(SpawnDigit(CurrentPlayer, Entry, Pose));
		}

		Display.DropDelay = new Delay(g_flDisplaySeconds, DropDisplay, [nUserID, Display], true);
	} catch (Failure) {
		try {
			RemoveDisplay(nUserID);
		} catch (CleanupFailure) {
			throw new AggregateError([Failure, CleanupFailure], "Combat Score display creation and cleanup failed.");
		}

		throw Failure;
	}
}

function FlushDamageDisplays() {
	g_FlushDelay = null;
	const vecPendingUserIDs = [...g_setPendingDisplayUserIDs];
	g_setPendingDisplayUserIDs.clear();

	for (const nUserID of vecPendingUserIDs) {
		try {
			const CurrentPlayer = FromUserID(nUserID);
			if (!CurrentPlayer?.Connected || CurrentPlayer.Dead) {
				continue;
			}

			const unTotalDamage = g_mapDamageTotals.get(nUserID);
			if (unTotalDamage !== undefined) {
				ShowScore(nUserID, CurrentPlayer, unTotalDamage);
			}
		} catch (Failure) {
			ReportDisplayFailure(Failure);
		}
	}
}

function RecordDamage(Event, strDamageKey) {
	const nReportedDamage = Event.GetEventInteger(strDamageKey, 0);
	if (!Number.isSafeInteger(nReportedDamage) || (nReportedDamage <= 0)) {
		return;
	}

	const nAttackerUserID = Event.GetEventInteger("attacker", 0);
	if (nAttackerUserID <= 0) {
		return;
	}

	const nVictimUserID = Event.GetEventInteger("userid", 0);
	if ((nVictimUserID === nAttackerUserID) || ((nVictimUserID <= 0) && (Event.GetEventInteger("entityid", 0) <= 0))) {
		return;
	}

	if (!FromUserID(nAttackerUserID)?.Connected) {
		return;
	}

	const unTotalDamage = (g_mapDamageTotals.get(nAttackerUserID) ?? 0n) + BigInt(nReportedDamage);
	g_mapDamageTotals.set(nAttackerUserID, unTotalDamage);
	g_setPendingDisplayUserIDs.add(nAttackerUserID);
	g_FlushDelay ??= new Delay(g_flRefreshSeconds, FlushDamageDisplays, [], true);
}

function HandlePlayerHurt(Event) {
	RecordDamage(Event, "dmg_health");
}

function HandlePlayerDeath(Event) {
	const nUserID = Event.GetEventInteger("userid", 0);
	if (nUserID > 0) {
		RemoveDisplay(nUserID);
	}
}

function HandleInfectedHurt(Event) {
	RecordDamage(Event, "amount");
}

function HandleDisconnect(Event) {
	const nUserID = Event.GetEventInteger("userid", 0);
	g_setPendingDisplayUserIDs.delete(nUserID);
	g_mapDamageTotals.delete(nUserID);
	RemoveDisplay(nUserID);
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

function ClearMap() {
	const vecCleanupErrors = [];
	CollectCleanupFailure(vecCleanupErrors, () => {
		g_FlushDelay?.DisposeDelay();
		g_FlushDelay = null;
	});

	g_setPendingDisplayUserIDs.clear();

	for (const nUserID of g_mapDisplays.keys()) {
		CollectCleanupFailure(vecCleanupErrors, () => RemoveDisplay(nUserID));
	}

	for (const strFilePath of g_setDownloads) {
		CollectCleanupFailure(vecCleanupErrors, () => {
			UntrackDownloadable(strFilePath);
			g_setDownloads.delete(strFilePath);
		});
	}

	g_vecModelIndices = [];
	g_bReportedDisplayFailure = false;

	ThrowCleanupFailures(vecCleanupErrors, "Combat Score map cleanup failed.");
}

function Unload() {
	const vecCleanupErrors = [];

	for (const [strEventName, Callback] of g_mapEventListeners) {
		CollectCleanupFailure(vecCleanupErrors, () => {
			UnregisterEventListener(strEventName, Callback);
			g_mapEventListeners.delete(strEventName);
		});
	}

	for (const Subscription of g_vecSubscriptions.splice(0)) {
		CollectCleanupFailure(vecCleanupErrors, () => Subscription.DisposeListener());
	}

	CollectCleanupFailure(vecCleanupErrors, ClearMap);
	g_mapDamageTotals.clear();

	if (g_bVPKMounted) {
		CollectCleanupFailure(vecCleanupErrors, () => {
			if (!UnmountVPK(g_strArchive)) {
				LogWarning(`Combat Score could not unmount ${g_strArchive}.`);
			}

			g_bVPKMounted = false;
		});
	}

	ThrowCleanupFailures(vecCleanupErrors, "Combat Score unload failed.");
}

function Load() {
	if ((typeof MountVPK !== "function") || !MountVPK(g_strArchive)) {
		throw new Error(`Combat Score could not mount ${g_strArchive}. Check the archive and the SourceJS build.`);
	}

	g_bVPKMounted = true;

	try {
		const strMissingFilePath = g_vecFiles.find((strFilePath) => !DoesFileExist(strFilePath));
		if (strMissingFilePath) {
			throw new Error(`Combat Score cannot read ${strMissingFilePath} after mounting ${g_strArchive}.`);
		}

		for (const [strEventName, Callback, bRequired] of [
			["player_hurt", HandlePlayerHurt, true],
			["player_death", HandlePlayerDeath, true],
			["player_disconnect", HandleDisconnect, true],
			["infected_hurt", HandleInfectedHurt, false],
		]) {
			if (RegisterEventListener(strEventName, Callback)) {
				g_mapEventListeners.set(strEventName, Callback);
			} else if (bRequired) {
				throw new Error(`Combat Score could not subscribe to ${strEventName}.`);
			}
		}

		for (const [Register, Callback] of [
			[RegisterLevelShutdownListener, ClearMap],
			[RegisterServerActivateListener, PrepareMap],
			[RegisterTickListener, UpdateDisplays],
		]) {
			const Subscription = Register(Callback);
			if (!Subscription) {
				throw new Error("Combat Score could not register a runtime listener.");
			}

			g_vecSubscriptions.push(Subscription);
		}
	} catch (Failure) {
		try {
			Unload();
		} catch (CleanupFailure) {
			throw new AggregateError([Failure, CleanupFailure], "Combat Score load and rollback failed.");
		}

		throw Failure;
	}
}

module.exports = { Load, Unload };
