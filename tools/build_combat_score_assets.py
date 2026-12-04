"""Build original seven-segment prop models for the Combat Score example."""

import argparse
import struct
import subprocess
import tempfile
from pathlib import Path

MODEL_DIRECTORY = Path("models/sourcejs/combat_score")
MATERIAL_DIRECTORY = Path("materials/models/sourcejs/combat_score")
DIGITS = ("abcdef", "bc", "abdeg", "abcdg", "bcfg", "acdfg", "acdefg", "abc", "abcdefg", "abcdfg")
SEGMENTS = {
	"a": (-1.35, 1.35, 2.70, 3.50),
	"b": (1.35, 2.15, 0.40, 2.65),
	"c": (1.35, 2.15, -2.65, -0.40),
	"d": (-1.35, 1.35, -3.50, -2.70),
	"e": (-2.15, -1.35, -2.65, -0.40),
	"f": (-2.15, -1.35, 0.40, 2.65),
	"g": (-1.35, 1.35, -0.40, 0.40),
}
SKELETON = 'version 1\nnodes\n0 "Body" -1\nend\nskeleton\ntime 0\n0 0 0 0 0 0 0\nend\n'

def MakeBox(flHalfDepth, flLeft, flRight, flBottom, flTop):
	vecVertices = (
		(-flHalfDepth, flLeft, flBottom),
		(flHalfDepth, flLeft, flBottom),
		(flHalfDepth, flRight, flBottom),
		(-flHalfDepth, flRight, flBottom),
		(-flHalfDepth, flLeft, flTop),
		(flHalfDepth, flLeft, flTop),
		(flHalfDepth, flRight, flTop),
		(-flHalfDepth, flRight, flTop),
	)
	vecFaces = (
		((0, 3, 2, 1), (0, 0, -1)),
		((4, 5, 6, 7), (0, 0, 1)),
		((0, 1, 5, 4), (0, -1, 0)),
		((2, 3, 7, 6), (0, 1, 0)),
		((1, 2, 6, 5), (1, 0, 0)),
		((3, 0, 4, 7), (-1, 0, 0)),
	)
	vecLines = []
	vecTextureCoordinates = ((0, 0), (1, 0), (1, 1), (0, 1))
	for (unA, unB, unC, unD), Normal in vecFaces:
		vecFaceVertices = (unA, unB, unC, unD)
		for Triangle in ((0, 1, 2), (0, 2, 3)):
			vecLines.append("digit")
			for unCorner in Triangle:
				Point = vecVertices[vecFaceVertices[unCorner]]
				TextureCoordinate = vecTextureCoordinates[unCorner]
				vecLines.append(" ".join(str(Value) for Value in (0, *Point, *Normal, *TextureCoordinate)))

	return "\n".join(vecLines) + "\n"

def WriteSMD(PathFile, strTriangles):
	PathFile.write_text(SKELETON + "triangles\n" + strTriangles + "end\n", encoding="ascii")

def WriteTexture(PathFile):
	# VTF 7.2, one RGBA8888 image, no thumbnail. Reserved bytes remain zero.
	unSize = 8
	arrHeader = bytearray(80)
	struct.pack_into("<4sIIIHHIHH", arrHeader, 0, b"VTF\0", 7, 2, len(arrHeader), unSize, unSize, 0x030C, 1, 0)
	struct.pack_into("<3f", arrHeader, 32, 1.0, 0.65, 0.12)
	struct.pack_into("<fIBiBBH", arrHeader, 48, 1.0, 0, 1, -1, 0, 0, 1)
	arrColor = bytes((255, 191, 61, 255))
	PathFile.write_bytes(arrHeader + arrColor * (unSize * unSize))

