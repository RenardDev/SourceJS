# `require("translations")`

Use the contents to find language lookup, phrase selection or file
operations. The native module parses the runtime language registry and
SourceJS phrase files. It also exposes the server-wide default language
and operations that can create files.

`packages/sourcejs/translations.js` exports the plugin context's native
`sourcejs.translations` object directly. Use it for one-shot lookups, file
inspection and token formatting.

## Contents

- [Import](#import)
- [Exports](#exports)
- [Language Registry](#language-registry)
- [Default Language](#default-language)
- [Translation Files](#translation-files)
- [Phrase Selection](#phrase-selection)
- [Arbitrary Formatting](#arbitrary-formatting)
- [INI Format](#ini-format)
- [Errors and Side Effects](#errors-and-side-effects)
- [Common Mistakes](#common-mistakes)
- [Related Modules](#related-modules)

## Import

```js
const {
	FormatText,
	GetDefaultLanguage,
	GetFallbackLanguage,
	GetLanguage,
	GetLanguages,
	GetPhrase,
	GetPhraseKeys,
	GetText,
	HasPhrase,
	LoadFile,
	SetDefaultLanguage,
} = require("translations");
```

Language and file lookups parse current files on each call. Loading the
module alone leaves the language registry unread. `FormatText()` performs
no language or phrase file access of its own.

Calls run synchronously on the JavaScript caller thread, normally the game
thread. Filesystem work and token getters or conversions can block that
thread.

## Exports

| Export | Result |
| --- | --- |
| `GetLanguages()` | Fresh language-registry record. |
| `GetLanguage(strLanguageAlias)` | Registered short code or `null` for an unresolved alias. |
| `GetDefaultLanguage()` | Current process-wide default short name. |
| `SetDefaultLanguage(strLanguageAlias)` | Sets a process-wide override and returns `true`. Throws if the alias cannot be resolved. |
| `GetFallbackLanguage()` | Fallback short code, `en`. |
| `LoadFile(strTranslationFilePath)` | Fresh parsed translation-file record. |
| `GetPhraseKeys(strTranslationFilePath)` | Fresh sorted phrase-key array. |
| `GetPhrase(strTranslationFilePath, strPhraseKey)` | Fresh phrase record or `null`. |
| `HasPhrase(strTranslationFilePath, strPhraseKey, strRequestedLanguageAlias?)` | Tests whether a phrase exists. With a language string, checks the resolved language without falling back. |
| `GetText(strTranslationFilePath, strPhraseKey, strRequestedLanguageAlias?, ReplacementTokens?)` | Returns the selected text after token replacement. Throws when no phrase text can be selected. |
| `FormatText(strMessageTemplate, ReplacementValues?)` | Arbitrary text after replacing own enumerable string `{Token}` names. |

See [Default Language](#default-language) for the override lifetime and
[Translation Files](#translation-files) for file side effects.

## Language Registry

The registry lives at `<DATA_ROOT>/languages.ini`, by default
`<game>/addons/sourcejs/data/languages.ini`. If it is absent, SourceJS attempts
to create it with its bundled Steam language names and short codes. Existing
registry files are preserved. If creation or reading fails, the built-in
`english` and `en` mappings remain available.

`GetLanguages()` returns a new JavaScript record on every call.

| Field | Type | Meaning |
| --- | --- | --- |
| `DefaultLanguage` | `string` | Current normalized default short name. |
| `FallbackLanguage` | `string` | Normalized fallback short name, `en`. |
| `Languages` | `object` | Lowercase full names and aliases mapped to normalized short names. |

`GetLanguage(strLanguageAlias)` trims the input and compares aliases
case-insensitively using C byte-wise case conversion. Empty, whitespace-only
and unresolved aliases return `null`.

```js
const {
	GetDefaultLanguage,
	GetFallbackLanguage,
	GetLanguage,
	GetLanguages,
} = require("translations");

function InspectLanguageRegistry(strLanguageAlias) {
	const Registry = GetLanguages();
	const strResolvedLanguage = GetLanguage(strLanguageAlias);
	const strDefaultLanguage = GetDefaultLanguage();
	const strFallbackLanguage = GetFallbackLanguage();

	return {
		DefaultMatchesRegistry: Registry.DefaultLanguage === strDefaultLanguage,
		FallbackMatchesRegistry: Registry.FallbackLanguage === strFallbackLanguage,
		Registered: strResolvedLanguage !== null,
		Registry,
		DefaultLanguage: strDefaultLanguage,
		FallbackLanguage: strFallbackLanguage,
		ResolvedLanguage: strResolvedLanguage,
	};
}
```

`InspectLanguageRegistry(" Russian ")` resolves to `ru` with the bundled
registry. The returned record is an independent copy. Call `GetLanguages()`
again to read current files and the process default. The example uses separate
reads, so changes between calls can make the comparison fields `false`.
Language aliases and short codes retain their resource spelling.

## Default Language

`SetDefaultLanguage(strLanguageAlias)` resolves a registered alias and stores
its short code in shared native state. Subsequent native translation calls
and all plugin contexts observe that override.

Use the setter for a deliberate server-wide change. It survives a JavaScript
plugin unload and is held in memory by the native module. Setting the previous
code uses that code as the new override. The API does not expose a way to
resume using `DEFAULT_LANGUAGE` from `languages.ini` once an override is set.

```js
const {
	GetDefaultLanguage,
	GetLanguage,
	SetDefaultLanguage,
} = require("translations");

function ConfigureDefaultLanguage(strLanguageAlias) {
	const strResolvedLanguage = GetLanguage(strLanguageAlias);
	if (strResolvedLanguage === null) {
		throw new RangeError(`Unknown configured language: ${strLanguageAlias}`);
	}

	const strPreviousLanguage = GetDefaultLanguage();
	SetDefaultLanguage(strResolvedLanguage);

	return {
		Changed: strPreviousLanguage !== strResolvedLanguage,
		CurrentLanguage: GetDefaultLanguage(),
		PreviousLanguage: strPreviousLanguage,
	};
}
```

With the bundled registry, `ConfigureDefaultLanguage("russian")` returns the
current and previous codes and leaves `ru` active process-wide. The override
remains active even if a file edit removes its alias. Other language lookups
continue to use the current registry.

## Translation Files

Relative file names resolve from `TRANSLATION_ROOT`, which defaults to
`<game>/addons/sourcejs/translations`. The loader accepts absolute paths,
converts backslashes to slashes, adds `.ini` when the extension is missing
and normalizes the path. Pass trusted plugin-owned paths. The translation
root is a base for relative resolution. [`TRANSLATION_ROOT`](paths.md#resources)

The loader merges a sibling `<stem>_server<extension>` file after the main
file. Server entries replace matching main-file entries. Loading a non-core
file can create the sibling when it is absent, including during inspection.

If the main file is missing or unreadable, `LoadFile()` still returns
resolved metadata and any parsed server overrides. Sibling creation is
best-effort. For names starting with `_core/`, the loader parses an existing
sibling and skips creation. The main phrase file is read-only.

`LoadFile(strTranslationFilePath)` requires a non-empty string and returns a
new JavaScript record.

| Field | Type | Meaning |
| --- | --- | --- |
| `Name` | `string` | Name relative to the translation root without its final extension when relative calculation succeeds; otherwise the main-file stem. |
| `Path` | `string` | Platform-native physical main-file path. |
| `ServerPath` | `string` | Platform-native physical server-override path. |
| `DefaultLanguage` | `string` | File default, or the current global default when the file defines none. |
| `Strings` | `object` | Exact phrase names mapped to fresh phrase records. |

A phrase record contains `Name`, `DefaultLanguage` and `Languages`.
`Languages` maps normalized short codes to parsed text.
`GetPhraseKeys(strTranslationFilePath)` returns case-sensitive keys in sorted
native-map order. `GetPhrase(strTranslationFilePath, strPhraseKey)` returns
`null` when the key is absent.

```js
const {
	GetPhrase,
	GetPhraseKeys,
	HasPhrase,
	LoadFile,
} = require("translations");

function InspectTranslationFile(strTranslationFilePath, strPhraseKey, strRequestedLanguageAlias = undefined) {
	const File = LoadFile(strTranslationFilePath);
	const vecPhraseKeys = GetPhraseKeys(strTranslationFilePath);
	const PhraseRecord = GetPhrase(strTranslationFilePath, strPhraseKey);

	return {
		PhraseKeys: vecPhraseKeys,
		HasExactLanguage: (strRequestedLanguageAlias === undefined) ? undefined : HasPhrase(strTranslationFilePath, strPhraseKey, strRequestedLanguageAlias),
		HasPhrase: HasPhrase(strTranslationFilePath, strPhraseKey),
		File,
		PhraseRecord,
	};
}
```

Call `InspectTranslationFile("plugin_translations", "RoundStart", "russian")`
with a plugin-owned file. Each operation parses separately. Returned objects
and arrays hold independent copies, so later disk changes require another
read. Use the spelling defined in the resource for phrase, language and
token keys.

`GetPhrase(strTranslationFilePath, strPhraseKey)`, `GetPhraseKeys(strTranslationFilePath)`,
`HasPhrase(strTranslationFilePath, strPhraseKey, strRequestedLanguageAlias?)`, and
`GetText(strTranslationFilePath, strPhraseKey, strRequestedLanguageAlias?, ReplacementTokens?)` map an empty file path to
`_core/translations_strings`. `LoadFile("")` throws instead. Prefer an explicit file path so the dependency remains visible.

## Phrase Selection

`GetText(strTranslationFilePath, strPhraseKey, strRequestedLanguageAlias?, ReplacementTokens?)`
loads the language registry and translation files, then uses the first of
the following languages with text for the phrase.

1. The requested language, when it resolves and the phrase has that exact short name.
2. The current process-wide default language.
3. The phrase record's default language.
4. The `en` fallback language.

An unresolved requested alias leaves selection to the defaults. Use
`HasPhrase(strTranslationFilePath, strPhraseKey)` to check whether the key
exists. With a string alias, it requires text for that exact resolved
language. Omission or `undefined` selects the two-argument membership check.

```js
const { GetText, HasPhrase } = require("translations");

function GetRequiredTranslation(strTranslationFilePath, strPhraseKey, strRequestedLanguageAlias, ReplacementTokens = {}) {
	if (!HasPhrase(strTranslationFilePath, strPhraseKey)) {
		throw new Error(`Missing translation phrase: ${strPhraseKey}`);
	}

	return GetText(strTranslationFilePath, strPhraseKey, strRequestedLanguageAlias, ReplacementTokens);
}
```

For a phrase named `RoundStart` with English text `"Round {Round} has started."`, calling
`GetRequiredTranslation(strTranslationFilePath, "RoundStart", "english", { Round: 3 })` returns `"Round 3 has started."`.

When supplied, `ReplacementTokens` must be a non-null object. Arrays and
callable objects qualify. Omit the argument when you have no tokens. To use
the default language with tokens, call
`GetText(strTranslationFilePath, strPhraseKey, undefined, ReplacementTokens)`.

SourceJS uses own enumerable string property names. For each key, it converts
the value to text and replaces every exact `{Token}` occurrence.
Non-enumerable properties, symbol keys, and inherited properties are not replacement names.
Getters and conversions run synchronously. A later key can match a
placeholder introduced by an earlier replacement. Placeholders without a
replacement remain visible.

## Arbitrary Formatting

`FormatText(strMessageTemplate, ReplacementValues?)` applies token replacement
to a supplied template without reading translation files. Use it with a
trusted template supplied by a cvar, database or other runtime source.

```js
const { FormatText } = require("translations");

function FormatCaptureNotice(strPlayerName, strItemName, nScore) {
	return FormatText("{Player} captured {Item}; {Player} scored {Score}.", { Item: strItemName, Player: strPlayerName, Score: nScore });
}
```

`FormatCaptureNotice("Ren", "the checkpoint", 5)` returns
`"Ren captured the checkpoint; Ren scored 5."`. Omit `ReplacementValues` to get
the unchanged template. Explicit `null` and `undefined` throw. An object uses
the same sequential replacement rules as `GetText()`.

## INI Format

Language registries use top-level key/value entries. A translation file can
set a top-level default and uses one section per phrase name.

```ini
DEFAULT_LANGUAGE = en

[RoundStart]
en = "Round {Round} has started."
es = "La ronda {Round} ha comenzado."
```

- The first `=` or `:` separates key and value. The parser ignores blank
  lines, lines starting with `#` or `;`, lines without a non-empty key and
  separator, and unrecognized language keys. Inline markers are value text.
- The parser trims values and removes matching outer quotes. Escapes are
  decoded with or without quotes. Supported escapes include `\n`, `\r`,
  `\t`, `\\`, escaped quotes and valid `\xNN` bytes.
- Unmatched quotes remain in the value. Unknown escapes drop the backslash.
  A final lone backslash remains literal.
- A section creates a phrase only when it has a recognized language entry.
  Later entries replace earlier text for the same language. File defaults
  resolve through the current language registry.

## Errors and Side Effects

- The module requires the SourceJS native runtime. Argument validation
  raises a native V8 `Error`. A supplied language argument must be a string
  or `undefined`. `HasPhrase()` can return `false` for a missing key before
  checking the optional language.
- A path containing an embedded NUL yields an empty parsed record with the
  current default language. This differs from an empty string, which
  `LoadFile()` rejects and the phrase operations map to the core file.
- Failed best-effort file creation or reads can leave only the bundled
  English registry mappings and any readable overrides. Missing phrases
  follow each function's documented return or exception contract.
- File arguments should come from trusted plugin configuration. Resolution
  supports paths outside the translation root, and lookups can create the
  registry or a non-core sibling file.

## Common Mistakes

- Request a language through `GetText()` for a single message. Use
  `SetDefaultLanguage()` only when the change should apply server-wide.
- Use `HasPhrase(strTranslationFilePath, strPhraseKey, strRequestedLanguageAlias)`
  to check for exact-language text. Use `GetText()` for fallback selection.
- Reload the file when you need current overrides. Editing a returned record
  changes only that copy.

## Related Modules

- [`translations/catalog`](translations-catalog.md) provides plugin-owned JSON catalogs and per-client rendering.
- [`translations/manager`](translations-manager.md) provides reusable stateless language-registry views.
- [`translations/strings`](translations-strings.md) provides `LangStrings` and `TranslationStrings` containers.
