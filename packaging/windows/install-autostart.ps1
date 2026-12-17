# SPDX-License-Identifier: MIT
#Requires -RunAsAdministrator
[CmdletBinding()]
param(
    [string]$Exe = '',
    [string]$TaskName = '',
    [ValidateRange(500,60000)][int]$Interval = 2000,
    [ValidateRange(0,199)][int]$Alarm = 90,
    [switch]$Fahrenheit,
    [switch]$AgTwoDigit,
    [ValidatePattern('^(0x)?0{0,3}[12348]$')][string]$DevicePid,
    [switch]$NoStart
)

$ErrorActionPreference = 'Stop'
if ([string]::IsNullOrWhiteSpace($Exe)) {
    $candidates = @(
        (Join-Path $PSScriptRoot 'deepcool-tiny-display.exe'),
        (Join-Path $PSScriptRoot '..\..\build\deepcool-tiny-display.exe')
    )
    foreach ($c in $candidates) {
        if (Test-Path -LiteralPath $c -PathType Leaf) {
            $Exe = $c
            break
        }
    }
    if ([string]::IsNullOrWhiteSpace($Exe)) {
        throw 'deepcool-tiny-display.exe not found next to this script or in build\. Pass -Exe explicitly.'
    }
}

$path = (Resolve-Path -LiteralPath $Exe).Path
if (-not (Test-Path -LiteralPath $path -PathType Leaf)) { throw 'Expected a built executable.' }

$pawnio = Get-Service -Name 'PawnIO' -ErrorAction SilentlyContinue
if (-not $pawnio) {
    Write-Warning 'PawnIO driver service was not detected. Install PawnIO from https://pawnio.eu/ so Windows can read CPU temperatures.'
}

$identity = [Security.Principal.WindowsIdentity]::GetCurrent()
$task = if ([string]::IsNullOrWhiteSpace($TaskName)) {
    'DeepCool Tiny Display - ' + $identity.User.Value
} else {
    $TaskName
}
$options = "--interval $Interval --alarm $Alarm"
if ($Fahrenheit) { $options += ' --fahrenheit' }
if ($AgTwoDigit -or ($DevicePid -and $DevicePid -match '8$')) {
    if ($Fahrenheit -or ($DevicePid -and $DevicePid -notmatch '8$')) {
        throw 'Two-digit AG displays (PID 0008) require Celsius.'
    }
    if ($AgTwoDigit) { $options += ' --ag-2digit' }
}
if ($DevicePid) { $options += " --pid $DevicePid" }
$action = New-ScheduledTaskAction -Execute $path -Argument $options -WorkingDirectory (Split-Path -Parent $path)
$trigger = New-ScheduledTaskTrigger -AtLogOn -User $identity.Name
$principal = New-ScheduledTaskPrincipal -UserId $identity.Name -LogonType Interactive -RunLevel Highest
$settings = New-ScheduledTaskSettingsSet `
    -ExecutionTimeLimit ([TimeSpan]::Zero) `
    -MultipleInstances IgnoreNew `
    -AllowStartIfOnBatteries `
    -DontStopIfGoingOnBatteries `
    -RestartCount 3 `
    -RestartInterval (New-TimeSpan -Minutes 1)
Register-ScheduledTask -TaskName $task -Action $action -Trigger $trigger -Principal $principal -Settings $settings -Force | Out-Null
Write-Host "Installed autostart task '$task' -> $path"
if (-not $NoStart) {
    Start-ScheduledTask -TaskName $task
    Write-Host "Started '$task'. Check status anytime with: & '$path' --status"
}
