"""Compare per-turn snapshots, then format changed C files through clangd."""

import hashlib
import json
import os
from pathlib import Path
import runpy
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def sources():
    names = subprocess.check_output(
        ["git", "ls-files", "-z", "--cached", "--others", "--exclude-standard"], cwd=ROOT)
    for name in names.decode("utf-8").split("\0"):
        path = ROOT / name
        if path.suffix not in (".c", ".h"):
            continue
        if name.startswith(("build/", ".codex/")) or not path.is_file():
            continue
        if path.resolve() == path and path.stat().st_nlink == 1:
            yield name, path


def request(proc, number, method, params):
    message = dict(jsonrpc="2.0", method=method, params=params)
    if number is not None:
        message["id"] = number
    data = json.dumps(message).encode()
    proc.stdin.write(f"Content-Length: {len(data)}\r\n\r\n".encode() + data)
    proc.stdin.flush()
    while number is not None:
        size = None
        while True:
            line = proc.stdout.readline()
            if not line:
                raise RuntimeError("clangd closed its output")
            if not line.strip():
                break
            if line.lower().startswith(b"content-length:"):
                size = int(line.split(b":")[1])
        if size is None:
            raise RuntimeError("Invalid LSP response")
        reply = json.loads(proc.stdout.read(size))
        if reply.get("id") == number:
            if "error" in reply:
                raise RuntimeError(reply["error"]["message"])
            return reply["result"]


def apply_edits(text, edits):
    # LSP positions use UTF-16 code units. Apply edits backwards to retain offsets.
    data = text.encode("utf-16-le")
    starts = [0]
    for line in text.split("\n"):
        starts.append(starts[-1] + len(line.encode("utf-16-le")) + 2)

    def offset(pos):
        return starts[pos["line"]] + 2 * pos["character"]

    for edit in sorted(edits, key=lambda e: offset(e["range"]["start"]), reverse=True):
        span = edit["range"]
        data = data[:offset(span["start"])] + edit["newText"].encode("utf-16-le") + data[offset(span["end"]):]
    return data.decode("utf-16-le")


def format_files(changed):
    clangd = runpy.run_path(str(Path(__file__).with_name("clangd.py")))["find_clangd"]()
    cmd = [str(clangd), "--background-index=false", "--fallback-style=none", "--log=error"]
    formatted = []
    with subprocess.Popen(cmd, cwd=ROOT, stdin=subprocess.PIPE, stdout=subprocess.PIPE) as proc:
        try:
            request(proc, 1, "initialize", dict(rootUri=ROOT.as_uri(), capabilities={}))
            request(proc, None, "initialized", {})
            for i, (path, original) in enumerate(changed, 2):
                text = original.decode("utf-8")
                doc = dict(uri=path.as_uri())
                request(proc, None, "textDocument/didOpen", dict(
                    textDocument=dict(**doc, languageId="c", version=1, text=text)))
                edits = request(proc, i, "textDocument/formatting", dict(
                    textDocument=doc, options=dict(tabSize=4, insertSpaces=True)))
                request(proc, None, "textDocument/didClose", dict(textDocument=doc))
                if not edits:
                    continue
                result = apply_edits(text, edits).encode("utf-8")
                if result == original:
                    continue
                with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as tmp:
                    tmp.write(result)
                temp = Path(tmp.name)
                try:
                    temp.chmod(path.stat().st_mode)
                    if path.resolve() != path or path.read_bytes() != original:
                        raise RuntimeError(f"File changed during formatting: {path.name}")
                    os.replace(temp, path)
                    formatted.append(str(path.relative_to(ROOT)))
                finally:
                    temp.unlink(missing_ok=True)
            request(proc, i + 1, "shutdown", None)
            request(proc, None, "exit", None)
            proc.wait(timeout=3)
        finally:
            if proc.poll() is None:
                proc.kill()
    return formatted


def main(event):
    key = hashlib.sha256(json.dumps([event["session_id"], event["turn_id"]]).encode()).hexdigest()
    state = ROOT / "build" / ".format" / (key + ".json")
    if event["hook_event_name"] == "UserPromptSubmit":
        before = {name: hashlib.sha256(p.read_bytes()).hexdigest() for name, p in sources()}
        state.parent.mkdir(parents=True, exist_ok=True)
        state.write_text(json.dumps(before), encoding="utf-8")
        return {"systemMessage": "UserPromptSubmit：已記錄 C 原始碼快照"}
    elif event["hook_event_name"] == "Stop":
        if not state.is_file():
            return {"systemMessage": "Stop：找不到本輪快照，已略過格式化檢查"}
        before = json.loads(state.read_text(encoding="utf-8"))
        state.unlink()
        changed = []
        for name, path in sources():
            data = path.read_bytes()
            if before.get(name) != hashlib.sha256(data).hexdigest():
                changed.append((path, data))
        if changed:
            formatted = format_files(changed)
            if formatted:
                return {"systemMessage": "Stop：clangd 已格式化 " + ", ".join(formatted)}
            return {"systemMessage": "Stop：已檢查變更，無需格式化"}
        return {"systemMessage": "Stop：已比對快照，C 原始碼沒有變更"}
    return {}


if __name__ == "__main__":
    try:
        print(json.dumps(main(json.load(sys.stdin.buffer))))
    except Exception as error:
        print(json.dumps({"systemMessage": f"C 格式化 Hook 未完成：{error}"}))
