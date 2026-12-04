"use strict";

const { IteratorObject } = require("filters/iterator");
const { GetModule } = require("internal/runtime");
const g_TeamsAPI = require("players/teams");

const g_unMaximumUserID = 2_147_483_647;

const g_NativePlayerFilters = GetModule("filters/players");

function CreateTeamFilter(TeamValue) {
	const nTeamNumber = g_TeamsAPI.GetTeamNumber(TeamValue);

	function IsPlayerInTeam(Player) {
		return Player.Team === nTeamNumber;
	}

	return IsPlayerInTeam;
}

function TokenizePlayerFilterExpression(strFilterExpression) {
	if (typeof strFilterExpression !== "string") {
		throw new TypeError("Player filter expression must be a string.");
	}

	const strExpressionText = strFilterExpression.trim();
	if (strExpressionText.length === 0) {
		throw new SyntaxError("Player filter expression must not be empty.");
	}

	const PlayerFilterTokenPattern = /\s*(\d+|[A-Za-z_][A-Za-z0-9_]*|\+|-|\(|\))/y;
	const vecPlayerFilterTokens = [];
	let unCharacterIndex = 0;

	while (unCharacterIndex < strExpressionText.length) {
		PlayerFilterTokenPattern.lastIndex = unCharacterIndex;
		const vecPlayerFilterTokenMatch = PlayerFilterTokenPattern.exec(strExpressionText);
		if (!vecPlayerFilterTokenMatch) {
			throw new SyntaxError(`Invalid filter expression near '${strExpressionText.slice(unCharacterIndex)}'.`);
		}

		vecPlayerFilterTokens.push(vecPlayerFilterTokenMatch[1]);
		unCharacterIndex = PlayerFilterTokenPattern.lastIndex;
	}

	return vecPlayerFilterTokens;
}

function ResolvePlayerIndex(Player) {
	const unPlayerIndex = Player?.Index;
	if (!Number.isSafeInteger(unPlayerIndex) || (unPlayerIndex < 0)) {
		throw new TypeError("Player filter values must expose a non-negative safe integer Index property.");
	}

	return unPlayerIndex;
}

function UnionPlayerSets(setLeftPlayers, setRightPlayers) {
	const mapPlayersByIndex = new Map();
	for (const LeftPlayer of setLeftPlayers) {
		mapPlayersByIndex.set(ResolvePlayerIndex(LeftPlayer), LeftPlayer);
	}

	for (const RightPlayer of setRightPlayers) {
		mapPlayersByIndex.set(ResolvePlayerIndex(RightPlayer), RightPlayer);
	}

	return new Set(mapPlayersByIndex.values());
}

function SubtractPlayerSets(setLeftPlayers, setRightPlayers) {
	const setRightPlayerIndices = new Set();
	for (const RightPlayer of setRightPlayers) {
		setRightPlayerIndices.add(ResolvePlayerIndex(RightPlayer));
	}

	const mapPlayersByIndex = new Map();
	for (const LeftPlayer of setLeftPlayers) {
		const unPlayerIndex = ResolvePlayerIndex(LeftPlayer);
		if (!setRightPlayerIndices.has(unPlayerIndex)) {
			mapPlayersByIndex.set(unPlayerIndex, LeftPlayer);
		}
	}

	return new Set(mapPlayersByIndex.values());
}

function RequirePlayerFromUserID(unUserID) {
	if (!Number.isSafeInteger(unUserID) || (unUserID < 0)) {
		throw new TypeError("Player filter user IDs must be non-negative safe integers.");
	}

	const MatchPlayerByUserID = (PlayerCandidate) => PlayerCandidate.UserID === unUserID;
	const Player = g_NativePlayerFilters.GetAllPlayers().find(MatchPlayerByUserID);
	if (Player === undefined) {
		throw new RangeError(`Unable to find player for user ID ${unUserID}.`);
	}

	return Player;
}

function ParsePlayerFilterTokens(vecFilterTokens, AvailableFilters) {
	let unTokenIndex = 0;

	function PeekToken() {
		return vecFilterTokens[unTokenIndex] ?? null;
	}

	function ConsumeToken(strExpectedToken = null) {
		const strCurrentToken = vecFilterTokens[unTokenIndex] ?? null;
		if ((strExpectedToken !== null) && (strCurrentToken !== strExpectedToken)) {
			throw new SyntaxError(`Expected '${strExpectedToken}', got '${strCurrentToken ?? "<end>"}'.`);
		}

		unTokenIndex += 1;

		return strCurrentToken;
	}

	function ParsePrimary() {
		const strCurrentToken = PeekToken();
		if ((strCurrentToken === null) || (strCurrentToken === undefined)) {
			throw new SyntaxError("Unexpected end of filter expression.");
		}

		if (strCurrentToken === "(") {
			ConsumeToken("(");
			const setGroupedPlayers = ParseExpression();
			ConsumeToken(")");
			return setGroupedPlayers;
		}

		ConsumeToken();

		if (/^\d+$/.test(strCurrentToken)) {
			const unUserID = Number(strCurrentToken);
			if (!Number.isSafeInteger(unUserID) || (unUserID > g_unMaximumUserID)) {
				throw new RangeError(`Player user ID is outside the supported range: ${strCurrentToken}`);
			}

			return new Set([RequirePlayerFromUserID(unUserID)]);
		}

		const strFilterName = strCurrentToken;
		if ((typeof strFilterName !== "string") || !/^[A-Za-z_][A-Za-z0-9_]*$/.test(strFilterName)) {
			throw new SyntaxError(`Player filter expression contains an invalid primary token: ${strFilterName}`);
		}

		if (!Object.hasOwn(AvailableFilters, strFilterName)) {
			throw new ReferenceError(`Unknown player filter: ${strFilterName}; tokens=${JSON.stringify(vecFilterTokens)}`);
		}

		return AvailableFilters[strFilterName];
	}

	function ParseExpression() {
		let setResolvedPlayers = ParsePrimary();

		while ((PeekToken() === "+") || (PeekToken() === "-")) {
			const strSetOperator = ConsumeToken();
			const setRightPlayers = ParsePrimary();

			if (strSetOperator === "+") {
				setResolvedPlayers = UnionPlayerSets(setResolvedPlayers, setRightPlayers);
			} else {
				setResolvedPlayers = SubtractPlayerSets(setResolvedPlayers, setRightPlayers);
			}
		}

		return setResolvedPlayers;
	}

	const setResolvedPlayers = ParseExpression();
	if (unTokenIndex < vecFilterTokens.length) {
		throw new SyntaxError(`Unexpected token '${vecFilterTokens[unTokenIndex]}'.`);
	}

	return setResolvedPlayers;
}

