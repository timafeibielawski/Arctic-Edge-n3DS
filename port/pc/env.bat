@call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
@set P=..\ref\p3p
@set FL=/nologo /std:c++20 /MD /Zc:preprocessor /utf-8 /FIshim.h /W0 /bigobj /EHsc /DPSPRECOMP_AOT_PRODUCTION_FASTPATHS=1 /DPSPRECOMP_NO_FRONTIER_DIAGNOSTICS=1 /DPSPRECOMP_AOT_ASSUME_NO_WRITE_WATCH=1 /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS /DNDEBUG /I. /I%P%\core\include /I%P%\recomp\PSPRecomp\include /I%P%\profiles\p3p\config /I%P%\third_party\atrac3plus\include /I%P%\platform\pc
