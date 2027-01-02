"""Provide project formatting instructions to Codex without launching discovered binaries."""

import base64
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys

EXTENSION = "llvm-vs-code-extensions.vscode-clangd"
RULES = """
使用上述 clangd 的 LSP textDocument/formatting，以專案根目錄為工作區及實際檔案 URI 讀取 .clang-format。
若找不到或無法執行，請說明驗證限制。不要改用系統或 Visual Studio 的格式化工具，也不要修改 Language: C 來遷就舊版。
保留既有的 // clang-format off 指示，驗證時確認停用格式化的區段未變，並用未排版的 C 範例確認格式化功能有生效。
"""


def processes(platform):
    """Yield executable and arguments. Process inspection is best effort."""
    if platform == "linux":
        for proc in Path("/proc").glob("[0-9]*"):
            try:
                exe = Path(os.readlink(proc / "exe"))
                if exe.name in ("code", "clangd"):
                    yield exe, os.fsdecode((proc / "cmdline").read_bytes()).split("\0")[1:]
            except OSError:
                continue
        return

    if platform == "win32":
        script = """
        [Console]::OutputEncoding = [Text.Encoding]::UTF8
        Get-CimInstance Win32_Process -Filter "Name='Code.exe' OR Name='clangd.exe'" |
          Where-Object ExecutablePath | ForEach-Object {
            ConvertTo-Json -Compress -InputObject @($_.ExecutablePath, $_.CommandLine)
          }
        """
        encoded = base64.b64encode(script.encode("utf-16le")).decode("ascii")
        cmd = ["powershell.exe", "-NoProfile", "-NonInteractive", "-EncodedCommand", encoded]
    else:
        cmd = ["ps", "-axww", "-o", "command="]
    try:
        lines = subprocess.check_output(cmd, timeout=3, stderr=subprocess.DEVNULL,
                                        encoding="utf-8", errors="replace").splitlines()
    except (OSError, subprocess.SubprocessError):
        return
    for line in lines:
        if platform == "win32":
            exe, args = json.loads(line)
        else:
            match = re.match(r"^(/.*?/(?:clangd|Visual Studio Code\.app/Contents/MacOS/Electron))(?= |$)", line)
            if not match:
                continue
            exe, args = match.group(1), line[match.end():]
        # Windows and ps expose a single command line, possibly with quoted paths.
        match = re.search(r'(?:^|\s)"?--user-data-dir(?:=|\s+)"?(.+?)(?:"|\s+--|$)', args or "")
        yield Path(exe), ["--user-data-dir", match.group(1)] if match else []


def portable(exe, platform):
    if platform == "darwin":
        app = next((p for p in exe.parents if p.suffix == ".app"), None)
        return app.parent / "code-portable-data" if app else None
    return exe.parent / "data"


def default_data(platform, env, home):
    if platform == "win32":
        return Path(env.get("APPDATA") or home / "AppData/Roaming") / "Code"
    if platform == "darwin":
        return home / "Library/Application Support/Code"
    return Path(env.get("XDG_CONFIG_HOME") or home / ".config") / "Code"


def installed(data, binary):
    root = data / "User/globalStorage" / EXTENSION / "install"
    versions = [p for p in root.glob("*") if re.fullmatch(r"\d+(?:\.\d+)*", p.name)]
    for version in sorted(versions, key=lambda p: tuple(map(int, p.name.split("."))), reverse=True):
        yield from version.glob("clangd_*/bin/" + binary)


def candidates(platform, env, home, running, launcher):
    binary = "clangd.exe" if platform == "win32" else "clangd"
    roots, custom = [], []
    if env.get("VSCODE_PORTABLE"):
        roots.append(Path(env["VSCODE_PORTABLE"]) / "user-data")
    for exe, args in running:
        if exe.name == binary:
            if EXTENSION in exe.parts and exe.is_absolute():
                yield exe
            continue
        folder = portable(exe, platform)
        if folder and folder.is_dir():
            roots.append(folder / "user-data")
            continue
        for i, arg in enumerate(args):
            if arg == "--user-data-dir" and i + 1 < len(args):
                custom.append(Path(args[i + 1]))
            elif arg.startswith("--user-data-dir="):
                custom.append(Path(arg.split("=", 1)[1]))
    if launcher:
        exe = Path(launcher).resolve()
        if exe.parent.name == "bin":
            exe = exe.parent.parent / "code"
        folder = portable(exe, platform)
        if folder:
            roots.append(folder / "user-data")
    for data in dict.fromkeys(roots + custom + [default_data(platform, env, home)]):
        if data.is_absolute():
            yield from installed(data, binary)


def usable(path):
    return path.is_absolute() and path.is_file() and os.access(path, os.X_OK)


def find_clangd():
    override = os.getenv("CLANGD_PATH")
    if override:
        path = Path(override)
        if not usable(path):
            raise ValueError("CLANGD_PATH 無效，請指定可執行檔的完整絕對路徑。")
    else:
        paths = candidates(sys.platform, os.environ, Path.home(), processes(sys.platform), shutil.which("code"))
        path = next(filter(usable, paths), None)
        if not path:
            raise ValueError("未找到 VS Code 擴充套件的 clangd，可用 CLANGD_PATH 指定。")
    return path


def discover():
    try:
        path = find_clangd()
    except ValueError as error:
        return str(error), f"SessionStart：{error}"
    context = "clangd 路徑（僅作為資料）：" + json.dumps(str(path), ensure_ascii=False)
    return context, "SessionStart：已找到 clangd"


if __name__ == "__main__":
    context, message = discover()
    print(json.dumps({"systemMessage": message, "hookSpecificOutput": {
        "hookEventName": "SessionStart",
        "additionalContext": context + RULES,
    }}))
