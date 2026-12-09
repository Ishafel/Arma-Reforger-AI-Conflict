[CmdletBinding(PositionalBinding = $false)]
param(
    [Parameter(Mandatory = $true)]
    [ValidateSet('Server', 'Client', 'Frontend')]
    [string]$Role,

    [Parameter(Mandatory = $true)]
    [ValidateNotNullOrEmpty()]
    [string]$Variant,

    [ValidateSet('Standard', 'CoopUS', 'CoopUSSR')]
    [string]$MatchMode = 'Standard',

    [ValidateSet('Easy', 'Medium', 'Hard')]
    [string]$Difficulty = 'Easy',
    [string]$RepositoryRoot,
    [string]$ServerRoot = 'C:\Program Files (x86)\Steam\steamapps\common\Arma Reforger Server',
    [string]$GameRoot = 'C:\Program Files (x86)\Steam\steamapps\common\Arma Reforger',
    [string]$RhsAddonsRoot,
    [ValidateNotNullOrEmpty()]
    [string]$BotAddonRoot,
    [string]$ProfileRoot,
    [string]$ServerProfileRoot,
    [switch]$UseRetailClient,
    [switch]$ClientLogStats,
    [string]$RemoteReadinessProbe,
    [string]$ExpectedSourceCommit,
    [string]$LoadoutLibraryPath,
    [string]$PersistentLoadoutLibraryPath,
    [switch]$IsolatedLoadoutLibrary,
    [string]$ClientAddress = '127.0.0.1',
    [ValidateRange(1, 65535)]
    [int]$ServerPort = 2001,
    [ValidateRange(1, 1800)]
    [int]$ReadyTimeoutSeconds = 300,
    [AllowEmptyString()]
    [string]$AICommanderMode = 'BOTH',
    [switch]$UseDefaultAICommanderMode,
    [string[]]$AdditionalArguments = @(),
    [switch]$DryRun
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

# Локальные Play/Host используют обычный игровой binary. Client остаётся
# direct-connect к Diag server с обязательным readiness gate.
if ($Role -eq 'Frontend') {
    foreach ($connectionParameter in @('ClientAddress','ServerPort','ServerProfileRoot','RemoteReadinessProbe','ExpectedSourceCommit')) {
        if ($PSBoundParameters.ContainsKey($connectionParameter)) {
            throw "[FRONTEND_CONNECTION_PARAMETER] Frontend не подключается к серверу: параметр -$connectionParameter относится к Client."
        }
    }
    if ('-world' -in $AdditionalArguments) { throw '[FRONTEND_WORLD_PARAMETER] Frontend запускает главное меню; -world не допускается.' }
}

if (-not $RepositoryRoot) {
    $RepositoryRoot = Split-Path -Parent $PSScriptRoot
}
. (Join-Path $PSScriptRoot 'AICF_Scenarios.ps1')
. (Join-Path $PSScriptRoot 'AICF_LoadoutLibrary.ps1')
$scenarioCatalog = Get-AICFScenarioCatalog
$scenarioPlan = Resolve-AICFScenario -Catalog $scenarioCatalog -Variant $Variant -MatchMode $MatchMode -Difficulty $Difficulty
$MatchMode = $scenarioPlan.matchMode
if ($BotAddonRoot -and ($Role -eq 'Frontend' -or $scenarioPlan.baseVariant -cne 'Stock')) {
    throw '-BotAddonRoot доступен для Stock в ролях Server и Client.'
}
if ($BotAddonRoot -and $RemoteReadinessProbe) {
    throw '-BotAddonRoot требует локальную проверку графа сервера через -ServerProfileRoot.'
}

function Resolve-AICFExistingDirectory {
    param(
        [Parameter(Mandatory = $true)]
        [string]$Path,
        [Parameter(Mandatory = $true)]
        [string]$Description
    )

    if (-not (Test-Path -LiteralPath $Path -PathType Container)) {
        throw "$Description не найден: $Path"
    }

    return (Resolve-Path -LiteralPath $Path).ProviderPath
}

function Resolve-AICFExistingFile {
    param(
        [Parameter(Mandatory = $true)]
        [string]$Path,
        [Parameter(Mandatory = $true)]
        [string]$Description
    )

    if (-not (Test-Path -LiteralPath $Path -PathType Leaf)) {
        throw "$Description не найден: $Path"
    }

    return (Resolve-Path -LiteralPath $Path).ProviderPath
}

function Resolve-AICFUnresolvedPath {
    param(
        [Parameter(Mandatory = $true)]
        [string]$Path
    )

    return $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Path)
}

