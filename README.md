## Set DLL for [chrome_plus](https://github.com/Bush2021/chrome_plus)

A utility tool for DLL injection into Windows executables, based on Microsoft Detours.

### Quick start (GUI)

1. Extract all files from [setdll.7z](https://github.com/Bush2021/chrome_plus/releases/latest) to the directory where the browser executable is located.
2. Drag the browser executable (e.g., `msedge.exe`) onto the `setdll-<arch>.exe` of the same architecture, or double-click `setdll-<arch>.exe` and pick the target with **Browse...**.
3. Click **Inject**. Chrome++ Next is copied from the `<arch>` folder to `lz32.dll` next to the browser, and loads with it from then on. **Restore** undoes this.

If you injected `version-<arch>.dll` with an older setdll, inject again: newer versions of Chrome++ Next only work in other browsers as `lz32.dll`.

A browser update replaces its executable, so inject again after each one.

To inject a different DLL, click **Change...** on the DLL row. For scripted or batch use, see the command line below.

### Command line

```
setdll [options] binary_files
```

Options:
* `/d:file.dll` — inject the specified DLL. A name is looked up next to the target, where you copy the DLL yourself. For Chrome++ Next, use `/d:lz32.dll`.
* `/r` — remove all injected DLLs from the target
* `/t:file.exe` — print PE architecture information; exits 0 on success, 1 if the file is not a recognized PE
* `/?` — help

Examples:

```
setdll /d:mymod-x64.dll target.exe
setdll /d:lz32.dll msedge.exe
setdll /r target.exe
setdll /t:target.exe
```

The exit code is 0 on success, 1 when a file could not be changed or the arguments are wrong, and 2 when the DLL can't be injected.

### Build

Install Visual Studio with the C++ workload and LLVM, then:

```powershell
git submodule update --init
.\build
```

Add `x86`, `x64` or `arm64`, and `debug` or `release`. `.\build test` builds and runs the tests.

### License

This project is licensed under GPL-3.0. 
Original project under MIT license.

### References:
- Original project: https://github.com/adonais/setdll
- Microsoft Detours: https://github.com/microsoft/Detours
