# SPDX-License-Identifier: GPL-3.0-or-later
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Engine,
    [Parameter(Mandatory)][string]$GameData,
    [string]$DllDirectory,
    [string]$SaveFixture,
    [switch]$OriginalVideo,
    [int[]]$Modes = @(7, 12),
    [int]$TimeoutSeconds = 600,
    [switch]$MovieAudio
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
if ($OriginalVideo) {
    'blackdahlia_original_video=true' | Add-Content -LiteralPath $config -Encoding ascii
}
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
if ($MovieAudio) {
    # SDL's disk backend captures mixer output without requiring an audio device.
    $env:SDL_AUDIODRIVER = 'disk'
    try {
        foreach ($speech in 192, 0) {
            $music = 192 - $speech
            $captureConfig = Join-Path $testDirectory "movie-speech-$speech.ini"
            $captureLog = Join-Path $testDirectory "movie-speech-$speech.log"
            $env:SDL_DISKAUDIOFILE = Join-Path $testDirectory "movie-speech-$speech.raw"
            Get-Content -LiteralPath $config | Set-Content -LiteralPath $captureConfig -Encoding ascii
            @("music_volume=$music", "speech_volume=$speech") | Add-Content -LiteralPath $captureConfig -Encoding ascii
            $null = Invoke-Engine @("--path=`"$GameData`"", '--gfx-mode=opengl', '--debuglevel=1', '--no-console',
                "--config=`"$captureConfig`"", "--savepath=`"$testDirectory`"", "--logfile=`"$captureLog`"",
                '--boot-param=179', 'blackdahlia') "movie-speech-$speech.txt"
            if (!(Select-String -LiteralPath $captureLog -Pattern 'IAVF .*JPSPINEE\.TSH completed' -Quiet)) {
                throw "The film did not finish in the audio test. Logs: $testDirectory"
            }
            $samples = [IO.File]::ReadAllBytes($env:SDL_DISKAUDIOFILE)
            if ($samples.Length -lt 4096) {
                throw "SDL did not capture the mixer output. Logs: $testDirectory"
            }
            $audible = $false
            foreach ($sample in $samples) {
                if ($sample -ne 0) {
                    $audible = $true
                    break
                }
            }
            if ($audible -ne ($speech -gt 0)) {
                throw "IAVF playback did not follow speech volume $speech with music volume $music. Logs: $testDirectory"
            }
        }
        Write-Output 'IAVF audio follows speech volume independently of music.'
    } finally {
        $env:SDL_AUDIODRIVER = 'dummy'
        $env:SDL_DISKAUDIOFILE = $null
    }
}
foreach ($mode in $Modes) {
    $log = Join-Path $testDirectory "mode-$mode.log"
    $null = Invoke-Engine @("--path=`"$GameData`"", '--gfx-mode=opengl', '--debuglevel=1', '--no-console',
        "--config=`"$config`"", "--savepath=`"$testDirectory`"", "--logfile=`"$log`"", "--boot-param=$mode", 'blackdahlia') "mode-$mode.txt"
    if (!(Select-String -LiteralPath $log -SimpleMatch '--- Log closed successfully.')) {
        throw "Incomplete log for mode $mode. Logs: $testDirectory"
    }
    if ($mode -eq 61) {
        $dreamReturn = Get-Content -LiteralPath $log -Raw
        if ($dreamReturn -notmatch '(?s)stopped D04WATER before the c30a dream return.*movie w330c\.ssk displayed.*verified the walk, pool vision and scripted return in d04a' -or
            $dreamReturn -notmatch '(?s)movie de3d4b\.ssk displayed.*stopped D04WATER before the c30b dream return.*movie cin330b1\.ssk displayed') {
            throw "D04 water did not stop at both scripted dream returns. Logs: $testDirectory"
        }
    }
    if ($mode -eq 178) {
        $inventoryEvidence = @(
            'opened the original revolver grip in the inventory',
            'opened original inventory page inv0a.pcx',
            'opened original inventory page inv0b.pcx',
            'movie inv7.smk displayed 31 frames',
            'opened original inventory page inv7a.pcx',
            'opened original inventory page inv7b.pcx',
            'opened original inventory page inv9a.pcx',
            'opened original inventory page inv11a.pcx',
            'movie inv21b1.smk displayed',
            'movie inv21b2.smk displayed',
            'opened the original P26 folding invitation',
            'movie inv28a.smk displayed 31 frames',
            'opened original inventory page inv30g.pcx',
            'movie inv33a.smk displayed',
            'movie inv33b.smk displayed',
            'opened original inventory page WMAP5A.PCX',
            'opened original inventory page inv39b.pcx',
            'opened original inventory page inv50b.pcx',
            'IAVF BDAHLIA/INVENTOR/inv18a.tsh completed',
            'verified inventory object clicks, revolver and casket pickups, and isolated page flags'
        )
        foreach ($marker in $inventoryEvidence) {
            if (!(Select-String -LiteralPath $log -SimpleMatch $marker -Quiet)) {
                throw "Inventory test did not reach '$marker'. Logs: $testDirectory"
            }
        }
    }
    if ($mode -eq 179 -and !(Select-String -LiteralPath $log -Pattern 'IAVF .*JPSPINEE\.TSH completed' -Quiet)) {
        throw "The panorama spin movie did not finish after button release. Logs: $testDirectory"
    }
    if ($mode -eq 197) {
        foreach ($detail in -1, 11) {
            if (!(Select-String -LiteralPath $log -SimpleMatch "opened inventory from P21 face 3 detail $detail" -Quiet)) {
                throw "P21 did not open the inventory from detail $detail. Logs: $testDirectory"
            }
        }
        if (@(Select-String -LiteralPath $log -SimpleMatch 'opened the original INVENTOR.PCX inventory').Count -ne 2) {
            throw "P21 did not show the inventory twice. Logs: $testDirectory"
        }
    }
    if ($mode -eq 185 -and @(Select-String -LiteralPath $log -SimpleMatch 'verified both documents inside the office cabinet').Count -ne 4) {
        throw "The cabinet and its documents did not open twice in both office variants. Logs: $testDirectory"
    }
    if ($mode -eq 186 -and !(Select-String -LiteralPath $log -SimpleMatch 'verified the original crypt object sequence' -Quiet)) {
        throw "The crypt object sequence did not finish. Logs: $testDirectory"
    }
    if ($mode -eq 207 -and !(Select-String -LiteralPath $log -SimpleMatch 'verified mouse input in C09B, C16, C16B, E09 and E12' -Quiet)) {
        throw "The room mouse regression did not reach all five scripts. Logs: $testDirectory"
    }
    if ($mode -eq 208) {
        foreach ($film in 'ms333ee', 'jp405ee', 'cin5t2ee', 'jp5l1ee1', 'jp5l1ee2', 'te3617a', 'te3617ee') {
            if (!(Select-String -LiteralPath $log -Pattern "movie $film\.ssk displayed .* completed" -Quiet)) {
                throw "The original hidden film '$film' did not complete. Logs: $testDirectory"
            }
        }
    }
    if ($mode -in 73, 209 -and !(Select-String -LiteralPath $log -Pattern 'movie cin411b\.ssk displayed 181 frames, .* completed' -Quiet)) {
        throw "The P44 solution film did not play to completion. Logs: $testDirectory"
    }
    if ($mode -eq 74) {
        $churchIntro = Get-Content -LiteralPath $log -Raw
        $churchEvidence = @(
            'movie cin413c\.ssk displayed 535 frames, [^\r\n]* completed',
            'cleared the screen for [^\r\n]*cin414a\.tsh before the picture at 11600 ms',
            'IAVF [^\r\n]*cin414a\.tsh completed \(1 segments, 968 frames\)',
            'verified E13 rune windows, goggles and dagger, and transfer to E14'
        )
        if ($churchIntro -notmatch ('(?s)' + ($churchEvidence -join '.*?'))) {
            throw "The E13 to E14 transition did not clear the old image before the audio-only intro or complete both films. Logs: $testDirectory"
        }
    }
    if ($mode -in 82, 83) {
        $twine = Get-Content -LiteralPath $log -Raw
        if ($twine -notmatch '(?s)opened the original INVENTOR\.PCX inventory.*?movie jp5t3b\.ssk displayed 237 frames, [^\r\n]* completed.*?used twine from the inventory with restored play time') {
            throw "Using twine from inventory did not complete JP5T3B with restored play time. Logs: $testDirectory"
        }
    }
    if ($mode -in 92, 211 -and !(Select-String -LiteralPath $log -Pattern 'movie jp5t3e\.ssk displayed 427 frames, .* completed' -Quiet)) {
        throw "The P59 solution film did not play to completion. Logs: $testDirectory"
    }
    if ($mode -eq 213) {
        $encounter = Get-Content -LiteralPath $log -Raw
        if ($encounter -notmatch '(?s)movie c10w14\.smk displayed 35 frames, [^\r\n]* completed.*?movie jp110e5\.ssk displayed 345 frames, [^\r\n]* completed.*?verified the direct C10B/N1 defeat') {
            throw "The direct C10B defeat did not play the walk and the loss film. Logs: $testDirectory"
        }
    }
    if ($mode -eq 215) {
        $solitaire = Get-Content -LiteralPath $log -Raw
        if ($solitaire -notmatch '(?s)opened C33A desk detail.*verified P78 masks, peg transfers, occupied holes and full pile.*restored the C33A detail after P78') {
            throw "P78 did not complete the original AGES call and restore the desk. Logs: $testDirectory"
        }
    }
    if ($mode -eq 89) {
        $phoneLog = Get-Content -LiteralPath $log -Raw
        $phoneMovies = [regex]::Matches($phoneLog, '(?i)movie (jp5l1a\.ssk|l01s2\.smk|to5l1i[cde]\.ssk) displayed [^\r\n]+ completed') |
            ForEach-Object { $_.Groups[1].Value.ToLowerInvariant() }
        $expectedPhoneMovies = 'jp5l1a.ssk,l01s2.smk,to5l1ic.ssk,to5l1ie.ssk,jp5l1a.ssk,l01s2.smk,to5l1id.ssk,to5l1ie.ssk'
        if (($phoneMovies -join ',') -ne $expectedPhoneMovies) {
            throw "The L01 approach, waiting view, call and hang-up did not play in order. Logs: $testDirectory"
        }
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
