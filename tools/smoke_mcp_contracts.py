"""Validate static MCP protocol, capability and CLI contracts."""

import json
import re
from pathlib import Path

g_PathRepository = Path(__file__).resolve().parents[1]

def ReadText(PathFile):
	return PathFile.read_text(encoding="utf-8")

def Require(bCondition, strMessage):
	if not bCondition:
		raise AssertionError(strMessage)

def ExtractCapabilities(strServerSource):
	unStart = strServerSource.find(r'"{\"tools')
	Require(unStart >= 0, "The static MCP capabilities payload is missing.")

	strLiteralPattern = r'"(?:[^"\\\r\n]|\\[^\r\n])*"'
	LiteralSequence = re.match(rf"((?:{strLiteralPattern}\s*)+);", strServerSource[unStart:])
	Require(LiteralSequence is not None, "The static MCP capabilities payload is unterminated.")

	try:
		strPayload = "".join(json.loads(strLiteral) for strLiteral in re.findall(strLiteralPattern, LiteralSequence.group(1)))
		return json.loads(strPayload)
	except json.JSONDecodeError as Error:
		raise AssertionError(f"The static MCP capabilities payload is invalid: {Error}") from Error

def ExtractToolNames(strServerSource):
	return re.findall(r'AddTool\(Tools, Allocator, "([^"]+)"', strServerSource)

def ExtractResourceNames(strServerSource):
	return re.findall(r'AddResource\(Resources, Allocator, "([^"]+)"', strServerSource)

def ExtractPromptNames(strServerSource):
	return re.findall(r'AddPrompt\(Prompts, Allocator, "([^"]+)"', strServerSource)

def CheckToolSchemas(strServerSource):
	vecToolLines = [strLine for strLine in strServerSource.splitlines() if "AddTool(Tools, Allocator," in strLine]
	Require(vecToolLines, "No static MCP tool registrations were found.")
	for strLine in vecToolLines:
		strToolName = re.search(r'AddTool\(Tools, Allocator, "([^"]+)"', strLine)
		Require(strToolName is not None, f"Could not parse an AddTool registration: {strLine}")
		Require(strLine.count("Make") >= 2, f"Tool {strToolName.group(1)} does not expose input and output schemas.")
		Require(strLine.rstrip().endswith("true);") or strLine.rstrip().endswith("false);"), f"Tool {strToolName.group(1)} has no read-only marker.")

def CheckNativeHookContract(strServerSource):
	strToolLine = next((strLine for strLine in strServerSource.splitlines() if '"sourcejs.hooks.create"' in strLine and "AddTool" in strLine), "")
	Require(strToolLine, "sourcejs.hooks.create registration is missing.")
	Require("MakeMemoryHookCreateInputSchema" in strToolLine, "sourcejs.hooks.create input schema is missing.")
	Require("MakeMemoryHookOutputSchema" in strToolLine, "sourcejs.hooks.create output schema is missing.")
	Require("bNativeTool" in strServerSource and 'strvName == "sourcejs.hooks.create"' in strServerSource, "sourcejs.hooks.create native scope classification is missing.")
	Require("IsMemoryHookArgumentType" in strServerSource and "IsMemoryHookReturnType" in strServerSource, "Native hook ABI validators are missing.")
	Require("HasHookAtAddress" in strServerSource, "Native hook duplicate-address guard is missing.")

def CheckFilesystemContract(strServerSource):
	for strToolName in ("sourcejs.files.list", "sourcejs.files.read", "sourcejs.files.write", "sourcejs.files.delete", "sourcejs.config.list", "sourcejs.config.get", "sourcejs.config.set", "sourcejs.config.reload"):
		Require(f'"{strToolName}"' in strServerSource, f"{strToolName} registration or handler is missing.")
	Require("ResolveMCPFilePath" in strServerSource, "MCP filesystem path resolver is missing.")
	Require("weakly_canonical" in strServerSource, "MCP filesystem canonicalization guard is missing.")
	Require('Component == ".."' in strServerSource, "MCP filesystem traversal rejection is missing.")
	Require("WriteMCPFileText" in strServerSource and "kMaximumBodyBytes" in strServerSource, "MCP filesystem write bounds are missing.")

def CheckCLI(strDispatcherSource):
	vecCommands = [
		"sjs version",
		"sjs profiler",
		"sjs extensions load <name>",
		"sjs extensions list",
		"sjs extensions [unload|reload|disable|enable] <name/index>",
		"sjs extensions [unload_all|reload_all]",
		"sjs selfcheck",
		"sjs auth",
		"sjs modules",
		"sjs plugins load <name>",
		"sjs plugins [unload|reload|disable|enable] <name/index>",
		"sjs plugins [unload_all|reload_all]",
		"sjs minifastdl",
		"sjs minifastdl status",
		"sjs minifastdl enable [--enable-bz2] [--public] [--port <port>]",
		"sjs minifastdl disable",
		"sjs mcp",
		"sjs mcp status",
		"sjs mcp enable [--public] [--port <port>]",
		"sjs mcp disable [--grace <seconds>]",
		"sjs mcp auth",
		"sjs mcp auth status",
		"sjs mcp auth configure",
		"sjs mcp auth rotate",
		"sjs mcp clients",
		"sjs mcp clients list",
		"sjs mcp clients revoke <id>",
		"sjs mcp policy",
		"sjs mcp policy show",
		"sjs mcp policy reload",
		"sjs mcp audit",
		"sjs mcp audit query [options]",
	]
	unPreviousOffset = -1
	for strCommand in vecCommands:
		unOffset = strDispatcherSource.find(strCommand, unPreviousOffset + 1)
		Require(unOffset > unPreviousOffset, f"CLI command is missing or out of order: {strCommand}")
		unPreviousOffset = unOffset

