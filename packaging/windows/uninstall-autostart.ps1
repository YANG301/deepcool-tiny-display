# SPDX-License-Identifier: MIT
#Requires -RunAsAdministrator
[CmdletBinding()]
param(
    [string]$TaskName = ''
)

$ErrorActionPreference = 'Stop'
$task = if ([string]::IsNullOrWhiteSpace($TaskName)) {
    'DeepCool Tiny Display - ' + [Security.Principal.WindowsIdentity]::GetCurrent().User.Value
} else {
    $TaskName
}
if (Get-ScheduledTask -TaskName $task -ErrorAction SilentlyContinue) {
    Unregister-ScheduledTask -TaskName $task -Confirm:$false
}
