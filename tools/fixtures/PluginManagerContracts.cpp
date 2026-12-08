
// C++
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

// STL
#include <filesystem>
#include <fstream>
#include <new>
#include <stdexcept>
#include <string>

// Third-party
#include <rapidjson/document.h>

// Project
#include "sourcejs/Log.h"
#include "sourcejs/ManagerManifest.h"
#include "sourcejs/ManagerState.h"
#include "sourcejs/PluginManager.h"
#include "sourcejs/RuntimePaths.h"
#include "sourcejs/V8Runtime.h"

namespace {
	bool g_bFailNextAllocation = false;
	bool g_bFailPluginPublication = false;
	std::size_t g_unWarningCount = 0;
	std::size_t g_unErrorCount = 0;

	void Require(const bool bCondition, char const* const pszMessage) {
		if (!bCondition) {
			throw std::runtime_error(pszMessage);
		}
	}

	void WriteFile(std::filesystem::path const& PathFile, std::string const& strContents) {
		std::filesystem::create_directories(PathFile.parent_path());

		std::ofstream OutputFile { PathFile, std::ios::binary };
		Require(OutputFile.is_open(), "fixture file open");

		OutputFile << strContents;
		OutputFile.close();

		Require(!OutputFile.fail(), "fixture file write");
	}

	void CreatePlugin(std::filesystem::path const& PathPlugins, std::string const& strName, std::string const& strManifest, std::string const& strEntry = "index.js") {
		WriteFile(PathPlugins / strName / "plugin.json", strManifest);
		WriteFile(PathPlugins / strName / strEntry, "module.exports = {};\n");
	}

	bool IsDisabled(std::filesystem::path const& PathState, std::string const& strName, bool& bDisabledOut) {
		rapidjson::Document Document = SourceJS::ReadManagerState(PathState);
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

		auto itDisabled = itEntry->value.FindMember("Disabled");
		if ((itDisabled == itEntry->value.MemberEnd()) || !itDisabled->value.IsBool()) {
			bDisabledOut = false;
			return true;
		}

		bDisabledOut = itDisabled->value.GetBool();

		return true;
	}

	bool HasPlugin(SourceJS::PluginManager const& Manager, std::string const& strName) {
		for (auto const& Plugin : Manager.GetPlugins()) {
			if (Plugin.m_strName == strName) {
				return true;
			}
		}

		return false;
	}
} // namespace

// Replaceable allocation is fault-injected only for the first allocation after
// the runtime double reports successful execution; all other calls retain the
// ordinary allocation/new-handler contract. This fixture is single-threaded.
void* operator new(const std::size_t unSize) {
	if (g_bFailNextAllocation) {
		g_bFailNextAllocation = false;
		throw std::bad_alloc {};
	}

	const std::size_t unAllocationSize = unSize ? unSize : 1;
	for (;;) {
		void* const pAddress = std::malloc(unAllocationSize);
		if (pAddress) {
			return pAddress;
		}

		std::new_handler const NewHandler = std::get_new_handler();
		if (!NewHandler) {
			throw std::bad_alloc {};
		}

		NewHandler();
	}
}

void operator delete(void* const pAddress) noexcept {
	std::free(pAddress);
}

void operator delete(void* const pAddress, std::size_t) noexcept {
	std::free(pAddress);
}

namespace SourceJS {
	RuntimePaths::RuntimePaths(std::filesystem::path const& PathPlugins, std::filesystem::path const& PathData) :
		m_PathPlugins(PathPlugins),
		m_PathData(PathData)
	{
	}

	std::filesystem::path const& RuntimePaths::GetPluginRootPath() const {
		return m_PathPlugins;
	}

	std::filesystem::path const& RuntimePaths::GetDataPath() const {
		return m_PathData;
	}

	V8Runtime::V8Runtime() {
		m_unExecutionCount = 0;
		m_unUnloadCount = 0;
	}

	bool V8Runtime::ExecutePluginFile(std::filesystem::path const& PathScript, std::string const&, std::filesystem::path const&) {
		m_PathLastScript = PathScript;
		++m_unExecutionCount;

		if (m_ExecuteCallback) {
			m_ExecuteCallback();
		}

		if (g_bFailPluginPublication) {
			g_bFailPluginPublication = false;
			g_bFailNextAllocation = true;
		}

		return true;
	}

	void V8Runtime::UnloadPlugin(std::string const& strPluginName) {
		++m_unUnloadCount;
		if (m_UnloadCallback) {
			m_UnloadCallback(strPluginName);
		}
	}

	void V8Runtime::EmitEvent(std::string const& strEventName, std::string const&) {
		if (m_EventCallback) {
			m_EventCallback(strEventName);
		}
	}

	void LogInfo(char const* const, ...) noexcept {
	}

