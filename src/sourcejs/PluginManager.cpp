#include "sourcejs/PluginManager.h"

// C++
#include <cstddef>
#include <cstdlib>
#include <utility>

// STL
#include <algorithm>
#include <cctype>
#include <optional>
#include <string_view>
#include <type_traits>

// Third-party
#include <rapidjson/document.h>
#include <rapidjson/stringbuffer.h>
#include <rapidjson/writer.h>

// Project
#if !defined(SOURCEJS_PLUGIN_MANAGER_TEST_NO_MCP)
#include "sourcejs/Application.h"
#endif
#include "sourcejs/ListenerPayload.h"
#include "sourcejs/LoadPath.h"
#include "sourcejs/Log.h"
#include "sourcejs/ManagerManifest.h"
#include "sourcejs/ManagerState.h"
#include "sourcejs/RuntimePaths.h"
#include "sourcejs/V8Runtime.h"

// ================================================================
// File helpers
// ================================================================

namespace SourceJS {

	namespace {

		struct PluginSelection {
			std::string m_strName;
			bool m_bDisabledDirectory;
		};

		constexpr char kDisabledPluginDirectoryName[] = "disabled";
		constexpr std::string_view kDisabledPluginPrefix = "disabled/";
		constexpr char kDisabledStateKey[] = "Disabled";
		constexpr char kPluginStateFileName[] = "PluginsState.json";

		bool IsDecimalText(std::string const& strText) {
			if (strText.empty()) {
				return false;
			}

			for (auto const& chCharacter : strText) {
				if (!std::isdigit(static_cast<unsigned char>(chCharacter))) {
					return false;
				}
			}

			return true;
		}

		bool IsValidPluginName(std::string const& strName) {
			if (strName.empty() || !std::isalpha(static_cast<unsigned char>(strName.front()))) {
				return false;
			}

			for (std::size_t unCharacterIndex = 1; unCharacterIndex < strName.size(); ++unCharacterIndex) {
				const unsigned char chCharacter = static_cast<unsigned char>(strName[unCharacterIndex]);
				if (!std::isalnum(chCharacter) && (chCharacter != '_') && (chCharacter != '-')) {
					return false;
				}
			}

			return std::isalnum(static_cast<unsigned char>(strName.back())) != 0;
		}

		std::optional<PluginSelection> ParsePluginSelection(std::string const& strSelector) {
			const bool bDisabledDirectory = strSelector.starts_with(kDisabledPluginPrefix);
			std::string strName = bDisabledDirectory ? strSelector.substr(kDisabledPluginPrefix.size()) : strSelector;
			if (!IsValidPluginName(strName) || (strName == kDisabledPluginDirectoryName)) {
				return {};
			}

			return PluginSelection { std::move(strName), bDisabledDirectory };
		}

		std::string GetPluginLoadSelector(std::string const& strName, const bool bDisabledDirectory) {
			return bDisabledDirectory ? (std::string(kDisabledPluginPrefix) + strName) : strName;
		}

		bool ReadPluginDisabledState(std::filesystem::path const& PathState, std::string const& strName, bool& bDisabledOut) {
			rapidjson::Document Document = ReadManagerState(PathState);
			if (!Document.IsObject()) {
				return false;
			}

			auto itEntry = Document.FindMember(strName.c_str());
			if (itEntry == Document.MemberEnd()) {
				bDisabledOut = false;
				return true;
			}

			if (!itEntry->value.IsObject()) {
				return false;
			}

			auto itDisabled = itEntry->value.FindMember(kDisabledStateKey);
			if (itDisabled == itEntry->value.MemberEnd()) {
				bDisabledOut = false;
				return true;
			}

			if (!itDisabled->value.IsBool()) {
				return false;
			}

			bDisabledOut = itDisabled->value.GetBool();

			return true;
		}

