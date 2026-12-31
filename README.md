# Playground C

C 語言實驗場，由 [nob.h](https://github.com/tsoding/nob.h) 建置。

## Bootstrap

第一次使用需要先用任意編譯器編譯出 `nob` 可執行檔，之後就可用 `nob` 建置其他目標(含 `nob` 本身)。  

**GCC / Clang**

```shell
cc -std=c11 -o nob nob.c
```

**MSVC**

在 Visual Studio 的 Developer PowerShell 中執行:

```powershell
cl.exe /nologo /std:c11 /utf-8 nob.c
```

## Build

專案下任何層級的子目錄只要含有 `main.c`，就是一個編譯目標。  
`nob` 會在 `build` 下保留原本的目錄結構，並自動建立所需的目錄。  
請使用相對於專案根目錄的路徑：

- 路徑不能超出專案根目錄
- 路徑不能指向根目錄下的 `build` 或其子目錄。

不指定目標時，`nob` 會遞迴編譯所有目標，略過隱藏目錄和輸出目錄。

```shell
$ ./nob
```

指定的子目錄若含有 `main.c`，就只編譯該目標，也可以一次指定多個目標。

```shell
$ ./nob leetcode/01
$ ./nob hello-world leetcode/01
```

若 `leetcode` 本身沒有 `main.c`，以下指令會一次編譯其下所有層級的目標。

```shell
$ ./nob leetcode

# leetcode
#  ├─ 01
#  │   └─ main.c
#  └─ easy
#      └─ 03
#          └─ main.c
# build
#  └─ leetcode
#      ├─ 01.exe
#      └─ easy
#          └─ 03.exe
```

加上 `--asan` 可啟用 AddressSanitizer 來偵測記憶體錯誤，輸出檔名會加上 `-asan` 後綴。  
例如：`hello-world/main.c` → `build/hello-world-asan`。

```shell
$ ./nob --asan [TARGET_DIR ...]
```

## Debug

安裝 [CodeLLDB](https://marketplace.visualstudio.com/items?itemName=vadimcn.vscode-lldb) 插件即可使用 VSCode 來除錯。

在設定中啟用偵錯伺服器：

```json
"lldb.rpcServer": { "host": "127.0.0.1", "port": 0 }
```
> 第一次設定需要重新載入視窗。

開啟整合終端機執行：

```shell
$ which codelldb-launch
# 檢查 CodeLLDB 有成功帶入偵錯命令
# ~/.vscode/extensions/vadimcn.vscode-lldb-*.*.*/bin/codelldb-launch

$ codelldb-launch TARGET_EXE [ARG1 ARG2 ...]
```

