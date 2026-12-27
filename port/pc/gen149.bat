@cd /d %~dp0
@call "%~dp0env.bat"
cl %FL% /Od /c /I..\gen6 ..\gen6\generated_unit_0149.cpp /Fob\gen.dir\Release\generated_unit_0149.obj
lib /nologo /out:b\Release\gen.lib b\gen.dir\Release\*.obj
