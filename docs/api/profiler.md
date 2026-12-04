# `require("profiler")`

SourceJS records elapsed time for instrumented frames and JavaScript activity.
Standard builds include a Tracy listener that starts disabled. Enable it from
the server console or RCON to listen on loopback.

Standard Windows and Linux packages install the pinned Tracy 0.15.0 tools in
`addons/sourcejs/bin/tracy`. Run `tracy-profiler.exe` on Windows or
`tracy-profiler-x86_64.AppImage` on Linux to view a trace. Use `tracy-capture`
for command-line collection. Run the tools separately on a compatible host.

Automatic zones cover tick dispatch, game events and command callbacks,
plugin lifecycle exports, asynchronous requests and callback delivery,
delayed entity input, SendProp proxies, engine traces and sweeps, and bone
and attachment transforms. A native zone inside a plugin callback inherits
that plugin's attribution. A connected Tracy viewer displays the source
filename and line when V8 provides them.

## JavaScript Zones

| Export | Contract |
| --- | --- |
| `Measure(strName, Callback)` | Calls `Callback` with no arguments, returns the result it produces synchronously, and propagates any exception. Use a string of 1–128 UTF-16 code units for `strName`. The callback also runs when profiling is disabled. |

`Measure()` requires exactly two arguments and throws `TypeError` for an
invalid name or callback. Use it to time a call or block of synchronous work.

```js
const { Measure } = require("profiler");

function AccumulateScore(vecScores) {
	return Measure("AccumulateScore", () => vecScores.reduce((nTotal, nScore) => nTotal + nScore, 0));
}

exports.AccumulateScore = AccumulateScore;
```

The example totals an array of integer scores. A zone ends when the
callback returns, even if its result is a pending Promise. Measure each
synchronous phase separately in asynchronous workflows. Use fixed,
non-sensitive labels.

A connected Tracy viewer can display the generated JavaScript filename
and line of the `Measure()` call when V8 reports them. Open the corresponding
file locally. If the recorded path differs, map it to the local file using
Tracy's **Source location substitutions** setting.

## Server Console

| Command | Result |
| --- | --- |
| `sjs profiler` or `sjs profiler status` | Current local capture state and Tracy enablement. |
| `sjs profiler help` | Usage and sort modes. |
| `sjs profiler start [<Seconds>] [--plugin <Name>]` | Start an idle local capture for 1–300 seconds (default 15). The filter matches the exact plugin name. |
| `sjs profiler stop` | Complete an active capture early. |
| `sjs profiler top [--sort <total\|p95\|max\|calls>]` | Rank plugin entry points without adding their nested zones to plugin totals. |
| `sjs profiler show <Plugin> [--sort <total\|self\|p95\|max\|calls>]` | Report the matching plugin's zones from the last completed capture. |
| `sjs profiler reset` | Discard both completed in-memory captures while neither recorder is active. |
| `sjs profiler export perfetto [<Name>]` | Export the last completed local capture as Chrome Trace Event JSON for Perfetto. |
| `sjs profiler v8 status` | Show the V8 recorder state, selected plugin and count of samples in the last completed CPU capture. |
| `sjs profiler v8 start <Plugin> [<Seconds>]` | Start one V8 CPU sampling session for the exact name of a loaded plugin, for 1–60 seconds (default 15). |
| `sjs profiler v8 stop` | End V8 sampling early. |
| `sjs profiler export cpuprofile [<Name>]` | Export the last completed V8 CPU capture for DevTools or VS Code. |
| `sjs profiler tracy status` | Report whether Tracy is built in, enabled, and connected. |
| `sjs profiler tracy enable` / `sjs profiler tracy disable` | Start or stop the loopback profiling listener. Save `.tracy` files in the viewer. |

The commands control three independent modes. Local instrumentation reports
the measured zones and counts dropped events when a capture reaches its
limits. Tracy streams instrumented zones to a viewer. V8 CPU sampling
observes the selected plugin's JavaScript execution.

### Export a Completed Capture

```text
sjs profiler start 10 --plugin MyPlugin
sjs profiler stop
sjs profiler export perfetto MyCapture
```

The worker exports the last completed local capture to
`addons/sourcejs/data/sourcejs/profiles/Trace-MyCapture.perfetto.json`.
This works without a Tracy connection. Wait for `Profiler exported Path=...`
or check `ExportPending` in `sjs profiler status`. Perfetto and V8 CPU
exports share one worker slot.

An explicit name uses 1–64 ASCII letters, digits, underscores, or hyphens.
Omitting the name generates one from the timestamp and capture number.
An existing destination causes the export to fail.

Open the JSON file in Perfetto. Each interval records its plugin or native
category, start and duration in microseconds, self time in nanoseconds, and
the available source filename and line. Metadata reports dropped events.
Review the exported source paths before sharing a trace.

### Export a V8 CPU Capture

```text
sjs profiler v8 start MyPlugin 10
sjs profiler v8 stop
sjs profiler export cpuprofile MyCPU
```

Run the plugin workload between `start` and `stop`. V8 samples the selected
plugin context at a target interval of 2 ms, so very short callbacks can be
missed. A capture finalizes on the first active server frame after the
deadline, on explicit stop, or before the selected plugin is unloaded.
SourceJS supports up to 32,768 samples and 32,768 call-tree nodes per
published capture.

Check for `V8 CPU capture completed` before exporting a new capture.
The export uses the last published capture. After `Profiler exported Path=...`,
open `addons/sourcejs/data/sourcejs/profiles/CPU-MyCPU.cpuprofile` in the CPU
profile viewer. The profile stores function locations as zero-based line and
column numbers and associates each sample with a call-tree node. The same
export name and destination rules apply as for Perfetto. See
[DevTools CPU profile format](https://chromedevtools.github.io/devtools-protocol/tot/Profiler/#type-Profile).
