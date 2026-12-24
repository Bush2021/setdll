## Set DLL for [chrome_plus](https://github.com/Bush2021/chrome_plus)

Adds Chrome++ Next, or another DLL, to a Windows program that doesn't load it on its own.

### Quick start

1. Extract all files from [setdll.7z](https://github.com/Bush2021/chrome_plus/releases/latest) to the folder of the browser's executable.
2. Open `setdll.exe`. If it doesn't show the browser, drop the browser's executable or shortcut on the window.
3. Click **Add Chrome++**. **Remove Chrome++** undoes this.

If you injected `version-<arch>.dll` with an older setdll, add Chrome++ again: newer versions of Chrome++ Next only work in other browsers as `lz32.dll`.

A browser update replaces its executable, so add Chrome++ again after each one.

### Command line

```
setdll [options] binary_files
```

Options:
* `/a` — add Chrome++ Next, as the window does
* `/d:file.dll` — inject the specified DLL. A name is looked up next to the target, where you copy the DLL yourself.
* `/r` — remove the injected DLL from the target
* `/t:file.exe` — print PE architecture information; exits 0 on success, 1 if the file is not a recognized PE
* `/?` — help

Examples:

```
setdll /a msedge.exe
setdll /d:mymod.dll target.exe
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

Add `debug` for a debug build. `.\build test` builds and runs the tests.

### License

This project is licensed under GPL-3.0. 
Original project under MIT license.

### References:
- Original project: https://github.com/adonais/setdll
