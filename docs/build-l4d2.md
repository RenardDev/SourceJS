# SDK Branch Build And Test Notes

> AI navigation: read one section at a time. Start with External Inputs and SDK
> Checkout for a new build. Use the Build Verification Checklist to validate an
> artifact for the selected target.

## Table of Contents

- [External Inputs](#external-inputs)
- [SDK Checkout](#sdk-checkout)
- [V8](#v8)
  - [Optional GNU2 TLS profile for Linux x86](#optional-gnu2-tls-profile-for-linux-x86)
  - [Extension ABI checks](#extension-abi-checks)
- [SOCI, redis++ and cpr](#soci-redis-and-cpr)
- [Current SourceJS Configure Shape](#current-sourcejs-configure-shape)
- [GitHub Actions](#github-actions)
- [Full SDK Sweep](#full-sdk-sweep)
  - [Upgrade An Existing Installation](#upgrade-an-existing-installation)
- [VSP Smoke Test](#vsp-smoke-test)
- [SSH Workflow](#ssh-workflow)
- [Build Verification Checklist](#build-verification-checklist)

Left 4 Dead 2 using the pinned `l4d2` SDK is the baseline validation target.
The GitHub workflow and local SDK sweep also build other supported Windows and
Linux targets. See the [SDK matrix](sdk-support.md) for branch, platform and
architecture combinations.

## External Inputs

- Use the [HL2SDK checkout](https://github.com/alliedmodders/hl2sdk) for the
  selected branch. The [build workflow](../.github/workflows/build.yml) lists
  supported CI inputs.
- Build V8 with [`v8.sh`](../v8.sh) on Linux or [`v8.bat`](../v8.bat) on Windows.
- Install SOCI, redis++, CPR, libcurl with WebSockets, RapidJSON, OpenSSL Crypto
  and zlib. The CI SOCI profile includes SQLite and MySQL/MariaDB. See
  [External Libraries](external-libraries.md) for dependency setup.
- For a remote Debian build, use the [SSH workflow](#ssh-workflow).
- Follow [CODE_STYLE_GUIDE.md](../CODE_STYLE_GUIDE.md) for source and examples.

## SDK Checkout

On the Debian VM, create a checkout of the pinned L4D2 SDK revision listed in
the [SDK matrix](sdk-support.md).

```sh
mkdir -p ~/sourcejs/external
cd ~/sourcejs/external
git clone --branch l4d2 https://github.com/alliedmodders/hl2sdk.git hl2sdk-l4d2
git -C hl2sdk-l4d2 checkout --detach c2badaa4f7e763a92427ac11202c349385810cc2
```

Branch definitions for the L4D2 target:

```text
ENGINE_BRANCH_L4D2
ENGINE_LEFT4DEAD2
GAME_DLL
```

The current common Linux compile contract is:

```text
Definitions: LINUX _LINUX POSIX GNUC COMPILER_GCC
Language mode: -std=c++20
Options: -Wall -Wextra -fPIC
```

CMake adds `-m32` for x86 Linux builds. L4D2 targets x86. TF2 supports x86 and
x64. Use dependencies built for the target ABI. The documented Linux profile
uses static native dependencies. `SOURCEJS_LINUX_LINKER` defaults to `lld`,
which accepts V8 archives with LLVM bitcode or CREL relocations. Choose `bfd`
only for archives that contain compatible ELF objects and relocations. Linux
links use `-z text` to reject text relocations.

For legacy x86 SDKs, CMake recompiles selected tier1, mathlib and interfaces
objects with PIC as needed. It also builds protobuf 2.5 from the selected SDK
when its sources are present. Replacement archives live in the build tree and
retain unwind metadata. The SOCI vcpkg overlay disables GCC LTO so `lld` can
link the static objects.

On Linux x86, CMake sets `-m32` before `project()` so package detection uses
the 32-bit ABI and accepts `x86-linux` vcpkg configurations. SourceJS also sets
`-msse -msse2 -mfpmath=sse` for the SDK math headers, including branches such
as TF2 that use SSE intrinsics.

The pinned L4D2 Linux SDK provides the following libraries used by SourceJS.

```text
lib/linux/mathlib_i486.a
lib/linux/tier1_i486.a
lib/linux/tier2_i486.a
lib/linux/tier3_i486.a
lib/linux/libtier0_srv.so
lib/linux/libvstdlib_srv.so
```

CMake requires `mathlib`, `tier1` and `tier0` for L4D2 Linux x86. It adds
`tier2`, `tier3` and `vstdlib` when present. SDK libraries come from the selected
checkout on every supported architecture.

SourceJS builds with C++20. On GNU C++, CMake generates any needed compatibility
headers from the selected SDK under `build/<configuration>/sourcejs-hl2sdk-cxx20`.
The overlays address ambiguous `CUtlSymbol` and `CUtlStringMap` conversions,
`CUtlMemory` swap and aligned allocation, missing `V_swap` and
`CCollisionProperty` declarations, checked `MyOffsetOf` arithmetic and
case-sensitive `IAppSystem.h` includes. They preserve SDK spellings and leave the
checkout intact. When requirements change, CMake removes stale files within the
generated overlay family.

## V8

The build scripts pin V8 `14.4.230` and build monolithic x86 and x64 archives in
Debug and Release. The scripts disable internationalization support, the ICU
data file and external startup data.

For a local Linux build, run the script from the SourceJS repository root
before configuring the plugin. Output paths are relative to the working directory.

```sh
./v8.sh
```

Use `SOURCEJS_V8_CONFIGS` to build one target and `SOURCEJS_V8_JOBS` to cap Ninja
parallelism. The L4D2 Release example builds x86.

```sh
SOURCEJS_V8_CONFIGS=x86.release SOURCEJS_V8_JOBS=8 ./v8.sh
```

The default script writes artifacts under these directories.

```text
v8/out/x86.debug/
v8/out/x86.release/
v8/out/x64.debug/
v8/out/x64.release/
```

Linux builds set `v8_monolithic_for_shared_library=true` for the relocations
needed when linking `libv8_monolith.a` into a dynamically loaded VSP `.so`. A V8
archive built with the Linux local-exec thread-local storage model is unsuitable
for this link.

The scripts set `v8_expose_public_symbols=true` so native extensions can link to
public V8 C++ symbols in the SourceJS binary. Extensions must match the host
configuration. Rebuild archives missing this option before linking an extension
that uses out-of-line V8 calls. Use the corresponding SourceJS and V8 headers,
plus the import library from the matching SourceJS build on Windows.

Set `V8_ROOT` to the compiled checkout and `V8_CONFIG` to the matching output
configuration. This example selects x86 Release.

```text
-DV8_ROOT=/path/to/v8
-DV8_CONFIG=x86.release
```

Keep `V8_ROOT/out/V8_CONFIG/v8_build_config.json` with the matching monolith.
CMake requires boolean pointer-compression, shared-cage, sandbox and direct-handle
flags. Missing metadata or invalid flags stop configuration. A digest of the
metadata and `include/v8-version.h` identifies the extension's V8 ABI. Changes to
either input trigger reconfiguration.

### Optional GNU2 TLS profile for Linux x86

The optional Linux x86 profile uses GNU2 thread-local storage descriptors.
Build it in a separate V8 output configuration.

```sh
SOURCEJS_V8_CONFIGS=x86.release.gnu2-tls SOURCEJS_V8_JOBS=4 ./v8.sh
```

Use `-DV8_CONFIG=x86.release.gnu2-tls` and a separate CMake build directory for
SourceJS. The ELF verification requires `R_386_TLS_DESC` and a non-weak
`GLIBC_ABI_GNU2_TLS` version dependency from `libc.so.6`. It rejects text
relocations. The resulting ELF records the glibc ABI requirement.

Check that the game server's **32-bit** glibc defines `GLIBC_ABI_GNU2_TLS`
before deploying this build. For example, on Debian with i386 multilib:

```sh
readelf --version-info /lib/i386-linux-gnu/libc.so.6 | grep -w GLIBC_ABI_GNU2_TLS
```

Use `x86.release` if the server lacks the ABI tag or its glibc version is
unknown. Keep GNU2-profile packages separate from the default Linux x86 packages.

### Extension ABI checks

The [extension-isolate fixture](../tools/fixtures/extension-isolate/CMakeLists.txt)
uses the same `V8_ROOT` and `V8_CONFIG` as the host. For x86, select `-A Win32`
with Visual Studio or pass `-DCMAKE_CXX_FLAGS=-m32` on Linux. Build the fixture
and run CTest to verify argument and result copying between isolates and
revocation of references held across unload and reload. With a V8 build that
exposes public symbols, add `-DSOURCEJS_TEST_V8_IMPORTS=ON` to exercise
out-of-line V8 calls from the extension.

## SOCI, redis++ and cpr

CMake requires libcurl 8.16 or later with the `WS` and `WSS` components. With
vcpkg, request `curl[websockets]` alongside `cpr` on each target triplet. The
build also requires SOCI, redis++, RapidJSON, OpenSSL Crypto and zlib.

`SOURCEJS_ENABLE_TRACY` defaults to `ON`. CMake downloads the pinned Tracy
source archive during configuration and verifies its SHA-256. Start the runtime listener
with `sjs profiler tracy enable`.

During installation, CMake verifies the platform's official Tracy 0.15.0 ZIP
and installs its tools in `addons/sourcejs/bin/tracy`. The archive is cached in
the build directory. For offline installation, set `SOURCEJS_TRACY_TOOLS_ARCHIVE`
to the unchanged official ZIP for the target OS. The standalone tools have their
own host architecture and display requirements.

Point CMake at the dependency installation through its toolchain file or package
prefix.

CMake requires SOCI's SQLite3 and MySQL/MariaDB backend targets. CI installs
`soci[mysql,sqlite3]` so the native `soci` module can open SQLite, MySQL and
MariaDB sessions.

The native plugin and extension managers use RapidJSON for manifests. Standalone
fixtures can use a system installation or set `SOURCEJS_RAPIDJSON_INCLUDE_DIR`
to the include directory containing `rapidjson/document.h`.

The GitHub workflow configures CMake with the vcpkg toolchain and triplet.

```text
-DCMAKE_TOOLCHAIN_FILE=<vcpkg>/scripts/buildsystems/vcpkg.cmake
-DVCPKG_TARGET_TRIPLET=<triplet>
```

Dependency installation uses the checked-in vcpkg overlays.

```text
--overlay-ports <repo>/cmake/vcpkg-ports
```

- The fmt 12.2.0 overlay supplies the missing bitwise-not operator for
  `fmt::detail::uint128`, which the `x86-linux` `long double` formatter needs.
- The SOCI overlay disables LTO so `lld` can link its static objects alongside
  LLVM-bitcode V8.
- The libmysql overlay selects `global-dynamic` thread-local storage so the
  plugin can load even when the L4D2 server has exhausted its static reserve.

Linux x86 links libstdc++ and libgcc statically and uses a version script to
limit their symbol exposure. The engine can keep using its own C++ runtime.

Linux x86 and x64 link the compiler's matching static `libatomic.a`. CMake
queries the compiler with `-m32` or `-m64` and fails configuration if the
archive is unavailable.

If the linker reports a relocation in a read-only section, rebuild the reported
archive or object from matching sources with PIC. Preserve unwind sections and
keep text relocation checks enabled. Before publishing a Linux package, run
`readelf -d addons/sourcejs/bin/sourcejs.so` and verify the absence of a
`TEXTREL` tag or flag.

## Current SourceJS Configure Shape

The Linux L4D2 example configures x86 Release with the pinned SDK checkout and
an x86 V8 archive. Run it from the SourceJS repository root after installing
the target's vcpkg dependencies.

```sh
cmake -S . -B build/linux-l4d2-release \
	-DSOURCEJS_PLATFORM=linux \
	-DSOURCEJS_ARCH=x86 \
	-DSOURCEJS_SDK_BRANCH=l4d2 \
	-DHL2SDK_ROOT="$HOME/sourcejs/external/hl2sdk-l4d2" \
	-DV8_ROOT="$PWD/v8" \
	-DV8_CONFIG=x86.release \
	-DCMAKE_TOOLCHAIN_FILE="$HOME/sourcejs/external/vcpkg/scripts/buildsystems/vcpkg.cmake" \
	-DVCPKG_TARGET_TRIPLET=x86-linux \
	-DCMAKE_BUILD_TYPE=Release

cmake --build build/linux-l4d2-release -j"$(nproc)"
cmake --install build/linux-l4d2-release --prefix package/sourcejs-linux-l4d2-x86
```

The Windows example builds TF2 x64 locally with Visual Studio 18 2026. Select
an installed generator from `cmake --help`. The reusable GitHub workflow uses
Visual Studio 17 2022. The commands below run in PowerShell.

```powershell
cmake -S . -B build/win-tf2-x64-msvc -G "Visual Studio 18 2026" -A x64 `
	'-DSOURCEJS_PLATFORM=windows' `
	'-DSOURCEJS_ARCH=x64' `
	'-DSOURCEJS_SDK_BRANCH=tf2' `
	'-DHL2SDK_ROOT=C:/path/to/hl2sdk-tf2' `
	'-DV8_ROOT=C:/path/to/v8' `
	'-DV8_CONFIG=x64.release' `
	'-DCMAKE_TOOLCHAIN_FILE=C:/path/to/vcpkg/scripts/buildsystems/vcpkg.cmake' `
	'-DVCPKG_TARGET_TRIPLET=x64-windows-static'

cmake --build build/win-tf2-x64-msvc --config Release --target sourcejs --parallel
```

## GitHub Actions

The [manual workflow](../.github/workflows/build.yml) uses the
[reusable SDK workflow](../.github/workflows/build-sdk-branch.yml). In **Actions →
Build SourceJS → Run workflow**, select the SDK, platform and architecture for
one Release package. Target validation runs before V8 preparation and the SDK
build.

Each target requires the Source 1 VSP interface and matching server-side `tier0`,
`tier1` and `mathlib` libraries from the pinned SDK. This table lists the
platform and architecture combinations accepted by CI. The [SDK matrix](sdk-support.md)
also records the pinned revisions.

| SDK branch | Linux | Windows |
| --- | --- | --- |
| `bgt` | x86 | x86 |
| `blade` | x86, x64 | x86, x64 |
| `bms` | x86 | x86 |
| `contagion` | x86 | x86 |
| `csgo` | x86 | x86 |
| `css` | x86, x64 | x86, x64 |
| `darkm` | - | x86 |
| `dods` | x86, x64 | x86, x64 |
| `doi` | x86 | x86, x64 |
| `episode1` | - | x86 |
| `eye` | x86 | x86 |
| `gmod` | x86 | x86 |
| `hl2dm` | x86, x64 | x86, x64 |
| `insurgency` | x86 | x86, x64 |
| `l4d` | x86 | x86 |
| `l4d2` | x86 | x86 |
| `mcv` | x86, x64 | x86, x64 |
| `nucleardawn` | x86 | x86 |
| `orangebox` | x86 | x86 |
| `portal2` | - | x86 |
| `pvkii` | x86 | x86 |
| `sdk2013` | x86 | x86 |
| `swarm` | - | x86 |
| `tf2` | x86, x64 | x86, x64 |

The manual workflow resolves a pinned `sdk_ref` and prepares the V8 Release
configuration for the target architecture. The `build_v8` input forces a
rebuild instead of using the cache. The reusable workflow receives both
`sdk_branch` for SourceJS definitions and artifact naming and `sdk_ref` for
the exact SDK commit.

The reusable workflow checks out the pinned SDK and installs
`soci[mysql,sqlite3]`, `redis-plus-plus`, `curl[websockets]` and `cpr` through
vcpkg for the target triplet. It configures and builds SourceJS, runs
`cmake --install`, verifies the runtime layout and package-module copies, then
uploads the install tree as an artifact.

Download the package from **Artifacts** on the successful run. Use the name
matching the selected platform, branch and architecture.

```text
sourcejs-linux-<sdk-branch>-<arch>
sourcejs-windows-<sdk-branch>-<arch>
```

## Full SDK Sweep

[`build_sdk_sweep.py`](../tools/build_sdk_sweep.py) runs the supported SDK matrix
locally using the project verifier's pinned revisions. It checks out isolated
HL2SDK worktrees, builds targets concurrently and writes a log and JSON result
per target. Use a dedicated build root. The tool clears each target's build
directory before building and removes successful builds after recording the
binary size. Pass `--keep-failed-builds` to retain failed build trees.

Run the Linux example from the SourceJS repository root.

```sh
python3 tools/build_sdk_sweep.py \
	--platform linux \
	--source-root "$PWD" \
	--v8-root "$PWD/v8" \
	--vcpkg-root "$HOME/sourcejs/external/vcpkg" \
	--sdk-repository "$HOME/sourcejs/sweep/hl2sdk" \
	--worktree-root "$HOME/sourcejs/sweep/worktrees" \
	--build-root "$HOME/sourcejs/sweep/build" \
	--log-root "$HOME/sourcejs/sweep/logs/linux" \
	--result-root "$HOME/sourcejs/sweep/results/linux" \
	--workers 4 \
	--jobs 8 \
	--resume
```

Run the Windows example from the repository root in PowerShell. Set
`--generator` to an installed Visual Studio generator.

```powershell
python tools/build_sdk_sweep.py `
	--platform windows `
	--source-root "$PWD" `
	--v8-root "$PWD\v8" `
	--vcpkg-root "$PWD\external\vcpkg" `
	--sdk-repository "$PWD\external\hl2sdk-sweep" `
	--worktree-root "$PWD\build\sdk-worktrees" `
	--build-root "$PWD\build\sdk-sweep" `
	--log-root "$PWD\artifacts\sdk-sweep\logs\windows" `
	--result-root "$PWD\artifacts\sdk-sweep\results\windows" `
	--workers 4 `
	--jobs 4 `
	--generator "Visual Studio 18 2026" `
	--resume
```

With no `--branches` or `--architectures` filters, the tool checks every target
supported on the selected platform. `--resume` reuses a successful result only
if its platform, branch, architecture, pinned SDK revision and source fingerprint
match. The fingerprint covers native source, CMake and Detours files under
`--source-root`. Omit `--resume` after changing external SDK, V8 or vcpkg files
in place. Run installation and VSP checks separately after verifying the binary.

Unreadable, malformed or non-object results and missing or mismatched metadata
are cache misses. Invalid UTF-8 also invalidates a result.

Run the sweep helper's local regression test. It uses test doubles for commands
and directory removal.

```sh
python3 tools/smoke_sdk_sweep.py
```

Use `python` instead of `python3` on Windows.

The CI V8 cache key includes the platform, architecture, V8 version and build
script hash. A miss builds the selected `<arch>.release` configuration on the
target platform.

Execute `v8.sh` as a script. It rejects sourcing before changing the caller's
shell options. `-h` and `--help` print usage. Invalid arguments, configurations
or decimal job counts exit with status `2` before dependency or build actions.
An executed build ends with one `V8_BUILD_SUCCESS` or `V8_BUILD_FAILURE` line.
Success exits `0`, and command failures preserve their nonzero status. Cleanup
attempts to restore the script's working directory, including during handled
interrupts and termination signals.

`v8.bat` uses the caller's current directory as its workspace. PowerShell
validates `SOURCEJS_V8_CONFIGS` and `SOURCEJS_V8_JOBS` before dependency commands.
Separate any of `x86.debug`, `x86.release`, `x64.debug` and `x64.release` with spaces
or tabs. Job counts use decimal digits, and `0` is passed as `-j 0`. The default
builds all four configurations.

Use `v8.bat --help` or `v8.bat -h` for usage. Invalid arguments or settings exit
with status `2` before building. An executed build ends with one
`V8_BUILD_SUCCESS` or `V8_BUILD_FAILURE` line and exits with status `0` or `1`,
respectively. The script restores the caller's directory and environment and
attempts to restore the captured console code page. A restore failure fails the
build. A headless session can proceed without acquiring a console code page.

The following paths apply to every supported branch. Each package includes the
binary for its target platform.

```text
addons/sourcejs.vdf
addons/sourcejs/bin/sourcejs.dll  # Windows packages
addons/sourcejs/bin/sourcejs.so   # Linux packages
addons/sourcejs/bin/tracy/       # standard builds with Tracy enabled
addons/sourcejs/configs/
addons/sourcejs/data/
addons/sourcejs/docs/sourcejs/
addons/sourcejs/extensions/
addons/sourcejs/gamedata/
addons/sourcejs/LICENSE
addons/sourcejs/logs/
addons/sourcejs/package-manifest.json
addons/sourcejs/packages/sourcejs/
addons/sourcejs/plugins/
addons/sourcejs/translations/
```

The runtime ZIP contains only the `addons/` tree at its root.

The [package manifest template](../packaging/package-manifest.json.in) records
`Name`, `Version`, `Author`, `SDKBranch`, `Platform`, `Architecture`, `Runtime`,
`Entrypoint`, `Packages`, `Docs`, `Plugins` and `Extensions`. The workflow checks
required paths and runs `tools/verify_package_copy.py` against the installed
CommonJS tree. Use the VSP smoke test for native loading.

The runtime ZIP includes the JavaScript SDK and plugin examples. Develop native
extensions using the repository's headers and `echo` example. Install the compiled
extension and its manifest under `addons/sourcejs/extensions/`.

### Upgrade An Existing Installation

Stop the server and back up the installation. Extract the new package into a
staging directory. Update the managed runtime files, including
`addons/sourcejs.vdf`, while preserving local configuration, plugins and native
extensions. When migrating from the old layout, remove obsolete copies of
`addons/sourcejs.dll` or `addons/sourcejs.so` after installing the new binary.
See [SSH Workflow](#ssh-workflow) for the staging and dry-run commands.

## VSP Smoke Test

From the server console before a map starts, use `plugin_print` to check whether
`addons/sourcejs.vdf` already loaded SourceJS. If it is absent, load it with
`plugin_load addons/sourcejs/bin/sourcejs`. Confirm it appears in `plugin_print`,
then run these queries before and after the map loads.

```text
sjs version
sjs plugins list
sjs extensions list
```

These log examples show what to look for during startup. The interface version,
address and path vary with the server. Console-command registration can appear
before or after interface connection, depending on early `ICvar` availability.

```text
[SourceJS] [INFO] SourceJSPlugin.RegisterConsoleCommands completed: sjs registered.
[SourceJS] [INFO] EngineInterfaces.LoadOptionalInterface loaded Interface="<version>" Address=<address>.
[SourceJS] [INFO] EngineInterfaces.Connect completed.
[SourceJS] [INFO] Load resolved game root Path="<game-root>"
[SourceJS] [INFO] V8Runtime.Initialize completed.
[SourceJS] [INFO] Load succeeded.
```

The bundled `server-administration` plugin autoloads. Run `sjs_help gag` to
confirm its command registration. The packaged `hello` plugin lives under
`addons/sourcejs/plugins/disabled`. Load it with `sjs plugins load disabled/hello`
when testing manual loading. Build and install `echo` separately using the
[native extension example](../examples/extensions/echo/README.md).

Run the gameplay and SQLite regressions in a disposable L4D2 server copy. Install
SourceJS, then copy `index.js` and `plugin.json` from the
[stock player-actions fixture](../tools/fixtures/stock-player-actions/)
into `addons/sourcejs/plugins/stock-player-actions-test`. Start the loopback test
clock on the same host before launching the server.

```sh
node -e "require('node:net').createServer(() => {}).listen(27352, '127.0.0.1')"
```

Start `c1m1_hotel`. The fixture changes test ConVars, creates bots and checks
movement transitions, angle-only teleport, additive velocity, slap damage,
death events and frag preservation. The burn test measures flame lifetime and
records health. The timebomb test checks the carrier's death, distance-based
damage to a teammate and the teammate's upward impulse. The fixture also tests
SQL group cleanup and persistence across a SQLite reopen. On success it logs
`Stock player actions test passed` and quits the server.

Run temporary IP-filter expiry in a separate disposable server copy with the
[stock IP-ban fixture](../tools/fixtures/stock-ip-ban/). Copy its `index.js` and
`plugin.json` into `addons/sourcejs/plugins/stock-ip-ban-test`, run
`node tools/fixtures/stock-ip-ban/probe.js` on the server host, and start
`c1m1_hotel` on `127.0.0.1:27362`. The fixture adds a one-minute filter for
`127.0.0.2` and the companion sends local status queries. Check that the first
`listip` shows the filter and the second shows an empty list. This procedure
checks expiry as local network traffic arrives. The fixture sets test ConVars
and quits the server when done.

## SSH Workflow

Connect to the configured Debian build VM from this workspace.

```sh
ssh debian@192.168.159.129
```

The build loop assumes a configured, clean checkout at `~/sourcejs`. For
uncommitted local changes, synchronize the relevant owned files separately and
compare their hashes before building. Keep the remote dependencies, build trees
and local configuration in place. The final command previews managed file changes
for an upgrade, excluding server configuration, plugins and extensions.

```sh
cd ~/sourcejs &&
	git pull --ff-only &&
	cmake --build build/linux-l4d2-release -j"$(nproc)" &&
	cmake --install build/linux-l4d2-release --prefix package/sourcejs-linux-l4d2-x86 &&
	rsync -ani \
		--exclude='/addons/sourcejs/configs/' \
		--exclude='/addons/sourcejs/plugins/' \
		--exclude='/addons/sourcejs/extensions/' \
		"package/sourcejs-linux-l4d2-x86/" "/path/to/l4d2/left4dead2/"
```

Use the complete staged package for a fresh installation. For an upgrade, stop
the server, review the dry run and back up any locally modified managed files.
Run the following as a shell script with the actual package and game paths. It
updates managed files while preserving configuration, plugins and extensions.
Manage linked add-on roots explicitly.

```sh
strPackageRoot="package/sourcejs-linux-l4d2-x86"
strGameRoot="/path/to/l4d2/left4dead2"
strConfigurationRoot="$strGameRoot/addons/sourcejs/configs"
strOldConfigurationRoot="$strGameRoot/cfg/sourcejs"

if [ ! -f "$strPackageRoot/addons/sourcejs/bin/sourcejs.so" ] || [ ! -d "$strGameRoot" ]; then
	printf '%s\n' 'Expected a staged Linux package and an existing game directory.' >&2
	exit 1
fi

if [ -L "$strGameRoot/addons" ] || [ -L "$strGameRoot/addons/sourcejs" ]; then
	printf '%s\n' 'Linked add-on root; update this installation explicitly.' >&2
	exit 1
fi

rsync -a \
	--exclude='/addons/sourcejs/configs/' \
	--exclude='/addons/sourcejs/plugins/' \
	--exclude='/addons/sourcejs/extensions/' \
	"$strPackageRoot/" "$strGameRoot/" || exit $?

if [ ! -e "$strConfigurationRoot" ] && [ ! -L "$strConfigurationRoot" ] &&
	[ ! -e "$strOldConfigurationRoot" ] && [ ! -L "$strOldConfigurationRoot" ]; then
	mkdir -p "$strConfigurationRoot" || exit $?
	rsync -r --ignore-existing "$strPackageRoot/addons/sourcejs/configs/" "$strConfigurationRoot/"
fi
```

The script seeds configuration only when both the old and new paths are absent.
To migrate the old layout, merge your `cfg/sourcejs` contents into
`addons/sourcejs/configs` before startup, keeping `auth` records and overrides.
Move custom SourceJS catalogs from `resource/sourcejs/translations` to
`addons/sourcejs/translations`. Keep old `logs/sourcejs` files in the backup or
archive them under `addons/sourcejs/logs`. Game configuration, game-event
resources and sounds continue to use their existing game paths.

## Build Verification Checklist

1. Configure with explicit SDK branch, platform, architecture, HL2SDK path, V8
   root and configuration, and vcpkg triplet.
2. Build `sourcejs`. Verify that the selected SDK libraries and target ABI are
   used and that the required native dependencies link. For Linux, check the
   ELF relocation flags before packaging.
3. Run `cmake --install`. Check the package manifest, runtime directories and
   CommonJS files. Run `python tools/verify_package_copy.py` with `--package-root`
   set to the installed `addons/sourcejs/packages/sourcejs` directory.
4. Run `python tools/verify_project.py` for the project contracts, package/API
   smoke tests and package copies under `package/` and `artifacts/`.
5. Run the [VSP smoke test](#vsp-smoke-test) on the target game. Verify `sjs`
   and plugin and extension loading before and after a map starts. Use enabled
   manifests and a compiled extension binary when checking autoload.