function Assert-AICFAddonProjectGuid {
    param([string]$Root, [string]$ExpectedGuid)
    $descriptor = Resolve-AICFExistingFile -Path (Join-Path $Root 'addon.gproj') -Description 'Addon descriptor'
    $contents = Get-Content -LiteralPath $descriptor -Raw
    if ($contents -notmatch ('(?m)^\s*GUID\s+"{0}"\s*$' -f $ExpectedGuid)) {
        throw "В $descriptor ожидался GUID $ExpectedGuid."
    }
}

function Test-AICFChildPath {
    param(
        [Parameter(Mandatory = $true)]
        [string]$Candidate,
        [Parameter(Mandatory = $true)]
        [string]$Parent
    )

    $normalizedParent = $Parent.TrimEnd('\', '/') + [System.IO.Path]::DirectorySeparatorChar
    return $Candidate.Equals($Parent, [System.StringComparison]::OrdinalIgnoreCase) -or
        $Candidate.StartsWith($normalizedParent, [System.StringComparison]::OrdinalIgnoreCase)
}

function Assert-AICFPathCanJoinAddonsDir {
    param(
        [Parameter(Mandatory = $true)]
        [string]$Path,
        [Parameter(Mandatory = $true)]
        [string]$Description
    )

    if ($Path.Contains(',')) {
        throw "$Description содержит запятую и не может быть однозначно передан в -addonsDir: $Path"
    }

    if ($Path.Contains("`r") -or $Path.Contains("`n")) {
        throw "$Description содержит перевод строки: $Path"
    }
}

function Test-AICFContainsOrdinalIgnoreCase {
    param(
        [Parameter(Mandatory = $true)]
        [string]$Text,
        [Parameter(Mandatory = $true)]
        [string]$Expected
    )

    return $Text.IndexOf($Expected, [System.StringComparison]::OrdinalIgnoreCase) -ge 0
}

function Get-AICFLatestConsoleLog {
    param(
        [Parameter(Mandatory = $true)]
        [string]$ProfilePath
    )

    $logsRoot = Join-Path $ProfilePath 'logs'
    if (-not (Test-Path -LiteralPath $logsRoot -PathType Container)) {
        return $null
    }

    return Get-ChildItem -LiteralPath $logsRoot -File -Recurse -Filter 'console.log' |
        Sort-Object LastWriteTimeUtc -Descending |
        Select-Object -First 1
}

function Read-AICFConsoleSnapshot {
    param([Parameter(Mandatory = $true)][string]$Path)

    # Native log продолжает расти. Получаем один UTF-8 string, разрешая
    # engine writer держать файл открытым; provider chunks не становятся array.
    $stream = [IO.File]::Open($Path, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::ReadWrite)
    $reader = [IO.StreamReader]::new($stream, [Text.Encoding]::UTF8)
    try { return $reader.ReadToEnd() }
    finally { $reader.Dispose() }
}

function Get-AICFLocalServerProcess {
    param(
        [Parameter(Mandatory = $true)]
        [int]$Port,
        [Parameter(Mandatory = $true)]
        [string]$ExpectedProfilePath
    )

    $endpoints = @(Get-NetUDPEndpoint -LocalPort $Port -ErrorAction SilentlyContinue)
    foreach ($endpoint in $endpoints) {
        $process = Get-Process -Id $endpoint.OwningProcess -ErrorAction SilentlyContinue
        if (-not $process -or $process.ProcessName -notmatch '^ArmaReforgerServer') {
            continue
        }

        try {
            $processInfo = Get-CimInstance Win32_Process -Filter "ProcessId = $($process.Id)" -ErrorAction Stop
            if ($processInfo.CommandLine -and
                -not (Test-AICFContainsOrdinalIgnoreCase $processInfo.CommandLine $ExpectedProfilePath)) {
                continue
            }
        }
        catch {
            # Exact CLI is independently verified from the fresh server log below.
        }

        return $process
    }

    return $null
}

function Wait-AICFServerReady {
    param(
        [Parameter(Mandatory = $true)]
        [string]$ProfilePath,
        [Parameter(Mandatory = $true)]
        [string[]]$RequiredCliFragments,
        [Parameter(Mandatory = $true)]
        [int]$Port,
        [Parameter(Mandatory = $true)]
        [int]$TimeoutSeconds,
        [object[]]$RequiredResourceDatabases = @()
    )

    $deadline = [DateTime]::UtcNow.AddSeconds($TimeoutSeconds)
    $lastState = 'console.log ещё не создан'

    while ([DateTime]::UtcNow -lt $deadline) {
        $log = Get-AICFLatestConsoleLog -ProfilePath $ProfilePath
        if (-not $log) {
            Start-Sleep -Milliseconds 1000
            continue
        }

        $logText = Read-AICFConsoleSnapshot -Path $log.FullName
        $cliLine = @($logText -split "`r?`n" | Where-Object { $_ -match 'CLI Params:' } | Select-Object -First 1)
        if ($cliLine.Count -eq 0) {
            $lastState = "CLI Params ещё не появился в $($log.FullName)"
            Start-Sleep -Milliseconds 1000
            continue
        }

        foreach ($fragment in $RequiredCliFragments) {
            if (-not (Test-AICFContainsOrdinalIgnoreCase $cliLine[0] $fragment)) {
                throw "Server CLI validation failed: отсутствует точный фрагмент '$fragment'. Строка: $($cliLine[0])"
            }
        }

        if (-not (Test-AICFContainsOrdinalIgnoreCase $logText '[AICF][STAGE1][INFO][ROSTER_READY]')) {
            $lastState = "CLI Params подтверждён, ожидается ROSTER_READY в $($log.FullName)"
            Start-Sleep -Milliseconds 1000
            continue
        }

        if ($RequiredResourceDatabases.Count -gt 0) {
            $resourceLog = $logText.Replace('/', '\')
            foreach ($database in $RequiredResourceDatabases) {
                $databasePath = $database.path.Replace('/', '\')
                $loadedDatabase = 'ResourceDB: loading cache \([^\r\n]* path={0}\)' -f [regex]::Escape($databasePath)
                if ($resourceLog -notmatch $loadedDatabase) {
                    throw "Server ResourceDB validation failed: к ROSTER_READY нет записи о загрузке $databasePath."
                }
            }
        }

        $process = Get-AICFLocalServerProcess -Port $Port -ExpectedProfilePath $ProfilePath
        if (-not $process) {
            $lastState = "ROSTER_READY найден, но живой ArmaReforgerServer process на UDP $Port не найден"
            Start-Sleep -Milliseconds 1000
            continue
        }

        return [pscustomobject]@{
            LogPath = $log.FullName
            ProcessId = $process.Id
        }
    }

    throw "Server readiness timeout через $TimeoutSeconds секунд: $lastState"
}

function Wait-AICFNewClientProcess {
    param(
        [int[]]$ExistingProcessIds,
        [Parameter(Mandatory = $true)]
        [string]$ExpectedProfilePath,
        [ValidateRange(1, 60)]
        [int]$TimeoutSeconds = 15
    )

    $deadline = [DateTime]::UtcNow.AddSeconds($TimeoutSeconds)
    while ([DateTime]::UtcNow -lt $deadline) {
        $newProcesses = @(Get-Process -Name 'ArmaReforgerSteamDiag','ArmaReforgerSteam' -ErrorAction SilentlyContinue |
            Where-Object { $ExistingProcessIds -notcontains $_.Id })
        foreach ($process in $newProcesses) {
            try {
                $processInfo = Get-CimInstance Win32_Process -Filter "ProcessId = $($process.Id)" -ErrorAction Stop
                if ($processInfo.CommandLine -and
                    (Test-AICFContainsOrdinalIgnoreCase $processInfo.CommandLine $ExpectedProfilePath)) {
                    return $process
                }
            }
            catch {
                # A single new process is still identity-safe relative to the pre-launch snapshot.
            }
        }

        if ($newProcesses.Count -eq 1) {
            return $newProcesses[0]
        }

        Start-Sleep -Milliseconds 250
    }

    return $null
}

function Assert-AICFResourceDatabases {
    param([object[]]$Databases)

    foreach ($database in $Databases) {
        if (-not $database.exists -or $database.bytes -le 0) {
            throw "Source resource database отсутствует или пуста: $($database.path). Выполни терминальный Workbench Validate/Compile для выбранного проекта и повтори запуск."
        }
    }
}

$repositoryPath = Resolve-AICFExistingDirectory -Path $RepositoryRoot -Description 'Repository root'
$botAddonPath = $null
$botAddonsDirectory = $null
$botProjects = [ordered]@{}
if ($BotAddonRoot) {
    $botAddonPath = Resolve-AICFExistingDirectory -Path $BotAddonRoot -Description 'AIConflictAI source addon root'
    $botAddonsDirectory = Split-Path -Parent $botAddonPath
    Assert-AICFPathCanJoinAddonsDir -Path $botAddonsDirectory -Description 'AIConflictAI addons directory'
    $botProjects['AC41A68E73B56D09'] = $botAddonPath
    $botProjects['BBA5C274D8270549'] = Join-Path $repositoryPath 'AIConflictAICAI'
    foreach ($addon in $botProjects.GetEnumerator()) {
        Assert-AICFAddonProjectGuid -Root $addon.Value -ExpectedGuid $addon.Key
    }
}
$serverRootPath = $null
if ($Role -ne 'Frontend') {
    $serverRootPath = Resolve-AICFExistingDirectory -Path $ServerRoot -Description 'Arma Reforger Server root'
}
$gameRootPath = $null
if ($Role -ne 'Server') {
    $gameRootPath = Resolve-AICFExistingDirectory -Path $GameRoot -Description 'Arma Reforger game root'
}

$rhsRootPath = $null
if ($scenarioPlan.externalAddons -or ($Role -eq 'Frontend' -and $RhsAddonsRoot)) {
    if (-not $RhsAddonsRoot) {
        $rhsCandidates = [System.Collections.Generic.List[string]]::new()
        $documentsRoot = [Environment]::GetFolderPath('MyDocuments')
        if ($documentsRoot) {
            $rhsCandidates.Add((Join-Path $documentsRoot 'My Games\ArmaReforger\addons'))
        }
        if ($env:OneDrive -and (Test-Path -LiteralPath $env:OneDrive -PathType Container)) {
            foreach ($oneDriveChild in Get-ChildItem -LiteralPath $env:OneDrive -Directory -ErrorAction SilentlyContinue) {
                $rhsCandidates.Add((Join-Path $oneDriveChild.FullName 'My Games\ArmaReforger\addons'))
            }
        }

        $resolvedRhsCandidates = @($rhsCandidates | Where-Object { Test-Path -LiteralPath $_ -PathType Container } | Select-Object -First 1)
        if ($resolvedRhsCandidates.Count -eq 0) {
            throw 'RHS addons root не найден автоматически; укажи -RhsAddonsRoot явно.'
        }
        $RhsAddonsRoot = $resolvedRhsCandidates[0]
    }
    $rhsRootPath = Resolve-AICFExistingDirectory -Path $RhsAddonsRoot -Description 'RHS addons root'
}

foreach ($pathCheck in @(
    @{ Path = $repositoryPath; Description = 'Repository root' }
)) {
    Assert-AICFPathCanJoinAddonsDir -Path $pathCheck.Path -Description $pathCheck.Description
}
if ($serverRootPath) {
    Assert-AICFPathCanJoinAddonsDir -Path $serverRootPath -Description 'Arma Reforger Server root'
}
if ($gameRootPath) {
    Assert-AICFPathCanJoinAddonsDir -Path $gameRootPath -Description 'Arma Reforger game root'
}
if ($rhsRootPath) {
    Assert-AICFPathCanJoinAddonsDir -Path $rhsRootPath -Description 'RHS addons root'
}

if ($UseDefaultAICommanderMode -and $PSBoundParameters.ContainsKey('AICommanderMode')) {
    throw 'Нельзя одновременно задавать -UseDefaultAICommanderMode и -AICommanderMode.'
}
if ($MatchMode -ne 'Standard') {
    if ($PSBoundParameters.ContainsKey('AICommanderMode') -and $AICommanderMode -cne $scenarioPlan.commander) {
        throw "$MatchMode требует AICommanderMode $($scenarioPlan.commander): сторона $($scenarioPlan.playerSide) принадлежит игрокам."
    }
    $AICommanderMode = $scenarioPlan.commander
}

$managedArguments = @(
    '-gproj', '-server', '-MissionHeader', '-worldSystemsConfig', '-client',
    '-addonsDir', '-addons', '-profile', '-backendFreshSession',
    '-aicfAICommanderMode', '-aicfScenarioVariant', '-aicfMatchMode', '-aicfDifficulty', '-maxFPS', '-logStats'
)
foreach ($argument in $AdditionalArguments) {
    if ($managedArguments -contains $argument) {
        throw "AdditionalArguments не может переопределять управляемый параметр $argument."
    }
}

$projectRelativePath = $scenarioPlan.project.Replace('/', [IO.Path]::DirectorySeparatorChar)
$scenario = $scenarioPlan.scenario
$missionHeader = $scenarioPlan.missionHeader
$addonIds = $scenarioPlan.addonIds
if ($botAddonPath) {
    $addonIds = (@($addonIds) + @($botProjects.Keys)) -join ','
}
$profileVariant = $scenarioPlan.profileSuffix
$projectPath = Resolve-AICFExistingFile -Path (Join-Path $repositoryPath $projectRelativePath) -Description "$Variant gproj"
$executable = $null
$addonsDirectories = @($repositoryPath)
if ($botAddonsDirectory -and $botAddonsDirectory -ne $repositoryPath) {
    $addonsDirectories += $botAddonsDirectory
}
$sourceAddonsDirectories = $addonsDirectories
if ($Role -eq 'Server') {
    $executable = Resolve-AICFExistingFile -Path (Join-Path $serverRootPath 'ArmaReforgerServerDiag.exe') -Description 'Diag server executable'
    $addonsDirectories += (Join-Path $serverRootPath 'addons')
}
else {
    $clientBinary = if ($Role -eq 'Frontend' -or $UseRetailClient) { 'ArmaReforgerSteam.exe' } else { 'ArmaReforgerSteamDiag.exe' }
    $executable = Resolve-AICFExistingFile -Path (Join-Path $gameRootPath $clientBinary) -Description 'Client executable'
    $addonsDirectories += (Join-Path $gameRootPath 'addons')
}
if ($rhsRootPath) {
    $addonsDirectories += $rhsRootPath
}
$addonsDir = $addonsDirectories -join ','

# Source-копия без индексов может стартовать как server, но client не разрешит
# MissionHeader/world GUID. DryRun остаётся доступен для подготовки Workbench.
$localProjects = [ordered]@{}
foreach ($project in $scenarioCatalog.localProjects.PSObject.Properties) {
    $localProjects[$project.Name] = Join-Path $repositoryPath $project.Value
}
foreach ($addon in $botProjects.GetEnumerator()) {
    $localProjects[$addon.Key] = $addon.Value
}
$resourceDatabases = @(
    foreach ($addonId in $addonIds.Split(',')) {
        if (-not $localProjects.Contains($addonId)) { continue }
        $databasePath = Join-Path $localProjects[$addonId] 'resourceDatabase.rdb'
        $databaseFile = Get-Item -LiteralPath $databasePath -ErrorAction SilentlyContinue
        $databaseBytes = 0
        $databaseHash = $null
        if ($databaseFile -and -not $databaseFile.PSIsContainer) {
            $databaseBytes = $databaseFile.Length
            $databaseHash = (Get-FileHash -LiteralPath $databasePath -Algorithm SHA256).Hash
        }
        [pscustomobject]@{ addonId = $addonId; path = $databasePath; exists = ($null -ne $databaseHash); bytes = $databaseBytes; sha256 = $databaseHash }
    }
)

if (-not $ProfileRoot) {
    $localAppData = [Environment]::GetFolderPath('LocalApplicationData')
    if (-not $localAppData) {
        throw 'Не удалось определить LocalApplicationData для fresh runtime profile.'
    }

    $stamp = Get-Date -Format 'yyyyMMdd-HHmmss-fff'
    $ProfileRoot = Join-Path $localAppData "AICF\$Role$profileVariant-$stamp"
}
$profilePath = Resolve-AICFUnresolvedPath -Path $ProfileRoot
if (Test-AICFChildPath -Candidate $profilePath -Parent $repositoryPath) {
    throw "Runtime profile нельзя создавать внутри репозитория: $profilePath"
}
if (Test-Path -LiteralPath $profilePath) {
    throw "Runtime profile уже существует; укажи новый путь: $profilePath"
}

# Перенос только библиотеки рецептов; campaign bindings в новый матч не входят.
$loadoutFiles = @()
$loadoutLibrarySource = $null
$persistentLoadoutPath = $null
$legacyPersonalPath = $null
if ($PersistentLoadoutLibraryPath -and ($Role -eq 'Client' -or $IsolatedLoadoutLibrary)) {
    throw 'Persistent loadout library requires Server/Frontend and cannot be combined with IsolatedLoadoutLibrary.'
}
if ($Role -eq 'Frontend' -and -not $IsolatedLoadoutLibrary -and -not $PersistentLoadoutLibraryPath) {
    $PersistentLoadoutLibraryPath = Join-Path ([Environment]::GetFolderPath('LocalApplicationData')) 'AICF/LoadoutLibrary'
}
if ($PersistentLoadoutLibraryPath) {
    $persistentLoadoutPath = Resolve-AICFUnresolvedPath -Path $PersistentLoadoutLibraryPath
    if ((Test-AICFChildPath -Candidate $persistentLoadoutPath -Parent $repositoryPath) -or
        (Test-AICFChildPath -Candidate $persistentLoadoutPath -Parent $profilePath) -or
        (Test-AICFChildPath -Candidate $profilePath -Parent $persistentLoadoutPath)) {
        throw 'Persistent library must be outside the repository and the fresh runtime profile.'
    }
    $null = Get-AICFLoadoutLibraryFiles -Path $persistentLoadoutPath
    $null = Get-AICFPersonalLoadoutFiles -Path (Join-Path $persistentLoadoutPath 'personal')
    if ($Role -eq 'Frontend') {
        $legacyPersonalPath = Join-Path ([Environment]::GetFolderPath('MyDocuments')) 'My Games/ArmaReforger/profile/AICF_PersonalLoadouts'
        $null = Get-AICFPersonalLoadoutFiles -Path $legacyPersonalPath
    }
}
# Первый локальный запуск переносит прежнюю штатную библиотеку копированием.
# Наличие любого canonical поколения (включая tombstone) запрещает повторный импорт.
if ($Role -eq 'Frontend' -and $persistentLoadoutPath -and -not $LoadoutLibraryPath -and
    @(Get-AICFLoadoutLibraryFiles -Path $persistentLoadoutPath).Count -eq 0) {
    $legacyLoadoutPath = Join-Path ([Environment]::GetFolderPath('MyDocuments')) 'My Games/ArmaReforger/profile/AICF_Loadouts'
    if (Test-Path -LiteralPath $legacyLoadoutPath -PathType Container) { $LoadoutLibraryPath = $legacyLoadoutPath }
}
if ($LoadoutLibraryPath) {
    if ($Role -eq 'Client') { throw '-LoadoutLibraryPath поддерживается только для Server/Frontend.' }
    $loadoutLibrarySource = Resolve-AICFExistingDirectory -Path $LoadoutLibraryPath -Description 'Loadout library'
    $loadoutFiles = @(Get-ChildItem -LiteralPath $loadoutLibrarySource -File | Where-Object {
        $_.Name -cmatch '^template_(0|[1-9][0-9]{0,2})(?:_([01]))?\.json$' -and [int]$Matches[1] -lt 256
    } | Sort-Object Name)
    foreach ($loadoutFile in $loadoutFiles) {
        $loadoutMaxBytes = 24576
        if ($loadoutFile.Name -cmatch '^template_[0-9]+_[01]\.json$') { $loadoutMaxBytes = 600000 }
        if ($loadoutFile.Length -gt $loadoutMaxBytes -or ($loadoutFile.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
            throw "Недопустимый файл библиотеки: $($loadoutFile.FullName)"
        }
    }
}

$nativeArguments = @('-gproj', $projectPath)
if ($Role -eq 'Server') {
    $nativeArguments += @(
        '-server', $scenario,
        '-MissionHeader', $missionHeader,
        '-worldSystemsConfig', 'Configs/Systems/ConflictSystems.conf'
    )
}
elseif ($Role -eq 'Client') {
    $clientTarget = $ClientAddress
    if ($ClientAddress -match '^(\[[^\]]+\]|[^:]+):(\d+)$') {
        if ([int]$Matches[2] -ne $ServerPort) {
            throw 'Порт в ClientAddress должен совпадать с ServerPort, который проверяет readiness сервера.'
        }
    }
    elseif ($ServerPort -ne 2001) {
        if ($ClientAddress.Contains(':') -and -not $ClientAddress.StartsWith('[')) {
            $clientTarget = "[$ClientAddress]"
        }
        $clientTarget = "${clientTarget}:$ServerPort"
    }
    $nativeArguments += @('-client', $clientTarget)
}
$nativeArguments += @(
    '-addonsDir', $addonsDir,
    '-addons', $addonIds,
    '-profile', $profilePath,
    '-backendFreshSession'
)
if ($Role -eq 'Server') {
    if (-not $UseDefaultAICommanderMode) {
        $nativeArguments += @('-aicfAICommanderMode', $AICommanderMode)
    }
    $nativeArguments += $scenarioPlan.selectionArguments
    if ($BotAddonRoot) {
        $nativeArguments += @('-aicfBotGraph', 'on')
    }
    $nativeArguments += @('-maxFPS', '60', '-logStats', '10000')
}
if ($ClientLogStats) {
    if ($Role -ne 'Client') { throw 'ClientLogStats требует Role Client.' }
    $nativeArguments += @('-logStats', '10000')
}
if (@($AdditionalArguments).Count -gt 0) {
    $nativeArguments += $AdditionalArguments
}

$manifest = [ordered]@{
    difficulty = $Difficulty
    schema = 1
    role = $Role
    variant = $Variant
    baseVariant = $scenarioPlan.baseVariant
    matchMode = $MatchMode
    playerSide = $scenarioPlan.playerSide
    scenario = $scenario
    executable = $executable
    profile = $profilePath
    addonsDir = $addonsDir
    arguments = @($nativeArguments)
    loadoutLibrarySource = $loadoutLibrarySource
    persistentLoadoutLibrary = $persistentLoadoutPath
    personalLibrarySource = $legacyPersonalPath
    resourceDatabases = $resourceDatabases
    loadoutLibraryFiles = @($loadoutFiles | ForEach-Object {
        [ordered]@{ name = $_.Name; sha256 = (Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash }
    })
}
if ($botAddonPath) {
    $manifest.botAddonRoot = $botAddonPath
    $manifest.addonIds = @($addonIds.Split(','))
    $manifest.addonDirectories = @($addonsDirectories)
}
$manifestJson = $manifest | ConvertTo-Json -Depth 4 -Compress
Write-Output "[AICF][RUNTIME_LAUNCHER][PLAN] role=$Role variant=$Variant profile=$profilePath argument_count=$($nativeArguments.Count)"
Write-Output "AICF_RUNTIME_PROFILE=$profilePath"
Write-Output "AICF_RUNTIME_MANIFEST_JSON=$manifestJson"

if ($DryRun) {
    Write-Output '[AICF][RUNTIME_LAUNCHER][RESULT][PASS] mode=DRY_RUN'
    exit 0
}

Assert-AICFResourceDatabases -Databases $resourceDatabases

$loadoutLibraryLease = $null
if ($persistentLoadoutPath) {
    $loadoutLibraryLease = Mount-AICFLoadoutLibrary -LibraryPath $persistentLoadoutPath -ProfilePath $profilePath -ImportFiles $loadoutFiles -LegacyPersonalPath $legacyPersonalPath
}
elseif ($loadoutFiles.Count -gt 0) {
    $loadoutDestination = Join-Path $profilePath 'profile\AICF_Loadouts'
    New-Item -ItemType Directory -Path $loadoutDestination -Force | Out-Null
    foreach ($loadoutFile in $loadoutFiles) {
        Copy-Item -LiteralPath $loadoutFile.FullName -Destination (Join-Path $loadoutDestination $loadoutFile.Name)
    }
}

if ($Role -eq 'Client' -and $RemoteReadinessProbe) {
    if (-not $ExpectedSourceCommit -or $ExpectedSourceCommit -notmatch '^[a-f0-9]{40}$') { throw 'Remote readiness requires exact source commit' }
    $probe = Resolve-AICFExistingFile -Path $RemoteReadinessProbe -Description 'Remote readiness probe'
    $ready = & $probe -Address $ClientAddress -Port $ServerPort -ExpectedSourceCommit $ExpectedSourceCommit
    $age = [DateTimeOffset]::UtcNow.ToUnixTimeSeconds() - [double]$ready.observed_at
    if ($ready.ok -isnot [bool] -or $ready.ok -ne $true -or [double]::IsNaN($age) -or [double]::IsInfinity($age) -or $ready.commit -ne $ExpectedSourceCommit -or $ready.address -ne $ClientAddress -or $ready.port -ne $ServerPort -or $ready.process_id -le 0 -or $age -lt -5 -or $age -gt 30) { throw 'Invalid or stale remote readiness evidence' }
    Write-Output "[AICF][RUNTIME_LAUNCHER][REMOTE_SERVER_READY] process_id=$($ready.process_id) commit=$($ready.commit) log=$($ready.log)"
}
elseif ($Role -eq 'Client') {
    if (-not $ServerProfileRoot) {
        throw 'Для Client обязателен -ServerProfileRoot: launcher проверяет server CLI, process и ROSTER_READY до подключения.'
    }

    $serverProfilePath = Resolve-AICFExistingDirectory -Path $ServerProfileRoot -Description 'Server profile root'
    $serverAddonsDirectories = $sourceAddonsDirectories + (Join-Path $serverRootPath 'addons')
    if ($rhsRootPath) {
        $serverAddonsDirectories += $rhsRootPath
    }
    $serverAddonsDir = $serverAddonsDirectories -join ','
    $requiredCliFragments = @(
        "-gproj $projectPath",
        "-server $scenario",
        "-MissionHeader $missionHeader",
        "-addonsDir $serverAddonsDir -addons $addonIds ",
        "-profile $serverProfilePath"
    )
    # Native targets are shared by mode/difficulty and full/North selections.
    for ($index = 0; $index -lt $scenarioPlan.selectionArguments.Count; $index += 2) {
        $requiredCliFragments += ($scenarioPlan.selectionArguments[$index] + ' ' + $scenarioPlan.selectionArguments[$index + 1] + ' ')
    }
    $requiredResourceDatabases = @($resourceDatabases | Where-Object { $botProjects.Contains($_.addonId) })
    $ready = Wait-AICFServerReady `
        -ProfilePath $serverProfilePath `
        -RequiredCliFragments $requiredCliFragments `
        -Port $ServerPort `
        -TimeoutSeconds $ReadyTimeoutSeconds `
        -RequiredResourceDatabases $requiredResourceDatabases
    Write-Output "[AICF][RUNTIME_LAUNCHER][SERVER_READY] process_id=$($ready.ProcessId) port=$ServerPort log=$($ready.LogPath)"
}

$existingClientProcessIds = @()
if ($Role -ne 'Server') {
    $existingClientProcessIds = @(Get-Process -Name 'ArmaReforgerSteamDiag','ArmaReforgerSteam' -ErrorAction SilentlyContinue |
        Select-Object -ExpandProperty Id)
}

try {
& $executable @nativeArguments
$lastExitCodeVariable = Get-Variable -Name LASTEXITCODE -ErrorAction SilentlyContinue
$nativeExitCode = $null
$exitCodeSource = 'NATIVE'
if ($Role -ne 'Server') {
    $clientProcess = Wait-AICFNewClientProcess `
        -ExistingProcessIds $existingClientProcessIds `
        -ExpectedProfilePath $profilePath
    if ($clientProcess) {
        Write-Output "[AICF][RUNTIME_LAUNCHER][PROCESS_STARTED] role=$Role process_id=$($clientProcess.Id) profile=$profilePath"
        $null = $clientProcess.Handle
        $clientProcess.WaitForExit()
        $clientProcess.Refresh()
        try {
            $nativeExitCode = $clientProcess.ExitCode
        }
        catch {
            $nativeExitCode = $null
        }
        if ($null -eq $nativeExitCode) {
            if ($Role -eq 'Frontend') { throw 'Frontend native exit code unavailable; результат не считается успешным.' }
            $nativeExitCode = 0
            $exitCodeSource = 'PROCESS_OBSERVED_NO_NATIVE_CODE'
        }
        else {
            $exitCodeSource = 'PROCESS_API'
        }
    }
    elseif ($Role -eq 'Frontend') {
        throw "Frontend process was not observed with profile $profilePath; native exit не подтверждён."
    }
    elseif ($lastExitCodeVariable) {
        $nativeExitCode = [int]$lastExitCodeVariable.Value
    }
    else {
        throw "$Role invocation returned without LASTEXITCODE and no new process matched profile $profilePath."
    }
}
elseif ($lastExitCodeVariable) {
    $nativeExitCode = [int]$lastExitCodeVariable.Value
}
else {
    throw 'Server process returned without LASTEXITCODE.'
}
Write-Output "[AICF][RUNTIME_LAUNCHER][EXIT] role=$Role variant=$Variant exit_code=$nativeExitCode exit_code_source=$exitCodeSource profile=$profilePath"
}
finally {
    if ($loadoutLibraryLease) { $loadoutLibraryLease.Dispose() }
}
exit $nativeExitCode
