"use strict";

const FileSystem = require("node:fs");

function ReadEngineDocumentation(strDocumentationPath, strSDKHeading = null) {
	const strSource = FileSystem.readFileSync(strDocumentationPath, "utf8").replace(/\r\n/g, "\n");
	const strSDKMarker = "\n## SDK-specific operations\n";
	const nSDKSectionIndex = strSource.indexOf(strSDKMarker);
	if (nSDKSectionIndex < 0) {
		throw new Error("Missing SDK-specific operations in " + strDocumentationPath);
	}

	if (strSDKHeading === null) {
		return strSource.slice(0, nSDKSectionIndex);
	}

	const strSDKHeadingMarker = "\n### " + strSDKHeading + "\n";
	const nHeadingIndex = strSource.indexOf(strSDKHeadingMarker, nSDKSectionIndex + strSDKMarker.length);
	if (nHeadingIndex < 0) {
		throw new Error("Missing SDK section " + strSDKHeading + " in " + strDocumentationPath);
	}

	const unBodyIndex = nHeadingIndex + strSDKHeadingMarker.length;
	const nNextHeadingIndex = strSource.indexOf("\n### ", unBodyIndex);

	return (nNextHeadingIndex < 0) ? strSource.slice(unBodyIndex) : strSource.slice(unBodyIndex, nNextHeadingIndex);
}

module.exports = { ReadEngineDocumentation };
