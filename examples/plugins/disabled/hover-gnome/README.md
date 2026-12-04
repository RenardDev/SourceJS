# Hover Gnome

Load the example manually from the server console or RCON:

```text
sjs plugins load disabled/hover-gnome
```

Aim at nearby ground and type `!gnome` in chat, or `/gnome` to hide the
invocation. The stock `models/props_junk/gnome.mdl` must be available on
the server. The plugin checks for enough space above the ground before
spawning the prop.

Each player can place one gnome. The new one replaces their previous gnome.
The plugin disables gravity, angular damping, and angular drag. It then applies
one angular impulse around the prop's vertical axis. A shove, collision, or hit that applies physics force can
still change its motion or spin. The plugin removes its props on player
disconnect, map shutdown, or plugin unload.
