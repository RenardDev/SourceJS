"use strict";

const { HasPlayerPermission } = require("auth");
const { CreateConVar, FindConVar } = require("cvars");
const { GetMaximumHumanClients } = require("engines/server");
const { GetAllPlayers } = require("filters/players");
const { GetModule } = require("internal/runtime");
const { Repeat, Delay } = require("listeners/tick");
const { GetPlayerNetChannelInfo, NET_FLOW } = require("netchannel");
const { Translate } = require("./translations");

const { GetPlayer, IsObserver } = GetModule("players");

const g_flAdmissionDelaySeconds = 0.1;
const g_flVisibilityIntervalSeconds = 1;
const g_ReservationMode = Object.freeze({ AdmitWithoutDisplacement: 0, LimitDisplacement: 2 });
const g_KickSelectionMode = Object.freeze({ LongestConnected: 1, Random: 2 });

const g_mapPendingAdmissions = new Map();
const g_mapPendingKicks = new Map();
let g_ReservedSlots = null;
let g_HideSlots = null;
let g_ReserveType = null;
let g_ReserveMaximumAdministrators = null;
let g_ReserveKickType = null;
let g_VisibleCapacity = null;
let g_VisibilityTask = null;
let g_strPreviousVisibleCapacity = null;
let g_strWrittenVisibleCapacity = null;
let g_bMapActive = false;

function HasReservation(unClientIndex) {
	return HasPlayerPermission(unClientIndex, "sourcejs.reservation");
}

function GetPopulation(unExcludedIndex) {
	const unMaximumClients = GetMaximumHumanClients();
	const unReservedSlots = Math.trunc(Number(g_ReservedSlots.Value));
	const unPublicLimit = Math.max(0, unMaximumClients - unReservedSlots);
	const vecHumans = (Number.isInteger(unMaximumClients) && (unMaximumClients > 0) && (unReservedSlots > 0))
		? GetAllPlayers().filter((Player) => Player.Connected && !Player.FakeClient && (Player.Index !== unExcludedIndex))
		: [];

	return { MaximumClients: unMaximumClients, ReservedSlots: unReservedSlots, PublicLimit: unPublicLimit, Humans: vecHumans };
}

function IsReservationEnabled(Population) {
	return Number.isInteger(Population.MaximumClients)
		&& (Population.MaximumClients > 0)
		&& Number.isInteger(Population.ReservedSlots)
		&& (Population.ReservedSlots > 0);
}

function RestoreVisibleCapacity() {
	if (g_strPreviousVisibleCapacity === null) {
		return;
	}

	if (g_VisibleCapacity.Value === g_strWrittenVisibleCapacity) {
		g_VisibleCapacity.Value = g_strPreviousVisibleCapacity;
	}

	g_strPreviousVisibleCapacity = null;
	g_strWrittenVisibleCapacity = null;
}

function UpdateVisibleCapacity(unExcludedIndex = 0) {
	if (!g_bMapActive || !g_VisibleCapacity?.Exists) {
		return;
	}

	if (Number(g_HideSlots.Value) !== 1) {
		RestoreVisibleCapacity();
		return;
	}

	const Population = GetPopulation(unExcludedIndex);
	if (!IsReservationEnabled(Population)) {
		RestoreVisibleCapacity();
		return;
	}

	const strCurrent = g_VisibleCapacity.Value;
	const strCapacity = String(Math.min(Population.MaximumClients, Math.max(Population.PublicLimit, Population.Humans.length)));
	if (strCurrent === strCapacity) {
		return;
	}

	if ((g_strPreviousVisibleCapacity === null) || (strCurrent !== g_strWrittenVisibleCapacity)) {
		g_strPreviousVisibleCapacity = strCurrent;
	}

	g_VisibleCapacity.Value = strCapacity;
	g_strWrittenVisibleCapacity = strCapacity;
}

function GetKickScore(unClientIndex, nKickType) {
	if (nKickType === g_KickSelectionMode.Random) {
		return Math.random();
	}

	try {
		const ChannelInformation = GetPlayerNetChannelInfo(unClientIndex);
		const flScore = (nKickType === g_KickSelectionMode.LongestConnected)
			? ChannelInformation?.TimeConnected
			: ChannelInformation?.GetNetChannelAverageLatency(NET_FLOW.Outgoing);

		return Number.isFinite(flScore) ? flScore : 0;
	} catch {
		// The network channel can disappear while a player is leaving.
		return 0;
	}
}

