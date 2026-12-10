@echo off
setlocal EnableExtensions DisableDelayedExpansion
pushd "%~dp0" || exit /b 1
set "ROOT=%CD:\=/%"
set "VT_CATALOGS=ON"
set "VT_BUILD=build"
set "VT_PACKAGE_ARGS="
if "%VT_PERSONAL%"=="1" (
  set "VT_CATALOGS=OFF"
  set "VT_BUILD=build-personal"
  set "VT_PACKAGE_ARGS=--personal"
)
where cmake >nul 2>&1 || goto missing
where py >nul 2>&1
if errorlevel 1 (set "PYTHON=python") else (set "PYTHON=py -3")
%PYTHON% -c "import sys; assert sys.version_info >= (3,9)" || goto missing
cmake -S . -B %VT_BUILD% -G "Visual Studio 17 2022" -A x64 ^
 -DSHVI_PLATFORM=win64 -DSHVI_PUBLIC_CATALOGS=%VT_CATALOGS% -DFETCHCONTENT_FULLY_DISCONNECTED=ON ^
 "-DFETCHCONTENT_SOURCE_DIR_IMGUI=%ROOT%/third_party/imgui" ^
 "-DFETCHCONTENT_SOURCE_DIR_MINHOOK=%ROOT%/third_party/minhook" ^
 "-DFETCHCONTENT_SOURCE_DIR_ZYCORE=%ROOT%/third_party/zycore" ^
 "-DFETCHCONTENT_SOURCE_DIR_ZYDIS=%ROOT%/third_party/zydis"
if errorlevel 1 goto failed
cmake --build %VT_BUILD% --config Release --target shvi_core trainer victory_density shvi_trainer_tests shvi_world_editor_tests shvi_tests --parallel 6
if errorlevel 1 goto failed
ctest --test-dir %VT_BUILD% -C Release -R "^(trainer_logic|world_editor|shvi_tests)$" --output-on-failure
if errorlevel 1 goto failed
powershell.exe -NoProfile -ExecutionPolicy Bypass -File victorytrainer\tools\build_input_adapter.ps1 -Jobs 6
if errorlevel 1 goto failed
echo Build and trainer/core/editor tests completed.
%PYTHON% victorytrainer\tools\package_standalone.py . %VT_BUILD% dist %VT_PACKAGE_ARGS%
if errorlevel 1 goto failed
if "%VT_PERSONAL%"=="1" (echo Release ZIP: dist\VIctoryTrainer 2.2.0-Personal-Test.zip) else (echo Release ZIP: dist\VIctoryTrainer 2.2.0.zip)
echo Core: build\Release\shvi_core.dll
echo Trainer: build\shvi\plugins\trainer.asi
echo Density plugin: build\shvi\plugins\victory_density.asi
if not defined VT_NO_PAUSE pause
popd
exit /b 0
:missing
echo Install Python 3.9+ with Pillow, Rust with the MSVC target, CMake 3.24+ and Visual Studio 2022 with Desktop development with C++.
:failed
echo Build or packaging failed.
if not defined VT_NO_PAUSE pause
popd
exit /b 1
