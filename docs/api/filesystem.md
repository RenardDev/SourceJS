# `require("filesystem")`

> AI navigation: start with Path domains to choose a file API. See SourceFile and SourceFileLease for handle and temporary-path ownership.

`filesystem` provides operating-system path helpers and Source engine
file access through `IFileSystem`, which can read mounted VPK assets.

Use `SourceFile` for owned engine file handles. Use the raw functions
when you need to manage a handle directly and `AcquireSourceFileLease()`
when a library needs a physical path for a mounted asset.
[SourceJS API Reference](README.md) ·
[`filesystem` package](../../packages/sourcejs/filesystem.js)

## Contents

- [Import](#import)
- [Path domains](#path-domains)
- [Exports](#exports)
- [SeekType](#seektype)
- [Physical helpers](#physical-helpers)
- [Raw engine handles](#raw-engine-handles)
- [SourceFile](#sourcefile)
- [SourceFileLease](#sourcefilelease)
- [Workflows](#workflows)
- [Errors and ownership](#errors-and-ownership)

## Import

```js
const {
	AcquireSourceFileLease,
	DoesFileExist,
	ReadTextFile,
	SourceFile,
	SourceFileLease,
} = require("filesystem");

function VerifyFilesystemImports() {
	if ((typeof SourceFile !== "function")
		|| (typeof SourceFileLease !== "function")
		|| (typeof AcquireSourceFileLease !== "function")
		|| (typeof DoesFileExist !== "function")
		|| (typeof ReadTextFile !== "function")) {
		throw new Error("The filesystem module has an incomplete high-level surface.");
	}
}

VerifyFilesystemImports();
```

The package exports the plugin context's native `filesystem` object. It
adds `SeekType`, `SourceFile`, `SourceFileLease`, and
`AcquireSourceFileLease()`, and wraps `OpenSourceFile()` and
`TruncateSourceFile()`. Use `GetSeekTypes()` to read the native seek values.

File operations run synchronously on the calling thread. Finish file
access inside a synchronous callback. `SourceFile.UseSourceFile()` closes
the file and `SourceFileLease.UseSourceFileLease()` releases the lease when
their callback returns.

## Path domains

| API family | Path domain | VPK access | `strPathID` |
| --- | --- | --- | --- |
| `ReadTextFile`, `WriteTextFile`, `EnsureDirectoryExists`, `RemoveFile` | Physical OS path, absolute or relative to the process working directory | No | No |
| `GetTemporaryFilePath` | Generates a physical path in the OS temporary directory or the process working directory | No | No |
| [`DoesFileExist`](#doesfileexiststrfilepath) | Tests the physical path first, then the engine search paths | Yes | No |
| `IsVPKFile` | Checks for an engine-visible path with no physical match at the supplied path | Yes | No |
| `OpenSourceFile`, `SourceFile.OpenSourceFile`, `SourceFile.UseSourceFile` | Source `IFileSystem` path | Yes | Optional |
| `SaveSourceFile`, `SourceFile.SaveSourceFile` | Borrowed Source handle input and writable `IFileSystem` destination | Source may be VPK-backed | No |
| `AcquireSourceFileLease` | Source `IFileSystem` input; physical OS path output | Yes | No |

`strPathID` is an SDK search-path identifier such as `"GAME"`. Pass
`null` or omit it to use the engine's default search paths. For physical
paths, use `SOURCE_DATA_ROOT` to locate existing core data and
`PLUGIN_DATA_ROOT` to locate plugin-owned data. [Runtime paths](paths.md)

## Exports

The module exposes 27 shared names. SDKs that support both VPK mounting
and removal also expose `MountVPK()` and `UnmountVPK()`.

| Export | Kind | Result |
| --- | --- | --- |
| [`SeekType`](#seektype) | Frozen namespace | `HEAD`/`CURRENT`/`TAIL` seek origins |
| [`SourceFile`](#sourcefile) | Class | Owned high-level wrapper around one engine handle |
| [`SourceFileLease`](#sourcefilelease) | Class | Physical-path lease with optional deletion ownership |
| `GetSeekTypes()` | Function | Native seek-origin values in `Head`, `Current`, and `Tail` |
| [`DoesFileExist(strFilePath)`](#doesfileexiststrfilepath) | Function | Whether a physical or engine-visible path exists |
| [`ReadTextFile(strFilePath)`](#readtextfilestrfilepath) | Function | Physical UTF-8 text, or `null` on an open, read, or buffering failure |
| [`WriteTextFile(strFilePath, strText)`](#writetextfilestrfilepath-strtext) | Function | `true` when a physical file was written; parent directories are created |
| [`EnsureDirectoryExists(strDirectoryPath)`](#ensuredirectoryexistsstrdirectorypath) | Function | `true` when the physical directory exists after the call |
| `IsVPKFile(strFilePath)` | Function | Whether an engine-visible file lacks a physical counterpart |
| `MountVPK(strRelativePath, Options = {})` | SDK-dependent function | Boolean mount status. `{ Private: true }` excludes the mounted archive from MiniFastDL. |
| `UnmountVPK(strRelativePath)` | SDK-dependent function | Boolean removal status for an archive mounted by the current plugin |
| `OpenSourceFile(strFilePath, strFileMode?, strPathID?)` | Function | File record with `Handle`/`FileMode`/`FilePath`/`PathID` fields |
| `CloseSourceFile(hFile)` | Function | Closes an engine handle and returns `true` |
| `ReadSourceFile(hFile, nSize?, bBinary?)` | Function | `string` or `Uint8Array` from the current cursor |
| `ReadSourceFileLine(hFile, nSize?, bBinary?)` | Function | One string or `Uint8Array` line from the current cursor |
| `WriteSourceFile(hFile, Data)` | Function | Nonnegative byte count. Buffers and views supply bytes. Other values are converted to strings and encoded as UTF-8. |
| `TruncateSourceFile(hSourceFile, strFilePath, strFileMode?, strPathID?, nTargetSize?)` | Function | Reopened handle record with `Handle`/`BytesWritten`/`FileSize` fields |
| `SeekSourceFile(hFile, nSeekOffset?, nSeekType?)` | Function | Moves the cursor and returns `true` |
| `GetSourceFileOffset(hFile)` | Function | Current byte offset |
| `GetSourceFileSize(hFile)` | Function | Complete file size in bytes |
| `FlushSourceFile(hFile)` | Function | Flushes buffered writes and returns `true` |
| `IsSourceFileAtEnd(hFile)` | Function | Whether the cursor reached the end |
| `IsSourceFileTTY(hFile)` | Function | Always `false` for Source `IFileSystem` handles |
| `IsSourceFileSeekable(hFile)` | Function | `true` for a valid Source file handle |
| `GetSourceFileDescriptor(hFile)` | Function | Throws because a Source handle is not an OS descriptor |
| `SaveSourceFile(hFile, strDestinationPath)` | Function | Copies bytes from the current cursor and returns the copied byte count |
| [`GetTemporaryFilePath(strFileNamePrefix?)`](#gettemporaryfilepathstrfilenameprefix--sourcejs-) | Function | Candidate physical path for a temporary file |
| [`RemoveFile(strFilePath)`](#removefilestrfilepath) | Function | Whether a physical file was removed |
| `AcquireSourceFileLease(strFilePath)` | Function | `SourceFileLease` for a physical path, extracting VPK data when needed |

## SeekType

The frozen `SeekType` object gives plugin code the selected SDK's
`FileSystemSeek_t` values.

| Member | Meaning |
| --- | --- |
| `SeekType.HEAD` | Offset from the beginning of the file |
| `SeekType.CURRENT` | Offset from the current cursor |
| `SeekType.TAIL` | Offset from the end of the file |

`GetSeekTypes()` returns a fresh record with own `Head`, `Current`, and
`Tail` data properties. The native binding creates those properties
directly and translates C++ exceptions to JavaScript errors.

| Use | Example |
| --- | --- |
| Obtain the SDK's seek origin for the start of the file. Import `GetSeekTypes` from `filesystem`. | `const nSeekOrigin = GetSeekTypes().Head;` |

## Physical helpers

`DoesFileExist()`, `ReadTextFile()`, `WriteTextFile()`, and
`EnsureDirectoryExists()` convert the required path to a JavaScript
string. `WriteTextFile()` also converts `strText`. Missing arguments raise
`TypeError` and coercion errors propagate. The native binding translates
C++ exceptions to JavaScript errors naming the operation. Ordinary I/O
failures use the return values described below.

An embedded null character in a path raises `TypeError` before physical
I/O or engine lookup. `WriteTextFile()` validates the path before coercing
the text. Native source-file paths, modes, and path IDs have the same
restriction. Text contents may include embedded null characters.

### `DoesFileExist(strFilePath)`

Returns `true` for an existing physical path. If the physical check does
not find it, the binding calls `IFileSystem::FileExists` and returns that
result. The fallback requires a live engine filesystem interface.
`DoesFileExist()` and `IsVPKFile()` both decode the physical path as UTF-8
on all supported platforms.

### `MountVPK(strRelativePath, Options = {})`

Call this from a plugin on the game thread on a supported SDK. Pass a
`.vpk` path relative to the plugin's own directory, such as
`data/models.vpk`. The loader rejects absolute paths, traversal, and paths
that resolve outside the plugin root. The mount appends the archive to the
engine search paths. Plugin unload releases its mounts.

By default, SourceJS attempts to index eligible files for MiniFastDL.
It publishes indexed paths to the engine's download table when MiniFastDL
is enabled. With `{ Private: true }`, the engine can still read the mounted
files and MiniFastDL skips indexing and advertisement.

An omitted or `undefined` `Options` defaults to public indexing.
Supplied options must be a non-null object other than an array or function.
An own `Private` property must be a boolean. The option controls MiniFastDL
indexing and advertisement for this mount.

Mounting the same archive again with the same setting returns `true`
and reuses the mount. A different setting returns `false`. Unmount first
to change it. After replacing a public mount, change the map to clear its
previous entries from the engine's download table.

`true` reports a registered mount. Use `DoesFileExist()` to check a
specific asset before precaching it. MiniFastDL indexing failures are
reported in the server log separately from the mount result.

A missing file, wrong extension, or unrecognized VPK signature returns
`false`. Invalid arguments or a missing plugin context raise an error.

### `UnmountVPK(strRelativePath)`

Pass the same plugin-relative path used with `MountVPK()`. This removes the
current plugin's tracked mount and returns `true`. With no matching mount,
it returns `false`. Release files you opened from the archive before
unmounting it. Engine precache entries follow the map lifecycle.

The example checks an engine path while the archive is mounted. Use the
paths of an archive and asset installed for your plugin.

```js
const { DoesFileExist, MountVPK, UnmountVPK } = require("filesystem");

function VerifyPrivateVPKMount() {
	const strVPKPath = "data/server-assets.vpk";
	const strAssetPath = "materials/vgui/white_additive.vmt";
	if (!MountVPK(strVPKPath, { Private: true })) {
		throw new Error(`Could not mount ${strVPKPath}.`);
	}

	let bAssetAvailable = false;
	try {
		bAssetAvailable = DoesFileExist(strAssetPath);
	} finally {
		if (!UnmountVPK(strVPKPath)) {
			throw new Error(`Could not unmount ${strVPKPath}.`);
		}
	}

	if (!bAssetAvailable) {
		throw new Error(`Could not find ${strAssetPath} in the engine search paths.`);
	}
}

VerifyPrivateVPKMount();
```

### `ReadTextFile(strFilePath)`

Reads a physical file into a JavaScript string. It returns `null` on an
ordinary open, read, or buffering failure. An empty file returns `""`.
The result preserves valid UTF-8 and embedded null characters across read
buffer boundaries. Use a binary source-file read for arbitrary bytes.

### `WriteTextFile(strFilePath, strText)`

Creates missing parent directories, opens the file with truncation, and
writes the UTF-8 encoding of `strText`, including embedded null bytes.
Ordinary directory, open, write, and close failures return `false`. A
failure after opening can leave the destination truncated or partially
written.

### `EnsureDirectoryExists(strDirectoryPath)`

Creates the physical directory chain and returns `true` if the directory
exists after the call. Pass the directory path itself. A file name at the
end of the path would be treated as another directory to create.

### `GetTemporaryFilePath(strFileNamePrefix = "sourcejs-")`

Generates a candidate temporary path and returns it as a string. SourceJS
uses the OS temporary directory, falling back to the process working
directory if needed. The caller creates and removes the file. Treat the
name as an opaque path.

Omit the prefix to use `"sourcejs-"`. Supply a filename prefix without
directory components. Supplied values are converted to strings and encoded
as UTF-8. Coercion errors propagate, an embedded null character raises
`TypeError`, and name-formatting failure raises `Error`.

### `RemoveFile(strFilePath)`

Takes a non-empty UTF-8 path and removes one physical file or empty
directory. It returns `true` if removal succeeds and `false` on an
ordinary removal failure or a missing path.

## Raw engine handles

### Native file record

The native opener holds the engine handle until its result record is
complete. The package maps the native `Handle`, `Mode`, `Path`, and
`PathID` values to the public record below. Both records use own data
properties.

Assign each successful handle one owner. A raw caller closes it exactly
once with `CloseSourceFile()`. If you transfer the handle to a
`SourceFile` instance, close it through that instance.

Raw operations translate C++ exceptions to JavaScript errors naming the
operation. Exceptions from string coercion in `WriteSourceFile()` propagate.

| Field | Type | Meaning |
| --- | --- | --- |
| `Handle` | Opaque engine handle (`bigint`) | Pass only to this module's raw handle functions or the `SourceFile` constructor |
| `FileMode` | string | Exact mode used to open the file |
| `FilePath` | string | Exact engine file path |
| `PathID` | string | Selected search-path ID, or an empty string |

Use only a live handle obtained from this filesystem API. Raw callers
must keep it live throughout each call, including any JavaScript data
coercion.

### Modes

The selected SDK interprets common C-style modes as follows.

| Mode | Behavior |
| --- | --- |
| `"rt"` | Read text |
| `"rb"` | Read bytes |
| `"wt"` | Replace and write text |
| `"wb"` | Replace and write bytes |
| `"at"` | Append text |
| `"rb+"` or `"wb+"` | Read and write |

Text `ReadSourceFileLine()` discards carriage returns and converts an
embedded null line separator to `\n`. The returned line includes its
terminator when present. Binary reads return a `Uint8Array` with the original
bytes. A binary line includes bytes through the first newline, subject
to the requested size and EOF.

`ReadSourceFile()` and `ReadSourceFileLine()` accept a signed integer size.
With a negative size, a file read uses the full file size as the bound
from the current cursor. It reports an error if that size exceeds the
engine's signed read limit. A line read with a negative size continues
to the next terminator or EOF.

Zero returns an empty result without advancing the cursor. A positive
size bounds returned bytes, and EOF can shorten the result. Text line
reads count retained bytes, so discarded carriage returns can consume
more input than the requested size.

`SourceFile.ReadSourceFileLines()` applies its positive hint after each
complete line. It counts UTF-16 code units for strings and bytes for
binary results, and stops once the accumulated length exceeds the hint
or the file reaches EOF.

### Cursor-sensitive operations

`ReadSourceFile()`, `ReadSourceFileLine()`, `WriteSourceFile()`, and
`SaveSourceFile()` start at the current cursor and can advance it.
`GetSourceFileSize()` reports the complete file size. Seek with
`SeekSourceFile(hFile, 0, SeekType.HEAD)` before copying a whole file.

`SaveSourceFile()` borrows the source handle and owns the destination it
opens through `IFileSystem`. Prepare the destination directory separately.
Use an absolute path when targeting a physical location. It accepts a
bounded short read and returns the byte count copied. A write failure can
leave a partial destination.

`TruncateSourceFile()` retains the requested prefix, adding zero bytes
if the new size is larger. It then closes the supplied handle, rewrites
the file, and reopens it. The package maps the native result property
`Size` to `FileSize`.

Validation and retained-data read failures leave the supplied handle
open. Once the native code hands off ownership for the close attempt,
any failure throws an `Error` with own `OriginalHandleConsumed: true` and
`cause` containing the original failure. Discard the old handle whenever
this flag is present, including when the close call itself threw. A
failure during the rewrite can leave the file changed.

| Field | Type | Meaning |
| --- | --- | --- |
| `Handle` | Opaque engine handle (`bigint`) | Replacement handle; the old handle is no longer valid |
| `FileSize` | number | Requested resulting size |
| `BytesWritten` | number | Bytes written while recreating the file |

Omit `nTargetSize` or pass `-1` to use the current cursor as the new size.
Values below `-1` are rejected. Modes containing `w` or `x` use a
non-truncating mode for the reopen. SourceJS asks the engine to return
the replacement handle to the original cursor position.

| Use | Example |
| --- | --- |
| Shrink a plugin-owned scratch file opened with `"r+b"` in the engine's default search path. Import `TruncateSourceFile` from `filesystem`. Close the new handle, not the consumed one. On failure follow the ownership rule above. | `const ReopenedFile = TruncateSourceFile(hSourceFile, strScratchPath, "r+b", null, 16);` |

## SourceFile

`SourceFile` owns one engine handle. Close it through
`CloseSourceFile()` or use `SourceFile.UseSourceFile()` for automatic
cleanup at callback exit. Explicit cleanup keeps the wrapper's state
in sync with the engine handle and releases it independently of
JavaScript garbage collection.

### Construction

| API | Result |
| --- | --- |
| [`new SourceFile(hSourceFile, strFileMode = "rt", strFilePath = "", strPathID = "")`](#sourcefile) | Wraps an already-open native `bigint` handle and assumes close ownership |
| `SourceFile.OpenSourceFile(strFilePath, strFileMode = "rt", strPathID = null)` | Opens through `IFileSystem` and returns an owned wrapper |
| `SourceFile.UseSourceFile(strFilePath, SourceFileCallback, Options?)` | Opens, calls the callback with the owned wrapper, returns its result, and closes in `finally` |

`Options` accepts `{ FileMode?: string, PathID?: string | null }`. Omitted
or `undefined` values use mode `"rt"` and the default search paths.
`null`, arrays, and functions are invalid as the options object. The
method reads both options before opening. It calls the callback once,
then closes any handle it still owns in `finally`. If both the callback
and close fail, the close error takes precedence.

### Fields and properties

| Member | Type | Behavior |
| --- | --- | --- |
| `Handle` | Opaque engine `bigint` handle or `null` | Owned handle. Becomes `null` after a successful close or a truncation failure that consumed the handle. |
| `FileMode` | string | Open mode used by `IsSourceFileReadable()` and `IsSourceFileWritable()` and for binary checks |
| `FilePath` | string | Source path needed when reopening after truncate |
| `PathID` | string | Source search-path ID, or empty string |
| `Closed` | boolean getter | Whether the wrapper no longer owns a handle |
| `FileSize` | number getter | Complete live file size; throws after close |
| `EndOfFile` | boolean getter | Live end-of-file state at the current cursor. Throws after close. |
| `BinaryMode` | boolean getter | Whether `FileMode` contains `b` |

Use the ownership methods to keep `Handle`, `FileMode`, `FilePath`, and
`PathID` synchronized. The metadata controls readability, byte mode,
and which file truncation reopens.

### Methods

| Method | Result |
| --- | --- |
| `CheckSourceFileClosed()` | Throws if closed. Returns `undefined` while open. |
| `CheckSourceFileReadable()` | Returns `undefined` while open in a mode containing `r` or `+`. Throws otherwise. |
| `CheckSourceFileWritable()` | Returns `undefined` while open in a mode containing `w`, `x`, `a`, or `+`. Throws otherwise. |
| `ReadSourceFile(nSize = -1)` | `string` or `Uint8Array` according to `BinaryMode` |
| `ReadSourceFileLine(nSize = -1)` | One normalized text line or exact binary line |
| `ReadSourceFileLines(nSizeHint = -1)` | Lines until EOF, or until total returned string code units / binary bytes exceed a positive hint |
| `WriteSourceFile(FileData)` | `number` of bytes written |
| `WriteSourceFileLines(vecFileLines)` | Sum of bytes written from the array. Include any separators in its items. |
| `TruncateSourceFile(nTargetSize = -1)` | Resulting size. The wrapper adopts the reopened handle on success. |
| `SeekSourceFile(nSeekOffset, unSeekTypeValue = SeekType.HEAD)` | `true` when the native seek returns |
| `GetSourceFileOffset()` | Current byte offset |
| `FlushSourceFile()` | `true` after flushing |
| `IsSourceFileTTY()` | `false` for a valid Source handle |
| `IsSourceFileSeekable()` | `true` for a valid Source handle |
| `GetSourceFileDescriptor()` | Throws because no OS descriptor exists |
| `IsSourceFileReadable()` | Whether the wrapper is open in a readable mode |
| `IsSourceFileWritable()` | Whether the wrapper is open in a writable mode |
| `SaveSourceFile(strDestinationPath)` | Bytes copied from the current cursor to an `IFileSystem` destination |
| `CloseSourceFile()` | `true` on first successful close, then `false` |

You can inspect `Closed` and `BinaryMode` after closure. Readability and
writability checks return `false` on a closed wrapper, and a repeated
`CloseSourceFile()` returns `false` as well. Methods that use the handle
check for closure before calling the native runtime.

While a synchronous write is active, including coercion and nested
writes, this wrapper rejects close, truncate, and assignment to
`Handle` before any ownership change. The guard ends when the write
returns or throws. Use this ownership protection through the wrapper
that opened the file.

On a truncation failure before ownership handoff, the wrapper retains
its handle. If the operation consumed it, the wrapper clears `Handle`
and `Closed` becomes `true`. The wrapper propagates the
`OriginalHandleConsumed` error described under raw engine handles.

## SourceFileLease

`SourceFileLease` provides a physical path and tracks whether the lease
owns its removal.

| Member | Type | Behavior |
| --- | --- | --- |
| `new SourceFileLease(strFilePath, bTemporaryFile)` | Constructor | Requires a non-empty path string and a boolean ownership flag. |
| `FilePath` | string property | Physical path supplied to consumers |
| `TemporaryFile` | boolean property | Whether `ReleaseSourceFileLease()` owns deletion of `FilePath` |
| `ReleaseSourceFileLease()` | Method | Returns `true` after removing a temporary file and clears `TemporaryFile`. Returns `false` for a failed removal, a permanent path, or an already released lease. |
| `UseSourceFileLease(LeaseCallback)` | Method | Calls the callback with `FilePath`, returns its result, and releases a temporary path in `finally`. |

`AcquireSourceFileLease(strFilePath)` returns a lease for the original
path whenever `IsVPKFile()` returns `false`, including for missing paths.
For an engine-only file, it opens a binary source handle, copies its data
to a temporary physical path, and returns a temporary lease.

Release a temporary lease explicitly or through `UseSourceFileLease()`.
Keep `FilePath` and `TemporaryFile` synchronized because they control
deletion. A failed removal leaves the lease available for retry, including
if the temporary file is already absent. If the callback and removal both
fail, the removal error takes precedence.

## Workflows

### Bootstrap and validate a plugin JSON file

This workflow reads and writes a physical settings file. It preserves an
existing file and cleans up a file it attempted to create. Run these
fixed-path examples in an isolated directory without concurrent writers.
The directory stays available for later examples.

The manual cleanup examples throw a sole failure unchanged. If both
the operation and cleanup fail, `AggregateError` lists the operation
failure first.

```js
const {
	DoesFileExist,
	EnsureDirectoryExists,
	ReadTextFile,
	RemoveFile,
	WriteTextFile,
} = require("filesystem");
const { SOURCE_DATA_ROOT } = require("paths");

function VerifyPluginSettingsFile() {
	const strDataDirectoryPath = `${SOURCE_DATA_ROOT}/examples`;
	const strSettingsFilePath = `${strDataDirectoryPath}/filesystem-settings.json`;
	if (!EnsureDirectoryExists(strDataDirectoryPath)) {
		throw new Error(`Unable to create ${strDataDirectoryPath}.`);
	}

	const vecFailures = [];
	let bAttemptedToCreateExampleFile = false;
	try {
		if (!DoesFileExist(strSettingsFilePath)) {
			bAttemptedToCreateExampleFile = true;

			if (!WriteTextFile(strSettingsFilePath, `${JSON.stringify({ Enabled: true, UpdateIntervalSeconds: 15 }, null, 2)}\n`)) {
				throw new Error(`Unable to write ${strSettingsFilePath}.`);
			}
		}

		const strSettingsFileText = ReadTextFile(strSettingsFilePath);
		if (strSettingsFileText === null) {
			throw new Error(`Unable to read ${strSettingsFilePath}.`);
		}

		const Settings = JSON.parse(strSettingsFileText);
		if ((Settings === null) || (typeof Settings !== "object") || Array.isArray(Settings)
			|| (typeof Settings.Enabled !== "boolean") || !Number.isInteger(Settings.UpdateIntervalSeconds)) {
			throw new TypeError("The filesystem example settings are malformed.");
		}
	} catch (Failure) {
		vecFailures.push(Failure);
	} finally {
		try {
			if (bAttemptedToCreateExampleFile && DoesFileExist(strSettingsFilePath) && !RemoveFile(strSettingsFilePath)) {
				throw new Error(`Unable to remove ${strSettingsFilePath}.`);
			}
		} catch (CleanupFailure) {
			vecFailures.push(CleanupFailure);
		}
	}

	if (vecFailures.length === 1) {
		throw vecFailures[0];
	}

	if (vecFailures.length > 1) {
		throw new AggregateError(vecFailures, "Settings validation and cleanup failed.");
	}
}

VerifyPluginSettingsFile();
```

### Append and inspect an audit log

`SourceFile.UseSourceFile()` closes the log when the callback exits.
Include newlines in the strings passed to `WriteSourceFileLines()`.
The example requires an unused path and verifies both records after
the write.

```js
const {
	DoesFileExist,
	EnsureDirectoryExists,
	ReadTextFile,
	RemoveFile,
	SourceFile,
} = require("filesystem");
const { GetRuntimeInfo } = require("globals");
const { SOURCE_DATA_ROOT } = require("paths");

function VerifyAuditLog() {
	const strDataDirectoryPath = `${SOURCE_DATA_ROOT}/examples`;
	const strLogFilePath = `${strDataDirectoryPath}/filesystem-audit.log`;
	const strMapName = GetRuntimeInfo().MapName;
	if (!strMapName) {
		throw new Error("The audit-log example requires an active map.");
	}

	if (!EnsureDirectoryExists(strDataDirectoryPath)) {
		throw new Error(`Unable to create ${strDataDirectoryPath}.`);
	}

	if (DoesFileExist(strLogFilePath)) {
		throw new Error(`The isolated audit-log path already exists: ${strLogFilePath}.`);
	}

	const vecAuditLogLines = [
		`MapStart MapName=${strMapName}\n`,
		"PluginLoaded Name=filesystem-example\n",
	];

	function WriteAuditLog(SourceFileValue) {
		SourceFileValue.CheckSourceFileWritable();

		const unAuditLogBytesWritten = SourceFileValue.WriteSourceFileLines(vecAuditLogLines);
		if (!SourceFileValue.FlushSourceFile()) {
			throw new Error("The audit log could not be flushed.");
		}

		return unAuditLogBytesWritten;
	}

	const vecFailures = [];
	try {
		const unAuditLogBytesWritten = SourceFile.UseSourceFile(strLogFilePath, WriteAuditLog, { FileMode: "at" });
		if (!Number.isInteger(unAuditLogBytesWritten) || (unAuditLogBytesWritten <= 0)) {
			throw new Error("The audit log write returned no bytes.");
		}

		const strAuditLogText = ReadTextFile(strLogFilePath);
		if ((strAuditLogText === null) || (strAuditLogText.replace(/\r\n/g, "\n") !== vecAuditLogLines.join(""))) {
			throw new Error("The audit record was not persisted.");
		}
	} catch (Failure) {
		vecFailures.push(Failure);
	} finally {
		try {
			if (DoesFileExist(strLogFilePath) && !RemoveFile(strLogFilePath)) {
				throw new Error(`Unable to remove ${strLogFilePath}.`);
			}
		} catch (CleanupFailure) {
			vecFailures.push(CleanupFailure);
		}
	}

	if (vecFailures.length === 1) {
		throw vecFailures[0];
	}

	if (vecFailures.length > 1) {
		throw new AggregateError(vecFailures, "Audit-log IO and cleanup failed.");
	}
}

VerifyAuditLog();
```

### Stream a line-oriented rules file

The example reads one line at a time until `EndOfFile`. It skips blank
lines and comments, then parses the remaining lines as key-value pairs.

```js
const {
	DoesFileExist,
	EnsureDirectoryExists,
	RemoveFile,
	SourceFile,
	WriteTextFile,
} = require("filesystem");
const { SOURCE_DATA_ROOT } = require("paths");

function VerifyRulesFile() {
	const strDataDirectoryPath = `${SOURCE_DATA_ROOT}/examples`;
	const strRulesFilePath = `${strDataDirectoryPath}/filesystem-rules.txt`;
	if (!EnsureDirectoryExists(strDataDirectoryPath)) {
		throw new Error(`Unable to create ${strDataDirectoryPath}.`);
	}

	if (DoesFileExist(strRulesFilePath)) {
		throw new Error(`The isolated rules path already exists: ${strRulesFilePath}.`);
	}

	const vecFailures = [];
	let RulesSourceFile = null;
	try {
		if (!WriteTextFile(strRulesFilePath, "# example\nMaximumPlayers=8\nFriendlyFire=0\n")) {
			throw new Error(`Unable to write ${strRulesFilePath}.`);
		}

		RulesSourceFile = SourceFile.OpenSourceFile(strRulesFilePath, "rt");
		RulesSourceFile.CheckSourceFileClosed();
		RulesSourceFile.CheckSourceFileReadable();

		const mapRuleValues = new Map();
		while (!RulesSourceFile.EndOfFile) {
			const strReadLine = RulesSourceFile.ReadSourceFileLine();
			if ((strReadLine.length === 0) && !RulesSourceFile.EndOfFile) {
				throw new Error("The rules file returned no data before EOF.");
			}

			const strRuleLine = strReadLine.trim();
			if ((strRuleLine.length === 0) || strRuleLine.startsWith("#")) {
				continue;
			}

			const nRuleSeparatorIndex = strRuleLine.indexOf("=");
			if (nRuleSeparatorIndex < 1) {
				throw new Error(`Malformed rule: ${strRuleLine}.`);
			}

			mapRuleValues.set(strRuleLine.slice(0, nRuleSeparatorIndex), strRuleLine.slice(nRuleSeparatorIndex + 1));
		}

		if ((mapRuleValues.get("MaximumPlayers") !== "8") || (mapRuleValues.get("FriendlyFire") !== "0")) {
			throw new Error("The rules file was not parsed correctly.");
		}
	} catch (Failure) {
		vecFailures.push(Failure);
	} finally {
		try {
			if ((RulesSourceFile !== null) && !RulesSourceFile.CloseSourceFile()) {
				throw new Error("The rules file could not be closed.");
			}
		} catch (CleanupFailure) {
			vecFailures.push(CleanupFailure);
		}

		try {
			if (DoesFileExist(strRulesFilePath) && !RemoveFile(strRulesFilePath)) {
				throw new Error(`Unable to remove ${strRulesFilePath}.`);
			}
		} catch (CleanupFailure) {
			vecFailures.push(CleanupFailure);
		}
	}

	if (vecFailures.length === 1) {
		throw vecFailures[0];
	}

	if (vecFailures.length > 1) {
		throw new AggregateError(vecFailures, "Rules-file IO and cleanup failed.");
	}
}

VerifyRulesFile();
```

### Write and inspect binary state

This example writes a scratch file, verifies its binary header, and saves
a second copy. Both paths must be unused. [SourceFile](#sourcefile)

```js
const {
	DoesFileExist,
	EnsureDirectoryExists,
	RemoveFile,
	SeekType,
	SourceFile,
} = require("filesystem");
const { SOURCE_DATA_ROOT } = require("paths");

function VerifyBinaryState() {
	const strDataDirectoryPath = `${SOURCE_DATA_ROOT}/examples`;
	const strStateFilePath = `${strDataDirectoryPath}/filesystem-state.bin`;
	const strStateCopyFilePath = `${strDataDirectoryPath}/filesystem-state-copy.bin`;

	if (!EnsureDirectoryExists(strDataDirectoryPath)) {
		throw new Error(`Unable to create ${strDataDirectoryPath}.`);
	}

	if (DoesFileExist(strStateFilePath) || DoesFileExist(strStateCopyFilePath)) {
		throw new Error("An isolated binary state path already exists.");
	}

	const arrStateBytes = Uint8Array.of(0x53, 0x4A, 0x53, 0x01, 0xFF);
	const unHeaderSize = 4;
	const MatchesHeaderByte = (unByte, unByteIndex) => unByte === arrStateBytes[unByteIndex];
	const vecFailures = [];
	let StateSourceFile = null;
	try {
		StateSourceFile = SourceFile.OpenSourceFile(strStateFilePath, "wb+");
		if (!StateSourceFile.BinaryMode || !StateSourceFile.IsSourceFileReadable() || !StateSourceFile.IsSourceFileWritable()) {
			throw new Error("The binary state file has the wrong mode.");
		}

		if (StateSourceFile.WriteSourceFile(arrStateBytes) !== arrStateBytes.byteLength) {
			throw new Error("The binary state write returned the wrong byte count.");
		}

		if (!StateSourceFile.FlushSourceFile()) {
			throw new Error("The binary state file could not be flushed.");
		}

		if ((StateSourceFile.FileSize !== arrStateBytes.byteLength) || (StateSourceFile.GetSourceFileOffset() !== arrStateBytes.byteLength)) {
			throw new Error("The binary state size or cursor is incorrect.");
		}

		if (!StateSourceFile.SeekSourceFile(0, SeekType.HEAD)) {
			throw new Error("The binary state cursor could not seek to the head.");
		}

		const arrStateHeaderBytes = StateSourceFile.ReadSourceFile(unHeaderSize);
		if (!(arrStateHeaderBytes instanceof Uint8Array) || (arrStateHeaderBytes.byteLength !== unHeaderSize) || !arrStateHeaderBytes.every(MatchesHeaderByte)) {
			throw new Error("The binary header did not round-trip.");
		}

		if (!StateSourceFile.SeekSourceFile(0, SeekType.HEAD)) {
			throw new Error("The binary state cursor could not return to the head.");
		}

		if (StateSourceFile.SaveSourceFile(strStateCopyFilePath) !== arrStateBytes.byteLength) {
			throw new Error("SourceFile.SaveSourceFile() did not copy the complete binary state.");
		}
	} catch (Failure) {
		vecFailures.push(Failure);
	} finally {
		try {
			if ((StateSourceFile !== null) && !StateSourceFile.CloseSourceFile()) {
				throw new Error("The binary state file could not be closed.");
			}
		} catch (CleanupFailure) {
			vecFailures.push(CleanupFailure);
		}

		for (const strCleanupFilePath of [strStateFilePath, strStateCopyFilePath]) {
			try {
				if (DoesFileExist(strCleanupFilePath) && !RemoveFile(strCleanupFilePath)) {
					throw new Error(`Unable to remove ${strCleanupFilePath}.`);
				}
			} catch (CleanupFailure) {
				vecFailures.push(CleanupFailure);
			}
		}
	}

	if (vecFailures.length === 1) {
		throw vecFailures[0];
	}

	if (vecFailures.length > 1) {
		throw new AggregateError(vecFailures, "Binary-state IO and cleanup failed.");
	}
}

VerifyBinaryState();
```

### Exercise raw handle IO

Use two unused paths for this example. It appends bytes through a raw
handle, reads from the beginning, and seeks back before saving a copy.
[Raw handle ownership](#raw-engine-handles)

```js
const {
	CloseSourceFile,
	DoesFileExist,
	EnsureDirectoryExists,
	FlushSourceFile,
	GetSourceFileDescriptor,
	GetSourceFileOffset,
	GetSourceFileSize,
	IsSourceFileAtEnd,
	IsSourceFileSeekable,
	IsSourceFileTTY,
	OpenSourceFile,
	ReadSourceFile,
	ReadSourceFileLine,
	RemoveFile,
	SaveSourceFile,
	SeekSourceFile,
	SeekType,
	WriteSourceFile,
	WriteTextFile,
} = require("filesystem");
const { SOURCE_DATA_ROOT } = require("paths");

function VerifyRawHandleOperations() {
	const strDataDirectoryPath = `${SOURCE_DATA_ROOT}/examples`;
	const strSourceFilePath = `${strDataDirectoryPath}/filesystem-raw.txt`;
	const strCopyFilePath = `${strDataDirectoryPath}/filesystem-raw-copy.txt`;
	if (!EnsureDirectoryExists(strDataDirectoryPath)) {
		throw new Error(`Unable to create ${strDataDirectoryPath}.`);
	}

	if (DoesFileExist(strSourceFilePath) || DoesFileExist(strCopyFilePath)) {
		throw new Error("An isolated raw file path already exists.");
	}

	const arrAppendedBytes = Uint8Array.of(0x67, 0x61, 0x6D, 0x6D, 0x61, 0x0A);
	const vecFailures = [];
	let hSourceFile = null;
	try {
		if (!WriteTextFile(strSourceFilePath, "alpha\nbeta\n")) {
			throw new Error(`Unable to write ${strSourceFilePath}.`);
		}

		const SourceFileRecord = OpenSourceFile(strSourceFilePath, "rb+");
		hSourceFile = SourceFileRecord.Handle;

		if (!SeekSourceFile(hSourceFile, 0, SeekType.TAIL)) {
			throw new Error("The raw cursor could not seek to the tail.");
		}

		if (WriteSourceFile(hSourceFile, arrAppendedBytes) !== arrAppendedBytes.byteLength) {
			throw new Error("The raw append returned the wrong byte count.");
		}

		if (!FlushSourceFile(hSourceFile)) {
			throw new Error("The raw file could not be flushed.");
		}

		if (!SeekSourceFile(hSourceFile, 0, SeekType.HEAD)) {
			throw new Error("The raw cursor could not seek to the head.");
		}

		if (ReadSourceFileLine(hSourceFile) !== "alpha\n") {
			throw new Error("Raw line reading failed.");
		}

		const strExpectedWord = "beta";
		if (ReadSourceFile(hSourceFile, strExpectedWord.length) !== strExpectedWord) {
			throw new Error("Raw bounded reading failed.");
		}

		const unExpectedCursor = 10;
		const unExpectedFileSize = 17;
		if ((GetSourceFileOffset(hSourceFile) !== unExpectedCursor)
			|| (GetSourceFileSize(hSourceFile) !== unExpectedFileSize)
			|| IsSourceFileAtEnd(hSourceFile)) {
			throw new Error("Raw cursor metadata is inconsistent.");
		}

		if (!IsSourceFileSeekable(hSourceFile) || IsSourceFileTTY(hSourceFile)) {
			throw new Error("Unexpected Source handle capabilities.");
		}

		let bDescriptorRejected = false;
		try {
			GetSourceFileDescriptor(hSourceFile);
		} catch (ErrorValue) {
			if (!String(ErrorValue?.message).includes("descriptor")) {
				throw ErrorValue;
			}

			bDescriptorRejected = true;
		}

		if (!bDescriptorRejected) {
			throw new Error("Source handles must not expose OS descriptors.");
		}

		if (!SeekSourceFile(hSourceFile, 0, SeekType.HEAD)) {
			throw new Error("The raw cursor could not return to the head.");
		}

		if (SaveSourceFile(hSourceFile, strCopyFilePath) !== unExpectedFileSize) {
			throw new Error("Raw save did not copy the complete file.");
		}
	} catch (Failure) {
		vecFailures.push(Failure);
	} finally {
		try {
			if ((hSourceFile !== null) && !CloseSourceFile(hSourceFile)) {
				throw new Error("The raw source file could not be closed.");
			}
		} catch (CleanupFailure) {
			vecFailures.push(CleanupFailure);
		}

		for (const strCleanupFilePath of [strSourceFilePath, strCopyFilePath]) {
			try {
				if (DoesFileExist(strCleanupFilePath) && !RemoveFile(strCleanupFilePath)) {
					throw new Error(`Unable to remove ${strCleanupFilePath}.`);
				}
			} catch (CleanupFailure) {
				vecFailures.push(CleanupFailure);
			}
		}
	}

	if (vecFailures.length === 1) {
		throw vecFailures[0];
	}

	if (vecFailures.length > 1) {
		throw new AggregateError(vecFailures, "Raw file IO and cleanup failed.");
	}
}

VerifyRawHandleOperations();
```

### Wrap an existing native record

The raw caller owns the handle until `SourceFile` construction succeeds.
After construction, close it through the wrapper. The example keeps both
states explicit so a constructor failure still closes the raw handle.

```js
const {
	CloseSourceFile,
	DoesFileExist,
	EnsureDirectoryExists,
	OpenSourceFile,
	RemoveFile,
	SourceFile,
} = require("filesystem");
const { SOURCE_DATA_ROOT } = require("paths");

function VerifyWrappedNativeRecord() {
	const strDataDirectoryPath = `${SOURCE_DATA_ROOT}/examples`;
	const strWrappedFilePath = `${strDataDirectoryPath}/filesystem-wrapped.txt`;
	if (!EnsureDirectoryExists(strDataDirectoryPath)) {
		throw new Error(`Unable to create ${strDataDirectoryPath}.`);
	}

	if (DoesFileExist(strWrappedFilePath)) {
		throw new Error(`The isolated wrapper path already exists: ${strWrappedFilePath}.`);
	}

	const vecFailures = [];
	let hUnwrappedSourceFile = null;
	let WrappedSourceFile = null;
	try {
		const SourceFileRecord = OpenSourceFile(strWrappedFilePath, "wt", null);
		hUnwrappedSourceFile = SourceFileRecord.Handle;
		WrappedSourceFile = new SourceFile(hUnwrappedSourceFile, SourceFileRecord.FileMode, SourceFileRecord.FilePath, SourceFileRecord.PathID);
		hUnwrappedSourceFile = null;

		WrappedSourceFile.CheckSourceFileWritable();

		const strFileText = "owned by SourceFile\n";
		if (WrappedSourceFile.WriteSourceFile(strFileText) !== strFileText.length) {
			throw new Error("The wrapped SourceFile write returned the wrong byte count.");
		}

		if (WrappedSourceFile.IsSourceFileTTY() || !WrappedSourceFile.IsSourceFileSeekable()) {
			throw new Error("The wrapped Source handle has unexpected capabilities.");
		}

		let bDescriptorRejected = false;
		try {
			WrappedSourceFile.GetSourceFileDescriptor();
		} catch (DescriptorError) {
			if (!String(DescriptorError?.message).includes("descriptor")) {
				throw DescriptorError;
			}

			bDescriptorRejected = true;
		}

		if (!bDescriptorRejected) {
			throw new Error("SourceFile must not expose an OS descriptor.");
		}
	} catch (Failure) {
		vecFailures.push(Failure);
	} finally {
		try {
			if (WrappedSourceFile !== null) {
				if (!WrappedSourceFile.CloseSourceFile()) {
					throw new Error("The wrapped source file could not be closed.");
				}

			} else if ((hUnwrappedSourceFile !== null) && !CloseSourceFile(hUnwrappedSourceFile)) {
				throw new Error("The unwrapped source file could not be closed.");
			}
		} catch (CleanupFailure) {
			vecFailures.push(CleanupFailure);
		}

		try {
			if (DoesFileExist(strWrappedFilePath) && !RemoveFile(strWrappedFilePath)) {
				throw new Error(`Unable to remove ${strWrappedFilePath}.`);
			}
		} catch (CleanupFailure) {
			vecFailures.push(CleanupFailure);
		}
	}

	if (vecFailures.length === 1) {
		throw vecFailures[0];
	}

	if (vecFailures.length > 1) {
		throw new AggregateError(vecFailures, "Wrapped file IO and cleanup failed.");
	}

	if ((WrappedSourceFile === null) || !WrappedSourceFile.Closed || WrappedSourceFile.CloseSourceFile()) {
		throw new Error("SourceFile close ownership is inconsistent.");
	}

	let bClosedGuardRejected = false;
	try {
		WrappedSourceFile.CheckSourceFileClosed();
	} catch (ClosedFileError) {
		if (!String(ClosedFileError?.message).includes("closed")) {
			throw ClosedFileError;
		}

		bClosedGuardRejected = true;
	}

	if (!bClosedGuardRejected) {
		throw new Error("Closed SourceFile should reject CheckSourceFileClosed().");
	}
}

VerifyWrappedNativeRecord();
```

### Read all lines with a size hint

Pass a JavaScript safe integer as the size hint. A positive hint applies
to the accumulated length after each complete line. A zero or negative
hint reads to EOF. The example verifies the first batch and reads the
next line from the same cursor.

```js
const {
	DoesFileExist,
	EnsureDirectoryExists,
	RemoveFile,
	SourceFile,
	WriteTextFile,
} = require("filesystem");
const { SOURCE_DATA_ROOT } = require("paths");

function VerifyQueueFile() {
	const strDataDirectoryPath = `${SOURCE_DATA_ROOT}/examples`;
	const strQueueFilePath = `${strDataDirectoryPath}/filesystem-queue.txt`;
	if (!EnsureDirectoryExists(strDataDirectoryPath)) {
		throw new Error(`Unable to create ${strDataDirectoryPath}.`);
	}

	if (DoesFileExist(strQueueFilePath)) {
		throw new Error(`The isolated queue path already exists: ${strQueueFilePath}.`);
	}

	const strFirstQueueLine = "first\n";
	const strSecondQueueLine = "second\n";
	const strThirdQueueLine = "third\n";
	const unFirstBatchSizeHint = 7;

	function ReadQueueFile(QueueSourceFile) {
		const vecFirstQueueLineBatch = QueueSourceFile.ReadSourceFileLines(unFirstBatchSizeHint);
		if ((vecFirstQueueLineBatch.length !== 2)
			|| (vecFirstQueueLineBatch[0] !== strFirstQueueLine)
			|| (vecFirstQueueLineBatch[1] !== strSecondQueueLine)) {
			throw new Error("SourceFile.ReadSourceFileLines() did not preserve complete lines.");
		}

		if (QueueSourceFile.ReadSourceFileLine() !== strThirdQueueLine) {
			throw new Error("The queue cursor did not stop after the first batch.");
		}
	}

	const vecFailures = [];
	try {
		if (!WriteTextFile(strQueueFilePath, strFirstQueueLine + strSecondQueueLine + strThirdQueueLine)) {
			throw new Error(`Unable to write ${strQueueFilePath}.`);
		}

		SourceFile.UseSourceFile(strQueueFilePath, ReadQueueFile);
	} catch (Failure) {
		vecFailures.push(Failure);
	} finally {
		try {
			if (DoesFileExist(strQueueFilePath) && !RemoveFile(strQueueFilePath)) {
				throw new Error(`Unable to remove ${strQueueFilePath}.`);
			}
		} catch (CleanupFailure) {
			vecFailures.push(CleanupFailure);
		}
	}

	if (vecFailures.length === 1) {
		throw vecFailures[0];
	}

	if (vecFailures.length > 1) {
		throw new AggregateError(vecFailures, "Queue-file IO and cleanup failed.");
	}
}

VerifyQueueFile();
```

### Give an OS-only library a VPK-backed asset

Run the OS-only read inside the lease callback, while the path is
available. The helper supplies the original path for a loose file and
a temporary copy for an engine-only file. The example verifies that the
temporary file was removed after use.

```js
const { AcquireSourceFileLease, DoesFileExist, IsVPKFile, ReadTextFile } = require("filesystem");

function VerifyVPKBackedAsset() {
	const strAssetFilePath = "materials/vgui/white_additive.vmt";
	const bAssetPacked = IsVPKFile(strAssetFilePath);

	function ReadLeasedAsset(strPhysicalFilePath) {
		if (bAssetPacked && (strPhysicalFilePath === strAssetFilePath)) {
			throw new Error("A packed asset must be extracted to a physical path.");
		}

		if (!DoesFileExist(strPhysicalFilePath)) {
			throw new Error(`The leased asset does not exist: ${strPhysicalFilePath}.`);
		}

		const strAssetFileText = ReadTextFile(strPhysicalFilePath);
		if (strAssetFileText === null) {
			throw new Error(`Unable to read leased asset: ${strPhysicalFilePath}.`);
		}

		return strAssetFileText.length;
	}

	const AssetLease = AcquireSourceFileLease(strAssetFilePath);
	const unAssetTextLength = AssetLease.UseSourceFileLease(ReadLeasedAsset);
	if (unAssetTextLength === 0) {
		throw new Error("The leased material is empty.");
	}

	if (AssetLease.TemporaryFile || (bAssetPacked && DoesFileExist(AssetLease.FilePath))) {
		throw new Error("The VPK extraction lease was not released.");
	}
}

VerifyVPKBackedAsset();
```

### Own a custom temporary lease

Construct a temporary lease for a path the plugin owns. Run the example
in an isolated directory without concurrent writers. It checks that the
generated path is unused and removes any partial file left by a failed
write.

```js
const {
	DoesFileExist,
	GetTemporaryFilePath,
	ReadTextFile,
	SourceFileLease,
	WriteTextFile,
} = require("filesystem");

function VerifyCustomTemporaryLease() {
	const strTemporaryFilePath = GetTemporaryFilePath("sourcejs-filesystem-example-");
	if (DoesFileExist(strTemporaryFilePath)) {
		throw new Error(`The isolated temporary path already exists: ${strTemporaryFilePath}.`);
	}

	function ReadLeaseText(strPhysicalFilePath) {
		const strFileText = ReadTextFile(strPhysicalFilePath);
		if (strFileText === null) {
			throw new Error(`Unable to read ${strPhysicalFilePath}.`);
		}

		return strFileText;
	}

	const strExpectedPayload = "temporary payload";
	const vecFailures = [];
	const TemporaryLease = new SourceFileLease(strTemporaryFilePath, true);
	try {
		if (!WriteTextFile(strTemporaryFilePath, strExpectedPayload)) {
			throw new Error(`Unable to write ${strTemporaryFilePath}.`);
		}

		const strLeasePayload = TemporaryLease.UseSourceFileLease(ReadLeaseText);
		if ((strLeasePayload !== strExpectedPayload) || DoesFileExist(strTemporaryFilePath) || TemporaryLease.TemporaryFile) {
			throw new Error("The temporary lease lifecycle failed.");
		}

		if (TemporaryLease.ReleaseSourceFileLease()) {
			throw new Error("A released lease must not delete twice.");
		}
	} catch (Failure) {
		vecFailures.push(Failure);
	} finally {
		try {
			if (TemporaryLease.TemporaryFile && DoesFileExist(TemporaryLease.FilePath) && !TemporaryLease.ReleaseSourceFileLease()) {
				throw new Error(`Unable to remove ${TemporaryLease.FilePath}.`);
			}
		} catch (CleanupFailure) {
			vecFailures.push(CleanupFailure);
		}
	}

	if (vecFailures.length === 1) {
		throw vecFailures[0];
	}

	if (vecFailures.length > 1) {
		throw new AggregateError(vecFailures, "Temporary lease IO and cleanup failed.");
	}
}

VerifyCustomTemporaryLease();
```

## Errors and ownership

Keep engine-handle access on the game thread and bound the work done
per tick. `SourceFile.OpenSourceFile()` throws when the engine cannot
open the requested path.

Pass a buffer or typed-array view to write raw bytes. An ordinary
JavaScript array undergoes string coercion even in binary mode.

Edits to an extracted asset affect the temporary copy. Release its
lease after use. Close long-lived `SourceFile` instances explicitly from
the plugin's unload handler.
