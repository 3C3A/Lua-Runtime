# Lua Runtime 5.5.1 (32-bit x86)

This runtime uses the supplied `lua.dll` directly through `LoadLibraryW` and `GetProcAddress`. The DLL was inspected as **PE32 / Intel i386** and identifies itself as **Lua 5.5.1**, so both outputs must be built with a 32-bit MinGW compiler.

## Build

Keep `lua.cpp`, `build.bat`, and `lua.dll` in the same directory, then run:

```bat
build.bat
```

The batch file builds:

- `lua.exe` — console runtime and packager.
- `lua_runtime.dll` — DLL template exporting `LuaRuntime_Run`, `LuaRuntime_RunArgs`, and `LuaRuntime_Version`.

It prefers `i686-w64-mingw32-g++` and falls back to `g++` only if that compiler is also 32-bit. It intentionally uses ordinary `main()` and `CommandLineToArgvW`; it does not use `wmain`.

## Commands

Run a source script:

```bat
lua.exe hello.lua
lua.exe hello.lua first second
```

You can also drag a `.lua` file onto `lua.exe` in Explorer. The file path is passed as the first command-line argument.

Create a self-contained EXE:

```bat
lua.exe hello.lua enbin hello.exe
```

Create an EXE with an additional resource package:

```bat
lua.exe resources.example.json rsrc resources.rsrc
lua.exe hello.lua resources.rsrc enbin hello.exe
```

The equivalent output-first form is also accepted:

```bat
lua.exe hello.lua enbin hello.exe resources.rsrc
```

Extract the exact source bytes from a packaged EXE/DLL:

```bat
lua.exe hello.exe debin recovered.lua
```

Create a DLL containing a script:

```bat
lua.exe hello.lua dll hello.dll
lua.exe hello.lua resources.rsrc dll hello.dll
```

`lua_runtime.dll` must be next to `lua.exe` for the `dll` command. A host program loads the result and calls the exported `LuaRuntime_Run()` function. `LuaRuntime_RunArgs(argc, argv)` passes additional UTF-8 arguments to the script; `LuaRuntime_Version()` returns the runtime version string. The DLL does not execute Lua code from `DllMain`.

A packaged EXE runs its embedded script when double-clicked. It can also receive command-line arguments; these are available in Lua through `arg[1..]` and `...`.

## Resource JSON format

Paths are relative to the JSON file's directory. Supported root fields:

- `version`: an object with optional `FileVersion`, `ProductVersion`, `CompanyName`, `FileDescription`, `ProductName`, `OriginalFilename`, `InternalName`, `LegalCopyright`, and `Comments` fields. Lower-camel equivalents are accepted.
- `icon`: optional path to a Windows `.ico` file.
- `manifest`: optional path to an application manifest.
- `files`: either an array of `{ "name": "logical-name", "path": "file-path" }` objects, or an object mapping logical names to paths.

Example file entry:

```json
{ "name": "바나나.txt", "path": "assets/banana.txt" }
```

`rsrc` creates a checksummed `LRSRC01` resource package with the `.rsrc` extension. During `enbin`/`dll`, the runtime injects its named files as actual `RT_RCDATA` resources in the PE `.rsrc` section; it also creates native `VERSIONINFO`, icon-group/icon, and manifest resources when those fields are present. Named resource IDs are preserved, so a later Lua `rsrc("바나나.txt")` library can read them without extracting files.

## Format and recovery behavior

`enbin` is a resource-backed Lua application packager, not a native-code compiler and not a Lua bytecode compiler. The original `.lua` source bytes and the supplied `lua.dll` are stored in PE `RT_RCDATA` resources. The `.text` section contains the runtime loader/interpreter integration, while the script remains intact in `.rsrc`. `debin` copies those source bytes back without parsing or reformatting them, so source recovery is byte-for-byte for files produced by this runtime.

The supplied `lua.o` is not required by this build: it is another 32-bit Lua object file, while this implementation uses the already-built `lua.dll` so the same DLL can be embedded in each packaged application.

## Planned next-stage libraries

The current build opens the normal Lua 5.5 standard libraries, including Lua's built-in `math`. Roblox-compatible math extensions, the C++-mapped `gui` library, and the Lua-facing `rsrc()` function are not added in this first runtime stage. The resource layout is prepared for the `rsrc()` implementation.

## Safety note

The standard `io`, `os`, `package`, and `debug` libraries are available. Lua scripts therefore run with the permissions of the Windows account that launched the runtime. Run only scripts you trust.
