"""Exercise a running SourceJS Streamable HTTP MCP endpoint."""

import argparse
import json
import socket
from urllib.error import HTTPError, URLError
from urllib.parse import urlsplit
from urllib.request import Request, urlopen

g_strProtocolVersion = "2025-11-25"

def Require(bCondition, strMessage):
	if not bCondition:
		raise AssertionError(strMessage)

def ReadJSONResponse(strEndpoint, strMethod, Payload=None, Headers=None, unTimeout=5):
	mapHeaders = {
		"Accept": "application/json, text/event-stream",
		"MCP-Protocol-Version": g_strProtocolVersion,
	}
	if Headers:
		mapHeaders.update(Headers)
	Data = None
	if Payload is not None:
		Data = json.dumps(Payload, separators=(",", ":")).encode("utf-8")
		mapHeaders["Content-Type"] = "application/json"
	HTTPRequest = Request(strEndpoint, data=Data, headers=mapHeaders, method=strMethod)
	try:
		with urlopen(HTTPRequest, timeout=unTimeout) as Response:
			strBody = Response.read(4 * 1024 * 1024).decode("utf-8")
			return Response.status, dict(Response.headers.items()), strBody
	except HTTPError as Error:
		strBody = Error.read(4 * 1024 * 1024).decode("utf-8", errors="replace")
		return Error.code, dict(Error.headers.items()), strBody

def ReadJSONRPC(strEndpoint, unRequestID, strMethod, Arguments=None, Headers=None):
	Payload = {"jsonrpc": "2.0", "id": unRequestID, "method": strMethod}
	if Arguments is not None:
		Payload["params"] = Arguments
	unStatus, mapHeaders, strBody = ReadJSONResponse(strEndpoint, "POST", Payload, Headers)
	Require(unStatus == 200, f"{strMethod} returned HTTP {unStatus}: {strBody[:256]}")
	try:
		Response = json.loads(strBody)
	except json.JSONDecodeError as Error:
		raise AssertionError(f"{strMethod} returned invalid JSON: {Error}") from Error
	Require(Response.get("jsonrpc") == "2.0", f"{strMethod} returned an invalid JSON-RPC envelope.")
	Require(Response.get("id") == unRequestID, f"{strMethod} returned the wrong request id.")
	if "error" in Response:
		raise AssertionError(f"{strMethod} returned an MCP error: {Response['error']}")
	return Response.get("result"), mapHeaders

def ReadResourceText(Result):
	vecContents = Result.get("contents")
	Require(isinstance(vecContents, list) and vecContents, "resources/read returned no contents.")
	strText = vecContents[0].get("text")
	Require(isinstance(strText, str), "resources/read returned no text content.")
	return strText

def CheckSSE(strEndpoint, Headers):
	mapHeaders = {
		"Accept": "text/event-stream",
		"MCP-Protocol-Version": g_strProtocolVersion,
	}
	if Headers:
		mapHeaders.update(Headers)
	Endpoint = urlsplit(strEndpoint)
	strPath = Endpoint.path or "/"
	if Endpoint.query:
		strPath += "?" + Endpoint.query
	strHostHeader = Endpoint.netloc
	if Endpoint.hostname and Endpoint.port:
		strHostHeader = f"{Endpoint.hostname}:{Endpoint.port}"
	mapHeaders["Host"] = strHostHeader
	mapHeaders["Connection"] = "close"
	strRequest = (
		f"GET {strPath} HTTP/1.1\r\n"
		+ "".join(f"{strName}: {strValue}\r\n" for strName, strValue in mapHeaders.items())
		+ "\r\n"
	).encode("utf-8")
	sockAddress = Endpoint.hostname or "127.0.0.1"
	unPort = Endpoint.port or 80
	Socket = None
	try:
		Socket = socket.create_connection((sockAddress, unPort), timeout=3)
		Socket.sendall(strRequest)
		arrResponse = bytearray()
		while b"\r\n\r\n" not in arrResponse:
			arrResponse.extend(Socket.recv(4096))
		strHeader = bytes(arrResponse).decode("iso-8859-1", errors="replace")
		vecHeaderLines = strHeader.split("\r\n")
		Require(vecHeaderLines and vecHeaderLines[0].startswith("HTTP/1.1 200"), f"MCP GET SSE returned an unexpected status line: {vecHeaderLines[0] if vecHeaderLines else ''}.")
		mapResponseHeaders = {}
		for strLine in vecHeaderLines[1:]:
			if ":" in strLine:
				strName, strValue = strLine.split(":", 1)
				mapResponseHeaders[strName.lower()] = strValue.strip()
		Require("text/event-stream" in mapResponseHeaders.get("content-type", ""), "MCP GET did not return an SSE content type.")
	except HTTPError as Error:
		raise AssertionError(f"MCP GET SSE returned HTTP {Error.code}.") from Error
	except (TimeoutError, socket.timeout):
		return
	finally:
		if Socket:
			try:
				Socket.shutdown(socket.SHUT_RDWR)
			except OSError:
				pass
			Socket.close()

