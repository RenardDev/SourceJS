"use strict";

const { RegisterCommand, UnregisterCommand } = require("commands/server");
const { LogInfo, LogWarning } = require("core/logger");
const { CreateTemporaryEntity } = require("effects");
const { PrecacheModel } = require("engines/precache");
const { ContentMasks, TraceRay } = require("engines/trace");
const { RegisterClientDisconnectListener, RegisterLevelShutdownListener, RegisterPlayerRunCommandListener } = require("listeners");
const { Repeat } = require("listeners/tick");
const { ConvertQAngleToVectors } = require("mathlib");
const { GetEyeLocation, Player } = require("players");

const g_strStatusCommand = "sjs_view_angle_ray_status";
const g_strBeamMaterial = "materials/sprites/laserbeam.vmt";
const g_flRefreshSeconds = 0.10;
const g_flBeamLifeSeconds = 0.2;
const g_flTraceRange = 4096;
const g_flBeamStartDistance = 12;
const g_flBeamDownOffset = 6;
const g_flBeamWidth = 1.5;
const g_BeamColor = Object.freeze({ Red: 80, Green: 230, Blue: 255, Alpha: 255 });

const g_mapPendingAngles = new Map();
const g_vecSubscriptions = [];
const g_Status = { Callbacks: 0, HumanCallbacks: 0, Samples: 0, BeamsAccepted: 0, BeamsRejected: 0 };
let g_BeamTask = null;
let g_nBeamModelIndex = 0;
let g_bReportedFailure = false;
let g_bStatusCommandRegistered = false;

function PrePlayerRunCommand(CurrentPlayer, UserCommand) {
	++g_Status.Callbacks;

	if (CurrentPlayer?.FakeClient === false) {
		++g_Status.HumanCallbacks;
	}

	if (!CurrentPlayer?.Connected || CurrentPlayer.FakeClient || CurrentPlayer.Dead) {
		return;
	}

	const nClientIndex = CurrentPlayer.Index;
	const nUserID = CurrentPlayer.UserID;
	const Angles = UserCommand?.ViewAngles;
	if (!Number.isSafeInteger(nClientIndex) || (nClientIndex <= 0)
		|| !Number.isSafeInteger(nUserID) || (nUserID <= 0)
		|| !Angles || !Number.isFinite(Angles.Pitch) || !Number.isFinite(Angles.Yaw) || !Number.isFinite(Angles.Roll)) {
		return;
	}

	// Keep only detached angles and the connection identity beyond the hook.
	g_mapPendingAngles.set(nClientIndex, {
		UserID: nUserID,
		Angles: { Pitch: Angles.Pitch, Yaw: Angles.Yaw, Roll: Angles.Roll },
	});
	++g_Status.Samples;
}

function HandleClientDisconnect(nClientIndex) {
	g_mapPendingAngles.delete(nClientIndex);
}

function HandleLevelShutdown() {
	g_mapPendingAngles.clear();
	g_nBeamModelIndex = 0;
	g_bReportedFailure = false;
	g_Status.Callbacks = 0;
	g_Status.HumanCallbacks = 0;
	g_Status.Samples = 0;
	g_Status.BeamsAccepted = 0;
	g_Status.BeamsRejected = 0;
}

function GetOrPrecacheBeamModelIndex() {
	if (g_nBeamModelIndex === 0) {
		const nBeamModelIndex = PrecacheModel(g_strBeamMaterial, true);
		if (!Number.isInteger(nBeamModelIndex) || (nBeamModelIndex <= 0)) {
			throw new Error(`Could not precache "${g_strBeamMaterial}".`);
		}

		g_nBeamModelIndex = nBeamModelIndex;
	}

	return g_nBeamModelIndex;
}