		bool WritePluginDisabledState(std::filesystem::path const& PathState, std::string const& strName, const bool bDisabled) {
			rapidjson::Document Document = ReadManagerState(PathState);
			if (!Document.IsObject() || strName.empty()) {
				return false;
			}

			auto itEntry = Document.FindMember(strName.c_str());
			if (itEntry == Document.MemberEnd()) {
				rapidjson::Value Key(strName.c_str(), Document.GetAllocator());
				rapidjson::Value Entry(rapidjson::kObjectType);
				Entry.AddMember(kDisabledStateKey, bDisabled, Document.GetAllocator());
				Document.AddMember(Key, Entry, Document.GetAllocator());

			} else {
				if (!itEntry->value.IsObject()) {
					return false;
				}

				auto itDisabled = itEntry->value.FindMember(kDisabledStateKey);
				if (itDisabled == itEntry->value.MemberEnd()) {
					itEntry->value.AddMember(kDisabledStateKey, bDisabled, Document.GetAllocator());
				} else {
					itDisabled->value.SetBool(bDisabled);
				}
			}

			return WriteManagerState(PathState, Document);
		}

	} // namespace

	// ----------------------------------------------------------------
	// PluginManager
	// ----------------------------------------------------------------

	PluginManager::PluginManager() {
		m_pRuntimePaths = nullptr;
		m_pRuntime = nullptr;
	}

	void PluginManager::Initialize(RuntimePaths const* const pRuntimePaths, V8Runtime* const pRuntime) {
		m_pRuntimePaths = pRuntimePaths;
		m_pRuntime = pRuntime;

		LoadAll();
	}

	void PluginManager::Shutdown() {
		UnloadAll();

		m_vecPlugins.clear();

		m_pRuntime = nullptr;
		m_pRuntimePaths = nullptr;
	}

	void PluginManager::Refresh() {
		LoadAll();
	}

	void PluginManager::LoadAll() {
		std::vector<std::string> const vecPluginNames = DiscoverNames();
		for (auto const& strPluginName : vecPluginNames) {
			// Continue after a false result; C++ exceptions still propagate.
			LoadWithPolicy(strPluginName, true);
		}
	}

	bool PluginManager::Load(std::string const& strSelector) {
		return LoadWithPolicy(strSelector, false);
	}

	bool PluginManager::LoadWithPolicy(std::string const& strSelector, const bool bAutoloadOnly) {
		if (IsDecimalText(strSelector)) {
			LogWarning("Plugin load expects a plugin name, not an index: %s", strSelector.c_str());
			return false;
		}

		auto Selection = ParsePluginSelection(strSelector);
		if (!Selection || (bAutoloadOnly && Selection->m_bDisabledDirectory)) {
			LogWarning("Invalid plugin name: %s", strSelector.c_str());
			return false;
		}

		std::string const& strName = Selection->m_strName;
		auto* const pLoadedPlugin = ResolveByName(strName);
		if (pLoadedPlugin) {
			if (pLoadedPlugin->m_bDisabledDirectory != Selection->m_bDisabledDirectory) {
				if (!bAutoloadOnly) {
					LogWarning("Unload the loaded copy of plugin before selecting a different directory: %s", strName.c_str());
				}

				return false;
			}

			if (!bAutoloadOnly || pLoadedPlugin->m_bAutoLoad) {
				LogInfo("Plugin already loaded: %s", pLoadedPlugin->m_strName.c_str());
			}

			return true;
		}

		PluginRecord NewPluginRecord {};
		if (!BuildRecord(strName, Selection->m_bDisabledDirectory, NewPluginRecord)) {
			LogWarning("Plugin not found: %s", strSelector.c_str());
			return false;
		}

		if (bAutoloadOnly && (!NewPluginRecord.m_bAutoLoad || !NewPluginRecord.m_bEnabled)) {
			return false;
		}

		auto* const pRuntime = m_pRuntime;
		auto const* const pRuntimePaths = m_pRuntimePaths;
		if (!pRuntime || !pRuntimePaths) {
			return false;
		}

		ListenerPayloadBuilder LoadingPayloadBuilder {};
		LoadingPayloadBuilder.AddString(NewPluginRecord.m_strName);

		pRuntime->EmitEvent("PluginLoading", LoadingPayloadBuilder.Build());

		if ((m_pRuntime != pRuntime) || (m_pRuntimePaths != pRuntimePaths) ||
			!pRuntime->ExecutePluginFile(NewPluginRecord.m_PathEntry, NewPluginRecord.m_strName, NewPluginRecord.m_PathDirectory)) {
			return false;
		}

		// A loading callback may shut down the manager before the new record is published.
		if ((m_pRuntime != pRuntime) || (m_pRuntimePaths != pRuntimePaths)) {
			pRuntime->UnloadPlugin(NewPluginRecord.m_strName);
			return false;
		}

		NewPluginRecord.m_bLoaded = true;

		try {
			bool bDisabled = false;
			if (ReadPluginDisabledState(pRuntimePaths->GetDataPath() / kPluginStateFileName, NewPluginRecord.m_strName, bDisabled)) {
				NewPluginRecord.m_bEnabled = !bDisabled;
			}

			m_vecPlugins.push_back(NewPluginRecord);
		} catch (...) {
			try {
				pRuntime->UnloadPlugin(NewPluginRecord.m_strName);
			} catch (...) {
				LogError("Plugin load rollback failed Name=\"%s\"", NewPluginRecord.m_strName.c_str());
			}

			throw;
		}

		if (m_pRuntime) {
			ListenerPayloadBuilder LoadedPayloadBuilder {};
			LoadedPayloadBuilder.AddString(NewPluginRecord.m_strName);

			m_pRuntime->EmitEvent("PluginLoaded", LoadedPayloadBuilder.Build());
		}

		LogInfo("Plugin loaded: %s", NewPluginRecord.m_strName.c_str());

#if !defined(SOURCEJS_PLUGIN_MANAGER_TEST_NO_MCP)
		g_Application.GetMCPServer().NotifyResourceUpdated("sourcejs://plugins");
#endif

		return true;
	}