function SelectKickTarget(vecHumans) {
	const nKickType = Math.trunc(Number(g_ReserveKickType.Value));
	let Target = null;
	let bTargetIsObserver = false;
	let flBestScore = -Infinity;

	for (const Player of vecHumans) {
		const unPlayerIndex = Player.Index;
		if (HasReservation(unPlayerIndex) || HasPlayerPermission(unPlayerIndex, "sourcejs.reskick_immunity")) {
			continue;
		}

		const bObserver = IsObserver(unPlayerIndex) === true;
		const flScore = GetKickScore(unPlayerIndex, nKickType);
		if (!Target || (bObserver && !bTargetIsObserver) || ((bObserver === bTargetIsObserver) && (flScore >= flBestScore))) {
			Target = Player;
			bTargetIsObserver = bObserver;
			flBestScore = flScore;
		}
	}

	return Target;
}

function CheckAdmission(unClientIndex, PendingAdmission) {
	if (!g_bMapActive || (g_mapPendingAdmissions.get(unClientIndex) !== PendingAdmission)) {
		return;
	}

	g_mapPendingAdmissions.delete(unClientIndex);

	const Population = GetPopulation(0);
	const vecHumans = Population.Humans.filter((Player) => g_mapPendingKicks.get(Player.Index) !== Player.UserID);
	const JoiningPlayer = vecHumans.find((Player) => (Player.Index === unClientIndex) && (Player.UserID === PendingAdmission.UserID));
	if (!JoiningPlayer || !IsReservationEnabled(Population) || (vecHumans.length <= Population.PublicLimit)) {
		return;
	}

	const nReserveType = Math.trunc(Number(g_ReserveType.Value));
	const bReservedAccess = HasReservation(unClientIndex);

	if (nReserveType === g_ReservationMode.LimitDisplacement) {
		const unAdministratorCount = vecHumans.filter((Player) => HasReservation(Player.Index)).length;
		if (unAdministratorCount >= Math.trunc(Number(g_ReserveMaximumAdministrators.Value))) {
			return;
		}
	}

	const Target = bReservedAccess
		? ((nReserveType === g_ReservationMode.AdmitWithoutDisplacement) ? null : SelectKickTarget(vecHumans))
		: JoiningPlayer;
	if (!Target) {
		return;
	}

	const CurrentPlayer = GetPlayer(Target.Index);
	if (!CurrentPlayer?.Connected || CurrentPlayer.FakeClient
		|| (CurrentPlayer.UserID !== Target.UserID) || HasReservation(Target.Index)) {
		return;
	}

	g_mapPendingKicks.set(Target.Index, Target.UserID);

	let bKicked = false;

	try {
		bKicked = CurrentPlayer.Kick(Translate(Target.Index, "ReservedSlot", "This slot is reserved for a player with reservation access."));
	} finally {
		if (!bKicked) {
			g_mapPendingKicks.delete(Target.Index);
		}
	}
}

function HandleReservationActive(unClientIndex) {
	UpdateVisibleCapacity();

	if (!g_bMapActive || !(Number(g_ReservedSlots.Value) >= 1)) {
		return;
	}

	const CurrentPlayer = GetPlayer(unClientIndex);
	if (!CurrentPlayer?.Connected || CurrentPlayer.FakeClient || (g_mapPendingKicks.get(unClientIndex) === CurrentPlayer.UserID)) {
		return;
	}

	const unUserID = CurrentPlayer.UserID;
	const PreviousAdmission = g_mapPendingAdmissions.get(unClientIndex);
	if (PreviousAdmission?.UserID === unUserID) {
		return;
	}

	PreviousAdmission?.Delay.DisposeDelay();
	g_mapPendingAdmissions.delete(unClientIndex);

	const Population = GetPopulation(0);
	if (!IsReservationEnabled(Population) || (Population.Humans.length <= Population.PublicLimit)) {
		return;
	}

	const Admission = { UserID: unUserID, Delay: null };
	Admission.Delay = new Delay(g_flAdmissionDelaySeconds, () => CheckAdmission(unClientIndex, Admission), [], true);
	g_mapPendingAdmissions.set(unClientIndex, Admission);
}

