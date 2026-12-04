#include "sourcejs/SourceSDKKeyValues.h"

// General
#include "filesystem.h"
#include "tier1/KeyValues.h"
#include "tier1/utlbuffer.h"

// C++
#include <cstddef>

// STL
#include <string>

namespace SourceJS {

	bool ConvertSourceSDKKeyValuesToString(KeyValues* const pKeyValues, std::string& strOutputOut) {
		if (!pKeyValues) {
			return false;
		}

		CUtlBuffer OutputBuffer = CUtlBuffer(0, 0, CUtlBuffer::TEXT_BUFFER);
		pKeyValues->RecursiveSaveToFile(OutputBuffer, 0);
		if (!OutputBuffer.IsValid()) {
			return false;
		}

		const int nLength = OutputBuffer.TellPut();
		if ((nLength < 0) || (nLength > OutputBuffer.Size())) {
			return false;
		}

		char const* const pszData = static_cast<char const*>(OutputBuffer.Base());
		if (!pszData && (nLength != 0)) {
			return false;
		}

		strOutputOut.assign(pszData ? pszData : "", static_cast<std::size_t>(nLength));

		return true;
	}

	std::string StripSourceModGameDataComments(std::string const& strSource) {
		constexpr unsigned char kUTF8ByteOrderMarkFirstByte = 0xEF;
		constexpr unsigned char kUTF8ByteOrderMarkSecondByte = 0xBB;
		constexpr unsigned char kUTF8ByteOrderMarkThirdByte = 0xBF;
		constexpr std::size_t kUTF8ByteOrderMarkByteCount = 3;
		constexpr char kCommentDelimiterPadding[] = "  ";

		std::size_t unStartIndex = 0;
		if ((strSource.size() >= kUTF8ByteOrderMarkByteCount)
			&& (static_cast<unsigned char>(strSource[0]) == kUTF8ByteOrderMarkFirstByte)
			&& (static_cast<unsigned char>(strSource[1]) == kUTF8ByteOrderMarkSecondByte)
			&& (static_cast<unsigned char>(strSource[2]) == kUTF8ByteOrderMarkThirdByte)) {
			unStartIndex = kUTF8ByteOrderMarkByteCount;
		}

		// Replacing comment text preserves line feeds and byte offsets after the optional BOM.
		std::string strGameData {};
		strGameData.reserve(strSource.size() - unStartIndex);

		bool bInsideQuotedString = false;
		bool bInsideLineComment = false;
		bool bInsideBlockComment = false;
		bool bEscapePending = false;

		for (std::size_t unCharacterIndex = unStartIndex; unCharacterIndex < strSource.size(); ++unCharacterIndex) {
			const char chCurrentCharacter = strSource[unCharacterIndex];
			const char chNextCharacter = ((unCharacterIndex + 1) < strSource.size()) ? strSource[unCharacterIndex + 1] : '\0';

			if (bInsideLineComment) {
				if (chCurrentCharacter == '\n') {
					strGameData.push_back(chCurrentCharacter);
					bInsideLineComment = false;
				} else {
					strGameData.push_back(' ');
				}

				continue;
			}

			if (bInsideBlockComment) {
				if ((chCurrentCharacter == '*') && (chNextCharacter == '/')) {
					strGameData.append(kCommentDelimiterPadding);
					++unCharacterIndex;
					bInsideBlockComment = false;
				} else if (chCurrentCharacter == '\n') {
					strGameData.push_back(chCurrentCharacter);
				} else {
					strGameData.push_back(' ');
				}

				continue;
			}

			if (bInsideQuotedString) {
				strGameData.push_back(chCurrentCharacter);

				if (bEscapePending) {
					bEscapePending = false;
				} else if (chCurrentCharacter == '\\') {
					bEscapePending = true;
				} else if (chCurrentCharacter == '"') {
					bInsideQuotedString = false;
				}

				continue;
			}

			if (chCurrentCharacter == '"') {
				bInsideQuotedString = true;
				strGameData.push_back(chCurrentCharacter);
			} else if ((chCurrentCharacter == '/') && (chNextCharacter == '/')) {
				strGameData.append(kCommentDelimiterPadding);
				++unCharacterIndex;
				bInsideLineComment = true;
			} else if ((chCurrentCharacter == '/') && (chNextCharacter == '*')) {
				strGameData.append(kCommentDelimiterPadding);
				++unCharacterIndex;
				bInsideBlockComment = true;
			} else if (chCurrentCharacter == ';') {
				strGameData.push_back(' ');
				bInsideLineComment = true;
			} else {
				strGameData.push_back(chCurrentCharacter);
			}
		}

		return strGameData;
	}

	bool LoadSourceSDKKeyValuesFromBuffer(KeyValues* const pKeyValues, IFileSystem* const pFileSystem, std::string const& strBuffer, const bool bUsesEscapeSequences) {
		if (!pKeyValues || !pFileSystem) {
			return false;
		}

		pKeyValues->UsesEscapeSequences(bUsesEscapeSequences);

		return pKeyValues->LoadFromBuffer("SourceJS", strBuffer.c_str(), pFileSystem, nullptr);
	}

	bool LoadSourceSDKKeyValuesFromFile(KeyValues* const pKeyValues, IFileSystem* const pFileSystem, std::string const& strPath, const bool bUsesEscapeSequences) {
		if (!pKeyValues || !pFileSystem) {
			return false;
		}

		pKeyValues->UsesEscapeSequences(bUsesEscapeSequences);

		return pKeyValues->LoadFromFile(pFileSystem, strPath.c_str(), nullptr);
	}

	bool SaveSourceSDKKeyValuesToFile(KeyValues* const pKeyValues, IFileSystem* const pFileSystem, std::string const& strPath) {
		if (!pKeyValues || !pFileSystem) {
			return false;
		}

		return pKeyValues->SaveToFile(pFileSystem, strPath.c_str(), nullptr);
	}
} // namespace SourceJS