	void LogWarning(char const* const, ...) noexcept {
		++g_unWarningCount;
	}

	void LogError(char const* const, ...) noexcept {
		++g_unErrorCount;
	}
} // namespace SourceJS

namespace {
	void CheckShutdownDuringLoad(std::filesystem::path const& PathRoot, const bool bShutdownOnExecute) {
		std::filesystem::path const PathPlugins = PathRoot / "plugins";
		CreatePlugin(PathPlugins, "Pending", "{\"Autoload\": false}");
		SourceJS::RuntimePaths const Paths { PathPlugins, PathRoot / "data" };
		SourceJS::V8Runtime Runtime {};
		SourceJS::PluginManager Manager {};
		Manager.Initialize(&Paths, &Runtime);

		if (bShutdownOnExecute) {
			Runtime.m_ExecuteCallback = [&Manager]() {
				Manager.Shutdown();
			};
		} else {
			Runtime.m_EventCallback = [&Manager](std::string const& strEventName) {
				if (strEventName == "PluginLoading") {
					Manager.Shutdown();
				}
			};
		}

		Require(!Manager.Load("Pending"), "shutdown during loading cancels publication");
		const std::size_t unExpectedCount = bShutdownOnExecute ? 1 : 0;
		Require((Runtime.m_unExecutionCount == unExpectedCount) && (Runtime.m_unUnloadCount == unExpectedCount), "loading cancellation cleans up only an executed runtime");
		Require(Manager.GetPlugins().empty(), "shutdown during loading leaves no record");

		Runtime.m_ExecuteCallback = nullptr;
		Runtime.m_EventCallback = nullptr;
		Manager.Initialize(&Paths, &Runtime);
		Require(Manager.Load("Pending") && HasPlugin(Manager, "Pending"), "load is retryable after reinitialization");
		Manager.Shutdown();
	}

	void CheckLoadPublicationFailure(std::filesystem::path const& PathRoot, const bool bRollbackThrows) {
		constexpr char const* const kPluginName = "Publication";

		std::filesystem::path const PathPlugins = PathRoot / "plugins";
		CreatePlugin(PathPlugins, kPluginName, "{\"Autoload\": false}");
		SourceJS::RuntimePaths const Paths = SourceJS::RuntimePaths(PathPlugins, PathRoot / "data");
		SourceJS::PluginManager Manager {};
		SourceJS::V8Runtime Runtime {};
		Manager.Initialize(&Paths, &Runtime);

		if (bRollbackThrows) {
			Runtime.m_UnloadCallback = [](std::string const&) {
				throw std::runtime_error("Expected load rollback failure");
			};
		}

		const std::size_t unErrorsBefore = g_unErrorCount;
		bool bCaughtAllocationFailure = false;
		g_bFailPluginPublication = true;
		try {
			Manager.Load(kPluginName);
		} catch (std::bad_alloc const&) {
			bCaughtAllocationFailure = true;
		}

		g_bFailPluginPublication = false;
		g_bFailNextAllocation = false;
		Require(bCaughtAllocationFailure, "record publication preserves its original allocation exception");
		Require((Runtime.m_unExecutionCount == 1) && (Runtime.m_unUnloadCount == 1), "failed record publication rolls back the successfully executed runtime exactly once");
		Require(!HasPlugin(Manager, kPluginName), "failed publication leaves no manager record");
		const std::size_t unExpectedErrors = unErrorsBefore + (bRollbackThrows ? 1 : 0);
		Require(g_unErrorCount == unExpectedErrors, "rollback failure is diagnosed without replacing the original exception");
		Runtime.m_UnloadCallback = nullptr;

		if (!bRollbackThrows) {
			Require(Manager.Load(kPluginName), "completed publication rollback leaves the manager retryable");
			Require(HasPlugin(Manager, kPluginName) && (Runtime.m_unExecutionCount == 2), "publication retry installs the manager record");
		}

		Manager.Shutdown();
	}