	bool PluginManager::Unload(std::string const& strSelector) {
		auto* const pPlugin = ResolveBySelector(strSelector);
		if (!pPlugin) {
			LogWarning("Plugin not found: %s", strSelector.c_str());
			return false;
		}

		if (pPlugin->m_bUnloading) {
			return false;
		}

		std::string const strName = pPlugin->m_strName;
		auto* const pRuntime = m_pRuntime;

		pPlugin->m_bUnloading = true;

		try {
			if (pRuntime) {
				ListenerPayloadBuilder UnloadingPayloadBuilder {};
				UnloadingPayloadBuilder.AddString(strName);
				pRuntime->EmitEvent("PluginUnloading", UnloadingPayloadBuilder.Build());
				pRuntime->UnloadPlugin(strName);
			}

			// Callbacks may move or remove records; never retain the original vector element.
			auto* const pCurrentPlugin = ResolveByName(strName);
			if (pCurrentPlugin && pCurrentPlugin->m_bUnloading) {
				RemoveRecord(strName);
			}

			if (pRuntime) {
				ListenerPayloadBuilder UnloadedPayloadBuilder {};
				UnloadedPayloadBuilder.AddString(strName);
				pRuntime->EmitEvent("PluginUnloaded", UnloadedPayloadBuilder.Build());
			}

			LogInfo("Plugin unloaded: %s", strName.c_str());
#if !defined(SOURCEJS_PLUGIN_MANAGER_TEST_NO_MCP)
			g_Application.GetMCPServer().NotifyResourceUpdated("sourcejs://plugins");
#endif

			return true;
		} catch (...) {
			auto* const pRemainingPlugin = ResolveByName(strName);
			if (pRemainingPlugin) {
				pRemainingPlugin->m_bUnloading = false;
			}

			throw;
		}
	}

	bool PluginManager::Reload(std::string const& strSelector) {
		auto* const pPlugin = ResolveBySelector(strSelector);
		if (!pPlugin) {
			LogWarning("Plugin not found: %s", strSelector.c_str());
			return false;
		}

		std::string const strLoadSelector = GetPluginLoadSelector(pPlugin->m_strName, pPlugin->m_bDisabledDirectory);
		if (!Unload(strLoadSelector)) {
			return false;
		}

		return Load(strLoadSelector);
	}

	void PluginManager::UnloadAll() {
		std::vector<std::string> vecPluginSelectors {};
		vecPluginSelectors.reserve(m_vecPlugins.size());
		for (auto const& Plugin : m_vecPlugins) {
			vecPluginSelectors.push_back(GetPluginLoadSelector(Plugin.m_strName, Plugin.m_bDisabledDirectory));
		}

		for (auto const& strPluginSelector : vecPluginSelectors) {
			// Continue after a false result; C++ exceptions still propagate.
			Unload(strPluginSelector);
		}
	}

