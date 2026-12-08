#!/usr/bin/env python3
"""Guard against docs claiming tools that the build does not produce.

BUG-1 of HANDOFF-bugs-2026-12-07 was the fourth instance of the same failure:
a tool authored against docs/ and never added to CMakeLists, so CI could not
have compiled it and "shipped" was never build-verified.

This test reads every command block in docs/, extracts the binary each command
invokes and the `mosaic <verb>` it uses, and fails when the binary has no
add_executable() or the verb has no dispatch in tools/main.c.

Known debt is listed in tests/docs_unwired.txt, one claim per line, with the
reason.  A claim there must still be absent from the build - if someone wires
it, the guard fails until the line is removed, so the list cannot rot.
"""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
DOCS = ROOT / "docs"
CMAKE = ROOT / "CMakeLists.txt"
MAIN = ROOT / "tools" / "main.c"
DEBT = ROOT / "tests" / "docs_unwired.txt"

BIN_RE = re.compile(r"\bbuild/(mosaic[a-z-]*)\b")
VERB_RE = re.compile(r"\bmosaic\s+([a-z][a-z-]*)\b")
SKIP_WORDS = {"out", "dir", "build", "the", "video", "palette"}
CLAIM_RE = re.compile(r"\[x\]\s*`(tools/[\w/]+\.c)`")


def executables():
    text = CMAKE.read_text(encoding="utf-8")
    return set(re.findall(r"add_executable\(\s*([\w-]+)", text))


def sources():
    """Every .c file the build actually compiles."""
    text = CMAKE.read_text(encoding="utf-8")
    return set(re.findall(r"(tools/[\w/]+\.c)", text))


def verbs():
    """Any short lowercase literal the CLI mentions.  Deliberately loose: the
    failure being guarded is a verb the CLI never heard of, not a dispatch
    style."""
    text = MAIN.read_text(encoding="utf-8")
    out = set()
    for lit in re.findall(r'"([a-z][a-z-]{1,14})"', text):
        out.add(lit)
    return out


def claims():
    found = {}
    for doc in sorted(DOCS.glob("*.md")):
        body = doc.read_text(encoding="utf-8")
        for m in BIN_RE.finditer(body):
            found.setdefault(("bin", m.group(1)), set()).add(doc.name)
        for m in CLAIM_RE.finditer(body):
            found.setdefault(("file", m.group(1)), set()).add(doc.name)
        for line in body.splitlines():
            if not line.lstrip().startswith(("$ ", "./", "build/", "mosaic")):
                continue
            for m in VERB_RE.finditer(line):
                v = m.group(1)
                if v in SKIP_WORDS:
                    continue
                found.setdefault(("verb", v), set()).add(doc.name)
    return found


def main():
    exe = executables()
    vbs = verbs()
    src = sources()
    debt = set()
    if DEBT.exists():
        for line in DEBT.read_text(encoding="utf-8").splitlines():
            line = line.split("#", 1)[0].strip()
            if line:
                debt.add(tuple(line.split(None, 1)))

    unwired, stale = [], []
    for (kind, name), docs in sorted(claims().items()):
        have = {"bin": name in exe, "verb": name in vbs, "file": name in src}[kind]
        listed = any(d[0] == "%s:%s" % (kind, name) for d in debt)
        if not have and not listed:
            unwired.append((kind, name, sorted(docs)))
        elif have and listed:
            stale.append((kind, name))

    for kind, name, docs in unwired:
        print("UNWIRED %s %s claimed by %s" % (kind, name, ", ".join(docs)))
    for kind, name in stale:
        print("STALE  %s:%s is in docs_unwired.txt but is now wired - delete the line"
              % (kind, name))

    print("%d binaries, %d verbs, %d debt entries" % (len(exe), len(vbs), len(debt)))
    return 1 if (unwired or stale) else 0


if __name__ == "__main__":
    sys.exit(main())