function ThrowReservationCleanupFailures(vecFailures, strMessage) {
	if (vecFailures.length === 1) {
		throw vecFailures[0];
	}

	if (vecFailures.length > 1) {
		throw new AggregateError(vecFailures, strMessage);
	}
}

function HandleReservationDisconnect(unClientIndex) {
	const PendingAdmission = g_mapPendingAdmissions.get(unClientIndex);
	g_mapPendingAdmissions.delete(unClientIndex);
	g_mapPendingKicks.delete(unClientIndex);

	const vecFailures = [];
	try {
		PendingAdmission?.Delay.DisposeDelay();
	} catch (Failure) {
		vecFailures.push(Failure);
	}

	try {
		UpdateVisibleCapacity(unClientIndex);
	} catch (Failure) {
		vecFailures.push(Failure);
	}

	ThrowReservationCleanupFailures(vecFailures, "Reserved slot disconnect cleanup failed.");
}

function HandleReservationLevelEnd() {
	g_bMapActive = false;

	const vecPendingAdmissions = Array.from(g_mapPendingAdmissions.values());
	g_mapPendingAdmissions.clear();
	g_mapPendingKicks.clear();

	const vecFailures = [];
	for (const { Delay: DelayInstance } of vecPendingAdmissions) {
		try {
			DelayInstance.DisposeDelay();
		} catch (Failure) {
			vecFailures.push(Failure);
		}
	}

	try {
		RestoreVisibleCapacity();
	} catch (Failure) {
		vecFailures.push(Failure);
	}

	ThrowReservationCleanupFailures(vecFailures, "Reserved slot level cleanup failed.");
}

function HandleReservationServerActivate() {
	g_bMapActive = true;

	UpdateVisibleCapacity();
}

function LoadReservations() {
	const unMaximumConfiguredSlots = 255;

	g_ReservedSlots = CreateConVar("sjs_reserved_slots", "0", "Number of slots reserved for clients with sourcejs.reservation.", 0, 0, unMaximumConfiguredSlots);
	g_HideSlots = CreateConVar("sjs_hide_slots", "0", "Hide unoccupied reserved slots from the server browser.", 0, 0, 1);
	g_ReserveType = CreateConVar("sjs_reserve_type", "0", "Reserved slot policy: 0 admit, 1 make room, 2 make room until the administrator threshold.", 0, 0, g_ReservationMode.LimitDisplacement);
	g_ReserveMaximumAdministrators = CreateConVar("sjs_reserve_maxadmins", "1", "Connected reservation holders at which policy 2 stops reserving slots.", 0, 0, unMaximumConfiguredSlots);
	g_ReserveKickType = CreateConVar("sjs_reserve_kicktype", "0", "Displacement priority: 0 highest outgoing latency, 1 longest connected, 2 random.", 0, 0, g_KickSelectionMode.Random);
	g_VisibleCapacity = FindConVar("sv_visiblemaxplayers");

	g_bMapActive = true;

	if (g_VisibleCapacity?.Exists) {
		// Read configuration changes even on SDKs without native ConVar change events.
		g_VisibilityTask = new Repeat(UpdateVisibleCapacity);
		g_VisibilityTask.StartRepeat(g_flVisibilityIntervalSeconds);
		UpdateVisibleCapacity();
	}
}

function UnloadReservations() {
	const VisibilityTask = g_VisibilityTask;
	g_VisibilityTask = null;

	const vecFailures = [];
	try {
		VisibilityTask?.DisposeRepeat();
	} catch (Failure) {
		vecFailures.push(Failure);
	}

	try {
		HandleReservationLevelEnd();
	} catch (Failure) {
		vecFailures.push(Failure);
	}

	ThrowReservationCleanupFailures(vecFailures, "Reserved slot unload cleanup failed.");
}

module.exports = {
	HandleReservationActive,
	HandleReservationDisconnect,
	HandleReservationLevelEnd,
	HandleReservationServerActivate,
	LoadReservations,
	UnloadReservations,
};
