# Running the Server Natively on Windows

This project now builds and runs directly on Windows with no WSL and no MSYS2 shell — you just need a working compiler.

## 1. Get a mingw-w64 compiler

Your compiler must be **mingw-w64**, not the older "MinGW.org" GCC. The MinGW.org distribution was built without Win32 threading support, so `std::thread`/`std::mutex`/`std::atomic` (used throughout this server) fail to compile with it entirely — this is unrelated to the socket code and cannot be worked around in source.

Check what you have:
```powershell
g++ --version
```
If it prints something like `MinGW.org GCC-6.3.0`, replace it. Two easy options:

- **MSYS2** (what this project is set up for): install from https://www.msys2.org, then open the **"MSYS2 UCRT64"** terminal from the Start menu (only needed once) and run:
  ```
  pacman -S mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-gdb mingw-w64-ucrt-x86_64-make
  ```
  This installs to `C:\msys64\ucrt64\bin`. You never need to open the MSYS2 shell again after this.
- **WinLibs** (alternative, simplest — just a zip): download a prebuilt mingw-w64 build from https://winlibs.com, extract it (e.g. to `C:\mingw64`), and add its `bin` folder to your `PATH`.

Verify from a normal PowerShell window:
```powershell
& "C:\msys64\ucrt64\bin\g++.exe" --version
```
It should report an MSYS2/mingw-w64 build (e.g. "Rev5, Built by MSYS2 project"), not `MinGW.org`.

**Note on `PATH` ordering:** if you already had an old MinGW install (e.g. `C:\MinGW\bin`) in your system `PATH`, it may still resolve before the new one when you type plain `g++` in a terminal. This project's `.vscode/tasks.json`, `.vscode/launch.json`, and `.vscode/c_cpp_properties.json` are already pointed at the absolute path `C:/msys64/ucrt64/bin/g++.exe`, so building through VS Code always uses the right compiler regardless of `PATH` order. If your compiler is installed somewhere else, update those three files' compiler paths accordingly.

**Note on Git Bash:** if you build from a Git Bash terminal instead of PowerShell/cmd, invoking `C:\msys64\ucrt64\bin\g++.exe` can silently fail (exit code 1, no output) due to a DLL-search conflict between Git Bash's bundled MinGW runtime and the MSYS2 UCRT64 one. Build from PowerShell, cmd, or the VS Code integrated terminal (set to PowerShell) instead.

## 2. Build

**Option A — VS Code (recommended):**
Open the folder in VS Code and press `Ctrl+Shift+B`. This runs the "build redis server" task in `.vscode/tasks.json` and produces `my_redis_server.exe` in the project root. Keep the terminal panel open to see compiler output/errors.

**Option B — PowerShell directly:**
```powershell
& "C:\msys64\ucrt64\bin\g++.exe" -std=c++17 -Wall -pthread -Iinclude src/Logger.cpp src/PubSubManager.cpp src/RedisCommandHandler.cpp src/RedisDatabase.cpp src/RedisServer.cpp src/main.cpp -o my_redis_server.exe -lws2_32
```

**Option C — `make`** (needs `mingw32-make`, usually installed alongside mingw-w64):
```powershell
mingw32-make rebuild
```

A warning like `ignoring '#pragma comment'` is harmless (GCC ignores it; `-lws2_32` already does the linking). `EXIT CODE: 0` / no errors means the build succeeded.

## 3. Run

**Option A — VS Code task (recommended):** `Ctrl+Shift+P` → "Tasks: Run Task" → **"run redis server"**. This builds first, then launches the exe in its own terminal panel showing the live dashboard. Leave that panel running.

**Option B — F5:** builds and launches under the GDB debugger in one step (`.vscode/launch.json`).

**Option C — manually, in a PowerShell terminal:**
```powershell
.\my_redis_server.exe          # default port 6379
.\my_redis_server.exe 6380     # custom port
```

Run it inside a normal terminal (PowerShell, cmd, or the VS Code integrated terminal) to see the live dashboard; redirect/pipe output for plain log lines instead.

Press `Ctrl+C` to shut down — this dumps the database to `dump.my_rdb` before exiting.

## 4. Connect a client and run commands

Once the server is running, open a **second, separate** PowerShell terminal tab (don't reuse the one running the server) and use the included [redis-client.ps1](redis-client.ps1) script — no `redis-cli` or telnet install needed:

```powershell
Set-ExecutionPolicy -Scope Process -ExecutionPolicy Bypass -Force
.\redis-client.ps1
```
(If the execution-policy step doesn't stick, run it directly instead: `powershell -ExecutionPolicy Bypass -File .\redis-client.ps1`.)

This drops you into a `redis>` prompt. Type commands directly and see the response:
```
PING
SET name Claude
GET name
RPUSH mylist a b c
LRANGE mylist 0 -1
KEYS *
```
Type `quit` to disconnect.

## 5. Debugging in VS Code

Press `F5`. This uses `.vscode/launch.json`, which builds first (`preLaunchTask`) then launches under GDB. Requires `gdb.exe` on `C:\msys64\ucrt64\bin` (install via `pacman -S mingw-w64-ucrt-x86_64-gdb` if missing).

## Notes

- `test_all.sh` / `test_extended.sh` are bash scripts — running them needs Git Bash or WSL. The server binary itself does not.
- `dump.my_rdb` and `appendonly.aof` are created next to wherever you run the executable from; both are already git-ignored.
