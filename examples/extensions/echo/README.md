# Echo Extension

The Echo extension demonstrates a native V8 callback. SourceJS creates a
separate isolate each time the extension loads. See [Echo.cpp](Echo.cpp) for
the C++ export and callback.

## Build and install

Build from the repository root with the same V8 checkout and configuration as
SourceJS. Use a matching target architecture and the extension headers from the
checkout.

For Windows x86:

```powershell
cmake -S examples/extensions/echo -B build/echo -A Win32 "-DV8_ROOT=external/v8" "-DV8_CONFIG=x86.release"
cmake --build build/echo --config Release
```

For Linux x86:

```bash
cmake -S examples/extensions/echo -B build/echo -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_FLAGS=-m32 -DV8_ROOT=external/v8 -DV8_CONFIG=x86.release
cmake --build build/echo
```

For x64, use a matching generator architecture and V8 configuration. Install
`extension.json` under `addons/sourcejs/extensions/echo`, then place the built
library at `bin/echo.dll` on Windows or `bin/echo.so` on Linux under that directory.

The default sample uses only inline V8 APIs. Set
`SOURCEJS_EXTENSION_HOST_LIBRARY` to the matching build's `sourcejs.lib` on
Windows or `sourcejs.so` on Linux to include `GetV8Version()`, which calls an
out-of-line V8 API in the host. Build V8 with the SourceJS scripts to export
its public symbols. The Linux sample configures a loader search path relative
to the installed extension so it can resolve the SourceJS host library.

## Load and call

```text
sjs extensions load echo
sjs extensions list
```

```js
const { Echo } = require("extensions/echo/echo");
const { LogInfo } = require("loggers");

LogInfo("%s", Echo("SourceJS"));
```

`Echo` returns a copy of its first argument when present. The isolate bridge
supports `BigInt`, typed arrays, and cyclic data. Function, promise, and live
game object arguments are unsupported.

Run `sjs extensions unload echo` to release the isolate and library. Unload or
reload invalidates previously saved exports, and calls to them throw. Use a
fresh `require()` after loading the extension again. For cleanup obligations,
see the [extension lifecycle and ABI contract](../../../docs/api/extensions.md).
