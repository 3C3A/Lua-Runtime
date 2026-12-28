@echo off
md o
md build
cd lua-master
start /wait lua-build.bat
cd ..
g++ -shared -o build\lua.dll o\lua.o
move build\lua.dll src\lua.dll
windres src\lua.rc -O coff -o o\lua_res.o
move src\lua.dll build\lua.dll
g++ -std=c++17 src\lua.cpp o\lua.o o\lua_res.o -o build\lua.exe -O2 -Wall -Wextra -static -static-libgcc -static-libstdc++ -mconsole -lshell32 -luser32 -lgdi32
g++ -std=c++17 src\lua.cpp -o build\lua_stub.exe -O2 -Wall -Wextra -ffunction-sections -fdata-sections -static -static-libgcc -static-libstdc++ -mconsole -DLUA_LOADER_STUB -Wl,--gc-sections -lshell32 -luser32 -lgdi32
g++ -std=c++17 src\lua.cpp -o build\lua_runtime.dll -O2 -Wall -Wextra -ffunction-sections -fdata-sections -shared -DLUA_LOADER_STUB -DLUA_RUNTIME_DLL -Wl,--gc-sections -static-libgcc -static-libstdc++ -lshell32 -luser32 -lgdi32
g++ -std=c++17 -shared src\gui.cpp -o build\gui.dll -O2 -Wall -Wextra -static-libgcc -static-libstdc++ -mwindows -luser32 -lgdi32 -lcomctl32 -lcomdlg32 -lshell32 -lole32
g++ -std=c++17 -shared src\rsrc.cpp -o build\rsrc.dll -O2 -Wall -Wextra -static-libgcc -static-libstdc++ -luser32 -lkernel32
pause
