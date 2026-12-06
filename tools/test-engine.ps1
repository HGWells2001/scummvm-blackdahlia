# SPDX-License-Identifier: GPL-3.0-or-later
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Engine,
    [Parameter(Mandatory)][string]$GameData,
    [string]$DllDirectory,
    [string]$SaveFixture,
    [int[]]$Modes = @(7, 12),
    [int]$TimeoutSeconds = 600
)
$ErrorActionPreference = 'Stop'
$Engine = (Resolve-Path -LiteralPath $Engine).Path
$GameData = (Resolve-Path -LiteralPath $GameData).Path
if ($DllDirectory) { $env:PATH = "$DllDirectory;$env:PATH" }
$env:SDL_AUDIODRIVER = 'dummy'
$testDirectory = Join-Path ([IO.Path]::GetTempPath()) ('blackdahlia-tests-' + [guid]::NewGuid().ToString('N'))
$null = New-Item -ItemType Directory -Path $testDirectory
if ($SaveFixture) {
    $fixture = Get-Item -LiteralPath $SaveFixture
    if ($fixture.PSIsContainer -or $fixture.Name -notmatch '^blackdahlia\.[0-9]{3}$') {
        throw 'Pass a blackdahlia.NNN save file produced by a diagnostic.'
    }
    Copy-Item -LiteralPath $fixture.FullName -Destination $testDirectory
}
$config = Join-Path $testDirectory 'scummvm.ini'
"[scummvm]`nenable_unsupported_game_warning=false" | Set-Content -LiteralPath $config -Encoding ascii
function Invoke-Engine([string[]]$EngineArguments, [string]$OutputName) {
    $output = Join-Path $testDirectory $OutputName
    $process = Start-Process -FilePath $Engine -ArgumentList $EngineArguments -WindowStyle Hidden -PassThru -RedirectStandardOutput $output
    # Retain the process handle so ExitCode stays available after the process exits.
    $null = $process.Handle
    if (!$process.WaitForExit($TimeoutSeconds * 1000)) {
        $process.Kill()
        $process.WaitForExit()
        throw "Engine test timed out. Logs: $testDirectory"
    }
    if ($process.ExitCode -ne 0) { throw "Engine exit $($process.ExitCode). Logs: $testDirectory" }
    return $output
}
$detection = Invoke-Engine @("--path=`"$GameData`"", '--detect') 'detection.txt'
if (!(Select-String -LiteralPath $detection -Pattern '^blackdahlia:blackdahlia')) {
    throw "Game detection failed. Logs: $testDirectory"
}
Write-Output 'Game detection passed.'
foreach ($mode in $Modes) {
    $log = Join-Path $testDirectory "mode-$mode.log"
    $null = Invoke-Engine @("--path=`"$GameData`"", '--gfx-mode=opengl', '--debuglevel=1', '--no-console',
        "--config=`"$config`"", "--savepath=`"$testDirectory`"", "--logfile=`"$log`"", "--boot-param=$mode", 'blackdahlia') "mode-$mode.txt"
    if (!(Select-String -LiteralPath $log -SimpleMatch '--- Log closed successfully.')) {
        throw "Incomplete log for mode $mode. Logs: $testDirectory"
    }
    Write-Output "Mode $mode passed."
    if ($mode -eq 20) {
        $startupLog = Join-Path $testDirectory 'saved-startup.log'
        $startup = Start-Process -FilePath $Engine -ArgumentList @(
            "--path=`"$GameData`"", '--gfx-mode=opengl', '--debuglevel=1', '--no-console',
            "--config=`"$config`"", "--savepath=`"$testDirectory`"",
            "--logfile=`"$startupLog`"", '-x77', 'blackdahlia'
        ) -WindowStyle Hidden -PassThru
        $loaded = $false
        try {
            $deadline = [DateTime]::UtcNow.AddSeconds($TimeoutSeconds)
            while (!$startup.HasExited -and [DateTime]::UtcNow -lt $deadline) {
                if ((Test-Path -LiteralPath $startupLog) -and
                    (Select-String -LiteralPath $startupLog -SimpleMatch 'C02A.AEX -> P1A/C02S1.PCX' -Quiet) -and
                    (Select-String -LiteralPath $startupLog -SimpleMatch 'loaded 3 original mouse cursors' -Quiet)) {
                    $loaded = $true
                    break
                }
                if ((Test-Path -LiteralPath $startupLog) -and
                    (Select-String -LiteralPath $startupLog -SimpleMatch 'Black Dahlia: movie ' -Quiet)) {
                    throw "Saved startup unexpectedly replayed a movie. Logs: $testDirectory"
                }
                Start-Sleep -Milliseconds 250
            }
        } finally {
            if (!$startup.HasExited) {
                $startup.Kill()
                $startup.WaitForExit()
            }
        }
        if (!$loaded) { throw "Saved startup failed. Logs: $testDirectory" }
        Write-Output 'Saved startup passed.'
    }
    if ($mode -eq 111) {
        $fireLog = Join-Path $testDirectory 'saved-fire.log'
        $started = [DateTime]::UtcNow
        $resumed = Start-Process -FilePath $Engine -ArgumentList @(
            "--path=`"$GameData`"", '--gfx-mode=opengl', '--debuglevel=1', '--no-console',
            "--config=`"$config`"", "--savepath=`"$testDirectory`"",
            "--logfile=`"$fireLog`"", '-x76', 'blackdahlia'
        ) -WindowStyle Hidden -PassThru
        try {
            $deadline = $started.AddSeconds($TimeoutSeconds)
            $expired = $false
            while (!$resumed.HasExited -and [DateTime]::UtcNow -lt $deadline) {
                if ((Test-Path -LiteralPath $fireLog) -and
                    (Select-String -LiteralPath $fireLog -Pattern 'movie l20lose.ssk displayed .* completed' -Quiet)) {
                    $expired = $true
                    break
                }
                Start-Sleep -Milliseconds 500
            }
            if (!$expired -or ([DateTime]::UtcNow - $started).TotalSeconds -lt 120 -or
                !(Select-String -LiteralPath $fireLog -SimpleMatch 'L20.AEX -> p6a/l20s2.smk' -Quiet)) {
                throw "Saved fire timer did not reach the L20 loss sequence. Logs: $testDirectory"
            }
        } finally {
            if (!$resumed.HasExited) {
                $resumed.Kill()
                $resumed.WaitForExit()
            }
        }
        Write-Output 'Saved startup and real-time L20 fire expiry passed.'
    }
}
Write-Output "Logs: $testDirectory"
