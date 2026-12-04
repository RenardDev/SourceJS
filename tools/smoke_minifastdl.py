"""Exercise the native MiniFastDL HTTP server without a game or a public listener."""

import argparse
import bz2
import concurrent.futures
import hashlib
import http.client
import queue
import socket
import struct
import subprocess
import tempfile
import threading
import zlib
from pathlib import Path

HOST = "127.0.0.1"
HTTP_TIMEOUT_SECONDS = 10

def BuildFixtureArchive(PathArchive, mapAssets, bVersion2=False, bReverseData=False):
	mapExtensions = {}
	for strAsset in mapAssets:
		PathAsset = Path(strAsset)
		strDirectory = PathAsset.parent.as_posix()
		mapDirectories = mapExtensions.setdefault(PathAsset.suffix[1:], {})
		mapDirectories.setdefault(strDirectory, {})[PathAsset.stem] = strAsset

	mapLocations = {}
	arrData = bytearray()
	vecPaths = list(mapAssets)
	if bReverseData:
		vecPaths.reverse()

	for strAsset in vecPaths:
		arrBytes = mapAssets[strAsset]
		unPreloadBytes = min(len(arrBytes), 7)
		mapLocations[strAsset] = (unPreloadBytes, len(arrData))
		arrData.extend(arrBytes[unPreloadBytes:])

	arrTree = bytearray()
	for strExtension, mapDirectories in mapExtensions.items():
		arrTree.extend(strExtension.encode("ascii") + b"\0")
		for strDirectory, mapFiles in mapDirectories.items():
			arrTree.extend(strDirectory.encode("ascii") + b"\0")
			for strStem, strAsset in mapFiles.items():
				arrBytes = mapAssets[strAsset]
				unPreloadBytes, unOffset = mapLocations[strAsset]
				arrTree.extend(strStem.encode("ascii") + b"\0")
				arrTree.extend(struct.pack("<IHHIIH", zlib.crc32(arrBytes), unPreloadBytes, 0x7FFF, unOffset, len(arrBytes) - unPreloadBytes, 0xFFFF))
				arrTree.extend(arrBytes[:unPreloadBytes])

			arrTree.append(0)

		arrTree.append(0)

	arrTree.append(0)
	arrHeader = struct.pack("<III", 0x55AA1234, 2 if bVersion2 else 1, len(arrTree))
	arrTrailer = b""
	if bVersion2:
		# Version 2 has a declared inline section followed by separate checksum data.
		arrTrailer = bytes(48)
		arrHeader += struct.pack("<IIII", len(arrData), 0, len(arrTrailer), 0)

	PathArchive.write_bytes(arrHeader + arrTree + arrData + arrTrailer)

def ReservePort():
	with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as Listener:
		Listener.bind((HOST, 0))

		return Listener.getsockname()[1]

def Request(unPort, strMethod, strAsset):
	Connection = http.client.HTTPConnection(HOST, unPort, timeout=HTTP_TIMEOUT_SECONDS)
	try:
		Connection.request(strMethod, strAsset, headers={"Connection": "close"})
		Response = Connection.getresponse()

		return Response.status, Response.getheader("Content-Length"), Response.read()
	finally:
		Connection.close()

def VerifyParallelDownloads(unPort, mapAssets):
	vecRequests = []
	for unIndex in range(24):
		strPath = "/models/sourcejs/test/first.mdl" if unIndex % 2 == 0 else "/models/sourcejs/test/second.mdl"
		vecRequests.append((strPath, unIndex % 3 != 0))

	def Fetch(RequestCase):
		strPath, bBzip2 = RequestCase
		strSuffix = ".bz2" if bBzip2 else ""
		nStatus, strLength, arrBody = Request(unPort, "GET", strPath + strSuffix)
		assert nStatus == 200, (strPath, nStatus)
		assert int(strLength) == len(arrBody)
		if bBzip2:
			arrBody = bz2.decompress(arrBody)

		assert arrBody == mapAssets[strPath[1:]], strPath

	with concurrent.futures.ThreadPoolExecutor(max_workers=16) as Executor:
		list(Executor.map(Fetch, vecRequests))

