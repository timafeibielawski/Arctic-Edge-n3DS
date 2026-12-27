@cd /d %~dp0
@call "%~dp0env.bat"
@if not exist tg mkdir tg
cl %FL% /O2 /MP /D__builtin_memcpy=memcpy /D__builtin_memset=memset ..\ref\p3p\tests\test_ge_geometry.cpp ..\ref\p3p\core\src\ge\geometry.cpp /Fotg\ /Fetg\test_geo.exe /link b\Release\core.lib
@if errorlevel 1 exit /b 1
tg\test_geo.exe
@echo test exit %ERRORLEVEL%
