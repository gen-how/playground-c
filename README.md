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

當前目錄下所有資料夾內若存在 `main.c` 就會被視為一個可編譯的目標。  
例如：`hello-world/main.c` → `build/hello-world`。  
`build` 資料夾是輸出位置，不會被當成目標；以 `..` 開頭的路徑會被拒絕。

編譯所有符合上述模式的目標：

```shell
$ ./nob
```

編譯特定幾個目標：

```shell
$ ./nob TARGET_DIR [...]
```

加上 `--asan` 會啟用 AddressSanitizer 來偵測記憶體錯誤，輸出檔名會加上 `-asan` 後綴。  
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

