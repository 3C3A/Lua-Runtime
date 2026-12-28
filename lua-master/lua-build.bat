@echo off
gcc -std=c11 -O2 -I"lua-master" -c "lua-master\onelua.c" -o "..\o\lua.o"
exit

