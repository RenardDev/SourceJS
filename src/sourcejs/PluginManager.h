#pragma once

// Compatibility profile (4.1): the canonical reserved include guard is intentional.
#ifndef _SOURCEJSPLUGINMANAGER_H_
#define _SOURCEJSPLUGINMANAGER_H_

// C++
#include <utility>

// STL
#include <filesystem>
#include <string>
#include <vector>

// ================================================================
// PluginManager
// ================================================================

namespace SourceJS {

	class RuntimePaths;
	class V8Runtime;

	// Metadata aggregate: initialize every field before use, normally with PluginRecord Record {}.
	struct PluginRecord {
		std::string m_strName;
		std::string m_strVersion;
		std::string m_strAuthor;
		std::filesystem::path m_PathDirectory;
		std::filesystem::path m_PathEntry;
		bool m_bDisabledDirectory;
		bool m_bAutoLoad;
		bool m_bEnabled;
		bool m_bLoaded;
		bool m_bUnloading;
	};

	// Game-thread-confined, explicit lifecycle; operations may allocate and do synchronous IO/runtime work.
	class PluginManager {
	public:
		PluginManager();

	public:
		// Borrows dependencies through Shutdown and active lifecycle calls; nullptr is tolerated but loading requires both.
		// Discovers eligible autoload plugins using persisted state. Call Shutdown before reinitializing or releasing dependencies.
		void Initialize(RuntimePaths const* const pRuntimePaths, V8Runtime* const pRuntime);
		void Shutdown();
		void Refresh();
		void LoadAll();

		// Explicit loads may also select disabled/<name>; the runtime identity is still <name>.
		bool Load(std::string const& strSelector);

		// Returns false when the selected plugin is already unloading; other plugins remain independent.
		bool Unload(std::string const& strSelector);
		bool Reload(std::string const& strSelector);
		void UnloadAll();
		void ReloadAll();
		std::vector<std::pair<std::string, bool>> ReloadAllDetailed();

		// Active records can change state even if their directory has since moved or been removed.
		bool Disable(std::string const& strSelector);
		bool Enable(std::string const& strSelector);
		std::vector<std::string> List() const;

		// Reads persisted state by plugin name or disabled/<name>. Missing records produce {}.
		// On failure, returns false and leaves the output unchanged.
		bool ReadState(std::string const& strName, std::string& strStateOut) const;

		// Borrows the manager's vector; do not retain record references/iterators across mutations or Shutdown.
		std::vector<PluginRecord> const& GetPlugins() const;

	private:
		PluginRecord* ResolveByName(std::string const& strName);
		PluginRecord* ResolveBySelector(std::string const& strSelector);
		bool LoadWithPolicy(std::string const& strSelector, const bool bAutoloadOnly);
		std::filesystem::path ResolveDirectoryByName(std::string const& strName, const bool bDisabledDirectory) const;
		bool BuildRecord(std::string const& strName, const bool bDisabledDirectory, PluginRecord& PluginRecordOut) const;
		bool RemoveRecord(std::string const& strName);
		std::vector<std::string> DiscoverNames() const;

	private:
		RuntimePaths const* m_pRuntimePaths;
		V8Runtime* m_pRuntime;
		std::vector<PluginRecord> m_vecPlugins;
	};
} // namespace SourceJS
#endif // _SOURCEJSPLUGINMANAGER_H_
