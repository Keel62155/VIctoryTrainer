@echo off
setlocal EnableExtensions DisableDelayedExpansion
pushd "%~dp0" || exit /b 1
set "ROOT=%CD:\=/%"
where cmake >nul 2>&1 || goto missing
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 ^
 -DSHVI_PLATFORM=win64 -DFETCHCONTENT_FULLY_DISCONNECTED=ON ^
 "-DFETCHCONTENT_SOURCE_DIR_IMGUI=%ROOT%/third_party/imgui" ^
 "-DFETCHCONTENT_SOURCE_DIR_MINHOOK=%ROOT%/third_party/minhook" ^
 "-DFETCHCONTENT_SOURCE_DIR_ZYCORE=%ROOT%/third_party/zycore" ^
 "-DFETCHCONTENT_SOURCE_DIR_ZYDIS=%ROOT%/third_party/zydis"
if errorlevel 1 goto failed
cmake --build build --config Release --target shvi_core trainer victory_density shvi_trainer_tests --parallel 3
if errorlevel 1 goto failed
ctest --test-dir build -C Release -R "^trainer_logic$" --output-on-failure
if errorlevel 1 goto failed
echo Build and trainer logic tests completed.
echo Core: build\Release\shvi_core.dll
echo Trainer: build\shvi\plugins\trainer.asi
echo Density plugin: build\shvi\plugins\victory_density.asi
popd
exit /b 0
:missing
echo Install CMake 3.24 or newer and Visual Studio 2022 with Desktop development with C++.
:failed
popd
exit /b 1
