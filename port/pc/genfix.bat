@cd /d %~dp0
@call "%~dp0env.bat"
cl %FL% /O2 /MP5 /c /I..\gen6 ..\gen6\generated_unit_0010.cpp ..\gen6\generated_unit_0022.cpp ..\gen6\generated_unit_0058.cpp ..\gen6\generated_unit_0063.cpp ..\gen6\generated_unit_0064.cpp /Fob\gen.dir\Release\
lib /nologo /out:b\Release\gen.lib b\gen.dir\Release\*.obj
