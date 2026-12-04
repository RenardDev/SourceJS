# View Angle Ray

This optional SourceJS example visualizes a player's aim as a cyan beam in
the game world. It displays no HUD text and does not modify user commands.

Load it from the server console or RCON:

```text
sjs plugins load disabled/view-angle-ray
```

The `PrePlayerRunCommand` callback reads the latest `UserCommand.ViewAngles`
for each living human player. A separate task traces from the player's eyes
using those angles up to ten times a second, ignoring the player who fired
the ray. The beam ends at the first solid hit, or at the 4,096-unit limit.
Only that player receives the beam. The trace starts at the player's eyes.
The visible beam begins slightly below and ahead of the eye so it can be seen
in first person.

The example requires a working pre-run-command hook, engine tracing, and
the `BeamPoints` effect. It uses the stock `materials/sprites/laserbeam.vmt`
material, so there are no plugin assets to install on the client.

If no beam appears, move the view as a living player and run
`sjs_view_angle_ray_status` from the server console or RCON. The counters
cover the current map since the plugin was loaded. `HumanCallbacks=0`
means the plugin has received no player commands from a human client.
`Samples=0` means no command passed the player and angle checks.
`BeamsAccepted` counts effects the server accepted for sending. Verify
rendering in the client. If the internal player-command listener package was
updated, restart the server before testing it again.

Stop the preview with `sjs plugins unload view-angle-ray`.
