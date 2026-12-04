#include "sourcejs/ManagerManifest.h"

// C++
#include <utility>

// STL
#include <fstream>
#include <string>
#include <string_view>

// Third-party
#include <rapidjson/document.h>
#include <rapidjson/error/en.h>

// Project
#include "sourcejs/LoadPath.h"

namespace SourceJS {

	namespace {

		bool ReadManifestFile(std::filesystem::path const& PathManifest, std::string& strTextOut) {
			constexpr std::streamsize kReadBufferSize = 4096;

			std::ifstream InputFile(PathManifest, std::ios::binary);
			if (!InputFile) {
				return false;
			}

			char arrBuffer[kReadBufferSize] {};
			std::string strText {};
			while (InputFile) {
				InputFile.read(arrBuffer, kReadBufferSize);
				strText.append(arrBuffer, static_cast<std::size_t>(InputFile.gcount()));
			}

			if (InputFile.bad() || !InputFile.eof()) {
				return false;
			}

			strTextOut.swap(strText);

			return true;
		}

		std::string ReadManagerListField(rapidjson::Document const& Manifest, char const* const pszKey) {
			auto itField = Manifest.FindMember(pszKey);
			if ((itField == Manifest.MemberEnd()) || !itField->value.IsString()) {
				return {};
			}

			// A descriptive field may contain JSON escapes, but still occupies one console line.
			std::string strValue = std::string(itField->value.GetString(), itField->value.GetStringLength());
			for (auto& chCharacter : strValue) {
				if ((static_cast<unsigned char>(chCharacter) < 0x20) || (chCharacter == 0x7F)) {
					chCharacter = ' ';
				}
			}

			const std::size_t unFirst = strValue.find_first_not_of(' ');
			if (unFirst == std::string::npos) {
				return {};
			}

			return strValue.substr(unFirst, strValue.find_last_not_of(' ') - unFirst + 1);
		}
	} // namespace

	bool ReadManagerManifest(std::filesystem::path const& PathManifest, const ManagerManifestType Type, ManagerManifest& ManifestOut, std::string& strErrorOut) {
		constexpr std::string_view kUTF8ByteOrderMark = "\xEF\xBB\xBF";

		const bool bExtension = Type == ManagerManifestType::Extension;
		char const* const pszPathKey = bExtension ? "Binary" : "Entry";
		ManagerManifest Candidate {};
		Candidate.m_PathLoadFile = bExtension ? "" : "index.js";
		Candidate.m_bAutoLoad = true;
		if (PathManifest.empty()) {
			ManifestOut = std::move(Candidate);
			return true;
		}

		std::string strText {};
		if (!ReadManifestFile(PathManifest, strText)) {
			strErrorOut = "Could not read manifest";
			return false;
		}

		// A raw NUL can look like end of input even to RapidJSON's length-bounded parser.
		if (strText.find('\0') != std::string::npos) {
			strErrorOut = "Manifest contains a raw NUL byte";
			return false;
		}

		std::string_view strvText = strText;
		if (strvText.starts_with(kUTF8ByteOrderMark)) {
			strvText.remove_prefix(kUTF8ByteOrderMark.size());
		}

		rapidjson::Document Document {};
		Document.Parse<rapidjson::kParseValidateEncodingFlag | rapidjson::kParseIterativeFlag>(strvText.data(), strvText.size());
		if (Document.HasParseError()) {
			strErrorOut = "Invalid JSON at byte " + std::to_string(Document.GetErrorOffset() + (strText.size() - strvText.size())) + ": " + rapidjson::GetParseError_En(Document.GetParseError());
			return false;
		}

		if (!Document.IsObject()) {
			strErrorOut = "Manifest must be a JSON object";
			return false;
		}

		bool bSawLoadPath = false;
		bool bSawAutoLoad = false;
		for (auto const& Member : Document.GetObject()) {
			std::string_view const strvKey = std::string_view(Member.name.GetString(), Member.name.GetStringLength());
			if (bExtension && ((strvKey == "binary") || (strvKey == "autoload"))) {
				strErrorOut = "Use Binary and Autoload instead of binary and autoload";
				return false;
			}

			if (strvKey == "Autoload") {
				if (bSawAutoLoad || !Member.value.IsBool()) {
					strErrorOut = "Autoload must be a single boolean";
					return false;
				}

				Candidate.m_bAutoLoad = Member.value.GetBool();
				bSawAutoLoad = true;
			}

			if (strvKey == pszPathKey) {
				if (bSawLoadPath || !Member.value.IsString()) {
					strErrorOut = std::string(pszPathKey) + " must be a single string";
					return false;
				}

				std::string_view const strvLoadPath = std::string_view(Member.value.GetString(), Member.value.GetStringLength());
				if (!(bExtension && strvLoadPath.empty()) && !LoadPath::IsRelativeManifestPath(strvLoadPath)) {
					strErrorOut = std::string(pszPathKey) + " must be a relative path inside the add-on directory";
					return false;
				}

				Candidate.m_PathLoadFile = std::u8string(strvLoadPath.begin(), strvLoadPath.end());
				bSawLoadPath = true;
			}
		}

		Candidate.m_strVersion = ReadManagerListField(Document, "Version");
		Candidate.m_strAuthor = ReadManagerListField(Document, "Author");
		ManifestOut = std::move(Candidate);

		return true;
	}

	std::string FormatManagerListLine(const std::size_t unIndex, std::string const& strName, std::string const& strVersion, std::string const& strAuthor, std::filesystem::path const& PathRoot, std::filesystem::path const& PathFile, const bool bCleanupPending) {
		std::string strLine = std::to_string(unIndex) + ". " + strName;
		if (!strVersion.empty()) {
			strLine += " [Version " + strVersion + ']';
		}

		if (!strAuthor.empty()) {
			strLine += " [" + strAuthor + ']';
		}

		if (bCleanupPending) {
			strLine += " [cleanup pending]";
		}

		std::filesystem::path PathDisplay = std::filesystem::path(".") / PathFile.lexically_relative(PathRoot).lexically_normal();
		PathDisplay.make_preferred();
		std::u8string const strDisplayPath = PathDisplay.u8string();
		strLine += " [";
		// Append the UTF-8 path bytes without a locale-dependent conversion.
		strLine.append(reinterpret_cast<char const*>(strDisplayPath.data()), strDisplayPath.size());
		strLine += ']';

		return strLine;
	}
} // namespace SourceJS