	void PluginManager::ReloadAll() {
		UnloadAll();

		LoadAll();
	}

	std::vector<std::pair<std::string, bool>> PluginManager::ReloadAllDetailed() {
		std::vector<std::string> const vecPluginNames = DiscoverNames();

		UnloadAll();

		std::vector<std::pair<std::string, bool>> vecResults {};
		vecResults.reserve(vecPluginNames.size());
		for (std::string const& strPluginName : vecPluginNames) {
			vecResults.emplace_back(strPluginName, Load(strPluginName));
		}

		return vecResults;
	}

	bool PluginManager::Disable(std::string const& strSelector) {
		if (!m_pRuntimePaths) {
			LogWarning("PluginManager.Disable failed: runtime paths are missing.");
			return false;
		}

		auto* const pPlugin = ResolveBySelector(strSelector);
		std::string const strLoadSelector = pPlugin ? GetPluginLoadSelector(pPlugin->m_strName, pPlugin->m_bDisabledDirectory) : strSelector;
		auto Selection = ParsePluginSelection(strLoadSelector);
		if (!Selection ||
			(!pPlugin && (ResolveByName(Selection->m_strName) || ResolveDirectoryByName(Selection->m_strName, Selection->m_bDisabledDirectory).empty()))) {
			LogWarning("Plugin not found: %s", strSelector.c_str());
			return false;
		}

		std::string const& strName = Selection->m_strName;
		// Unload callbacks may clear or replace the manager's runtime paths.
		std::filesystem::path const PathState = m_pRuntimePaths->GetDataPath() / kPluginStateFileName;

		if (pPlugin && !Unload(strLoadSelector)) {
			return false;
		}

		if (!WritePluginDisabledState(PathState, strName, true)) {
			LogWarning("PluginManager.Disable failed to save state Path=\"%s\"", PathState.string().c_str());
			return false;
		}

		LogInfo("Plugin disabled: %s", strName.c_str());

		return true;
	}

	bool PluginManager::Enable(std::string const& strSelector) {
		if (!m_pRuntimePaths) {
			LogWarning("PluginManager.Enable failed: runtime paths are missing.");
			return false;
		}

		auto* const pPlugin = ResolveBySelector(strSelector);
		std::string const strLoadSelector = pPlugin ? GetPluginLoadSelector(pPlugin->m_strName, pPlugin->m_bDisabledDirectory) : strSelector;
		auto Selection = ParsePluginSelection(strLoadSelector);
		if (!Selection ||
			(!pPlugin && (ResolveByName(Selection->m_strName) || ResolveDirectoryByName(Selection->m_strName, Selection->m_bDisabledDirectory).empty()))) {
			LogWarning("Plugin not found: %s", strSelector.c_str());
			return false;
		}

		std::string const& strName = Selection->m_strName;
		std::filesystem::path const PathState = m_pRuntimePaths->GetDataPath() / kPluginStateFileName;
		if (!WritePluginDisabledState(PathState, strName, false)) {
			LogWarning("PluginManager.Enable failed to save state Path=\"%s\"", PathState.string().c_str());
			return false;
		}

		if (pPlugin) {
			pPlugin->m_bEnabled = true;
		}

		LogInfo("Plugin enabled: %s", strName.c_str());

		return Load(strLoadSelector);
	}

	std::vector<std::string> PluginManager::List() const {
		std::vector<std::string> vecPluginLines {};
		vecPluginLines.reserve(m_vecPlugins.size());

		for (std::size_t unPluginIndex = 0; unPluginIndex < m_vecPlugins.size(); ++unPluginIndex) {
			PluginRecord const& LoadedPlugin = m_vecPlugins[unPluginIndex];
			std::filesystem::path const PathDirectoryParent = LoadedPlugin.m_PathDirectory.parent_path();
			std::filesystem::path const PathPluginRoot = LoadedPlugin.m_bDisabledDirectory ? PathDirectoryParent.parent_path() : PathDirectoryParent;
			vecPluginLines.push_back(FormatManagerListLine(unPluginIndex + 1, LoadedPlugin.m_strName, LoadedPlugin.m_strVersion, LoadedPlugin.m_strAuthor, PathPluginRoot, LoadedPlugin.m_PathEntry, false));
		}

		if (vecPluginLines.empty()) {
			vecPluginLines.push_back("No plugins loaded.");
		}

		return vecPluginLines;
	}

