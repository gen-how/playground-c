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
例如：`hello-world/main.c` → `hello-world/build/main`。

編譯所有符合上述模式的目標：

```shell
$ ./nob
```

編譯特定幾個目標：

```shell
$ ./nob TARGET_DIR [...]
```