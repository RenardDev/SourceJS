# No Jump

This optional example uses the synchronous pre-run `CommandEdit` editor
to clear the SDK's `IN_JUMP` bit from each player's command. Other button
bits, movement fields, and view angles are unchanged. The client may
briefly predict a jump, but the server will not process the jump input.

With a matching SourceJS binary and JavaScript packages installed, run
this in the server console:

```text
sjs plugins load disabled/no-jump
```

Restore normal input with `sjs plugins unload no-jump`. The example is
disabled by default.
