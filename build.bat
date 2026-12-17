@echo off
setlocal
rem Native Windows build of UnitXP_SP3.dll, mirroring the Makefile.
rem Needs Visual Studio's C++ tools (for the x86 environment), clang-cl and lld-link on PATH,
rem and the D3DX9 headers in .\d3d9x_headers (see .github\workflows\build.yml).

for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -property installationPath`) do set VS=%%i
call "%VS%\VC\Auxiliary\Build\vcvarsall.bat" x86 || exit /b 1

set MH=MinHook_134
set CXXFLAGS=--target=i686-pc-windows-msvc /O1 /MT /EHsc /W3 -Wno-microsoft-cast -Wno-unused-parameter -Wno-unused-variable -Wno-unused-function /nologo /hotpatch /arch:SSE2 /fp:precise /std:c++17 /Zc:__cplusplus /DWIN32_LEAN_AND_MEAN /D_X86_ /D_WIN32 /DNULL=0 /Z7 /GS /Gy -flto=thin -imsvc %MH%\include -imsvc d3d9x_headers

del /q *.obj *.dll *.lib *.exp *.pdb 2>nul
for %%f in (coffTimeDateStamp distanceBetween dllmain editCamera edit_CWorld_Intersect FPScap gameEvent gameQuit gameSocket inSight LuaDebug modernNameplateDistance notifyOS performanceProfiling polyfill sceneBegin_sceneEnd screenshot stb_image_write targeting timer utf8_to_utf16 Vanilla1121_functions weather worldText) do (
    clang-cl %CXXFLAGS% /c %%f.cpp /Fo%%f.obj || exit /b 1
)
for %%f in (%MH%\src\buffer %MH%\src\hook %MH%\src\trampoline %MH%\src\hde\hde32) do (
    clang-cl %CXXFLAGS% /c %%f.c /Fo%%~nf.obj || exit /b 1
)
lld-link /NOLOGO /DLL /MACHINE:X86 /OPT:REF /OPT:ICF /SAFESEH /NXCOMPAT /FUNCTIONPADMIN /DEBUG /PDB:UnitXP_SP3.pdb /ignore:4099 /OUT:UnitXP_SP3.dll *.obj user32.lib kernel32.lib gdi32.lib libcmt.lib || exit /b 1
endlocal
