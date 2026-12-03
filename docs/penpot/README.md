# Kaarne Design Bridge

Two separate plugins served locally. They share Kaarne metadata via the Penpot shared plugin data namespace (with a fallback to existing private plugin data). Both use the supported Penpot manifest format version 2.

- Sync: http://localhost:8765/manifest.json — send the current page snapshot and receive a GitHub patch. Repository, branch and fine-grained PAT are entered in the UI. PAT stays in memory.
- One-time source import: http://localhost:8765/import-manifest.json — source model, component library and screen batches.

## Sync

Send writes the current page to snapshot.json. Receive applies the operations in patch.json. Normal mode checks the remote base SHA and local state. Force send replaces snapshot.json with the local page, using the observed current GitHub blob SHA; commit history is preserved. Force receive skips base conflicts and applies the patch's properties to current shapes, preserving unrelated local edits. Force is not a full Penpot file restore: unknown shape IDs, invalid operations, wrong page, cycles and component removals are still rejected. Explicit deletion permission is required in either mode. Force and deletion permissions reset after each action. Applied patch SHAs are recorded on the page to prevent duplicate additions on repeated pulls. Concurrent remote changes still abort; retry deliberately. After pulling, send to update the snapshot.

## Full transfer

1. Start the local host using `python docs/penpot/serve.py` or `docs/penpot/start-windows.cmd` (Windows).
2. Install/reinstall the manifest at http://localhost:8765/import-manifest.json. Use a **new blank design file**, not the bridge test.
3. Load `model.json` from the source-transfer package. Use the exact font DejaVu Sans (regular and bold); upload it to the team's Fonts section if missing. The preflight refuses to substitute a font or a missing raster.
4. Press Check model and fonts. Run **Import next batch** first: it creates a compact visual check of source buttons, checkboxes, switch, field and row. Inspect at 100% against reference PNGs. Revision 4 explicitly stacks each new primitive above the preceding one; previous imports must be discarded in a new file. The complete library is imported before the screens, with catalog assets grouped by control family. Source-specific size/state masters are kept separate from the named catalog variants and reused across pages by source ID and model SHA-256. The 44 original symbolic SVG assets are imported as separate native component masters; their viewports are checked.
5. If the first batch is good, use Import all remaining batches. The worker creates new pages in small batches; the stop checkbox takes effect after each batch. If Penpot closes the plugin during page activation, reopen it, reload the same model, and continue. Do not change the model bytes mid-import. Existing pages are not overwritten; a failed batch may leave a partial page. Inspect/undo before manually removing an incomplete page. Use a backup for any valuable file.
6. Inspect representative boards against the source X11 PNG reference archive before using Publish all imported pages. Publish to your private `BlackF1re/kaarne-design` repository using the same token as the pilot. Never share the token in chat. The pause checkbox works for publication as well.

## Known limits

Native Penpot renders are not guaranteed pixel-identical to Xft. Source reference PNGs are the authoritative pixel comparison. The model preserves native shape geometry, control boundaries, text, theme colors, original action/argument/target coordinates and source IDs. The two sleep screens are raster-only in the existing CI export. The raw target traces do not identify every destination, so unknown navigation is preserved as metadata, not fabricated. Native Penpot component variant sets and token bindings are not created in this build; the catalog variants are individual native components in semantic asset folders. The native browser import has not yet been integration-tested at full scale. The snapshot/patch protocol remains limited to 8 MB per page. The local server only hosts the plugin files.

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

The sync plugin compares the current snapshot with the published snapshot unless force is enabled. It rechecks both GitHub blob SHAs before applying. Only one operation per shape is permitted in a patch.
Supported operations: set (geometry, text, solid paints, common styling), add (rectangle,
ellipse, text, board, path inside existing board, with width/height), move (existing shape
into another existing board, relative x/y), remove (requires separate explicit confirmation,
component removals refused), navigate (replace click interaction with destination board).
Example add: {"op":"add","key":"new-label","type":"text","parent":"<board UUID>",
"props":{"name":"Label","characters":"Example","width":200,"height":40,"parentX":24,"parentY":90}}
The plugin wraps edits in one Penpot undo block. Penpot API failures can still leave a
partial application; undo the block and inspect before retrying. Never use this on a
valuable design without a backup. Publish the resulting page after reviewing it.

