param([ValidateRange(1,6)][int]$Jobs=6)
$ErrorActionPreference='Stop'
$root=Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$compat=Join-Path $root 'compat\classy'
& python (Join-Path $compat 'scripts\prepare-truekeys.py')
if ($LASTEXITCODE) { throw 'TrueKeys authored icon preparation failed' }
$flags=@("--remap-path-prefix=$root=VIctoryTrainer")
if ($env:USERPROFILE) { $flags+="--remap-path-prefix=$env:USERPROFILE=user" }
$flags+='-C','link-arg=/PDBALTPATH:%_PDB%'
$env:CARGO_ENCODED_RUSTFLAGS=$flags -join [char]0x1f
& cargo build --release --locked --manifest-path (Join-Path $compat 'third_party\truekeys\Cargo.toml') --target-dir (Join-Path $root 'build\truekeys') -p truekeys-runtime --jobs $Jobs
if ($LASTEXITCODE) { throw 'TrueKeys input adapter compilation failed' }