def RunContracts(PathProgram, PathArchive, mapAssets):
	unPort = ReservePort()
	Server = subprocess.Popen([str(PathProgram), str(PathArchive), str(unPort)], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
	queStatus = queue.Queue()

	def ReadOutput():
		for strLine in Server.stdout:
			queStatus.put(strLine.rstrip())

		queStatus.put(None)

	def Command(strCommand, strExpected):
		Server.stdin.write(strCommand + "\n")
		Server.stdin.flush()
		strResult = queStatus.get(timeout=HTTP_TIMEOUT_SECONDS)
		assert strResult == strExpected, (strCommand, strExpected, strResult)

	Reader = threading.Thread(target=ReadOutput, daemon=True)
	Reader.start()
	try:
		Command("start-bz2", "started")
		VerifyParallelDownloads(unPort, mapAssets)
		strFirst = "/models/sourcejs/test/first.mdl"
		strSecond = "/models/sourcejs/test/second.mdl"
		assert Request(unPort, "HEAD", strFirst) == (200, str(len(mapAssets[strFirst[1:]])), b"")
		assert Request(unPort, "GET", "/models/sourcejs/test/empty.mdl") == (200, "0", b"")
		assert Request(unPort, "GET", "/materials/sourcejs/test/preload.vmt") == (200, "7", b"preload")
		for strMaterial in ("materials/sourcejs/test/first_unaligned.vmt", "materials/sourcejs/test/second_unaligned.vmt"):
			arrMaterial = mapAssets[strMaterial]
			assert Request(unPort, "GET", "/" + strMaterial) == (200, str(len(arrMaterial)), arrMaterial)

		# Mounted assets must outlive changes to the archive on disk.
		arrArchive = PathArchive.read_bytes()
		PathArchive.write_bytes(b"")
		try:
			assert Request(unPort, "GET", strSecond) == (200, str(len(mapAssets[strSecond[1:]])), mapAssets[strSecond[1:]])
		finally:
			PathArchive.write_bytes(arrArchive)

		for strUnpublished in ("/", "/configs/private.json", "/models/sourcejs/test/private.js", "/models/sourcejs/test/missing.mdl"):
			assert Request(unPort, "GET", strUnpublished)[0] == 404, strUnpublished

		assert Request(unPort, "POST", strFirst)[0] >= 400
		Command("stop", "stopped")
		Command("start", "started")
		assert Request(unPort, "GET", strFirst)[0] == 200
		assert Request(unPort, "GET", strFirst + ".bz2")[0] == 404
		Transfer = http.client.HTTPConnection(HOST, unPort, timeout=HTTP_TIMEOUT_SECONDS)
		try:
			Transfer.request("GET", strSecond)
			Response = Transfer.getresponse()
			assert Response.status == 200
			arrPrefix = Response.read(257)
			Command("remove", "removed")
			assert arrPrefix + Response.read() == mapAssets[strSecond[1:]]
		finally:
			Transfer.close()

		assert Request(unPort, "GET", strFirst)[0] == 404
		Command("index", "indexed")
		assert Request(unPort, "GET", strFirst) == (200, str(len(mapAssets[strFirst[1:]])), mapAssets[strFirst[1:]])
		Command("stop", "stopped")
		Server.stdin.write("quit\n")
		Server.stdin.flush()
		assert Server.wait(timeout=HTTP_TIMEOUT_SECONDS) == 0
	finally:
		if Server.poll() is None:
			Server.kill()
			Server.wait(timeout=HTTP_TIMEOUT_SECONDS)

		Server.stdin.close()
		Reader.join(timeout=HTTP_TIMEOUT_SECONDS)
		Server.stdout.close()

def Main():
	Parser = argparse.ArgumentParser(description=__doc__)
	Parser.add_argument("--program", type=Path, required=True, help="Built sourcejs_minifastdl_contracts executable.")
	Arguments = Parser.parse_args()
	PathProgram = Arguments.program.resolve(strict=True)
	mapAssets = {
		"models/sourcejs/test/first.mdl": hashlib.shake_128(b"first").digest(1 << 20),
		"models/sourcejs/test/second.mdl": hashlib.shake_128(b"second").digest(1 << 20),
		"models/sourcejs/test/empty.mdl": b"",
		"materials/sourcejs/test/one.vmt": b"sample material",
		"materials/sourcejs/test/preload.vmt": b"preload",
		"materials/sourcejs/test/first_unaligned.vmt": hashlib.shake_128(b"first unaligned").digest(14_000),
		"materials/sourcejs/test/second_unaligned.vmt": hashlib.shake_128(b"second unaligned").digest(9_000),
		"models/sourcejs/test/private.js": b"not an asset",
		"configs/private.json": b"not an asset",
	}
	with tempfile.TemporaryDirectory(prefix="sourcejs-minifastdl-") as strDirectory:
		PathArchive = Path(strDirectory) / "archive.vpk"
		for bVersion2 in (False, True):
			BuildFixtureArchive(PathArchive, mapAssets, bVersion2, bReverseData=bVersion2)
			RunContracts(PathProgram, PathArchive, mapAssets)

	print("MiniFastDL: VPK 1/2, reordered and unaligned offsets, preload-only/empty assets, 48 parallel raw/BZip2 transfers, HEAD, snapshot, isolation and in-flight unmount passed.")

if __name__ == "__main__":
	Main()