	void CheckUnloadReentry(std::filesystem::path const& PathRoot) {
		constexpr std::size_t kCaseCount = 2;
		constexpr char const* const kPluginName = "Reentrant";

		for (std::size_t unCaseIndex = 0; unCaseIndex < kCaseCount; ++unCaseIndex) {
			std::filesystem::path const PathCase = PathRoot / std::to_string(unCaseIndex);
			std::filesystem::path const PathPlugins = PathCase / "plugins";
			CreatePlugin(PathPlugins, kPluginName, "{\"Autoload\": false}");
			SourceJS::RuntimePaths const Paths = SourceJS::RuntimePaths(PathPlugins, PathCase / "data");
			std::size_t unReentryCount = 0;
			SourceJS::PluginManager Manager {};
			SourceJS::V8Runtime Runtime {};
			Manager.Initialize(&Paths, &Runtime);
			Require(Manager.Load(kPluginName), "reentry fixture plugin load");

			auto Reenter = [&Manager, &unReentryCount, kPluginName]() {
				++unReentryCount;
				Require(unReentryCount == 1, "Recursive manager unload dispatched twice");
				Require(!Manager.Unload(kPluginName), "An in-progress manager unload must not run again");
			};

			if (unCaseIndex == 0) {
				Runtime.m_EventCallback = [Reenter](std::string const& strEventName) {
					if (strEventName == "PluginUnloading") {
						Reenter();
					}
				};
			} else {
				Runtime.m_UnloadCallback = [Reenter](std::string const&) {
					Reenter();
				};
			}

			Require(Manager.Unload(kPluginName), "outer manager unload succeeds");
			Require(!HasPlugin(Manager, kPluginName) && (Runtime.m_unUnloadCount == 1) && (unReentryCount == 1), "manager unload owns callback and removal once");
			Runtime.m_EventCallback = nullptr;
			Runtime.m_UnloadCallback = nullptr;
			Manager.Shutdown();
		}
	}

	void CheckUnloadRetry(std::filesystem::path const& PathRoot) {
		constexpr std::size_t kCaseCount = 2;
		constexpr char const* const kPluginName = "Retry";

		for (std::size_t unCaseIndex = 0; unCaseIndex < kCaseCount; ++unCaseIndex) {
			std::filesystem::path const PathCase = PathRoot / std::to_string(unCaseIndex);
			std::filesystem::path const PathPlugins = PathCase / "plugins";
			CreatePlugin(PathPlugins, kPluginName, "{\"Autoload\": false}");
			SourceJS::RuntimePaths const Paths = SourceJS::RuntimePaths(PathPlugins, PathCase / "data");
			bool bThrow = true;
			SourceJS::PluginManager Manager {};
			SourceJS::V8Runtime Runtime {};
			Manager.Initialize(&Paths, &Runtime);
			Require(Manager.Load(kPluginName), "retry fixture plugin load");

			if (unCaseIndex == 0) {
				Runtime.m_EventCallback = [&bThrow](std::string const& strName) {
					if ((strName == "PluginUnloading") && bThrow) {
						bThrow = false;
						throw std::runtime_error("Expected manager event failure");
					}
				};
			} else {
				Runtime.m_UnloadCallback = [&bThrow](std::string const&) {
					if (bThrow) {
						bThrow = false;
						throw std::runtime_error("Expected manager unload failure");
					}
				};
			}

			bool bCaught = false;
			try {
				Manager.Unload(kPluginName);
			} catch (std::runtime_error const&) {
				bCaught = true;
			}

			const std::size_t unExpectedUnloadCount = (unCaseIndex == 0) ? 1 : 2;
			Require(bCaught && HasPlugin(Manager, kPluginName), "native failure keeps the plugin record retryable");
			Require(Manager.Unload(kPluginName) && !HasPlugin(Manager, kPluginName) && (Runtime.m_unUnloadCount == unExpectedUnloadCount), "manager retry must not retain the in-progress guard");
			Runtime.m_EventCallback = nullptr;
			Runtime.m_UnloadCallback = nullptr;
			Manager.Shutdown();
		}
	}

	void CheckUnloadShutdown(std::filesystem::path const& PathRoot, const bool bDisable) {
		constexpr char const* const kPluginName = "Shutdown";

		std::filesystem::path const PathPlugins = PathRoot / "plugins";
		CreatePlugin(PathPlugins, kPluginName, "{\"Autoload\": false}");
		SourceJS::RuntimePaths const Paths = SourceJS::RuntimePaths(PathPlugins, PathRoot / "data");
		bool bRequestedShutdown = false;
		SourceJS::PluginManager Manager {};
		SourceJS::V8Runtime Runtime {};
		Manager.Initialize(&Paths, &Runtime);
		Require(Manager.Load(kPluginName), "shutdown fixture plugin load");

		Runtime.m_EventCallback = [&Manager, &bRequestedShutdown](std::string const& strName) {
			if ((strName == "PluginUnloading") && !bRequestedShutdown) {
				bRequestedShutdown = true;
				Manager.Shutdown();
			}
		};

		const bool bUnloaded = bDisable ? Manager.Disable(kPluginName) : Manager.Unload(kPluginName);
		Require(bUnloaded && bRequestedShutdown && Manager.GetPlugins().empty() && (Runtime.m_unUnloadCount == 1), "manager shutdown during an event must retain the active runtime borrow until cleanup");
		bool bDisabled = false;
		Require(IsDisabled(Paths.GetDataPath() / "PluginsState.json", kPluginName, bDisabled) && (bDisabled == bDisable), "disable persists to the original state path after shutdown during unload");
		Runtime.m_EventCallback = nullptr;
		Manager.Shutdown();
	}

