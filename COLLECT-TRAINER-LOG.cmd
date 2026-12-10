@echo off
setlocal EnableExtensions DisableDelayedExpansion
set "VT_LOG=%~1"
if not "%~1"=="" set "VT_LOG=%~1"
set "VT_REPORT=%~dp0VIctoryTrainer-diagnostics.txt"
if not defined VT_LOG set /p "VT_LOG=Enter the profile shvi.log path: "
if not exist "%VT_LOG%" (
  echo Trainer log not found: "%VT_LOG%"
  pause
  exit /b 1
)
powershell.exe -NoProfile -Command "$ErrorActionPreference='Stop'; $lines=Get-Content -LiteralPath $env:VT_LOG; $head=$lines | Where-Object { $_ -match 'resource bridge|resource callback|resource interpreter|title TLS array|VIctoryTrainer 2\.2\.0|Freecam|Character switch|native .*faulted|online guard|game-ready gate|tick after script_call' } | Select-Object -Last 300; $report=@('=== Relevant diagnostic lines ===') + @($head) + @('=== Last 200 lines ===') + @($lines | Select-Object -Last 200); $report | Set-Content -LiteralPath $env:VT_REPORT -Encoding UTF8; try { Get-Content -LiteralPath $env:VT_REPORT -Raw | Set-Clipboard } catch {}; Write-Host ('Saved: '+$env:VT_REPORT)"
if errorlevel 1 (
  echo Log collection failed. Read the original log manually.
  pause
  exit /b 1
)
echo Attach VIctoryTrainer-diagnostics.txt to the chat, or paste the clipboard contents.
pause
