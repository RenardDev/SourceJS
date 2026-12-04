# Bundled server administration

The package installs `server-administration` in
`addons/sourcejs/plugins/server-administration` and loads it by default.
The server console can run administration commands directly. In-game
moderation requires the corresponding SourceJS player permissions.

## Contents

- [Add an administrator](#add-an-administrator) and [choose languages](#languages)
- [Commands and permissions](#commands-and-permissions) and [information triggers](#information-triggers)
- [MapChooser](#mapchooser), [nominations](#map-nominations), and [Rock the Vote](#rock-the-vote)
- [Reserved slots](#reserved-slots) and [optional SQL administrators](#optional-sql-administrators)

## Add an administrator

Use the server console or an authenticated RCON session to grant individual
permissions. Copy the exact network ID reported by the game, including the
Steam2 universe prefix.

```text
sjs auth permission player add "STEAM_1:0:12345" sourcejs.kick
sjs auth permission player test "STEAM_1:0:12345" sourcejs.kick
```

`sjs auth` lists the available subcommands. An authenticated engine RCON
session runs them through `rcon sjs auth`. Obtain current grants with `list`
and revoke a direct permission with `remove`. Successful changes apply
immediately and are saved in `addons/sourcejs/configs/auth/players.json`.
A group or `simple.txt` grant can still supply the permission after removal.

For trusted operators who should have **all** SourceJS permissions, put one
bare network ID per line in `addons/sourcejs/configs/auth/simple.txt`. The
parser skips blank lines and treats `#` as the start of a comment.

```text
STEAM_1:0:12345 # server owner
```

SourceJS reads this file at startup, at map initialization, and when
administrators reload authorization. After editing it, run `sjs_reloadadmins`
in the server console or through RCON to apply the change immediately.
Removing an ID from `simple.txt` revokes the blanket grant after reload.
Individual permissions and group memberships use separate records.

Run `sjs_kick "Player Name" reason` from a console. In chat, use
`!kick "Player Name" reason` to leave the command visible in its public or
team channel, or use `/kick "Player Name" reason` to suppress the invocation
from chat. The dispatcher suppresses recognized `/` commands even on access
denial and leaves unrecognized chat text alone. Single-line chat replies go
privately to the invoking player when supported. Longer replies and console
command output use the invoking player's console.

If a game client drops a bare command such as `sjs_help`, run `cmd sjs_help`
in the client console or `/help` in chat. Help is available to every player.
Stock chat interception depends on the SDK console interface and the commands
registered by the game DLL. See [Say commands](api/commands-say.md).

Use `sjs plugins list` in the server console to verify that
`server-administration` is loaded. When targeting a player from the server
console or RCON, specify the player's name or `#userid`.

## Languages

The administration and protection plugins each include catalogs for the 31
languages in the Steamworks platform table. The catalogs cover menus, ban reasons, voting, map announcements,
moderation, validation errors, player preferences, effect countdowns, flood
warnings, and reserved-slot messages. Translations apply to the labels and
messages supplied by the plugin. See [Steamworks platform languages](https://partner.steamgames.com/doc/store/localization/languages).

For chat, menus, and the HUD, SourceJS looks up each phrase in the recipient's
reported language, the server language, and then English. The server language
comes from `DEFAULT_LANGUAGE` in `addons/sourcejs/data/languages.ini`. Server
and client console replies use the built-in English text, including chat
replies delivered through the console fallback.

Each language has a UTF-8 JSON file under
`addons/sourcejs/translations/server-administration/` or
`addons/sourcejs/translations/server-protection/`. To customize phrases,
create an override beside the packaged catalog, such as `ru.server.json`.
Use the same phrase key and keep its named placeholders, such as `{Map}` and
`{Seconds}`. An invalid override falls back through the remaining catalogs
and the built-in phrase. Reload the plugin or change the map to pick up edits.

## Commands and permissions

| Permission | Commands (add `sjs_` in the console) |
| --- | --- |
| `sourcejs.admin` | `admin`, `who`, `play` |
| `sourcejs.ban` | `ban`, `abortban`, `banip` (arbitrary IPv4 also requires `sourcejs.rcon`) |
| `sourcejs.unban` | `unban` |
| `sourcejs.kick` | `kick` |
| `sourcejs.slay` | `slap`, `slay`, `rename`, `burn`, `beacon`, `blind`, `freeze`, `noclip`, `gravity`, `timebomb`, `firebomb`, `freezebomb`, `drug` |
| `sourcejs.cheats` | Also required for `noclip` and for access to cheat ConVars through `cvar` and `resetcvar` |
| `sourcejs.chat` | `gag`, `ungag`, `mute`, `unmute`, `silence`, `unsilence`, `say`, `chat`, `csay`, `dsay`, `hsay`, `msay`, `tsay`, `psay` |
| `sourcejs.cvar` | `cvar`, `resetcvar` (protected ConVars also require `sourcejs.password`) |
| `sourcejs.config` | `execcfg`, `reloadadmins` |
| `sourcejs.rcon` | `rcon`, `addban` |
| `sourcejs.map` | `map`, `setnextmap`, `maphistory`, `nominate_addmap`, `mapchooser_refresh` |
| `sourcejs.vote` | `vote`, `cancelvote`, `votemap`, `votekick`, `voteban`, `voteslay`, `voteburn`, `votealltalk`, `voteff`, `votegravity`, `mapvote` |
| No permission required | `help`, `searchcmd`, `votefor`, `revote`, `currentmap`, `nextmap`, `timeleft`, `thetime`, `ff`, `motd`, `listmaps`, `nominate`, `rtv`, `settings`, `cookies` |
| Server console only, when SQL administration is enabled | `create_adm_tables`, `update_adm_tables`, `sql_reload`, `sql_addadmin`, `sql_deladmin`, `sql_addgroup`, `sql_delgroup`, `sql_setadmingroups` |

Player votes that would perform a privileged action require its permission in
addition to `sourcejs.vote`. `votemap` and `mapvote` require `sourcejs.map`.
`votekick` requires `sourcejs.kick` and `voteban` requires `sourcejs.ban`.
`voteslay` and `voteburn` require `sourcejs.slay`. `votealltalk`, `voteff`,
and `votegravity` require `sourcejs.cvar`.

Grant `sourcejs.rcon`, `sourcejs.config`, and protected ConVar permissions to
trusted operators. These permissions can change server settings.
`sjs_rcon <command> [arguments]` submits one engine console command. The engine
output goes to the server console. An in-game caller receives submission status.
`sjs_execcfg <filename.cfg>` accepts letters, digits, underscores, and hyphens
in the basename before `.cfg`. The file must exist in the game's `cfg` search
path. A successful reply confirms that the engine accepted the submission.

- Target a connected player by unique name, unique partial name, `#userid`,
  exact `#name`, or exact `#Steam2 ID`. Group-capable commands also accept
  `@all`, `@bots`, `@humans`, `@alive`, `@dead`, `@me`, and `@!me`. Targeting
  another player with `sourcejs.immunity` requires `sourcejs.targetimmune`
  from an in-game caller. The server console can target an immune player.
- Use `0` minutes for a permanent ban. Permanent bans and unbans request a
  ban-list write. `sjs_addban <minutes|0> <Steam2 ID|Steam3 ID> [reason]` and
  `sjs_unban <Steam2 ID|Steam3 ID|IPv4>` accept individual Steam IDs. In LAN
  mode, use `sjs_banip` for IPv4 bans. `addban` checks offline immunity in
  native authorization and the enabled SQL backend unless the caller has
  `sourcejs.targetimmune`. It validates the optional reason and submits only
  the account ID and duration to the engine. Replies describe the submitted
  request and report failed write requests or unconfirmed kicks separately.
- `sjs_banip` resolves a player target using the current connection's IPv4
  address. Passing an address directly requires `sourcejs.rcon` in addition
  to `sourcejs.ban`. The command rejects `0` and `0.0.0.0`.
  `sjs_show_activity` controls the notice for a connected player's ban
  submitted through `sjs_ban`, its menu, or a successful ban vote. The notice
  displays the target name and duration.
- `sjs_help [page|search]` lists up to ten commands per page and filters by
  command name or usage when given a nonnumeric argument. `sjs_searchcmd
  [command fragment]` searches bundled command names case-insensitively and
  returns all matching entries. Both use the dispatch access checks and write
  the results to the caller's console. From chat they also direct the caller
  to the console. The server console can use `sjs_cookies` to list the cookie
  catalog. Commands such as `revote` and `settings` require an in-game player.
- `sjs_cvar <cvar> [value]` reads or sets a ConVar. `sjs_resetcvar <cvar>`
  restores its engine default. Values of ConVars flagged `PROTECTED` or with
  `password` in their name are hidden from the output.
  Enter secrets only through a private administrative console. The server
  console can run `sjs_cvar protect <cvar>` to make a ConVar console-only
  for the current plugin load. `sjs_show_activity` is console-only by default.
  Setting or resetting `servercfgfile` or `lservercfgfile` as a player also
  requires `sourcejs.config`. A new value must be a `.cfg` basename or an empty
  string.
- With `sourcejs.admin`, use `sjs_who` to list connected players and the
  permissions they hold for bundled commands. `sjs_who <target>` and
  **Admin → Identify player** look up one player. The report includes direct
  and inherited permissions from current authorization data, including the
  SQL cache when enabled and available. Some commands require multiple grants.
  A targeted lookup checks immunity when invoked, including through an already
  open menu. Chat and menu results go to the caller.
### Moderation and menus

- `sjs_kick <target> [reason]` requires `sourcejs.kick`. In chat, `/kick` or
  `!kick` without arguments opens the player picker. A console invocation
  without arguments displays usage. The picker uses the default reason and
  checks permission, identity, and immunity again at selection time.
  Direct commands accept group selectors, process the caller last if selected,
  and reject a group containing an immune player unless the caller can target
  that player. The reported count covers requests accepted by the engine.
  `sjs_show_activity` controls who sees the action and its author. The activity
  shows the targets, and the server log records caller and target UserIDs. The
  reason stays out of both.
- The admin menu has player pickers for kick, ban, slay, gag, mute, and Fun
  Commands. A menu ban requires a connected human target, duration, and reason.
  Choose a preset or enter a custom reason in chat. The plugin consumes the
  custom reason before it reaches other players. `/abortban`, `sjs_abortban`,
  disconnect, map change, and plugin unload clear the pending reason.
  Presets come from a JSON array of single-line strings in
  `addons/sourcejs/configs/server-administration/BanReasons.json` when present.
- Gags block incoming `say`, `say_team`, and supported `say_squad` commands.
  Mutes suppress voice. Both clear on disconnect or plugin unload. Beacon,
  sound, burn, HUD, and menu features depend on game support. The blind picker
  requires `Fade`. The gravity and blind pickers validate the target before
  opening presets and again before applying a choice. If the target disconnects,
  dies, or becomes immune, the picker refreshes. Use **Back to actions** when
  the picker has no eligible players.

### Announcements and activity

- `sjs_dsay <message>` sends a green HUD message for three seconds when
  `HudMsg` is available. `sjs_hsay <message>` delivers its message through
  `HintText`. `sjs_tsay [color] <message>` sends a top-left notification in
  white by default. For example, `sjs_tsay lightblue "Round starts soon"`.
- `sjs_psay <target> <message>` includes the sender and recipient names. It
  reaches the two participants, with one delivery when the sender is the target.
  `sjs_msay <message>` opens a dismissible ten-second panel for connected human
  players. Its header shows the actual sender. Write a literal `\n` in a console
  argument to start a new line. Panel delivery to each recipient is independent.
- With `sourcejs.chat`, use `@ message`, `@@ "player name" message`, or
  `@@@ message` in all-chat for a public, private, or centered announcement.
  In team chat and supported squad chat, `@ message` reaches the sender and
  players with `sourcejs.chat`. Set `sjs_chat_mode` to `0` to restrict the
  team and squad shortcut to players with `sourcejs.chat`. The default is `1`.
  Denied private messages and staff requests are consumed. Gags block these
  shortcuts.
- `sjs_show_activity` controls attribution for `say`, `csay`, `dsay`, `hsay`,
  `tsay`, and their public chat shortcuts. Combine flags `1` and `2` to show the
  author's name to ordinary players. Combine `4` and `8` for recipients with
  `sourcejs.admin` or `sourcejs.chat`. Flag `16` reveals names to recipients
  with `sourcejs.activity.seenames`. The default `13` shows names to admins and
  displays `Admin` to other players. Explicit announcements remain visible with
  either label.
- For automatic `ban`, `kick`, `play`, `cvar`, and `resetcvar` activity, the
  configured mask must include the recipient's audience flag (`1` or `4`),
  or the recipient must qualify for flag `16`. ConVar notices describe accepted changes and omit the value.
  Protected and console-only ConVars are excluded. The caller still receives
  the regular reply. Console announcements use the recipient's translation of
  `Console`. Private messages and administrator chat show their own attribution.

### Player effects

- `sjs_freeze <target> [seconds]` toggles the freeze with no duration.
  `sjs_freeze_duration` defaults to 10 seconds and also applies to `freezebomb`.
  A positive duration sets or renews the freeze. `0` clears it. The plugin
  confirms that movement was disabled before applying tint or announcing the
  freeze. A failed thaw keeps the record for retry. The affected player gets
  private countdown and thaw messages. Tint, glow, and positional sound depend
  on game support. On expiry, round end, map end, or unload, the plugin tries
  to restore the previous movement mode and color where it still owns them.
- `sjs_freeze`, `sjs_noclip`, and `sjs_gravity` require writable SDK datamap
  fields. `sjs_noclip <target>` requires `sourcejs.slay` and `sourcejs.cheats`.
  It switches live targets between noclip and walk and preserves active
  plugin freezes. `sjs_gravity <target> [multiplier]` accepts finite decimal
  multipliers in the engine's float range, clamps negatives to `0`, and
  restores `1` when omitted. It verifies writes by reading back the value on
  the same player connection. Both commands report confirmed changes, and
  each group target is handled independently.
- `sjs_blind <target> [opacity]` sends a persistent black fade to eligible
  live human targets. The command clamps opacity to `0`–`255`. Omit opacity
  or pass `0` to clear the fade. Group results count accepted sends. The fade
  persists until cleared by a later effect or by the game.
- `sjs_show_activity` controls notices for successful blind, burn, freeze,
  gravity, noclip, and drug changes. The caller still receives a direct reply.
  `voteburn` reports its outcome through the vote result.
- `sjs_beacon <target> [0|1]` shows two expanding rings above the live target's
  feet and plays a positional sound at eye level each second. Omit the mode to
  toggle, pass `0` to cancel, or pass `1` to enable. An active beacon keeps its
  current timer. `sjs_show_activity` controls start and cancellation notices.
  The inner ring tracks team changes, with a GameData fallback color for
  unknown teams. `sjs_beacon_radius` defaults to 375 game units. The beacon
  stops on death or disconnect.
- `sjs_timebomb`, `sjs_firebomb`, and `sjs_freezebomb` accept `<target> [0|1]`.
  Omit the mode to toggle, pass `0` to cancel, or pass `1` to enable while
  keeping an active fuse. Each effect uses `sjs_<command>_ticks` for the fuse
  (default 10 seconds) and `sjs_<command>_radius` for the blast radius (default
  600 game units). `sjs_<command>_mode` selects the affected players. `0`
  affects the target alone, `1` adds nearby teammates, and `2` adds all nearby
  players. The effects show a countdown with tint, rings, and sound where
  supported. Assets come from `funcommands.games.txt`, with stock fallbacks
  where available. Starts and cancellations follow `sjs_show_activity`.
- The firebomb shows stacked orange rings and uses `sjs_burn_duration`
  (default 20 seconds). The burn duration decreases with distance for
  secondary targets. The blast is centered at the top ring when its sprites
  are available, or at the target's eye position otherwise. The freezebomb
  draws beams where supported and freezes for `sjs_freeze_duration`. It thaws
  players already frozen by this plugin and preserves freezes owned by the
  game or other plugins.
- A blast checks each nearby player's position and connection independently.
  A failed timebomb slay leaves the rest of the blast active. With overlapping
  bombs and freezes, the newest effect supplies the visible tint. Removing it
  reveals any remaining effect. SourceJS restores the original color when all
  effects end if it still owns the color. Disconnect cleanup stops timers and
  discards the old player slot.

## Information triggers

Type `currentmap`, `nextmap`, `timeleft`, `thetime`, `ff`, or `motd` in chat.
A bare trigger matches the whole message case-insensitively and leaves it
visible. The reply goes to the caller by default. `sjs_trigger_show 1` shares
bare-trigger text replies with connected human players. `/` replies and MOTD
panels remain private to the caller. The `sjs_` forms are available in the
console.

`timeleft` reports estimated time remaining from map activation and any
supported round, win, and frag limits. Completed rounds without a winner
count toward the displayed round allowance, while MapChooser advances on its
own completed-round counter. The display counter resets on map start and
supported match restarts.

`sjs_timeleft_interval` controls periodic time-left announcements in game-time
seconds. The default `0` disables them, as do values below one second. The
maximum is 1800 seconds. A new setting or map starts a fresh interval.
Announcements go to player chat and the server console.

`nextmap` distinguishes an unresolved automatic vote from a confirmed next
map. `ff` reads `mp_friendlyfire` when available. On games with
difficulty-based survivor friendly fire, it can report the damage percentage.

`thetime` uses the server's local time zone. `sjs_time_adjustment` adds a
signed offset in seconds and defaults to `0`. `sjs_datetime_format` defaults
to `%m/%d/%Y - %H:%M:%S`. Supported tokens are `%Y`, `%m`, `%d`, `%H`, `%I`,
`%M`, `%S`, `%p`, `%F` (ISO date), `%T` (24-hour time), and `%%` (literal
percent). Use a single-line format. An empty value restores the default.
An unsupported token produces an error.

## MapChooser

Set `sjs_mapchooser 1` to enable automatic end-of-map votes. After enabling
it mid-map, run `sjs_mapchooser_refresh` to start the periodic checks.

| Limit | When it is checked | Lead setting |
| --- | --- | --- |
| `mp_timelimit` | Every five seconds | `sjs_mapvote_start`, default 3 minutes |
| `mp_maxrounds`, `mp_winlimit` | Completed-round events | `sjs_mapvote_startround`, default 2 rounds or wins |
| `mp_fraglimit` | Attacker's live score on `player_death` | `sjs_mapvote_startfrags`, default 5 frags |

An automatic vote needs a positive limit, eligible voters, and a free vote
slot. A pending map change delays it. Round tracking starts at map activation.
TF2 uses win-panel scores where available. Event-driven checks require the
corresponding game event.

`sjs_mapvote` requires `sourcejs.vote` and `sourcejs.map` from player callers.
An unrelated ballot can delay one pending request, with a retry every five
seconds even when automatic voting is off. The queue checks the caller's
connection identity and permissions before starting. Map shutdown, plugin
unload, manual next-map selection, and a scheduled map change can cancel or
invalidate a queued request. A running rotation vote fills the rotation
vote slot.

- `sjs_mapvote_include` caps the map choices at five by default. Nominations
  go first. The remaining choices are drawn at random from the cycle, exclude
  the current map, and avoid the last `sjs_mapvote_exclude` maps (default five).
  Short cycles can use recent maps to fill the minimum of two choices.
- Set `sjs_mapvote_persistentmaps 1` to keep exclusions across reloads and
  restarts. At map end the plugin writes up to 20 distinct names to
  `addons/sourcejs/data/plugins/server-administration/RecentMaps.txt` and
  restores them when needed. MapChooser, nominations, and random rotation
  share the list and apply their own limits. `sjs_maphistory` timestamps
  and reasons use separate in-memory records.
- `sjs_mapvote_voteduration` defaults to 20 seconds per ballot.
  `sjs_mapvote_runoff 1` starts a second ballot with the two highest choices
  that received votes if the leader falls short of
  `sjs_mapvote_runoffpercent` (default 50%). Ties are ranked in ballot order.
  When the ballot decides the winner, the first tied leader wins.
- With `sjs_mapvote_novote 1` (default), an expired ballot with no votes
  chooses a valid candidate for the next map. An explicit cancellation leaves
  the next-map choice alone.
- Automatic checks resume if a ballot ends without a map selection. A new
  qualifying round or score, a changed limit, or a changed threshold can
  trigger the next ballot.
- `sjs_mapvote_extend` defaults to zero extensions per map. An extension
  adjusts positive supported limits using `sjs_extendmap_timestep` for time
  (default 15 minutes), `sjs_extendmap_roundstep` for rounds and wins (default
  5), and `sjs_extendmap_fragstep` for frags (default 10). It leaves `nextlevel`
  in place and resumes automatic checks. On SDKs with `mp_timelimit` in
  seconds, set `sjs_mapvote_timelimit_seconds 1` for scheduling and extensions.
- `sjs_mapvote_dontchange 1` (default) offers **Don't Change** in early votes.
  A winning **Don't Change** keeps the current map in place. The special
  **Don't Change** or **Extend Map** choice uses one of eight menu slots and
  can reach a runoff. The no-vote fallback only considers eligible maps.

## Map nominations

Set `sjs_nominations 1` to enable nominations. Type `nominate` or `/nominate`
to open the map list, or `/nominate <name>` to search the rotation.
An exact match takes precedence. A unique partial match selects the map,
and several matches open a filtered menu. `sjs_nominate_maxfound` limits
the search menu when positive. Its default `0` shows all matches.

The current map and already nominated maps appear as unavailable. By default
the previous five maps are also unavailable. Configure recent-map exclusions
with `sjs_nominate_excludeold` and `sjs_nominate_history`.

The ballot accepts up to `sjs_mapvote_include` nominations, with a slot
reserved when a special choice would occupy the eighth slot. A player can
replace their own nomination in place even when the list is full.
`sjs_nominate_addmap <map>` lets an administrator with `sourcejs.map` force
an eligible map from the cycle into the ballot, evicting the oldest
nominations when needed.

The ballot uses nominations first and fills remaining slots from the cycle.
Nominations clear when the vote opens or the level ends. An individual
nomination is also removed when its owner disconnects or its map leaves
the cycle.

## Rock the Vote

Set `sjs_rockthevote 1` to enable player-initiated map votes. Players can use
`rtv`, `rockthevote`, `/rtv`, or `!rtv` in chat, or `sjs_rtv` in the client
console. Each connected human can request the vote once per attempt. SourceJS
recalculates the threshold when a player leaves.

- `sjs_rtv_needed` sets the fraction of connected humans required
  (default `0.60`, rounded up). `sjs_rtv_minplayers` sets the minimum
  human population and defaults to `0`.
- `sjs_rtv_initialdelay` defaults to 30 seconds from map activation.
  `sjs_rtv_interval` defaults to 240 seconds between attempts that reach the
  threshold. Active or queued votes and scheduled map changes delay RTV.
- `sjs_rtv_changetime` controls when the winning map takes effect. `0` schedules
  the usual three-second change. `1` sets the next map and changes to it on
  a supported round-end event. `2` sets the next map for the game to load at
  map end. With `1`, games without the event still get the next-map setting.
- After a rotation vote or `sjs_setnextmap` selects the next map,
  `sjs_rtv_postvoteaction 0` (default) lets players request an early change
  to that map. `1` closes RTV for the result. Writing a different `nextlevel`
  directly invalidates the recorded choice.

If the plugin loads mid-map, it reads the cycle on the first simulating frame,
preserves a valid `nextlevel`, and starts the RTV initial delay there. Until
the next map activates, `timeleft` reports the configured round limit where
available and treats the time remaining as unknown. Elapsed-time automatic
votes stay disabled. Round and win
tracking uses events observed since loading, including scores supplied by
supported game events.

## Reserved slots

`sjs_reserved_slots` sets the number of reserved slots. Its default `0`
disables reservation. The public limit is the game's human client capacity
minus the reserved count, floored at zero. Only connected humans count toward
the limit. `sourcejs.reservation` grants access to the reserved slots.

| `sjs_reserve_type` | Policy above the public limit |
| --- | --- |
| `0` (default) | Ordinary players are denied. Reservation holders can use free slots. |
| `1` | A joining reservation holder can displace an eligible public client. |
| `2` | Mode `1` applies until the connected reservation count, including the joining player, reaches `sjs_reserve_maxadmins` (default `1`). At that point any player can use remaining slots. |

Eligible spectators have displacement priority. `sjs_reserve_kicktype`
selects the highest outgoing average latency (`0`, default), longest
connection (`1`), or a random candidate (`2`). The candidate pool excludes
bots and holders of `sourcejs.reservation` or `sourcejs.reskick_immunity`.
`sourcejs.reskick_immunity` protects against displacement.

Set `sjs_hide_slots 1` to hide unused reserved slots through
`sv_visiblemaxplayers` where the game exposes it. The displayed limit
is at least the number of connected humans, subject to the engine's human
client capacity. Disabling hiding or unloading restores the prior override
when the plugin still owns the current value.

SourceJS checks admission shortly after a client becomes active. A reservation
holder still needs a free connection slot when the engine is at capacity.

## Optional SQL administrators

Set `sjs_sql_admin_enabled 1` and run `sjs_sql_reload` from the server console.
The plugin loads `addons/sourcejs/configs/auth/permissions.sqlite3`
asynchronously and refreshes its authorization cache on map activation.
`sjs_reloadadmins` and its menu action reload the file configuration and
request a separate SQL refresh when enabled. The two results are reported
separately. The bundled administration commands accept SQL grants alongside
native permissions.

Run `sjs_create_adm_tables` from the server console to ensure the SourceJS
tables exist. `sjs_update_adm_tables` creates a SQLite index for group
membership lookups. Both can run again and preserve existing permissions
and group assignments. They maintain only the SourceJS SQLite schema.
Wait for the console reply before submitting another SQL command. An empty,
hibernating server may defer the reply until it resumes ticking.

```text
sjs_sql_addgroup Moderators sourcejs.kick
sjs_sql_addadmin STEAM_1:0:12345 Moderators
sjs_sql_setadmingroups STEAM_1:0:12345 Moderators
sjs_sql_deladmin STEAM_1:0:12345
sjs_sql_delgroup Moderators
```

Groups use SourceJS permission names. `sjs_sql_addadmin` with group names
sets the player's SQL group list. `sjs_sql_setadmingroups` replaces the list
and clears it when given only the player ID. Deleting a group removes its
memberships and grants. `sjs_sql_admin_enabled 0` disables SQL permissions and
leaves the database in place.

To try a bundled demonstration, run `sjs plugins load disabled/<name>` from
the server console. For details on the manual and automatic load paths, see
[Plugin commands](runtime-commands.md#plugins).
