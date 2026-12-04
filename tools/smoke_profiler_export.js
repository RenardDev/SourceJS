"use strict";

const g_Assert = require("node:assert/strict");
const g_FileSystem = require("node:fs");
const g_Path = require("node:path");
const g_OS = require("node:os");
const g_ChildProcess = require("node:child_process");

const g_strFixtureSourcePath = "fixtures/Test\t\\\"profile\"-\u00E9.js";

function RunFixture(strExecutable, strDirectory) {
	const Run = g_ChildProcess.spawnSync(strExecutable, [strDirectory], { input: "", encoding: "utf8", timeout: 10000, windowsHide: true });
	g_Assert.ifError(Run.error);
	g_Assert.equal(Run.status, 0, Run.stdout + Run.stderr);

	return Run.stdout;
}

const g_strExecutable = process.argv[2];
if (!g_strExecutable || (process.argv.length !== 3)) {
	throw new Error("Usage: node tools/smoke_profiler_export.js <native-profiler-fixture>");
}

const g_strTemporaryParent = g_FileSystem.realpathSync(g_OS.tmpdir());
const g_strTemporaryDirectory = g_FileSystem.realpathSync(g_FileSystem.mkdtempSync(g_Path.join(g_strTemporaryParent, "sourcejs-profiler-export-")));
g_Assert.equal(g_Path.dirname(g_strTemporaryDirectory), g_strTemporaryParent);
g_Assert.ok(g_Path.basename(g_strTemporaryDirectory).startsWith("sourcejs-profiler-export-"));

try {
	const strOutput = RunFixture(g_strExecutable, g_strTemporaryDirectory);
	g_Assert.equal((strOutput.match(/Profiler exported Path=/g) ?? []).length, 2);

	const strProfileDirectory = g_Path.join(g_strTemporaryDirectory, "profiles");
	g_Assert.deepStrictEqual(g_FileSystem.readdirSync(g_strTemporaryDirectory), ["profiles"]);
	g_Assert.deepStrictEqual(g_FileSystem.readdirSync(strProfileDirectory).sort(), ["CPU-CheckedCPU.cpuprofile", "Trace-CheckedTrace.perfetto.json"]);

	const strTracePath = g_Path.join(strProfileDirectory, "Trace-CheckedTrace.perfetto.json");
	const strTrace = g_FileSystem.readFileSync(strTracePath, "utf8");
	const Trace = JSON.parse(strTrace);
	const vecSlices = Trace.traceEvents.filter((Event) => Event.ph === "X");
	g_Assert.equal(vecSlices.length, 3);
	g_Assert.equal(vecSlices[0].name, "SourceJS frame");
	g_Assert.equal(vecSlices[1].name, "entry");
	g_Assert.equal(vecSlices[2].name, "native child");
	g_Assert.equal(vecSlices[2].cat, "example");
	g_Assert.equal(vecSlices[2].args.Source, g_strFixtureSourcePath);
	g_Assert.match(strTrace, /\\u0009/);
	g_Assert.equal(vecSlices[2].args.Line, 54);
	g_Assert.equal(Trace.otherData.DroppedEvents, 0);

	for (let unSliceIndex = 0; unSliceIndex < vecSlices.length; unSliceIndex += 1) {
		const Slice = vecSlices[unSliceIndex];
		g_Assert.ok((Slice.ts >= 0) && (Slice.dur >= 0) && (Slice.args.SelfNanoseconds >= 0));

		if (unSliceIndex > 0) {
			const Parent = vecSlices[unSliceIndex - 1];
			g_Assert.ok(Slice.ts >= Parent.ts);
			g_Assert.ok((Slice.ts + Slice.dur) <= (Parent.ts + Parent.dur + 0.001));
		}
	}

	const strCPUPath = g_Path.join(strProfileDirectory, "CPU-CheckedCPU.cpuprofile");
	const strCPU = g_FileSystem.readFileSync(strCPUPath, "utf8");
	const CPU = JSON.parse(strCPU);
	g_Assert.equal(CPU.startTime, 100);
	g_Assert.equal(CPU.endTime, 130);
	g_Assert.deepStrictEqual(CPU.samples, [2, 2]);
	g_Assert.deepStrictEqual(CPU.timeDeltas, [10, 14]);
	g_Assert.deepStrictEqual(CPU.nodes[0].children, [2]);
	g_Assert.deepStrictEqual(CPU.nodes[1].callFrame, { functionName: "TestCPU", scriptId: "42", url: g_strFixtureSourcePath, lineNumber: 53, columnNumber: 6 });
	g_Assert.match(strCPU, /\\u0009/);

	g_Assert.equal((RunFixture(g_strExecutable, g_strTemporaryDirectory).match(/Profiler export failed:/g) ?? []).length, 2);
	g_Assert.equal(g_FileSystem.readFileSync(strTracePath, "utf8"), strTrace);
	g_Assert.equal(g_FileSystem.readFileSync(strCPUPath, "utf8"), strCPU);
	console.log("Perfetto and V8 CPU profile exports validated, including source lines, escaping and no overwrite.");
} finally {
	g_FileSystem.rmSync(g_strTemporaryDirectory, { recursive: true, force: true });
}