	void CheckStateChangesAfterDirectoryRemoval(std::filesystem::path const& PathRoot) {
		std::filesystem::path const PathPlugins = PathRoot / "plugins";
		std::filesystem::path const PathDisabled = PathPlugins / "disabled";
		CreatePlugin(PathDisabled, "Pending", "{}");
		SourceJS::RuntimePaths const Paths { PathPlugins, PathRoot / "data" };
		SourceJS::V8Runtime Runtime {};
		SourceJS::PluginManager Manager {};
		Manager.Initialize(&Paths, &Runtime);
		Require(Manager.Load("disabled/Pending"), "load active manual copy before moving its directory");
		std::filesystem::rename(PathDisabled / "Pending", PathRoot / "MovedPlugin");

		Require(Manager.Enable("1") && (Runtime.m_unExecutionCount == 1), "enable uses active plugin record without reopening its removed directory");
		Require(Manager.Disable("disabled/Pending") && Manager.GetPlugins().empty() && (Runtime.m_unUnloadCount == 1), "disable unloads a plugin after its directory is moved");
		bool bDisabled = false;
		Require(IsDisabled(Paths.GetDataPath() / "PluginsState.json", "Pending", bDisabled) && bDisabled, "disable after removal persists");
		Require(!Manager.Enable("disabled/Pending") && !Manager.Disable("disabled/Pending"), "an unloaded missing directory cannot be enabled or disabled");
		Manager.Shutdown();
	}

	void CheckUnloadOtherPlugin(std::filesystem::path const& PathRoot) {
		std::filesystem::path const PathPlugins = PathRoot / "plugins";
		CreatePlugin(PathPlugins, "Inner", "{\"Autoload\": false}");
		CreatePlugin(PathPlugins, "Outer", "{\"Autoload\": false}");
		SourceJS::RuntimePaths const Paths = SourceJS::RuntimePaths(PathPlugins, PathRoot / "data");
		SourceJS::PluginManager Manager {};
		SourceJS::V8Runtime Runtime {};
		Manager.Initialize(&Paths, &Runtime);
		Require(Manager.Load("Inner") && Manager.Load("Outer"), "nested fixture plugins load");

		Runtime.m_UnloadCallback = [&Manager](std::string const& strName) {
			if (strName == "Outer") {
				Require(Manager.Unload("Inner"), "another plugin can unload during the callback");
			}
		};

		Require(Manager.Unload("Outer") && Manager.GetPlugins().empty() && (Runtime.m_unUnloadCount == 2), "another unload may move the original vector record without invalid access");
		Runtime.m_UnloadCallback = nullptr;
		Manager.Shutdown();
	}

	void CheckManifestReader(std::filesystem::path const& PathRoot) {
		std::filesystem::path const PathManifest = PathRoot / "Reader" / "plugin.json";
		SourceJS::ManagerManifest Manifest {};
		std::string strError {};
		Require(SourceJS::ReadManagerManifest({}, SourceJS::ManagerManifestType::Plugin, Manifest, strError), "absent manifest is valid");
		Require((Manifest.m_PathLoadFile == "index.js") && Manifest.m_bAutoLoad && Manifest.m_strVersion.empty() && Manifest.m_strAuthor.empty(), "absent plugin manifest uses defaults");
		Require(!SourceJS::ReadManagerManifest(PathManifest, SourceJS::ManagerManifestType::Plugin, Manifest, strError), "an unreadable file is not an absent manifest");

		WriteFile(PathManifest, "\xEF\xBB\xBF{\"Entr\\u0079\":\"dist\\/\\u0069ndex.js\",\"Autoload\":false,\"Version\":\"1.2\",\"Author\":\"First\\nAuthor\",\"Nested\":{\"Entry\":42,\"Autoload\":true}}");
		Require(SourceJS::ReadManagerManifest(PathManifest, SourceJS::ManagerManifestType::Plugin, Manifest, strError), "valid UTF8 with BOM and escaped key");
		Require((Manifest.m_PathLoadFile == "dist/index.js") && !Manifest.m_bAutoLoad, "exact root controls from the parsed JSON");
		Require((Manifest.m_strVersion == "1.2") && (Manifest.m_strAuthor == "First Author"), "metadata read and trimmed from the same document");

		constexpr char const* kInvalidManifests[] = {
			"", "[]", "null", "{\"Autoload\":false,}", "{} trailing",
			"{\"Entry\":false}", "{\"Entry\":\"\"}", "{\"Entry\":\"../index.js\"}", "{\"Entry\":\"index.js\\u0000\"}",
			"{\"Entry\":\"bad\\uDC00.js\"}", "{\"Entry\":\"\xC0\xAF.js\"}",
			"{\"Autoload\":\"false\"}", "{\"Autoload\":1}", "{\"Autoload\":true,\"Autoload\":false}",
			"{\"Entry\":\"index.js\",\"Entr\\u0079\":\"other.js\"}"
		};

		for (auto const& pszInvalidManifest : kInvalidManifests) {
			WriteFile(PathManifest, pszInvalidManifest);
			strError.clear();
			Require(!SourceJS::ReadManagerManifest(PathManifest, SourceJS::ManagerManifestType::Plugin, Manifest, strError) && !strError.empty(), "invalid manifest is rejected with a diagnostic");
			Require((Manifest.m_PathLoadFile == "dist/index.js") && !Manifest.m_bAutoLoad, "invalid manifest leaves the previous output unmodified");
		}

		constexpr char kRawNULManifest[] = "{\"Autoload\":false}\0ignored";
		WriteFile(PathManifest, std::string(kRawNULManifest, sizeof(kRawNULManifest) - 1));
		Require(!SourceJS::ReadManagerManifest(PathManifest, SourceJS::ManagerManifestType::Plugin, Manifest, strError), "raw NUL after valid JSON is rejected");
	}