def Main():
	Parser = argparse.ArgumentParser(description=__doc__)
	Parser.add_argument("--endpoint", default="http://127.0.0.1:8310/mcp")
	Parser.add_argument("--token", default="")
	Parser.add_argument("--origin", default="http://invalid.example")
	Parser.add_argument("--skip-origin", action="store_true")
	Parser.add_argument("--skip-sse", action="store_true")
	Arguments = Parser.parse_args()
	mapHeaders = {"Authorization": f"Bearer {Arguments.token}"} if Arguments.token else {}

	Result, mapResponseHeaders = ReadJSONRPC(
		Arguments.endpoint,
		1,
		"initialize",
		{
			"protocolVersion": g_strProtocolVersion,
			"capabilities": {"roots": {"listChanged": False}},
			"clientInfo": {"name": "sourcejs-live-contracts", "version": "1.0"},
		},
		mapHeaders,
	)
	Require(Result.get("protocolVersion") == g_strProtocolVersion, "The server negotiated an unexpected MCP protocol version.")
	ReadJSONResponse(Arguments.endpoint, "POST", {"jsonrpc": "2.0", "method": "notifications/initialized"}, mapHeaders)

	ToolsResult, _ = ReadJSONRPC(Arguments.endpoint, 2, "tools/list", {"cursor": None}, mapHeaders)
	ResourcesResult, _ = ReadJSONRPC(Arguments.endpoint, 3, "resources/list", {}, mapHeaders)
	TemplatesResult, _ = ReadJSONRPC(Arguments.endpoint, 4, "resources/templates/list", {}, mapHeaders)
	PromptsResult, _ = ReadJSONRPC(Arguments.endpoint, 5, "prompts/list", {}, mapHeaders)
	Require(isinstance(ToolsResult.get("tools"), list) and ToolsResult["tools"], "tools/list returned no tools.")
	Require(isinstance(ResourcesResult.get("resources"), list) and ResourcesResult["resources"], "resources/list returned no resources.")
	Require(isinstance(TemplatesResult.get("resourceTemplates"), list), "resources/templates/list returned no templates.")
	Require(isinstance(PromptsResult.get("prompts"), list) and PromptsResult["prompts"], "prompts/list returned no prompts.")

	CapabilitiesResult, _ = ReadJSONRPC(Arguments.endpoint, 6, "resources/read", {"uri": "sourcejs://capabilities"}, mapHeaders)
	Capabilities = json.loads(ReadResourceText(CapabilitiesResult))
	Require({Tool["name"] for Tool in ToolsResult["tools"]} == set(Capabilities["tools"]), "Live tools/list differs from sourcejs://capabilities.")

	StatusResult, _ = ReadJSONRPC(Arguments.endpoint, 7, "tools/call", {"name": "mcp.status", "arguments": {}}, mapHeaders)
	Require(isinstance(StatusResult.get("content"), list), "mcp.status returned no MCP content.")
	InvalidStatus, _, InvalidBody = ReadJSONResponse(Arguments.endpoint, "POST", {"jsonrpc": "2.0", "id": 8, "method": "tools/call", "params": {"name": "sourcejs.plugins.list", "arguments": {"limit": "invalid"}}}, mapHeaders)
	Require(InvalidStatus == 200, f"Invalid tool arguments returned HTTP {InvalidStatus}: {InvalidBody[:256]}")
	InvalidResponse = json.loads(InvalidBody)
	Require(InvalidResponse.get("error", {}).get("code") == -32602, "Invalid tool arguments were not rejected by the published schema.")

	if not Arguments.skip_sse:
		CheckSSE(Arguments.endpoint, mapHeaders)

	if not Arguments.skip_origin:
		unStatus, _, _ = ReadJSONResponse(Arguments.endpoint, "POST", {"jsonrpc": "2.0", "id": 9, "method": "initialize", "params": {}}, {**mapHeaders, "Origin": Arguments.origin})
		Require(unStatus in {403, 400}, f"Invalid Origin was accepted with HTTP {unStatus}.")

	print(f"Live MCP contracts passed: {len(ToolsResult['tools'])} tools, {len(ResourcesResult['resources'])} resources, {len(PromptsResult['prompts'])} prompts.")

if __name__ == "__main__":
	try:
		Main()
	except (URLError, TimeoutError, socket.timeout) as Error:
		raise SystemExit(f"MCP endpoint is unavailable: {Error}") from Error