function IsConnectedPlayer(Player) {
	return Player.Connected;
}

function GetConnectedPlayers() {
	return g_NativePlayerFilters.GetAllPlayers().filter(IsConnectedPlayer);
}

class PlayerIterator extends IteratorObject {
	static Iterator() {
		return g_NativePlayerFilters.GetAllPlayers();
	}
}

function GetDefaultPlayerFilters() {
	return PlayerIterator.DefaultFilters();
}

function RequireAvailableFilters(AvailableFilters) {
	if ((AvailableFilters === null) || (AvailableFilters === undefined)) {
		return GetDefaultPlayerFilters();
	}

	if ((typeof AvailableFilters !== "object") || Array.isArray(AvailableFilters)) {
		throw new TypeError("Available player filters must be an object of iterable player collections.");
	}

	const AvailableFiltersPrototype = Object.getPrototypeOf(AvailableFilters);
	if ((AvailableFiltersPrototype !== null) && (AvailableFiltersPrototype !== Object.prototype)) {
		throw new TypeError("Available player filters must be a plain or null-prototype object.");
	}

	const ValidatedAvailableFilters = Object.create(null);
	for (const strFilterName of Object.keys(AvailableFilters)) {
		if (!/^[A-Za-z_][A-Za-z0-9_]*$/.test(strFilterName)) {
			throw new TypeError(`Invalid player filter name: ${strFilterName}`);
		}

		const PlayerCollection = AvailableFilters[strFilterName];
		const bPlayerCollectionIsMissing = (PlayerCollection === null) || (PlayerCollection === undefined);
		const bPlayerCollectionIsString = typeof PlayerCollection === "string";
		const PlayerIteratorMethod = bPlayerCollectionIsMissing ? null : PlayerCollection[Symbol.iterator];

		if (bPlayerCollectionIsMissing || bPlayerCollectionIsString || (typeof PlayerIteratorMethod !== "function")) {
			throw new TypeError(`Player filter '${strFilterName}' must be an iterable collection.`);
		}

		const itPlayer = PlayerIteratorMethod.call(PlayerCollection);
		const PlayerIterable = {
			[Symbol.iterator]() {
				return itPlayer;
			},
		};

		const mapFilterPlayersByIndex = new Map();
		for (const Player of PlayerIterable) {
			mapFilterPlayersByIndex.set(ResolvePlayerIndex(Player), Player);
		}

		ValidatedAvailableFilters[strFilterName] = new Set(mapFilterPlayersByIndex.values());
	}

	return ValidatedAvailableFilters;
}

function ParsePlayerFilterExpression(strFilterExpression, AvailableFilters = null) {
	return ParsePlayerFilterTokens(TokenizePlayerFilterExpression(strFilterExpression), RequireAvailableFilters(AvailableFilters));
}

function IsPlayerAlwaysValid() {
	return true;
}

function IsBotPlayer(Player) {
	return Player.FakeClient;
}

function IsHumanPlayer(Player) {
	return !Player.FakeClient;
}

function IsAlivePlayer(Player) {
	return !Player.Dead;
}

function IsDeadPlayer(Player) {
	return Player.Dead;
}

PlayerIterator.RegisterFilter("All", IsPlayerAlwaysValid);
PlayerIterator.RegisterFilter("Bot", IsBotPlayer);
PlayerIterator.RegisterFilter("Human", IsHumanPlayer);
PlayerIterator.RegisterFilter("Alive", IsAlivePlayer);
PlayerIterator.RegisterFilter("Dead", IsDeadPlayer);
PlayerIterator.RegisterFilter("Connected", IsConnectedPlayer);

for (const vecTeamEntry of Object.entries(g_TeamsAPI.GetTeamNames())) {
	const strTeamName = vecTeamEntry[0];
	const nTeamNumber = vecTeamEntry[1];
	PlayerIterator.RegisterFilter(strTeamName, CreateTeamFilter(nTeamNumber));
}

Object.assign(g_NativePlayerFilters, {
	PlayerIterator,
	GetConnectedPlayers,
	GetDefaultPlayerFilters,
	ParsePlayerFilterExpression,
});

module.exports = g_NativePlayerFilters;