	void CheckManifest(std::filesystem::path const& PathRoot) {
		std::filesystem::path const PathPlugins = PathRoot / "Manifest" / "Plugins";
		CreatePlugin(PathPlugins, "automatic", "{\"Entry\":\"dist/main.js\",\"Autoload\":true,\"Version\":\"1.0.0\",\"Author\":\"First\\nAuthor\"}", "dist/main.js");
		CreatePlugin(PathPlugins, "manual", "{\"Entry\":\"main.js\",\"Autoload\":false,\"Version\":17,\"Author\":\" \",\"Nested\":{\"Version\":\"2.0.0\",\"Author\":\"Nested\"}}", "main.js");
		CreatePlugin(PathPlugins, "wrongsuffix", "{\"Entry\":\"main.txt\",\"Autoload\":false}", "main.txt");

		SourceJS::RuntimePaths const Paths { PathPlugins, PathRoot / "Manifest" / "Data" };
		SourceJS::V8Runtime Runtime {};
		SourceJS::PluginManager Manager {};
		Manager.Initialize(&Paths, &Runtime);
		Require(Manager.GetPlugins().size() == 1, "PascalCase Autoload controls startup");
		Require(Runtime.m_PathLastScript == (PathPlugins / "automatic" / "dist/main.js"), "PascalCase nested Entry controls execution");
		Require(Manager.Load("manual"), "explicit load bypasses Autoload false");
		Require(Runtime.m_PathLastScript == (PathPlugins / "manual" / "main.js"), "explicit load uses PascalCase Entry");
		Require(!Manager.Load("wrongsuffix"), "manifest must select a JavaScript entry even when the file exists");
		std::filesystem::path PathAutomaticEntry = std::filesystem::path(".") / "automatic" / "dist" / "main.js";
		PathAutomaticEntry.make_preferred();
		std::filesystem::path PathManualEntry = std::filesystem::path(".") / "manual" / "main.js";
		PathManualEntry.make_preferred();
		std::vector<std::string> const vecListedPlugins = Manager.List();
		Require((vecListedPlugins.size() == 2) && (vecListedPlugins[0] == ("1. automatic [Version 1.0.0] [First Author] [" + PathAutomaticEntry.string() + ']')), "listing shows metadata and a relative entry path");
		Require(vecListedPlugins[1] == ("2. manual [" + PathManualEntry.string() + ']'), "listing skips non-string, blank and nested metadata");
		Require(!Manager.Unload("0"), "zero selector rejected");
		Require(!Manager.Unload("184467440737095516160"), "overflow selector rejected");
		Require(Manager.Unload("1"), "one-based selector removes first record");
		Require(Manager.GetPlugins().size() == 1, "only selected record removed");
		Require(Manager.GetPlugins().front().m_strName == "manual", "remaining record preserved");
		Require((Runtime.m_unExecutionCount == 2) && (Runtime.m_unUnloadCount == 1), "runtime calls match selected lifecycle operations");
		Manager.Shutdown();
	}

