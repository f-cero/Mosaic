# Mosaic MCP server

Every Mosaic tool and function, exposed as an MCP tool over stdio.
One file, no dependencies: `tools/mcp/mosaic_mcp.py` (Python 3.8+, Linux / macOS / Windows).

## Why stdio and no SDK

MCP over stdio is JSON-RPC 2.0, one message per line. The official SDKs drag in a
dependency tree that has no place on a build machine or a fresh Windows box, so the
framing lives in ~120 lines here. The server is the same file on every platform.

## Tools

| group | tool | does |
|---|---|---|
| suite | `ms_cc` | assemble + check every ESP in a selection |
| suite | `ms_build` | emit one ESP-IDF project per chip |
| suite | `ms_detect` | enumerate attached boards, chip/bridge/confidence |
| suite | `ms_theme` | check / pack / info / from-cart a .theme16 |
| suite | `ms_urgency` | deadline class + starvation trace |
| suite | `ms_inputs` | which input signals a build ships |
| hardware | `flash_probe` | identify a board, writes nothing |
| hardware | `flash_write` | write an .mrom (**gated**, see below) |
| art | `swf_probe` | SWF census + protection verdict |
| art | `swf_convert` | SWF -> scene.ppv + textures.tex + logic.c |
| art | `swf_preview` | host rasteriser contact sheet |
| art | `svg_convert` | SVG -> .ppv |
| render | `ppv_render` | .ppv -> PPM through the host PPU |
| room | `ms_room` | author a room.txt headlessly: new / show / info / set / fill / check / render |

`python3 tools/mcp/mosaic_mcp.py --list` prints the same table;
`--selftest` reports which dependencies it can see.

## Register it

```json
{
  "mcpServers": {
    "mosaic": {
      "command": "python3",
      "args": ["/abs/path/to/Mosaic/tools/mcp/mosaic_mcp.py"],
      "env": { "MOSAIC_ROOT": "/abs/path/to/Mosaic",
               "MOSAIC_ESP_PPU": "/abs/path/to/ESP-PPU" }
    }
  }
}
```

Windows uses `"command": "py"` with `"-3"` first in `args`.

Root discovery: `MOSAIC_ROOT`, else walk up from the script, else the cwd.
ESP-PPU defaults to a sibling directory of the Mosaic root.

## Requirements per tool group

* suite / layout: `node` (>= 20). The JS is shipped as source; nothing to install.
* hardware: `mosaic-flash` on PATH, or in `build/`, or beside the repo root.
* art / render: Python 3 + Pillow for preview; `ppv_render` must be built from ESP-PPU.

## Safety

`flash_write` touches hardware and is refused unless the server process has
`MOSAIC_MCP_ALLOW_FLASH=1`. Probe first, and pass an explicit `port`.

## Known gap

`tools/suite/bin/msflash.mjs` imports `../src/solver.js` and `../src/plan.js`, which are
not in this tree (`plan2.js` ships `planFlash`/`romId`, no `solve`), and `blocks/` does
not exist. That CLI therefore cannot run, so its three tools are **not** registered here
rather than shipped broken. Layout solving is reachable through `ms_build`, which uses
the assembler directly.
