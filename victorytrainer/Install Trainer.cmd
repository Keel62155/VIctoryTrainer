@echo off
setlocal EnableExtensions DisableDelayedExpansion
set "TRAINER_INSTALL_SOURCE=%~dp0"
set "TRAINER_INSTALL_PROFILE=%~1"
set "TRAINER_INSTALL_RUNTIME=%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe"
"%TRAINER_INSTALL_RUNTIME%" -NoLogo -NoProfile -NonInteractive -Command ^
  "$ErrorActionPreference = 'Stop';" ^
  "function CheckPath($path) {" ^
  "  for ($dir = [IO.DirectoryInfo]::new($path); $null -ne $dir; $dir = $dir.Parent) {" ^
  "    $item = Get-Item -LiteralPath $dir.FullName -Force -ErrorAction SilentlyContinue;" ^
  "    if ($item -and ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)) { throw ('Linked paths are unsupported: ' + $dir.FullName) };" ^
  "    if (Test-Path -LiteralPath (Join-Path $dir.FullName 'game_scarlett_master.exe') -PathType Leaf) { throw 'Choose a trainer profile outside the GTA VI game folder.' }" ^
  "  }" ^
  "};" ^
  "function FileDigest($path) {" ^
  "  $reader = [IO.File]::OpenRead($path);" ^
  "  $sha = [Security.Cryptography.SHA256]::Create();" ^
  "  try { return [Convert]::ToBase64String($sha.ComputeHash($reader)) }" ^
  "  finally { $reader.Dispose(); $sha.Dispose() }" ^
  "};" ^
  "try {" ^
  "  $files = [ordered]@{'shvi_core.dll'='shvi\shvi_core.dll'; 'trainer_vehicle_catalog.txt'='shvi\trainer_vehicle_catalog.txt'; '1794606036.json'='shvi\natives\1794606036.json'; 'trainer.asi'='shvi\plugins\trainer.asi'};" ^
  "  foreach ($name in $files.Keys) {" ^
  "    if (!(Test-Path -LiteralPath (Join-Path $env:TRAINER_INSTALL_SOURCE $name) -PathType Leaf)) { throw ('Missing ' + $name + '. Extract the full ZIP and run this installer beside the four trainer files.') }" ^
  "  };" ^
  "  $profile = $env:TRAINER_INSTALL_PROFILE;" ^
  "  if (!$profile) { $profile = $env:VICTORY_SCRIPTHOOK_DIR };" ^
  "  if (!$profile) { $profile = Join-Path $env:LOCALAPPDATA 'VIctoryTrainer' };" ^
  "  $profile = [IO.Path]::GetFullPath($profile);" ^
  "  if ($profile -eq [IO.Path]::GetPathRoot($profile)) { throw 'Choose a trainer profile folder, not a drive root.' };" ^
  "  foreach ($path in @($profile, (Join-Path $profile 'trainer-backups')) + @($files.Values | ForEach-Object { Join-Path $profile $_ })) {" ^
  "    CheckPath $path" ^
  "  };" ^
  "  [void][IO.Directory]::CreateDirectory($profile);" ^
  "  $lockPath = Join-Path $profile '.trainer-install.lock';" ^
  "  CheckPath $lockPath;" ^
  "  $lock = [IO.FileStream]::new($lockPath, [IO.FileMode]::CreateNew, [IO.FileAccess]::Write, [IO.FileShare]::None, 1, [IO.FileOptions]::DeleteOnClose);" ^
  "  $backup = Join-Path $profile ('trainer-backups\before-install-' + [Guid]::NewGuid().ToString('N'));" ^
  "  $done = @();" ^
  "  try {" ^
  "    foreach ($name in $files.Keys) {" ^
  "      $dest = Join-Path $profile $files[$name];" ^
  "      $src = Join-Path $env:TRAINER_INSTALL_SOURCE $name;" ^
  "      $existed = [IO.File]::Exists($dest);" ^
  "      if ($existed -and (FileDigest $src) -eq (FileDigest $dest)) { continue };" ^
  "      [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($dest));" ^
  "      $temp = Join-Path ([IO.Path]::GetDirectoryName($dest)) ('.trainer-' + [Guid]::NewGuid().ToString('N') + '.tmp');" ^
  "      $saved = Join-Path $backup $files[$name];" ^
  "      try {" ^
  "        [IO.File]::Copy($src, $temp);" ^
  "        if ($existed) {" ^
  "          [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($saved));" ^
  "          [IO.File]::Replace($temp, $dest, $saved)" ^
  "        } else { [IO.File]::Move($temp, $dest) };" ^
  "        $done += @{Dest=$dest; Saved=$saved; Existed=$existed}" ^
  "      } finally { if ([IO.File]::Exists($temp)) { [IO.File]::Delete($temp) } }" ^
  "    }" ^
  "  } catch {" ^
  "    for ($i=$done.Count-1; $i -ge 0; $i--) {" ^
  "      $file=$done[$i];" ^
  "      try {" ^
  "        if ($file.Existed) { [IO.File]::Copy($file.Saved, $file.Dest, $true) }" ^
  "        else { [IO.File]::Delete($file.Dest) }" ^
  "      } catch { Write-Warning ('Could not restore ' + $file.Dest) }" ^
  "    };" ^
  "    throw" ^
  "  } finally { $lock.Dispose() };" ^
  "  Write-Host ('Trainer installed in ' + $profile);" ^
  "  if ([IO.Directory]::Exists($backup)) { Write-Host ('Previous files backed up to ' + $backup) };" ^
  "  Write-Host 'VIctoryTrainer 2.1.5';" ^
  "  Write-Host ('In Classy use Play with VIctoryTrainer, or set VICTORY_SCRIPTHOOK_DIR in your launcher to ' + $profile);" ^
  "  Write-Host 'Enable VICTORY_SCRIPTHOOK=1. For vehicle spawning set SHVI_EXPERIMENTAL_VEHICLE=1.';" ^
  "  Write-Host 'Start offline Story Mode and press F4.';" ^
  "} catch { [Console]::Error.WriteLine('Trainer install failed: ' + $_.Exception.Message); exit 1 }"
set "result=%errorlevel%"
if not "%TRAINER_INSTALL_NO_PAUSE%"=="1" pause
exit /b %result%
