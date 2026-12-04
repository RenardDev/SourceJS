# Combat Score

Combat Score displays the total damage a player has dealt during their
connection. It adds the game's reported `dmg_health` from `player_hurt` and
`amount` from `infected_hurt` when that event is available. The total includes
lethal hits that report damage. Death announcements, armor damage, self-damage,
world damage, and hits without a positive reported amount add zero.

Damage is recorded as each hit arrives, including when a display update is
cancelled by a map change. The total appears as 3D digits above the attacker
when the player model has a `spine` attachment. Digits are spaced evenly on
both sides of the center (for example, `1234` uses offsets `-8.25`, `-2.75`,
`2.75`, and `8.25` Source units). The digits are parented to the player's
`spine` attachment with the row center 35 units above it in world space.
The plugin compensates for the attachment's rotation on each simulation tick.
Each digit uses a fixed pitch of 0 degrees, yaw offset of 270 degrees relative
to the row, and roll of 0 degrees.

The digits follow the player for three seconds after the last display update.
The plugin then sends one client-simulated debris effect per digit from its
current position. The client handles gravity, ground contact, and expiration.
The server removes the display props after sending the debris effects.

## Install on Left 4 Dead 2

If upgrading from the temporary tuning build, restart the dedicated server
once to clear any console variables registered by that build.

1. With the server stopped, extract the archive into its `left4dead2` game
   directory. It includes a SourceJS build with `filesystem.MountVPK()` and the
   example under `addons/sourcejs/plugins/disabled/combat-score`. Leave the VPK
   in the plugin's `data` directory. The plugin mounts it on load.
2. In the server console or RCON, run `sjs minifastdl enable --enable-bz2`
   and check `sjs minifastdl status`. Clients must be able to reach the reported
   address and port. Add `--public` if clients need the server's public IPv4
   address advertised in `sv_downloadurl`. With FastDL disabled, players must
   install the VPK in their local `left4dead2/addons` directory and restart
   their client.
3. Start a map and run `sjs plugins load disabled/combat-score` from the server
   console or RCON. Clients already connected may need to reconnect to download
   the assets. Use `sjs plugins unload combat-score` to remove the display and
   reset its totals. The example does not autoload.

After upgrading from a version that advertised VPK contents even without
FastDL, reload the plugin and change the map. Reloading alone does not remove
entries already sent to the current map's download table.

The VPK was compiled with the Left 4 Dead 2 tools. Other Source branches may
require rebuilding the assets and exposing the same game events and temporary
entity fields. The asset generator uses original geometry and color data.

## Rebuild the VPK

From the repository root on Windows, with the Left 4 Dead 2 client tools
installed:

```powershell
python -B tools/build_combat_score_assets.py --game-bin 'C:/Games/Left 4 Dead 2/bin' --output 'package/sourcejs_combat_score.vpk'
```

The output directory must already exist and the output VPK must not already
exist. The generator stages the assets in a temporary directory, compiles the
models with `studiomdl.exe`, and packages them with `vpk.exe`.
