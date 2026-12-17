# SPDX-License-Identifier: MIT
#Requires -RunAsAdministrator
[CmdletBinding()]
param(
    [string]$Exe = (Join-Path $PSScriptRoot '..\..\build\deepcool-tiny-display.exe'),
    [string]$TaskName = '',
    [ValidateRange(500,60000)][int]$Interval = 2000,
    [ValidateRange(0,199)][int]$Alarm = 90,
    [switch]$Fahrenheit,
    [switch]$AgTwoDigit,
    [ValidatePattern('^(0x)?0{0,3}[12348]$')][string]$DevicePid
)

$ErrorActionPreference = 'Stop'
$path = (Resolve-Path -LiteralPath $Exe).Path
if (-not (Test-Path -LiteralPath $path -PathType Leaf)) { throw 'Expected a built executable.' }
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
Register-ScheduledTask -TaskName $task -Action $action -Trigger $trigger -Principal $principal -Settings $settings -Force