def CheckTransport(strServerSource, strCMakeSource, strMiniFastDLSource):
	Require('constexpr char kMCPEndpoint[] = "/mcp"' in strServerSource, "The MCP endpoint must be /mcp.")
	Require('constexpr char kProtocolVersion[] = "2025-11-25"' in strServerSource, "The pinned MCP protocol version is missing.")
	Require("EVHTTP_REQ_POST" in strServerSource, "MCP POST handling is missing.")
	Require("EVHTTP_REQ_GET" in strServerSource, "MCP GET SSE handling is missing.")
	Require("evhttp" in strServerSource, "The MCP listener must use libevent evhttp.")
	Require("stdio" not in strServerSource.lower(), "The MCP adapter must not implement stdio transport.")
	Require("OpenSSL::SSL" not in strCMakeSource, "The SourceJS target must not link OpenSSL::SSL.")
	Require("OpenSSL::Crypto" in strCMakeSource, "The SourceJS target must link OpenSSL::Crypto for JWT.")
	Require("EVENT__DISABLE_OPENSSL ON" in strMiniFastDLSource, "MiniFastDL/libevent OpenSSL support must remain disabled.")
	Require("SSL_CTX" not in strServerSource, "The MCP listener must not create a TLS context.")
	Require("bufferevent_openssl" not in strServerSource, "The MCP listener must not create an OpenSSL bufferevent.")
	Require('"http://" + m_strBindAddress' in strServerSource, "MCP status must publish an HTTP endpoint.")

def CheckScopes(strServerSource):
	for strScope in ("sourcejs.read", "sourcejs.observe", "sourcejs.control", "sourcejs.moderate", "sourcejs.admin", "sourcejs.native", "sourcejs.root"):
		Require(strScope in strServerSource, f"MCP scope is missing: {strScope}")

def CheckNames(strRepository):
	for PathRoot in (strRepository / "src", strRepository / "docs", strRepository / "cmake", strRepository / "tools"):
		for PathFile in PathRoot.rglob("*"):
			if not PathFile.is_file() or PathFile.suffix.lower() not in {".cpp", ".h", ".md", ".cmake", ".py"}:
				continue
			strText = ReadText(PathFile)
			Require("M" + "cp" not in strText, f"Mixed-case MCP identifier found in {PathFile}.")

def CheckStaticContracts(Contracts, strServerSource, vecTools, vecResources, vecTemplates):
	vecMissingTools = sorted(set(Contracts["Tools"]) - set(vecTools))
	Require(not vecMissingTools, f"The implementation is missing required MCP tools: {vecMissingTools}")

	vecMissingResources = sorted(set(Contracts["Resources"]) - (set(vecResources) | set(vecTemplates)))
	Require(not vecMissingResources, f"The implementation is missing required MCP resources: {vecMissingResources}")

	vecMissingEvents = [strTopic for strTopic in Contracts["Events"] if ('\\"' + strTopic + '\\"') not in strServerSource]
	Require(not vecMissingEvents, f"The implementation is missing required MCP event topics: {vecMissingEvents}")

def Main():
	PathServer = g_PathRepository / "src" / "sourcejs" / "MCPServer.cpp"
	PathDispatcher = g_PathRepository / "src" / "sourcejs" / "CommandDispatcher.cpp"
	PathCMake = g_PathRepository / "CMakeLists.txt"
	PathMiniFastDL = g_PathRepository / "cmake" / "SourceJSMiniFastDL.cmake"
	PathContracts = g_PathRepository / "tools" / "fixtures" / "mcp_static_contracts.json"
	strServerSource = ReadText(PathServer)
	strDispatcherSource = ReadText(PathDispatcher)
	strCMakeSource = ReadText(PathCMake)
	strMiniFastDLSource = ReadText(PathMiniFastDL)
	Capabilities = ExtractCapabilities(strServerSource)
	vecTools = ExtractToolNames(strServerSource)
	vecResources = ExtractResourceNames(strServerSource)
	vecPrompts = ExtractPromptNames(strServerSource)
	vecTemplates = re.findall(r'AddResourceTemplate\(Templates, Allocator, "([^"]+)"', strServerSource)

	Require(len(vecTools) == len(set(vecTools)), "Static MCP tool registrations contain duplicates.")
	Require(set(vecTools) == set(Capabilities["tools"]), "tools/list and sourcejs://capabilities tool names differ.")
	Require(set(vecResources).issubset(set(Capabilities["resources"])), "A registered resource is missing from sourcejs://capabilities.")
	Require(set(vecPrompts) == set(Capabilities["prompts"]), "prompts/list and sourcejs://capabilities prompt names differ.")
	CheckToolSchemas(strServerSource)
	CheckNativeHookContract(strServerSource)
	CheckFilesystemContract(strServerSource)
	CheckCLI(strDispatcherSource)
	CheckTransport(strServerSource, strCMakeSource, strMiniFastDLSource)
	CheckScopes(strServerSource)
	CheckStaticContracts(json.loads(ReadText(PathContracts)), strServerSource, vecTools, vecResources, vecTemplates)
	CheckNames(g_PathRepository)
	print(f"MCP static contracts passed: {len(vecTools)} tools, {len(vecResources)} resources, {len(vecPrompts)} prompts.")

if __name__ == "__main__":
	Main()
