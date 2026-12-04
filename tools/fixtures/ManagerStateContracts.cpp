
// C++
#include <cstdio>

// STL
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <system_error>

// Third-party
#include <rapidjson/document.h>
#include <rapidjson/stringbuffer.h>
#include <rapidjson/writer.h>

// Project
#include "sourcejs/ManagerState.h"

namespace {

	constexpr char kDisabledKey[] = "Disabled";

	void Require(const bool bCondition, char const* const pszReason) {
		if (!bCondition) {
			throw std::runtime_error(pszReason);
		}
	}

	void WriteFile(std::filesystem::path const& PathFile, std::string const& strText) {
		std::ofstream OutputFile(PathFile, std::ios::binary);
		OutputFile << strText;
		OutputFile.close();
		Require(static_cast<bool>(OutputFile), "write fixture");
	}

	bool ReadDisabled(rapidjson::Document const& Document, std::string const& strName, bool& bDisabledOut) {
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

		auto itDisabled = itEntry->value.FindMember(kDisabledKey);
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

	bool SetDisabled(rapidjson::Document& Document, std::string const& strName, const bool bDisabled) {
		if (!Document.IsObject() || strName.empty()) {
			return false;
		}

		auto itEntry = Document.FindMember(strName.c_str());
		if (itEntry == Document.MemberEnd()) {
			rapidjson::Value Key(strName.c_str(), Document.GetAllocator());
			rapidjson::Value Entry(rapidjson::kObjectType);
			Entry.AddMember(kDisabledKey, bDisabled, Document.GetAllocator());
			Document.AddMember(Key, Entry, Document.GetAllocator());
		} else {
			if (!itEntry->value.IsObject()) {
				return false;
			}

			auto itDisabled = itEntry->value.FindMember(kDisabledKey);
			if (itDisabled == itEntry->value.MemberEnd()) {
				itEntry->value.AddMember(kDisabledKey, bDisabled, Document.GetAllocator());
			} else {
				itDisabled->value.SetBool(bDisabled);
			}
		}

		return true;
	}

	bool SerializeEntry(rapidjson::Document const& Document, std::string const& strName, std::string& strStateOut) {
		if (!Document.IsObject()) {
			return false;
		}

		auto itEntry = Document.FindMember(strName.c_str());
		if (itEntry == Document.MemberEnd()) {
			strStateOut = "{}";
			return true;
		}

		rapidjson::StringBuffer Buffer {};
		rapidjson::Writer<rapidjson::StringBuffer> Writer(Buffer);
		if (!itEntry->value.Accept(Writer)) {
			return false;
		}

		strStateOut.assign(Buffer.GetString(), Buffer.GetSize());

		return true;
	}

	void TestStates(std::filesystem::path const& PathRoot) {
		std::filesystem::path const PathPlugins = PathRoot / "data" / "PluginsState.json";
		std::filesystem::path const PathExtensions = PathRoot / "data" / "ExtensionsState.json";
		rapidjson::Document Document = SourceJS::ReadManagerState(PathPlugins);
		bool bDisabled = true;
		Require(Document.IsObject() && ReadDisabled(Document, "Named", bDisabled) && !bDisabled, "missing state means enabled");
		Require(SetDisabled(Document, "Named", true) && SourceJS::WriteManagerState(PathPlugins, Document), "save disabled state");
		Document = SourceJS::ReadManagerState(PathPlugins);
		Require(ReadDisabled(Document, "Named", bDisabled) && bDisabled, "restore disabled state");
		Document = SourceJS::ReadManagerState(PathExtensions);
		Require(Document.IsObject() && ReadDisabled(Document, "Named", bDisabled) && !bDisabled, "plugins and extensions use separate files");
		Document = SourceJS::ReadManagerState(PathPlugins);
		Require(SetDisabled(Document, "Other", true) && SourceJS::WriteManagerState(PathPlugins, Document), "save another disabled name");
		Document = SourceJS::ReadManagerState(PathPlugins);
		Require(SetDisabled(Document, "Named", false) && SourceJS::WriteManagerState(PathPlugins, Document), "atomically replace the state file");
		Document = SourceJS::ReadManagerState(PathPlugins);
		Require(ReadDisabled(Document, "Named", bDisabled) && !bDisabled, "restore enabled state");
		Require(ReadDisabled(Document, "Other", bDisabled) && bDisabled, "a write preserves other entries");
		Require(!std::filesystem::exists(PathPlugins.string() + ".sourcejs-write"), "no staging directory remains");

		WriteFile(PathPlugins, "{\"Named\":{\"Note\":\"keep\",\"Options\":{\"Retry\":3,\"Modes\":[\"A\",false]}},\"Other\":{\"Disabled\":true}}");
		Document = SourceJS::ReadManagerState(PathPlugins);
		std::string strState {};
		Require(SerializeEntry(Document, "Named", strState) && (strState == "{\"Note\":\"keep\",\"Options\":{\"Retry\":3,\"Modes\":[\"A\",false]}}"), "read all fields for one addon");
		Require(ReadDisabled(Document, "Named", bDisabled) && !bDisabled, "a record without Disabled is enabled");
		Require(SerializeEntry(Document, "Unknown", strState) && (strState == "{}"), "a missing record is empty");
		Require(SetDisabled(Document, "Named", true) && SourceJS::WriteManagerState(PathPlugins, Document), "add Disabled to a record containing custom fields");
		Document = SourceJS::ReadManagerState(PathPlugins);
		Require(SerializeEntry(Document, "Named", strState) && (strState == "{\"Note\":\"keep\",\"Options\":{\"Retry\":3,\"Modes\":[\"A\",false]},\"Disabled\":true}"), "adding Disabled preserves custom fields");
		Require(SetDisabled(Document, "Named", false) && SourceJS::WriteManagerState(PathPlugins, Document), "change Disabled in an extended record");
		Document = SourceJS::ReadManagerState(PathPlugins);
		Require(SerializeEntry(Document, "Named", strState) && (strState == "{\"Note\":\"keep\",\"Options\":{\"Retry\":3,\"Modes\":[\"A\",false]},\"Disabled\":false}"), "changing Disabled in an extended record");

		for (auto const& pszInvalidState : { "", "[]", "{\"Named\":[]}", "{\"Named\":{\"Disabled\":1}}", "{\"Named\":{\"Disabled\":\"true\"}}", "{\"Named\":{\"Disabled\":false,\"Disabled\":true}}", "{\"Named\":{\"Options\":{\"Retry\":1,\"Retry\":2}}}", "{\"Named\":{\"Disabled\":true},\"Named\":{\"Disabled\":false}}", "{\"Named\":{\"Disabled\":true}} garbage" }) {
			WriteFile(PathPlugins, pszInvalidState);
			Document = SourceJS::ReadManagerState(PathPlugins);
			Require(Document.IsNull(), "invalid state is rejected");
			Require(!SourceJS::WriteManagerState(PathPlugins, Document), "invalid state is not overwritten");
		}

		WriteFile(PathPlugins, "{\"Named\":{\"Options\":" + std::string(64, '[') + "0" + std::string(64, ']') + "}}");
		Document = SourceJS::ReadManagerState(PathPlugins);
		Require(Document.IsNull(), "excessive nesting is rejected");

		constexpr char kEmbeddedNUL[] = "{\"Named\":{\"Disabled\":false}}\0garbage";
		WriteFile(PathPlugins, std::string(kEmbeddedNUL, sizeof(kEmbeddedNUL) - 1));
		Document = SourceJS::ReadManagerState(PathPlugins);
		Require(Document.IsNull(), "raw NUL must not terminate parsing early");
		WriteFile(PathPlugins, std::string(4096, ' ') + "{\"Named\":{\"Disabled\":false}}");
		Document = SourceJS::ReadManagerState(PathPlugins);
		Require(ReadDisabled(Document, "Named", bDisabled) && !bDisabled, "read across several buffer boundaries");

		WriteFile(PathPlugins, "{\"Disabled\":[\"Named\",\"Other\",\"Named\"]}");
		Document = SourceJS::ReadManagerState(PathPlugins);
		Require(ReadDisabled(Document, "Named", bDisabled) && bDisabled, "legacy disabled names remain disabled");
		Require(SetDisabled(Document, "Named", false) && SourceJS::WriteManagerState(PathPlugins, Document), "update legacy document");
		Document = SourceJS::ReadManagerState(PathPlugins);
		Require(ReadDisabled(Document, "Other", bDisabled) && bDisabled, "legacy conversion preserves unrelated disabled names");
		std::ifstream StateFile(PathPlugins, std::ios::binary);
		std::string strWritten {};
		std::getline(StateFile, strWritten, '\0');
		Require(strWritten == "{\n\t\"Named\": {\n\t\t\"Disabled\": false\n\t},\n\t\"Other\": {\n\t\t\"Disabled\": true\n\t}\n}\n", "new state format and indentation");
		StateFile.close();

		Document = SourceJS::ReadManagerState(PathPlugins);
		Require(std::filesystem::create_directory(PathPlugins.string() + ".sourcejs-write"), "block staging directory");
		Require(!SourceJS::WriteManagerState(PathPlugins, Document), "a failed write reports failure");
		Document = SourceJS::ReadManagerState(PathPlugins);
		Require(ReadDisabled(Document, "Named", bDisabled) && !bDisabled, "failed write preserves old state");

		std::error_code ErrorCode {};
		std::filesystem::create_symlink(PathPlugins, PathExtensions, ErrorCode);
		if (!ErrorCode) {
			Document = SourceJS::ReadManagerState(PathExtensions);
			Require(Document.IsNull(), "redirected state is rejected");
			Require(!SourceJS::WriteManagerState(PathExtensions, Document), "redirected state cannot be written");
			Document = SourceJS::ReadManagerState(PathPlugins);
			Require(ReadDisabled(Document, "Named", bDisabled) && !bDisabled, "redirected writes preserve the target");
		}
	}

} // namespace

int main(const int nArgumentCount, char const* const* const ppszArguments) {
	if (nArgumentCount != 2) {
		std::fprintf(stderr, "Usage: ManagerStateContracts <new-fixture-directory>\n");
		return 2;
	}

	try {
		std::filesystem::path const PathRoot = ppszArguments[1];
		std::error_code ErrorCode {};
		if (!std::filesystem::create_directory(PathRoot, ErrorCode)) {
			std::fprintf(stderr, "[ERROR] ManagerStateContracts requires a new isolated directory.\n");
			return 2;
		}

		TestStates(PathRoot);
	} catch (std::exception const& Exception) {
		std::fprintf(stderr, "[ERROR] ManagerStateContracts failed: %s\n", Exception.what());
		return 1;
	}

	std::puts("ManagerStateContracts PASS: rapidjson documents, strict JSON, atomic writes and file isolation");

	return 0;
}
