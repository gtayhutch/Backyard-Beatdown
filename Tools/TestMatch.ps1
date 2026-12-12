param(
    [string]$UnrealRoot = 'C:\Program Files\Epic Games\UE_5.8',
    [string]$GameExecutable,
    [string]$MatchMap,
    [switch]$Solo,
    [switch]$Combo,
    [int]$Port = 17880,
    [int]$LagMs = 0,
    [int]$LossPercent = 0
)

$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
if (!$MatchMap) {
    $engineConfig = Join-Path $projectRoot 'Config\DefaultEngine.ini'
    $configuredMap = Select-String -LiteralPath $engineConfig -Pattern '^GameDefaultMap=([^\.]+)' |
        Select-Object -First 1
    if (!$configuredMap) {
        throw 'Set GameDefaultMap in Config\DefaultEngine.ini or pass -MatchMap.'
    }
    $MatchMap = $configuredMap.Matches[0].Groups[1].Value
}
$logFolder = Join-Path $projectRoot ('Saved\MatchTests\' + [Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $logFolder | Out-Null

$launchArgs = @()
if ($GameExecutable) {
    $exe = (Resolve-Path -LiteralPath $GameExecutable).Path
    $executableName = [IO.Path]::GetFileNameWithoutExtension($exe)
    $packagedGame = Join-Path (Split-Path -Parent $exe) "$executableName\Binaries\Win64\$executableName.exe"
    if (Test-Path -LiteralPath $packagedGame) {
        $exe = $packagedGame
    }
} else {
    $exe = Join-Path $UnrealRoot 'Engine\Binaries\Win64\UnrealEditor.exe'
    $project = Join-Path $projectRoot 'BackyardBeatdown.uproject'
    $launchArgs += ('"{0}"' -f $project)
    $launchArgs += '-game'
}

$smokeFlag = if ($Solo) { '-BackyardPracticeSmoke' } else { '-BackyardSmoke' }
$common = @('-Windowed', '-NullRHI', '-NoSound', '-NoSplash', '-Unattended', '-NoCrashReports',
    $smokeFlag, '-NoLoadingScreen', '-NoLiveCoding', '-MULTIHOME=127.0.0.1',
    "-PktLag=$LagMs", "-PktLoss=$LossPercent")
if ($Combo) {
    $common += '-BackyardComboSmoke'
}
$hostLog = Join-Path $logFolder 'Host.log'
$clientLog = Join-Path $logFolder 'Client.log'

function Start-TestGame([string]$Travel, [string]$LogPath, [string[]]$TailArgs) {
    $arguments = $launchArgs + @($Travel) + $common + @('-abslog="{0}"' -f $LogPath) + $TailArgs
    Start-Process -FilePath $exe -ArgumentList ($arguments -join ' ') -WindowStyle Hidden -PassThru
}

function Has-Marker([string]$LogPath, [string]$Marker) {
    (Test-Path -LiteralPath $LogPath) -and
        (Select-String -LiteralPath $LogPath -SimpleMatch $Marker -Quiet)
}

try {
    if ($Solo) {
        $soloArgs = @()
        $expectedArena = 'ConstructionYard'
        if ($MatchMap -eq '/Game/Maps/Warehouse') {
            $MatchMap = '/Game/Maps/ConstructionYard'
            $soloArgs += '-BackyardPracticeWarehouse'
            $expectedArena = 'Warehouse'
        }
        $hostGame = Start-TestGame $MatchMap $hostLog $soloArgs
        $deadline = [DateTime]::UtcNow.AddSeconds(60)
        $soloComplete = if ($Combo) { 'BACKYARD_COMBO_SMOKE_OK Slot=0' } else { 'BACKYARD_PRACTICE_OK Rematch=2' }
        while (!(Has-Marker $hostLog $soloComplete)) {
            if ($hostGame.HasExited -or [DateTime]::UtcNow -gt $deadline) {
                throw "Solo Practice failed to complete $soloComplete."
            }
            Start-Sleep -Milliseconds 350
        }
        if ($Combo) {
            "PASS. Solo Practice confirmed all three routes and stopped blocked, missed, and late follow-ups. Logs: $logFolder"
            return
        }
        foreach ($marker in @('BACKYARD_STARTUP_OK Logo Warning Title Join Back',
            "Backyard solo fighters Player=2 CPU=3 Arena=$expectedArena",
            'Strike=1 Target=0 Outcome=blocked', 'Strike=1 Target=0 Outcome=hit',
            'Strike=0 Target=1 Outcome=hit', 'Backyard practice player dodged',
            'Backyard Knockdown Slot=1', 'Backyard GetUp Slot=1')) {
            if (!(Has-Marker $hostLog $marker)) {
                throw "Missing practice event $marker"
            }
        }
        $dodges = Select-String -LiteralPath $hostLog -Pattern 'Backyard Dodge Slot=0 Direction=\d+ Travel=([0-9.]+)'
        if (!($dodges | Where-Object { [double]$_.Matches[0].Groups[1].Value -ge 85 })) {
            throw 'The practice player did not move at least 85 cm during a dodge.'
        }
        "PASS. Solo Practice completed a round, rematched, and paused and resumed. Logs: $logFolder"
        return
    }

    $hostGame = Start-TestGame ("${MatchMap}?listen") $hostLog @("-port=$Port")
    $deadline = [DateTime]::UtcNow.AddSeconds(55)
    while (!(Has-Marker $hostLog "listening on port $Port")) {
        if ($hostGame.HasExited -or [DateTime]::UtcNow -gt $deadline) {
            throw 'The listen server did not start.'
        }
        Start-Sleep -Milliseconds 350
    }
    $clientGame = Start-TestGame "127.0.0.1:$Port" $clientLog @()

    $deadline = [DateTime]::UtcNow.AddSeconds(40)
    if ($Combo) {
        while (!(Has-Marker $hostLog 'BACKYARD_COMBO_SMOKE_OK Slot=0') -or
            !(Has-Marker $clientLog 'BACKYARD_COMBO_SMOKE_OK Slot=1')) {
            if ($hostGame.HasExited -or $clientGame.HasExited -or [DateTime]::UtcNow -gt $deadline) {
                throw 'The networked combo results did not agree on both clients.'
            }
            Start-Sleep -Milliseconds 350
        }
        "PASS. The remote fighter landed three routes, and both players saw matching damage and block or miss feedback. Logs: $logFolder"
        return
    }
    while (!(Has-Marker $hostLog 'BACKYARD_SMOKE_OK Slot=0 Rematch=2') -or
        !(Has-Marker $clientLog 'BACKYARD_SMOKE_OK Slot=1 Rematch=2') -or
        !(Has-Marker $hostLog 'BACKYARD_COMBAT_SMOKE_OK Slot=0 Kick Counter') -or
        !(Has-Marker $clientLog 'BACKYARD_COMBAT_SMOKE_OK Slot=1 Kick Counter')) {
        if ($hostGame.HasExited -or $clientGame.HasExited -or [DateTime]::UtcNow -gt $deadline) {
            throw 'One or both players failed to confirm the round, rematch, kick, and counter.'
        }
        Start-Sleep -Milliseconds 350
    }

    foreach ($marker in @('Outcome=miss', 'Outcome=blocked Health=83', 'Strike=1 Target=0 Outcome=hit Health=88',
        'Backyard fighter confirmed Slot=0 Fighter=2', 'Backyard fighter confirmed Slot=1 Fighter=3',
        'Backyard Round=1 Phase=1', 'Backyard Round=1 Phase=2',
        'Backyard kick contact Slot=0', 'Backyard counter started Slot=1')) {
        if (!(Has-Marker $hostLog $marker)) {
            throw "Missing server event $marker"
        }
    }
    if (!(Has-Marker $clientLog 'Backyard Dodge replicated to client')) {
        throw 'The client did not observe the dodge.'
    }
    "PASS. Two networked players selected fighters, completed a round, and landed a kick and counter in the rematch. Logs: $logFolder"
} finally {
    foreach ($game in @($clientGame, $hostGame)) {
        if ($game -and !$game.HasExited) {
            Stop-Process -Id $game.Id
        }
    }
    if ($hostLog -or $clientLog) {
        "Match test logs: $logFolder"
    }
}