	bool PluginManager::ReadState(std::string const& strName, std::string& strStateOut) const {
		auto Selection = ParsePluginSelection(strName);
		if (!m_pRuntimePaths || !Selection) {
			return false;
		}

		rapidjson::Document Document = ReadManagerState(m_pRuntimePaths->GetDataPath() / kPluginStateFileName);
		if (!Document.IsObject()) {
			return false;
		}

		auto itEntry = Document.FindMember(Selection->m_strName.c_str());
		if (itEntry == Document.MemberEnd()) {
			strStateOut = "{}";
			return true;
		}

		if (!itEntry->value.IsObject()) {
			return false;
		}

		auto itDisabled = itEntry->value.FindMember(kDisabledStateKey);
		if ((itDisabled != itEntry->value.MemberEnd()) && !itDisabled->value.IsBool()) {
			return false;
		}

		rapidjson::StringBuffer Buffer {};
		rapidjson::Writer<rapidjson::StringBuffer> Writer(Buffer);
		if (!itEntry->value.Accept(Writer)) {
			return false;
		}

		strStateOut.assign(Buffer.GetString(), Buffer.GetSize());

		return true;
	}

	std::vector<PluginRecord> const& PluginManager::GetPlugins() const {
		return m_vecPlugins;
	}

	PluginRecord* PluginManager::ResolveByName(std::string const& strName) {
		for (auto& Plugin : m_vecPlugins) {
			if (Plugin.m_strName == strName) {
				return &Plugin;
			}
		}

		return nullptr;
	}

	PluginRecord* PluginManager::ResolveBySelector(std::string const& strSelector) {
		if (IsDecimalText(strSelector)) {
			const unsigned long long unPluginIndex = std::strtoull(strSelector.c_str(), nullptr, 10);
			if ((unPluginIndex > 0) && (unPluginIndex <= m_vecPlugins.size())) {
				return &m_vecPlugins[static_cast<std::size_t>(unPluginIndex - 1)];
			}
		}

		auto Selection = ParsePluginSelection(strSelector);
		if (!Selection) {
			return nullptr;
		}

		auto* const pPlugin = ResolveByName(Selection->m_strName);
		if (!pPlugin || (pPlugin->m_bDisabledDirectory != Selection->m_bDisabledDirectory)) {
			return nullptr;
		}

		return pPlugin;
	}

	std::filesystem::path PluginManager::ResolveDirectoryByName(std::string const& strName, const bool bDisabledDirectory) const {
		if (!m_pRuntimePaths || !IsValidPluginName(strName)) {
			return {};
		}

		std::filesystem::path const PathPluginRoot = m_pRuntimePaths->GetPluginRootPath();
		std::filesystem::path const PathManagedRoot = LoadPath::ResolveDirectory(PathPluginRoot);
		if (PathManagedRoot.empty()) {
			return {};
		}

		if (!bDisabledDirectory) {
			return LoadPath::ResolveDirectory(PathManagedRoot / strName);
		}

		std::filesystem::path const PathDisabledRoot = LoadPath::ResolveDirectory(PathManagedRoot / kDisabledPluginDirectoryName);
		if (PathDisabledRoot.empty()) {
			return {};
		}

		return LoadPath::ResolveDirectory(PathDisabledRoot / strName);
	}

