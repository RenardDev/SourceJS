# `require("translations/catalog")`

`RenderEnglish(Message)` returns a plain string unchanged, formats a phrase's
English fallback with its tokens, or returns the result of calling the
message callback with `null`. It reads no catalog files.

`CreateTranslationCatalog(strDirectory)` creates a plugin-owned translator.
Pass a single directory name beginning with a lowercase ASCII letter and
containing only lowercase ASCII letters, digits and hyphens. For each
language, it lazily reads `<language>.json` and `<language>.server.json` from
`<TRANSLATION_ROOT>/<strDirectory>`. The default translation directory is
`<game>/addons/sourcejs/translations`. [`TRANSLATION_ROOT`](paths.md#resources)

```js
const { RenderEnglish, CreateTranslationCatalog } = require("translations/catalog");

const { Phrase, RenderPhrase, Translate } = CreateTranslationCatalog("my-plugin");

const Message = Phrase("RoundStart", "Round {Round} is starting.", { Round: 3 });
const unClientIndex = 2;
const strForClient = RenderPhrase(unClientIndex, Message);
const strForConsole = RenderEnglish(Message);
const strForServerChat = Translate(0, "Ready", "The server is ready.");
```

`Phrase(strKey, strFallback, Tokens = {})` creates a record with `Key`,
`Fallback` and `Tokens`. `Translate(unClientIndex, strKey, strFallback, Tokens)`
creates and renders that record in one call.

For a receiving client, lookup tries the resolved client language, the cached
server default and English in that order. Once it reaches English, it uses
an English override or the supplied fallback. The catalog recognizes Steam
language names and short codes, including supported regional variants. Use
client index `0` to begin with the server default.

For each non-English language, a valid entry in `<language>.server.json`
takes precedence over the shipped phrase. Missing, blank or invalid entries
fall through. A valid entry contains no control characters and uses the same
set of named placeholders as `strFallback`. For English, the translator
chooses between `en.server.json` and `strFallback`.

Replacement values are inserted once. Unfilled placeholders remain visible.
Pass player-authored text as a plain string.

`RenderPhrase(unClientIndex, Message)` returns a plain string unchanged or
invokes a message callback with `unClientIndex`. For console output, pass
`null` as `unClientIndex` to select `RenderEnglish()` directly. That mode uses
the supplied fallback and passes `null` to callbacks.

`ResetTranslations()` drops this catalog's cached file contents and server
default, then returns `undefined`. The stock plugins reset their catalogs at
map boundaries.
