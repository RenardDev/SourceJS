#include "sourcejs/ManagerState.h"

// C++
#include <cstddef>

// STL
#include <fstream>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_set>

// Third-party
#include <rapidjson/document.h>
#include <rapidjson/prettywriter.h>
#include <rapidjson/stringbuffer.h>
#include <rapidjson/writer.h>

namespace SourceJS {

	namespace {

		constexpr char kDisabledKey[] = "Disabled";

		bool IsStateName(std::string_view strvName) {
			return !strvName.empty() && (strvName != ".") && (strvName != "..") && (strvName.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_.") == std::string_view::npos);
		}

		bool ConvertLegacyState(rapidjson::Value const& Names, rapidjson::Document& ConvertedOut) {
			for (auto const& Name : Names.GetArray()) {
				if (!Name.IsString() || !IsStateName(std::string_view(Name.GetString(), Name.GetStringLength()))) {
					return false;
				}
			}

			ConvertedOut.SetObject();
			for (auto const& Name : Names.GetArray()) {
				if (ConvertedOut.FindMember(Name) == ConvertedOut.MemberEnd()) {
					rapidjson::Value Key(Name, ConvertedOut.GetAllocator());
					rapidjson::Value State(rapidjson::kObjectType);
					State.AddMember(kDisabledKey, true, ConvertedOut.GetAllocator());
					ConvertedOut.AddMember(Key, State, ConvertedOut.GetAllocator());
				}
			}

			return true;
		}

		bool IsValidStateValue(rapidjson::Value const& Value, const std::size_t unDepth) {
			// RapidJSON visits values recursively when writing a validated record.
			constexpr std::size_t kMaximumStateDepth = 64;

			if (unDepth > kMaximumStateDepth) {
				return false;
			}

			if (Value.IsArray()) {
				for (auto const& Element : Value.GetArray()) {
					if (!IsValidStateValue(Element, unDepth + 1)) {
						return false;
					}
				}
			}

			if (Value.IsObject()) {
				std::unordered_set<std::string_view> usetFields {};
				for (auto const& Member : Value.GetObject()) {
					std::string_view const strvField(Member.name.GetString(), Member.name.GetStringLength());
					if (!usetFields.insert(strvField).second || !IsValidStateValue(Member.value, unDepth + 1)) {
						return false;
					}
				}
			}

			return true;
		}

		bool IsValidStateRecord(rapidjson::Value const& State) {
			if (!State.IsObject()) {
				return false;
			}

			auto itDisabled = State.FindMember(kDisabledKey);

			return ((itDisabled == State.MemberEnd()) || itDisabled->value.IsBool()) && IsValidStateValue(State, 0);
		}

		bool IsValidStateDocument(rapidjson::Value const& Document) {
			if (!Document.IsObject()) {
				return false;
			}

			std::unordered_set<std::string_view> usetNames {};
			for (auto const& Member : Document.GetObject()) {
				std::string_view const strvName = std::string_view(Member.name.GetString(), Member.name.GetStringLength());
				if (!IsStateName(strvName) || !usetNames.insert(strvName).second || !IsValidStateRecord(Member.value)) {
					return false;
				}
			}

			return true;
		}

		bool WriteManagerStateFile(std::filesystem::path const& PathState, rapidjson::Document const& Document) {
			rapidjson::StringBuffer Buffer {};
			rapidjson::PrettyWriter<rapidjson::StringBuffer> Writer(Buffer);
			Writer.SetIndent('\t', 1);
			if (!Document.Accept(Writer)) {
				return false;
			}

			std::error_code Error {};
			std::filesystem::create_directories(PathState.parent_path(), Error);
			if (Error) {
				return false;
			}

			// Reserve a same-filesystem staging directory without following an existing link.
			std::filesystem::path PathTemporaryDirectory = PathState;
			PathTemporaryDirectory += ".sourcejs-write";
			if (!std::filesystem::create_directory(PathTemporaryDirectory, Error)) {
				return false;
			}

			std::filesystem::path const PathTemporaryFile = PathTemporaryDirectory / PathState.filename();
			std::ofstream OutputFile(PathTemporaryFile, std::ios::binary);
			OutputFile.write(Buffer.GetString(), static_cast<std::streamsize>(Buffer.GetSize()));
			OutputFile.put('\n');
			OutputFile.close();
			const bool bWritten = static_cast<bool>(OutputFile);
			if (bWritten) {
				std::filesystem::rename(PathTemporaryFile, PathState, Error);
			}

			const bool bSaved = bWritten && !Error;
			std::filesystem::remove(PathTemporaryFile, Error);
			std::filesystem::remove(PathTemporaryDirectory, Error);

			return bSaved;
		}
	} // namespace

	rapidjson::Document ReadManagerState(std::filesystem::path const& PathState) {
		constexpr std::streamsize kReadBufferSize = 1024;

		std::error_code Error {};
		std::filesystem::file_status const Status = std::filesystem::symlink_status(PathState, Error);
		if ((Status.type() == std::filesystem::file_type::not_found) && (!Error || (Error == std::errc::no_such_file_or_directory))) {
			return rapidjson::Document(rapidjson::kObjectType);
		}

		if (Error || !std::filesystem::is_regular_file(Status)) {
			return {};
		}

		std::ifstream InputFile(PathState, std::ios::binary);
		if (!InputFile) {
			return {};
		}

		char arrBuffer[kReadBufferSize] {};
		std::string strState {};
		while (InputFile) {
			InputFile.read(arrBuffer, kReadBufferSize);
			strState.append(arrBuffer, static_cast<std::size_t>(InputFile.gcount()));
		}

		// RapidJSON treats a raw NUL as end of input even with a bounded length.
		if (InputFile.bad() || !InputFile.eof() || (strState.find('\0') != std::string::npos)) {
			return {};
		}

		rapidjson::Document Document {};
		Document.Parse<rapidjson::kParseValidateEncodingFlag | rapidjson::kParseIterativeFlag>(strState.data(), strState.size());
		if (Document.HasParseError() || !Document.IsObject()) {
			// Preserve RapidJSON parse diagnostics on the null result.
			Document.SetNull();
			return Document;
		}

		auto itLegacy = Document.FindMember(kDisabledKey);
		if ((Document.MemberCount() == 1) && (itLegacy != Document.MemberEnd()) && itLegacy->value.IsArray()) {
			rapidjson::Document Converted {};
			if (!ConvertLegacyState(itLegacy->value, Converted)) {
				return {};
			}

			return Converted;
		}

		if (!IsValidStateDocument(Document)) {
			return {};
		}

		return Document;
	}

	bool WriteManagerState(std::filesystem::path const& PathState, rapidjson::Document const& Document) {
		if (!IsValidStateDocument(Document)) {
			return false;
		}

		return WriteManagerStateFile(PathState, Document);
	}
} // namespace SourceJS
