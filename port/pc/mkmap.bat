@cd /d %~dp0
@call "%~dp0env.bat"
@if not exist o mkdir o
cl %FL% /O2 /MP /DP3P3DS_USER_HEAP_BASE=0x08AB9500u /D__builtin_memcpy=memcpy /D__builtin_memset=memset /I..\port ..\port\pc_main.cpp ..\port\motorstorm_hle.cpp ..\port\motorstorm_atrac.cpp /Foo\ /Fearctic.exe /link /STACK:67108864 /MAP:arctic.map b\Release\gen.lib b\Release\core.lib winmm.lib psapi.lib