	void CheckDisabledDirectory(std::filesystem::path const& PathRoot) {
		std::filesystem::path const PathPlugins = PathRoot / "Plugins";
		std::filesystem::path const PathDisabled = PathPlugins / "disabled";
		CreatePlugin(PathPlugins, "roulette", "{\"Autoload\":false}");
		CreatePlugin(PathDisabled, "roulette", "{\"Autoload\":true,\"Version\":\"0.4.1\"}");
		CreatePlugin(PathDisabled, "preview", "{}");

		SourceJS::RuntimePaths const Paths { PathPlugins, PathRoot / "Data" };
		SourceJS::V8Runtime Runtime {};
		SourceJS::PluginManager Manager {};
		Manager.Initialize(&Paths, &Runtime);
		Require(Manager.GetPlugins().empty(), "disabled directory is never discovered, regardless of its manifests");
		Require(!Manager.Load("preview"), "plain name does not implicitly search the disabled directory");
		Require(!Manager.Load("disabled/../roulette"), "explicit selection cannot leave the disabled directory");
		Require(Manager.Load("disabled/roulette"), "explicit selection opens the disabled copy");
		Require(Runtime.m_PathLastScript == (PathDisabled / "roulette/index.js"), "entry belongs to the selected copy");
		Require(HasPlugin(Manager, "roulette") && !Manager.GetPlugins().front().m_bAutoLoad, "manual copy keeps the leaf name and does not acquire autoload");
		std::filesystem::path PathEntry = std::filesystem::path(".") / "disabled" / "roulette" / "index.js";
		PathEntry.make_preferred();
		Require(Manager.List().front().find(PathEntry.string()) != std::string::npos, "listing includes the real root-relative path");
		Require(!Manager.Load("roulette"), "another directory cannot claim a loaded identity");
		Require(!Manager.Unload("roulette"), "a bare name does not select a manual copy");
		Require(Manager.Reload("1") && (Runtime.m_PathLastScript == (PathDisabled / "roulette/index.js")), "reload by index retains the loaded origin");
		Require(Manager.Unload("disabled/roulette"), "explicit selector unloads the selected copy");
		Require(Manager.Load("roulette"), "ordinary copy can be loaded after unload");
		Require(!Manager.Unload("disabled/roulette"), "manual selector cannot unload the ordinary copy");
		Require(Manager.Load("disabled/preview"), "load a manual copy alongside an ordinary plugin");

		const std::size_t unPreviousUnloadCount = Runtime.m_unUnloadCount;
		Manager.ReloadAll();
		Require(Manager.GetPlugins().empty(), "bulk reload unloads manual copies without autoloading them");
		Require(Runtime.m_unUnloadCount == (unPreviousUnloadCount + 2), "bulk reload runs each selected plugin's unload lifecycle");
		Manager.Shutdown();

#if defined(__linux__)
		std::filesystem::path const PathRedirectedPlugins = PathRoot / "RedirectedPlugins";
		std::filesystem::create_directory(PathRedirectedPlugins);
		std::filesystem::create_directory_symlink(PathDisabled, PathRedirectedPlugins / "disabled");
		std::filesystem::create_directory_symlink(PathPlugins / "roulette", PathDisabled / "redirected");
		SourceJS::RuntimePaths const RedirectedPaths { PathRedirectedPlugins, PathRoot / "Data" };
		Manager.Initialize(&RedirectedPaths, &Runtime);
		Require(!Manager.Load("disabled/roulette"), "redirecting the disabled directory is rejected");
		Manager.Shutdown();
		Manager.Initialize(&Paths, &Runtime);
		Require(!Manager.Load("disabled/redirected"), "redirecting a manual plugin directory is rejected");
		Manager.Shutdown();
#endif
	}

