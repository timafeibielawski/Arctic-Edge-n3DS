@cd /d %~dp0
@call "%~dp0env.bat"
@if not exist op mkdir op
@if not exist op\gen mkdir op\gen
@for %%f in (..\genp6\generated_*.cpp) do @if not "%%~nf"=="generated_unit_0149" @echo %%f>>op\list.rsp
cl %FL% /Od /c /I..\genp6 ..\genp6\generated_unit_0149.cpp /Foop\gen\generated_unit_0149.obj
cl %FL% /O1 /Ob1 /MP24 /c /I..\genp6 @op\list.rsp /Foop\gen\
@call "%~dp0prof2.bat"
