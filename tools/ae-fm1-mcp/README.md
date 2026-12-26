# Æ FM1's assistant

An MCP server that works Æ FM1 over USB and tests it. `tools/make_mcpb.sh` packs it as `site/AE-FM1.mcpb`, a Claude
desktop extension. It needs Æ FM1 0.7 or later.

    npm ci && node server.mjs                                # the FM-1 on USB
    node server.mjs --sim ../../app/build/emu/app.wasm       # the firmware itself, no FM-1
    node test_mcp.mjs                                        # every tool, against the firmware

`check_everything` runs all the checks: pages, knobs, controls, octave lights, stuck notes, built-in sounds, and the load
with six notes held. They play out loud, put everything back and save nothing. They read what the firmware reports, so
someone still has to listen, and look at the lights and the screen.

After FM 101's assistant (MPL-2.0, same author).