	void CheckManifestEscapes(std::filesystem::path const& PathRoot) {
		constexpr char const* kInvalidPluginNames[] = { "invalidhex", "unpaired", "truncated", "dangling" };

		std::filesystem::path const PathPlugins = PathRoot / "ManifestEscapes" / "Plugins";
		CreatePlugin(PathPlugins, "unicode", "{\"Entry\":\"\\u0069ndex.js\",\"Autoload\":false}");
		CreatePlugin(PathPlugins, "slash", "{\"Entry\":\"dist\\/main.js\",\"Autoload\":false}", "dist/main.js");
		CreatePlugin(PathPlugins, "nullentry", "{\"Entry\":\"index.js\\u0000ignored.js\",\"Autoload\":false}");
		CreatePlugin(PathPlugins, "invalidhex", "{\"Entry\":\"\\uZZZZ.js\",\"Autoload\":false}");
		CreatePlugin(PathPlugins, "unpaired", "{\"Entry\":\"\\uD800.js\",\"Autoload\":false}");
		CreatePlugin(PathPlugins, "truncated", "{\"Autoload\":false,\"Entry\":\"\\u12");
		CreatePlugin(PathPlugins, "dangling", "{\"Autoload\":false,\"Entry\":\"\\");
#if defined(__linux__)
		CreatePlugin(PathPlugins, "twobyte", "{\"Entry\":\"\\u00E9.js\",\"Autoload\":false}", "\xC3\xA9.js");
		CreatePlugin(PathPlugins, "threebyte", "{\"Entry\":\"\\u20AC.js\",\"Autoload\":false}", "\xE2\x82\xAC.js");
		CreatePlugin(PathPlugins, "fourbyte", "{\"Entry\":\"\\uD83D\\uDE00.js\",\"Autoload\":false}", "\xF0\x9F\x98\x80.js");
#endif

		SourceJS::RuntimePaths const Paths { PathPlugins, PathRoot / "ManifestEscapes" / "Data" };
		SourceJS::V8Runtime Runtime {};
		SourceJS::PluginManager Manager {};
		Manager.Initialize(&Paths, &Runtime);
		Require(Manager.GetPlugins().empty() && (Runtime.m_unExecutionCount == 0), "invalid manifests cannot trigger startup loading");
		Require(Manager.Load("unicode"), "JSON Unicode escapes in Entry decode before native path validation");
		Require(Runtime.m_PathLastScript == (PathPlugins / "unicode" / "index.js"), "escaped Entry selects the decoded script path");
		Require(Manager.Load("slash"), "JSON escaped slashes select nested scripts");
		Require(Runtime.m_PathLastScript == (PathPlugins / "slash" / "dist/main.js"), "escaped slash preserves the native entry path");
		Require(!Manager.Load("nullentry"), "decoded NUL cannot truncate a native entry path");

		for (auto const& pszInvalidPluginName : kInvalidPluginNames) {
			Require(!Manager.Load(pszInvalidPluginName), "malformed manifest cannot fall back to index.js on explicit load");
		}

#if defined(__linux__)
		Require(Manager.Load("twobyte"), "two-byte UTF8 entry from a JSON escape");
		Require(Runtime.m_PathLastScript.filename().string() == "\xC3\xA9.js", "two-byte UTF8 entry bytes");
		Require(Manager.Load("threebyte"), "three-byte UTF8 entry from a JSON escape");
		Require(Runtime.m_PathLastScript.filename().string() == "\xE2\x82\xAC.js", "three-byte UTF8 entry bytes");
		Require(Manager.Load("fourbyte"), "four-byte UTF8 entry from a surrogate pair");
		Require(Runtime.m_PathLastScript.filename().string() == "\xF0\x9F\x98\x80.js", "surrogate-pair UTF8 entry bytes");
#endif
		Manager.Shutdown();
	}

	void CheckState(std::filesystem::path const& PathRoot, std::string const& strDisabledName) {
		std::filesystem::path const PathPlugins = PathRoot / "State" / "Plugins";
		std::filesystem::path const PathData = PathRoot / "State" / "Data";
		CreatePlugin(PathPlugins, strDisabledName, "{\"Autoload\":true}");
		CreatePlugin(PathPlugins, "other", "{}");
		std::filesystem::path const PathState = PathData / "PluginsState.json";
		WriteFile(PathState, "{\"" + strDisabledName + "\":{\"Disabled\":true,\"Setting\":{\"Mode\":\"test\"}}}");

		SourceJS::RuntimePaths const Paths { PathPlugins, PathData };
		SourceJS::V8Runtime Runtime {};
		SourceJS::PluginManager Manager {};
		Manager.Initialize(&Paths, &Runtime);
		Require((Manager.GetPlugins().size() == 1) && HasPlugin(Manager, "other"), "state applies only to its named plugin");
		std::string strState {};
		Require(Manager.ReadState(strDisabledName, strState) && (strState == "{\"Disabled\":true,\"Setting\":{\"Mode\":\"test\"}}"), "native query sees all state fields without a loaded record");
		Require(Manager.ReadState("other", strState) && (strState == "{}"), "native query treats a missing record as empty");
		Require(Manager.Load(strDisabledName), "manual load accepts a disabled plugin");
		Require(!Manager.GetPlugins().back().m_bEnabled, "manual load preserves disabled autoload policy");
		Manager.ReloadAll();
		Require(!HasPlugin(Manager, strDisabledName), "bulk reload does not autoload a disabled plugin");
		Require(Manager.Enable(strDisabledName), "enable a plugin by name");
		Require(Manager.ReadState(strDisabledName, strState) && (strState == "{\"Disabled\":false,\"Setting\":{\"Mode\":\"test\"}}"), "native toggle preserves other state fields");
		Manager.Shutdown();
		Manager.Initialize(&Paths, &Runtime);
		Require(HasPlugin(Manager, strDisabledName), "enable survives restart");
		Require(Manager.Disable(strDisabledName), "disable persists in shared plugin state");
		Manager.Shutdown();
		Manager.Initialize(&Paths, &Runtime);
		Require(!HasPlugin(Manager, strDisabledName), "disable survives restart");
		Manager.Shutdown();

		WriteFile(PathState, "{\"" + strDisabledName + "\":{\"Disabled\":\"false\"}}");
		Manager.Initialize(&Paths, &Runtime);
		Require(!Manager.Load(strDisabledName) && Manager.GetPlugins().empty(), "invalid shared state never permits loading");
		strState = "unchanged";
		Require(!Manager.ReadState(strDisabledName, strState) && (strState == "unchanged"), "native query rejects malformed state without modifying its output");
		Require(!Manager.Enable(strDisabledName), "enable does not overwrite a malformed file");
		WriteFile(PathState, "{\"Disabled\":[\"" + strDisabledName + "\"]}");
		Require(Manager.Enable(strDisabledName), "enable converts a legacy list on write");
		Manager.Shutdown();
	}