def BuildModels(PathStudioCompiler, PathVPKCompiler, PathOutput):
	with tempfile.TemporaryDirectory(prefix="sourcejs-combat-models-") as strStage:
		PathStage = Path(strStage)
		PathSource = PathStage / "source"
		PathSource.mkdir()
		PathGame = PathStage / "game"
		PathGame.mkdir()
		(PathGame / "gameinfo.txt").write_text('GameInfo { game "Combat Score Models" FileSystem { SteamAppId 550 SearchPaths { Game "|gameinfo_path|." } } }\n', encoding="ascii")
		(PathGame / MODEL_DIRECTORY).mkdir(parents=True)
		PathMaterial = PathGame / MATERIAL_DIRECTORY
		PathMaterial.mkdir(parents=True)
		WriteTexture(PathMaterial / "digit.vtf")
		(PathMaterial / "digit.vmt").write_text('"UnlitGeneric"\n{\n\t"$basetexture" "models/sourcejs/combat_score/digit"\n}\n', encoding="ascii")
		(PathSource / "Idle.smd").write_text(SKELETON, encoding="ascii")
		WriteSMD(PathSource / "Collision.smd", MakeBox(0.72, -2.15, 2.15, -3.5, 3.5))

		for unDigit, strSegments in enumerate(DIGITS):
			strModelName = f"digit_{unDigit}"
			WriteSMD(PathSource / f"{strModelName}.smd", "".join(MakeBox(0.55, *SEGMENTS[chSegment]) for chSegment in strSegments))
			PathQC = PathSource / f"{strModelName}.qc"
			PathQC.write_text(
				f'$modelname "sourcejs/combat_score/{strModelName}.mdl"\n'
				f'$body "Digit" "{strModelName}.smd"\n'
				'$cdmaterials "models/sourcejs/combat_score/"\n'
				'$surfaceprop "metal"\n'
				'$sequence "idle" "Idle.smd" fps 1\n'
				'$collisionmodel "Collision.smd" { $mass 1 }\n',
				encoding="ascii",
			)
			subprocess.run([str(PathStudioCompiler), "-game", str(PathGame), str(PathQC)], cwd=PathStudioCompiler.parent, check=True)
			for strExtension in (".mdl", ".vvd", ".dx90.vtx", ".phy"):
				if not (PathGame / MODEL_DIRECTORY / (strModelName + strExtension)).is_file():
					raise RuntimeError(f"StudioMDL did not produce {strModelName}{strExtension}.")

		# Pack only engine asset directories, never the tools or temporary game configuration.
		PathAssets = PathStage / "sourcejs_combat_score"
		PathAssets.mkdir()
		(PathAssets / "addoninfo.txt").write_text(
			'AddonInfo\n{\n'
			'\t"addonTitle" "SourceJS Combat Score Digits"\n'
			'\t"addonAuthor" "RenardDev"\n'
			'\t"addonVersion" "0.4.0"\n'
			'\t"addonDescription" "Original 3D numerals for the SourceJS Combat Score plugin."\n'
			'}\n',
			encoding="ascii",
		)
		for strDirectory in ("models", "materials"):
			(PathGame / strDirectory).rename(PathAssets / strDirectory)

		subprocess.run([str(PathVPKCompiler), str(PathAssets)], cwd=PathStage, check=True)
		PathVPK = PathStage / "sourcejs_combat_score.vpk"
		with PathVPK.open("rb") as Source, PathOutput.open("xb") as Output:
			Output.write(Source.read())

def Main():
	Parser = argparse.ArgumentParser(description=__doc__)
	Parser.add_argument("--game-bin", required=True, type=Path, help="L4D2 client bin directory containing studiomdl.exe and vpk.exe.")
	Parser.add_argument("--output", required=True, type=Path, help="New output VPK path; its parent directory must already exist.")
	Arguments = Parser.parse_args()
	if Arguments.output.exists():
		Parser.error(f"Output already exists: {Arguments.output}")

	PathBin = Arguments.game_bin.resolve(strict=True)
	PathStudioCompiler = (PathBin / "studiomdl.exe").resolve(strict=True)
	PathVPKCompiler = (PathBin / "vpk.exe").resolve(strict=True)
	BuildModels(PathStudioCompiler, PathVPKCompiler, Arguments.output.resolve())

if __name__ == "__main__":
	Main()
