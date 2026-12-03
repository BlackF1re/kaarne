# Kaarne Design Bridge — pilot

Penpot is the visual editor; GitHub stores structured page snapshots and proposed patches.
The working C/X11 shell is not touched. No third-party server, no MCP quota.

## Setup

1. Download this branch or clone it. From the repository root run:
   python3 docs/penpot/serve.py
   On Windows: double-click docs/penpot/start-windows.cmd (or py -3 docs/penpot/serve.py).
2. Open a new blank design at https://design.penpot.app. Plugins → manage/install plugin,
   enter http://localhost:8765/manifest.json. Start Kaarne Design Bridge.
   If Chrome asks for local network access, allow it for Penpot. The pilot is local-only;
   GitHub Pages deployment requires changing the UI URL in plugin.js to the actual hosted URL.
3. Extract model.json from kaarne-wireframe-v2.zip (previous exported artifact).
   Select 1–12 screen IDs (the UI preselects a small portrait flow).
   Import into an EMPTY page only. Real library components and instances are created for
   referenced controls, with original render trace coordinates. Click targets are editable
   transparent rectangles. Only transitions between selected boards are connected.
4. In a separate public repository BlackF1re/kaarne-design initialize main with a README;
   grant the ChatGPT GitHub connection access. Make a fine-grained token with Contents
   read/write restricted to that repository. Enter it ONLY in the local plugin UI; never
   send it in chat, commit it, or put it in a URL. Plugin holds token in memory, sends it only
   to https://api.github.com, and clears it when closed. Public repo snapshots are public.
5. Publish the current page. A JSON file is written to design/<file-id>/<page-id>/snapshot.json.
   Send the repository path to ChatGPT. Edit shapes in Penpot and publish again to share
   your changes. The plugin refuses to overwrite a snapshot with an unexpected SHA.

## Patch protocol

The assistant reads snapshot.json from GitHub, then commits a separate patch.json beside it:

    {
      "schema": "kaarne-penpot-patch/1",
      "fileId": "<from snapshot>",
      "pageId": "<from snapshot>",
      "baseSha": "<GitHub blob SHA of snapshot.json>",
      "ops": [
        {"op":"set","id":"<existing Penpot UUID>","props":{"parentX":24,"width":300}},
        {"op":"navigate","id":"<existing hit shape UUID>","destination":"<board UUID>"}
      ]
    }

Review the patch in Penpot. The plugin compares the complete current snapshot with the
published snapshot; if anything changed, it refuses to apply. It also rechecks both GitHub
blob SHAs before applying. Only one operation per shape is permitted in a patch.
Supported operations: set (geometry, text, solid paints, common styling), add (rectangle,
ellipse, text, board, path inside existing board, with width/height), move (existing shape
into another existing board, relative x/y), remove (requires separate explicit confirmation,
component removals refused), navigate (replace click interaction with destination board).
Example add: {"op":"add","key":"new-label","type":"text","parent":"<board UUID>",
"props":{"name":"Label","characters":"Example","width":200,"height":40,"parentX":24,"parentY":90}}
The plugin wraps edits in one Penpot undo block. Penpot API failures can still leave a
partial application; undo the block and inspect before retrying. Never use this on a
valuable design without a backup. Publish the resulting page after reviewing it.

## Pilot boundaries

This is a deliberately bounded first integration, NOT a complete import of 619 screens.
The page snapshot contains native UUIDs, hierarchy, indices, geometry, text, colors,
component identities and interaction destinations, not the complete internal Penpot file
format. Unsupported properties (e.g. rich-text ranges, arbitrary layout constraints,
image asset bytes, full token collections and variants) are not restored from patches.
Imported control masters are separate size/state components on the same page; variant
grouping and a dedicated library page are later qualification steps. Model font may fall
back to Roboto. Dynamic system operations, keyboard entry, and omitted destinations are
not simulated as working navigation. Keep the original Penpot file as source of truth.
Each published JSON is limited to 8 MB; the plugin uses the Git Blobs API for files over
1 MB. Split larger designs across pages. Only the public plugin assets are served locally. Native Penpot/browser compatibility must be verified
by the user before full transfer. Unit tests exercise protocol logic with a mock only.
