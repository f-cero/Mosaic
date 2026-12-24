#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Mosaic MCP server — every Mosaic tool as an MCP tool, over stdio.

Design notes (why this file has no dependencies):

* MCP over stdio is JSON-RPC 2.0 with one message per line. The official SDKs
  pull in a dependency tree that has no business on a build machine or on
  Windows without a package manager, so the framing is implemented here in
  ~120 lines. Same file runs on Linux, macOS and Windows.
* Tools are thin, typed wrappers over the CLIs that already exist (`ms`,
  `msflash`, `mosaic-flash`, the ESP-PPU python tools). Nothing is
  reimplemented: a tool that drifts from its CLI is a bug factory.
* Every tool returns the child's stdout+stderr verbatim plus its exit status.
  Trimming would hide the diagnostics these tools exist to print.
* Hardware writes (`flash_write`) are destructive and are not exposed by
  default: they require MOSAIC_MCP_ALLOW_FLASH=1 in the server environment.
"""

import json
import os
import shutil
import subprocess
import sys

SERVER_NAME = "mosaic"
SERVER_VERSION = "1.2.0"
DEFAULT_PROTO = "2024-11-05"
MAX_TEXT = 120000  # chars; protects a chat context from a runaway build log


# --------------------------------------------------------------------------
# root discovery

def find_root():
    """Locate the Mosaic tree: env var, then walk up from this file."""
    env = os.environ.get("MOSAIC_ROOT")
    if env and os.path.isdir(env):
        return os.path.abspath(env)
    here = os.path.dirname(os.path.abspath(__file__))
    for _ in range(6):
        if os.path.isdir(os.path.join(here, "tools", "suite")):
            return here
        parent = os.path.dirname(here)
        if parent == here:
            break
        here = parent
    return os.getcwd()


ROOT = find_root()
ESP_PPU = os.environ.get("MOSAIC_ESP_PPU") or os.path.join(
    os.path.dirname(ROOT), "ESP-PPU")
ALLOW_FLASH = os.environ.get("MOSAIC_MCP_ALLOW_FLASH") == "1"


def run(argv, cwd=None, timeout=900, env_extra=None):
    """Run a child CLI and fold its output into one MCP text block."""
    env = dict(os.environ)
    env.setdefault("PYTHONIOENCODING", "utf-8")
    if env_extra:
        env.update(env_extra)
    try:
        p = subprocess.run(argv, cwd=cwd or ROOT, capture_output=True,
                           text=True, encoding="utf-8", errors="replace",
                           timeout=timeout, env=env)
    except FileNotFoundError:
        return ("missing executable: %s\n"
                "Install it or set MOSAIC_ROOT / MOSAIC_ESP_PPU." % argv[0]), 127
    except subprocess.TimeoutExpired:
        return "timed out after %ss: %s" % (timeout, " ".join(argv)), 124
    out = (p.stdout or "") + (p.stderr or "")
    if len(out) > MAX_TEXT:
        out = out[:MAX_TEXT] + "\n... [truncated at %d chars]" % MAX_TEXT
    return (out or "(no output)") + "\n[exit %d]" % p.returncode, p.returncode


def node_cli(script, args):
    node = shutil.which("node") or "node"
    return run([node, script] + [str(a) for a in args if a is not None])


def py_tool(rel, args, cwd=None):
    return run([sys.executable, os.path.join(ESP_PPU, rel)] +
               [str(a) for a in args if a is not None], cwd=cwd or ESP_PPU)


# --------------------------------------------------------------------------
# tool implementations

def t_ms_cc(a):
    return node_cli(os.path.join(ROOT, "tools/suite/bin/ms.mjs"),
                    ["cc", a["selection"]])


def t_ms_build(a):
    return node_cli(os.path.join(ROOT, "tools/suite/bin/ms.mjs"),
                    ["build", a["selection"], a.get("out", "build")])


def t_ms_detect(a):
    return node_cli(os.path.join(ROOT, "tools/suite/bin/ms.mjs"),
                    ["detect", a["ports"], a.get("replies")])


def t_ms_theme(a):
    sub = a["action"]
    args = ["theme", sub, a.get("src")]
    if sub == "pack":
        args.append(a["out"])
    return node_cli(os.path.join(ROOT, "tools/suite/bin/ms.mjs"), args)


def t_ms_urgency(a):
    return node_cli(os.path.join(ROOT, "tools/suite/bin/ms.mjs"),
                    ["urgency"] + list(a.get("decls") or []))


def t_ms_inputs(a):
    mask = a.get("mask")
    return node_cli(os.path.join(ROOT, "tools/suite/bin/ms.mjs"),
                    ["inputs"] + ([json.dumps(mask)] if mask is not None else []))


def flash_bin():
    exe = "mosaic-flash.exe" if os.name == "nt" else "mosaic-flash"
    cand = [os.path.join(ROOT, "build", exe), os.path.join(ROOT, exe)]
    for c in cand:
        if os.path.isfile(c):
            return c
    return shutil.which("mosaic-flash") or cand[0]


def t_flash_probe(a):
    return run([flash_bin(), "probe", "--probe"] +
               (["--port", a["port"]] if a.get("port") else []))


def t_flash_write(a):
    if not ALLOW_FLASH:
        return ("refused: hardware writes are disabled.\n"
                "Start the server with MOSAIC_MCP_ALLOW_FLASH=1 after you are "
                "sure the MROM and the target board are the intended ones.", 2)
    argv = [flash_bin(), "write", a["mrom"], "--yes"]
    for k in ("port", "chip"):
        if a.get(k):
            argv += ["--" + k, a[k]]
    if a.get("baud"):
        argv += ["--baud", str(a["baud"])]
    return run(argv, timeout=1800)


def t_swf_probe(a):
    return py_tool("tools/swf/probe.py", [a["swf"]])


def t_swf_convert(a):
    out = a["out"]
    args = [a["swf"], "-o", out]
    if a.get("max_frames"):
        args += ["--max-frames", str(a["max_frames"])]
    if a.get("canvas"):
        args += ["--canvas", a["canvas"]]
    if a.get("no_logic"):
        args += ["--no-logic"]
    return py_tool("tools/swf/swf2rom.py", args)


def t_swf_preview(a):
    args = [a["swf"], "-o", a.get("out", "preview.png")]
    if a.get("count"):
        args += ["-n", str(a["count"])]
    if a.get("height"):
        args += ["--height", str(a["height"])]
    return py_tool("tools/swf/preview.py", args)


def t_svg_convert(a):
    args = [a["svg"], a["out"]]
    if a.get("canvas"):
        args += ["--canvas", a["canvas"]]
    return py_tool("tools/vec/svg2ppv.py", args)


def t_ppv_render(a):
    exe = "ppv_render.exe" if os.name == "nt" else "ppv_render"
    rnd = os.path.join(ROOT, "build", exe)
    if not os.path.isfile(rnd):
        rnd = os.path.join(ESP_PPU, "build", exe)
    if not os.path.isfile(rnd):
        return ("ppv_render is not built. Build the host renderer first:\n"
                "  gcc -O2 -I %s/include src/*.c "
                "examples/host/ppv_render.c -o build/ppv_render -lm" % ESP_PPU, 2)
    argv = [rnd, a["ppv"], a["out"],
            str(a.get("width", 240)), str(a.get("height", 180))]
    if a.get("backdrop") is not None:
        argv.append(str(a["backdrop"]))
    return run(argv, timeout=300)



# ---- agent loop: run, trace, and look ------------------------------------

def mosaic_bin():
    exe = "mosaic.exe" if os.name == "nt" else "mosaic"
    for c in (os.path.join(ROOT, "build", exe), os.path.join(ROOT, exe)):
        if os.path.isfile(c):
            return c
    return shutil.which("mosaic") or os.path.join(ROOT, "build", exe)


def _probe_mod():
    here = os.path.dirname(os.path.abspath(__file__))
    if here not in sys.path:
        sys.path.insert(0, here)
    import mosaic_probe
    return mosaic_probe


def _json(text, code=0):
    return json.dumps(text, indent=1), code


def t_ms_run(a):
    """Run a cart headless and report what happened. Never judge a frame by
    the build log; this is the tool that answers 'did it run'."""
    argv = [mosaic_bin(), "run", a["cart"], "--json",
            "--frames", str(a.get("frames", 60))]
    if a.get("script"):
        argv += ["--script", a["script"]]
    for sh in a.get("shots") or []:
        argv += ["--shot", "%d=%s" % (sh["frame"], sh["path"])]
    out, code = run(argv, timeout=a.get("timeout", 300))
    body = out.rsplit("[exit ", 1)[0].strip()
    try:
        first = json.loads(body.splitlines()[0]) if body else {}
    except ValueError:
        return out, code
    first["exit"] = code
    return _json(first, code)


def t_ms_trace(a):
    """Per-frame entity state from a scripted run, summarised: what existed,
    where it moved, where each entity is parked (pc), and the events."""
    import tempfile
    path = a.get("path") or os.path.join(tempfile.mkdtemp(prefix="ms-trace-"),
                                         "run.jsonl")
    argv = [mosaic_bin(), "run", a["cart"], "--trace", path,
            "--frames", str(a.get("frames", 60))]
    if a.get("script"):
        argv += ["--script", a["script"]]
    out, code = run(argv, timeout=a.get("timeout", 300))
    if not os.path.isfile(path):
        return out, code
    info = _probe_mod().trace(path)
    info["trace_file"] = path
    info["exit"] = code
    return _json(info, code)


def t_ms_frame_stats(a):
    """Coverage, palette census, and blob bounding boxes for a frame PNG."""
    bd = a.get("backdrop")
    bd = int(bd, 16) if isinstance(bd, str) else bd
    return _json(_probe_mod().stats(a["png"], bd))


def t_ms_frame_diff(a):
    """Did an edit change the frame, and where. Identical frames are the
    most common surprise; this names the pixels that moved."""
    return _json(_probe_mod().diff(a["a"], a["b"]))


def t_ms_zoom(a):
    """Crop a region and upscale it nearest-neighbour, for the one blob that
    matters. Use the bbox from ms_frame_stats, not an eyeballed guess."""
    box = a["box"] if isinstance(a["box"], (list, tuple)) else \
        tuple(int(v) for v in str(a["box"]).split(","))
    return _json(_probe_mod().zoom(a["png"], box, a.get("scale", 6), a["out"]))


TOOLS = {
    # ---- suite: platform assembly -------------------------------------
    "ms_cc": (t_ms_cc, "Assemble and check every ESP in a selection against the board "
              "definition; prints the per-chip resource report and diagnostics.",
              {"selection": {"type": "string", "description": "path to selection.json"}},
              ["selection"]),
    "ms_build": (t_ms_build, "Emit one ESP-IDF project per chip for a selection.",
                 {"selection": {"type": "string"}, "out": {"type": "string",
                  "description": "output directory (default 'build')"}},
                 ["selection"]),
    "ms_detect": (t_ms_detect, "Enumerate attached boards from a ports.json snapshot "
                  "and optional handshake replies; prints chip, bridge and confidence.",
                  {"ports": {"type": "string"}, "replies": {"type": "string"}},
                  ["ports"]),
    "ms_theme": (t_ms_theme, "Validate, pack, inspect or extract a .theme16 container.",
                 {"action": {"type": "string", "enum": ["check", "pack", "info", "from-cart"]},
                  "src": {"type": "string", "description": "theme dir or container"},
                  "out": {"type": "string", "description": "output path (pack only)"}},
                 ["action", "src"]),
    "ms_urgency": (t_ms_urgency, "Classify service deadlines and print a starvation trace. "
                   "decls are 'svc:deadline_ms[:flag...]' strings.",
                   {"decls": {"type": "array", "items": {"type": "string"}}}, []),
    "ms_inputs": (t_ms_inputs, "Show which input signals a build ships for a control mask.",
                  {"mask": {"type": "integer", "description": "bitmask, default 7"}}, []),
    # ---- art pipeline (ESP-PPU) ---------------------------------------
    "swf_probe": (t_swf_probe, "Inspect a SWF: version, frame count, shape/bitmap tag census, "
                  "protection verdict. Reads only.",
                  {"swf": {"type": "string"}}, ["swf"]),
    "swf_convert": (t_swf_convert, "Convert a SWF to a Mosaic cart: scene.ppv, textures.tex and "
                    "logic.c from the AVM1 timeline.",
                    {"swf": {"type": "string"}, "out": {"type": "string"},
                     "max_frames": {"type": "integer"}, "canvas": {"type": "string",
                      "description": "WxH, e.g. 240x180"}, "no_logic": {"type": "boolean"}},
                    ["swf", "out"]),
    "swf_preview": (t_swf_preview, "Rasterise SWF shapes on the host into a PNG contact sheet "
                    "(decoder check, not the engine).",
                    {"swf": {"type": "string"}, "out": {"type": "string"},
                     "count": {"type": "integer"}, "height": {"type": "integer"}}, ["swf"]),
    "svg_convert": (t_svg_convert, "Convert an SVG to a .ppv vector scene.",
                    {"svg": {"type": "string"}, "out": {"type": "string"},
                     "canvas": {"type": "string"}}, ["svg", "out"]),
    "ppv_render": (t_ppv_render, "Render a .ppv with the host PPU build to a PPM "
                   "(native canvas is 240x180).",
                   {"ppv": {"type": "string"}, "out": {"type": "string"},
                    "width": {"type": "integer"}, "height": {"type": "integer"},
                    "backdrop": {"type": "integer"}}, ["ppv", "out"]),
}


TOOLS.update({
    # ---- agent loop: run, trace, look ---------------------------------
    "ms_run": (t_ms_run, "Build and run a cart headless; returns frames, entity "
               "count, audio energy and VM error as JSON. Use --shots to capture "
               "frames. This is the only proof a frame happened.",
               {"cart": {"type": "string"},
                "frames": {"type": "integer", "description": "default 60"},
                "script": {"type": "string", "description": "pad script path"},
                "shots": {"type": "array", "items": {"type": "object",
                          "properties": {"frame": {"type": "integer"},
                                         "path": {"type": "string"}},
                          "required": ["frame", "path"]}}},
               ["cart"]),
    "ms_trace": (t_ms_trace, "Run with a pad script and summarise the per-frame "
                  "trace: entities, x/y ranges, where each is parked (pc), spawn "
                  "and destroy events, determinism (distinct frame hashes).",
                  {"cart": {"type": "string"}, "frames": {"type": "integer"},
                   "script": {"type": "string"}, "path": {"type": "string"}},
                  ["cart"]),
    "ms_frame_stats": (t_ms_frame_stats, "Frame PNG to numbers: coverage, palette "
                       "census, connected blobs with bounding boxes. Text before "
                       "pixels.", {"png": {"type": "string"},
                       "backdrop": {"type": "string", "description": "RRGGBB"}},
                       ["png"]),
    "ms_frame_diff": (t_ms_frame_diff, "Compare two frame PNGs: changed pixels, "
                      "bounding box, largest per-channel delta, hot cells.",
                      {"a": {"type": "string"}, "b": {"type": "string"}},
                      ["a", "b"]),
    "ms_zoom": (t_ms_zoom, "Crop and nearest-upscale a region of a frame. Feed it "
                "a blob box from ms_frame_stats.", {"png": {"type": "string"},
                "box": {"type": "string", "description": "X,Y,W,H"},
                "scale": {"type": "integer"}, "out": {"type": "string"}},
                ["png", "box", "out"]),
})


def t_ms_room(a):
    """Headless room authoring: the edits a room tab would make, as verbs."""
    verb = a["verb"]
    argv = [mosaic_bin(), "room", verb, a["file"]]
    if verb == "new":
        if a.get("width"):
            argv += ["--w", str(a["width"])]
        if a.get("height"):
            argv += ["--h", str(a["height"])]
    elif verb == "set":
        argv += [str(a["x"]), str(a["y"]), a["ch"]]
    elif verb == "fill":
        argv += [str(a["x"]), str(a["y"]), str(a["width"]),
                 str(a["height"]), a["ch"]]
    elif verb == "render":
        argv += [a["out"]]
    return run(argv, timeout=120)


TOOLS.update({
    "ms_room": (t_ms_room,
                "Author a platformer room (room.txt) headlessly: new / show / "
                "info / set / fill / check / render. Cell coordinates, no GUI, "
                "no SDL2.",
                {"verb": {"type": "string",
                          "enum": ["new", "show", "info", "set", "fill", "check",
                                   "render"]},
                 "file": {"type": "string", "description": "room.txt path"},
                 "x": {"type": "integer"}, "y": {"type": "integer"},
                 "width": {"type": "integer"}, "height": {"type": "integer"},
                 "ch": {"type": "string",
                        "enum": [".", "#", "-", "/", "\\", "^", "P", "E"]},
                 "out": {"type": "string", "description": "PPM path (render only)"}},
                ["verb", "file"]),
})

def tool_list():
    out = []
    for name, (fn, desc, schema, required) in TOOLS.items():
        s = {"type": "object", "properties": schema,
             "additionalProperties": False}
        if required:
            s["required"] = required
        out.append({"name": name, "description": desc, "inputSchema": s})
    return out


def call_tool(name, args):
    entry = TOOLS.get(name)
    if entry is None:
        return {"content": [{"type": "text", "text": "unknown tool: %s" % name}],
                "isError": True}
    fn = entry[0]
    try:
        text, code = fn(args or {})
    except KeyError as e:
        text, code = "missing required argument: %s" % e, 2
    except Exception as e:  # a tool crash must not kill the server
        text, code = "%s: %s" % (type(e).__name__, e), 2
    return {"content": [{"type": "text", "text": text}], "isError": code != 0}


# --------------------------------------------------------------------------
# JSON-RPC framing

def send(msg):
    sys.stdout.write(json.dumps(msg, ensure_ascii=False) + "\n")
    sys.stdout.flush()


def handle(req):
    method = req.get("method")
    rid = req.get("id")
    params = req.get("params") or {}

    def ok(result):
        send({"jsonrpc": "2.0", "id": rid, "result": result})

    if method == "initialize":
        want = params.get("protocolVersion") or DEFAULT_PROTO
        ok({"protocolVersion": want,
            "capabilities": {"tools": {"listChanged": False}},
            "serverInfo": {"name": SERVER_NAME, "version": SERVER_VERSION}})
        return
    if method in ("notifications/initialized", "initialized"):
        return
    if method == "ping":
        ok({})
        return
    if method == "tools/list":
        ok({"tools": tool_list()})
        return
    if method == "tools/call":
        ok(call_tool(params.get("name"), params.get("arguments")))
        return
    if rid is not None:
        send({"jsonrpc": "2.0", "id": rid,
              "error": {"code": -32601, "message": "method not found: %s" % method}})


def main():
    if "--list" in sys.argv:
        for t in tool_list():
            print("%-16s %s" % (t["name"], t["description"].split(".")[0]))
        return 0
    if "--selftest" in sys.argv:
        print("root      %s" % ROOT)
        print("esp-ppu   %s%s" % (ESP_PPU, "" if os.path.isdir(ESP_PPU) else " (missing)"))
        print("node      %s" % (shutil.which("node") or "MISSING"))
        print("flasher   %s" % flash_bin())
        print("tools     %d" % len(TOOLS))
        return 0
    for line in sys.stdin:
        line = line.strip()
        if not line:
            continue
        try:
            req = json.loads(line)
        except ValueError:
            send({"jsonrpc": "2.0", "id": None,
                  "error": {"code": -32700, "message": "parse error"}})
            continue
        if isinstance(req, list):  # batch
            for r in req:
                handle(r)
        else:
            handle(req)
    return 0


if __name__ == "__main__":
    sys.exit(main())
