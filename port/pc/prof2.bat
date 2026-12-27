@cd /d %~dp0
@call "%~dp0env.bat"
@if not exist op mkdir op
lib /nologo /out:op\gen.lib op\gen\*.obj
cl %FL% /O2 /MP /DARCTIC_PROFILE /DP3P3DS_USER_HEAP_BASE=0x08AB9500u /D__builtin_memcpy=memcpy /D__builtin_memset=memset /I..\port ..\port\pc_main.cpp ..\port\motorstorm_hle.cpp ..\port\motorstorm_atrac.cpp /Foop\ /Fearctic-prof.exe /link /STACK:67108864 op\gen.lib b\Release\core.lib winmm.lib psapi.lib