function DrawViewRay(CurrentPlayer, Angles) {
	const Start = GetEyeLocation(CurrentPlayer);
	const Basis = ConvertQAngleToVectors(Angles);
	const End = {
		X: Start.X + (Basis.Forward.X * g_flTraceRange),
		Y: Start.Y + (Basis.Forward.Y * g_flTraceRange),
		Z: Start.Z + (Basis.Forward.Z * g_flTraceRange),
	};
	const Trace = TraceRay({ Start, End }, ContentMasks.Solid, [CurrentPlayer.Index]);
	if (!Trace?.EndPosition || Trace.StartSolid || Trace.AllSolid
		|| ((Trace.Fraction * g_flTraceRange) <= g_flBeamStartDistance)) {
		return;
	}

	// Start the visual just below the view so the owner can see the beam in first person.
	const StartPoint = {
		X: Start.X + (Basis.Forward.X * g_flBeamStartDistance) - (Basis.Up.X * g_flBeamDownOffset),
		Y: Start.Y + (Basis.Forward.Y * g_flBeamStartDistance) - (Basis.Up.Y * g_flBeamDownOffset),
		Z: Start.Z + (Basis.Forward.Z * g_flBeamStartDistance) - (Basis.Up.Z * g_flBeamDownOffset),
	};
	const bAccepted = CreateTemporaryEntity("BeamPoints", {
		StartPoint,
		EndPoint: Trace.EndPosition,
		Model: GetOrPrecacheBeamModelIndex(),
		Halo: 0,
		LifeTime: g_flBeamLifeSeconds,
		StartWidth: g_flBeamWidth,
		EndWidth: g_flBeamWidth,
		FadeLength: 0,
		Amplitude: 0,
		Speed: 0,
		Color: g_BeamColor,
	}, [CurrentPlayer.Index]);
	if (bAccepted) {
		++g_Status.BeamsAccepted;
	} else {
		++g_Status.BeamsRejected;
	}
}

function DrawPendingRays() {
	const vecSamples = [...g_mapPendingAngles];
	g_mapPendingAngles.clear();

	for (const [nClientIndex, Sample] of vecSamples) {
		try {
			const CurrentPlayer = Player(nClientIndex);
			if (CurrentPlayer?.Connected && !CurrentPlayer.FakeClient && !CurrentPlayer.Dead && (CurrentPlayer.UserID === Sample.UserID)) {
				DrawViewRay(CurrentPlayer, Sample.Angles);
			}
		} catch (Failure) {
			if (!g_bReportedFailure) {
				LogWarning(`View Angle Ray could not draw the beam: ${Failure}`);
				g_bReportedFailure = true;
			}
		}
	}
}

function ShowViewAngleRayStatus() {
	LogInfo(`View Angle Ray: Callbacks=${g_Status.Callbacks} HumanCallbacks=${g_Status.HumanCallbacks} Samples=${g_Status.Samples} BeamsAccepted=${g_Status.BeamsAccepted} BeamsRejected=${g_Status.BeamsRejected}`);
}

function Unload() {
	const vecCleanupErrors = [];
	const AttemptCleanup = (Cleanup) => {
		try {
			Cleanup();
		} catch (Failure) {
			vecCleanupErrors.push(Failure);
		}
	};

	if (g_bStatusCommandRegistered) {
		AttemptCleanup(() => {
			UnregisterCommand(g_strStatusCommand, ShowViewAngleRayStatus);
			g_bStatusCommandRegistered = false;
		});
	}

	AttemptCleanup(() => {
		g_BeamTask?.DisposeRepeat();
		g_BeamTask = null;
	});

	for (const Subscription of g_vecSubscriptions.splice(0)) {
		AttemptCleanup(() => Subscription.DisposeListener());
	}

	HandleLevelShutdown();

	if (vecCleanupErrors.length === 1) {
		throw vecCleanupErrors[0];
	}

	if (vecCleanupErrors.length > 1) {
		throw new AggregateError(vecCleanupErrors, "View Angle Ray unload failed.");
	}
}

function Load() {
	try {
		g_bStatusCommandRegistered = RegisterCommand(g_strStatusCommand, ShowViewAngleRayStatus);
		if (!g_bStatusCommandRegistered) {
			throw new Error("View Angle Ray could not register its status command.");
		}

		for (const [Register, Callback] of [
			[RegisterPlayerRunCommandListener, PrePlayerRunCommand],
			[RegisterClientDisconnectListener, HandleClientDisconnect],
			[RegisterLevelShutdownListener, HandleLevelShutdown],
		]) {
			const Subscription = Register(Callback);
			if (!Subscription) {
				throw new Error("View Angle Ray could not register a listener.");
			}

			g_vecSubscriptions.push(Subscription);
		}

		g_BeamTask = new Repeat(DrawPendingRays);
		if (!g_BeamTask.StartRepeat(g_flRefreshSeconds)) {
			throw new Error("View Angle Ray could not start its beam timer.");
		}
	} catch (Failure) {
		try {
			Unload();
		} catch (CleanupFailure) {
			throw new AggregateError([Failure, CleanupFailure], "View Angle Ray load and rollback failed.");
		}

		throw Failure;
	}
}

module.exports = { Load, Unload };