	void CheckFilesystemFailures(std::filesystem::path const& PathRoot) {
		std::filesystem::path const PathPlugins = PathRoot / "Failures" / "Plugins";
		std::filesystem::path const PathData = PathRoot / "Failures" / "Data";
		CreatePlugin(PathPlugins, "persistent", "{}");
		std::filesystem::create_directories(PathData / "PluginsState.json.sourcejs-write");

		SourceJS::RuntimePaths const Paths { PathPlugins, PathData };
		SourceJS::V8Runtime Runtime {};
		SourceJS::PluginManager Manager {};
		Manager.Initialize(&Paths, &Runtime);
		Require(HasPlugin(Manager, "persistent"), "load fixture plugin");
		Require(!Manager.Disable("persistent"), "disable reports that state could not be saved");
		Require(!std::filesystem::exists(PathData / "PluginsState.json"), "failed disable did not create an incomplete state file");
		Require(!Manager.Enable("persistent"), "enable reports that state could not be saved");
		Require(!Manager.Enable("missing"), "enable does not create a missing plugin directory");
		Manager.Shutdown();
	}

	void CheckDiscoverySkipsNonDirectories(std::filesystem::path const& PathRoot) {
		std::filesystem::path const PathPlugins = PathRoot / "Plugins";
		WriteFile(PathPlugins / "PlainFile", "not a directory");
#if !defined(_WIN32)
		std::filesystem::create_directory_symlink(PathRoot / "Missing", PathPlugins / "Broken");
#endif
		CreatePlugin(PathPlugins, "Usable", "{}");
		SourceJS::RuntimePaths const Paths { PathPlugins, PathRoot / "Data" };
		SourceJS::V8Runtime Runtime {};
		SourceJS::PluginManager Manager {};
		const std::size_t unWarningsBefore = g_unWarningCount;
		Manager.Initialize(&Paths, &Runtime);
		Require((Manager.GetPlugins().size() == 1) && HasPlugin(Manager, "Usable"), "non-directories do not interrupt plugin discovery");
		Require(g_unWarningCount == unWarningsBefore, "ordinary files and dangling links need no startup warning");
		Manager.Shutdown();
	}
} // namespace

int main(const int nArgumentCount, char const* const* const ppszArguments) {
	constexpr int kRequiredArgumentCount = 2;
	constexpr int kInvalidArgumentExitCode = 2;

	if (nArgumentCount != kRequiredArgumentCount) {
		std::fputs("Usage: Contracts <fixture-directory>\n", stderr);
		return kInvalidArgumentExitCode;
	}

	try {
		std::filesystem::path const PathRoot = ppszArguments[1];
		CheckShutdownDuringLoad(PathRoot / "LoadingShutdown", false);
		CheckShutdownDuringLoad(PathRoot / "ExecutingShutdown", true);
		CheckLoadPublicationFailure(PathRoot / "LoadPublication", false);
		CheckLoadPublicationFailure(PathRoot / "LoadPublicationRollback", true);
		CheckManifestReader(PathRoot);
		CheckManifest(PathRoot);
		CheckDisabledDirectory(PathRoot / "ManualDirectory");
		CheckManifestEscapes(PathRoot);
		CheckState(PathRoot / "Upper", "Disabled");
		CheckState(PathRoot / "Lower", "disabled-state");
		CheckUnloadReentry(PathRoot / "Reentry");
		CheckUnloadRetry(PathRoot / "Retry");
		CheckUnloadShutdown(PathRoot / "UnloadShutdown", false);
		CheckUnloadShutdown(PathRoot / "DisableShutdown", true);
		CheckStateChangesAfterDirectoryRemoval(PathRoot / "RemovedDirectory");
		CheckUnloadOtherPlugin(PathRoot / "UnloadOther");
		CheckFilesystemFailures(PathRoot);
		CheckDiscoverySkipsNonDirectories(PathRoot / "Discovery");

		std::puts("Plugin manager contracts passed (runtime/path/log doubles; no V8/server).");

		return 0;
	} catch (std::exception const& Exception) {
		std::fprintf(stderr, "Plugin manager contract failed: %s\n", Exception.what());
		return 1;
	}
}