	bool PluginManager::BuildRecord(std::string const& strName, const bool bDisabledDirectory, PluginRecord& PluginRecordOut) const {
		static_assert(std::is_nothrow_move_assignable_v<PluginRecord>, "Plugin record outputs must commit without throwing.");

		std::filesystem::path const PathDirectory = ResolveDirectoryByName(strName, bDisabledDirectory);
		if (PathDirectory.empty()) {
			return false;
		}

		bool bDisabled = false;
		std::filesystem::path const PathState = m_pRuntimePaths->GetDataPath() / kPluginStateFileName;
		if (!ReadPluginDisabledState(PathState, strName, bDisabled)) {
			LogWarning("PluginManager.BuildRecord rejected state Path=\"%s\"", PathState.string().c_str());
			return false;
		}

		std::filesystem::path PathManifest {};
		if (!LoadPath::ResolveOptionalFile(PathDirectory, PathDirectory / "plugin.json", PathManifest)) {
			return false;
		}

		ManagerManifest Manifest {};
		std::string strManifestError {};
		if (!ReadManagerManifest(PathManifest, ManagerManifestType::Plugin, Manifest, strManifestError)) {
			LogError("PluginManager.BuildRecord rejected manifest Path=\"%s\" Reason=\"%s\".", PathManifest.string().c_str(), strManifestError.c_str());
			return false;
		}

		std::filesystem::path const PathEntry = LoadPath::ResolveFileWithExtension(PathDirectory, PathDirectory / Manifest.m_PathLoadFile, ".js");
		if (PathEntry.empty()) {
			return false;
		}

		PluginRecord Candidate {};
		Candidate.m_strName = strName;
		Candidate.m_strVersion = std::move(Manifest.m_strVersion);
		Candidate.m_strAuthor = std::move(Manifest.m_strAuthor);
		Candidate.m_PathDirectory = PathDirectory;
		Candidate.m_PathEntry = PathEntry;
		Candidate.m_bDisabledDirectory = bDisabledDirectory;
		Candidate.m_bAutoLoad = !bDisabledDirectory && Manifest.m_bAutoLoad;
		Candidate.m_bEnabled = !bDisabled;
		Candidate.m_bLoaded = false;
		Candidate.m_bUnloading = false;

		PluginRecordOut = std::move(Candidate);

		return true;
	}

	bool PluginManager::RemoveRecord(std::string const& strName) {
		for (auto itPlugin = m_vecPlugins.begin(); itPlugin != m_vecPlugins.end(); ++itPlugin) {
			if (itPlugin->m_strName == strName) {
				m_vecPlugins.erase(itPlugin);
				return true;
			}
		}

		return false;
	}

	std::vector<std::string> PluginManager::DiscoverNames() const {
		if (!m_pRuntimePaths) {
			return {};
		}

		std::filesystem::path const PathPluginRoot = m_pRuntimePaths->GetPluginRootPath();
		std::error_code ErrorCode {};

		// Discovery also performs startup setup by creating a missing plugin root.
		std::filesystem::create_directories(PathPluginRoot, ErrorCode);
		if (ErrorCode) {
			LogWarning("DiscoverPlugins failed Path=\"%s\" Error=0x%08X", PathPluginRoot.string().c_str(), static_cast<unsigned int>(ErrorCode.value()));
			return {};
		}

		auto itDirectory = std::filesystem::directory_iterator(PathPluginRoot, ErrorCode);
		if (ErrorCode) {
			LogWarning("DiscoverPlugins open failed Path=\"%s\" Error=0x%08X", PathPluginRoot.string().c_str(), static_cast<unsigned int>(ErrorCode.value()));
			return {};
		}

		std::vector<std::string> vecPluginNames {};
		auto const itDirectoryEnd = std::filesystem::directory_iterator {};
		while (itDirectory != itDirectoryEnd) {
			std::filesystem::file_status const Status = itDirectory->symlink_status(ErrorCode);
			if (ErrorCode) {
				LogWarning("DiscoverPlugins entry failed Path=\"%s\" Error=0x%08X", itDirectory->path().string().c_str(), static_cast<unsigned int>(ErrorCode.value()));
			} else if (std::filesystem::is_directory(Status)) {
				std::string const strName = itDirectory->path().filename().string();
				if ((strName != kDisabledPluginDirectoryName) && IsValidPluginName(strName)) {
					vecPluginNames.push_back(strName);
				}
			}

			itDirectory.increment(ErrorCode);
			if (ErrorCode) {
				LogWarning("DiscoverPlugins iteration failed Path=\"%s\" Error=0x%08X", PathPluginRoot.string().c_str(), static_cast<unsigned int>(ErrorCode.value()));
				break;
			}
		}

		std::sort(vecPluginNames.begin(), vecPluginNames.end());

		return vecPluginNames;
	}

} // namespace SourceJS
