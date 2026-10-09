#Requires -Version 7.0
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version 3.0

. (Join-Path (Split-Path -Parent $PSScriptRoot) 'EditorHolders.ps1')

$Root = [System.IO.Path]::GetFullPath([System.IO.Path]::Combine([System.IO.Path]::GetTempPath(), 'DreamCityHost'))
$UProject = [System.IO.Path]::Combine($Root, 'DreamCityTestHost.uproject')
$Engine = [System.IO.Path]::GetFullPath([System.IO.Path]::Combine([System.IO.Path]::GetTempPath(), 'UE', 'Engine', 'Binaries', 'Win64'))
$Sibling = $Root + '2'

$NoCim = { throw [System.TypeInitializationException]::new('Microsoft.Management.Infrastructure.Native.ApplicationMethods', $null) }
$None = { @() }
function New-Cim([int] $Id, [string] $CommandLine) { [pscustomobject]@{ ProcessId = $Id; CommandLine = $CommandLine } }
function New-Editor([int] $Id, [string[]] $Files) {
    [pscustomobject]@{ Id = $Id; Modules = @($Files | ForEach-Object { [pscustomobject]@{ FileName = $_ } }) }
}
function New-Hidden([int] $Id) {
    $Process = [pscustomobject]@{ Id = $Id }
    $Process | Add-Member -MemberType ScriptProperty -Name Modules -Value { throw [System.ComponentModel.Win32Exception]::new(5) }
    $Process
}
$Plugin = [System.IO.Path]::Combine($Root, 'Plugins', 'DreamCity', 'Binaries', 'Win64', 'UnrealEditor-DreamCityEditor.dll')
$EngineModule = [System.IO.Path]::Combine($Engine, 'UnrealEditor-Core.dll')

$Cases = @(
    @{ Name = 'CIM finds the editor by its command line'; Cim = { @((New-Cim 10 "UnrealEditor.exe `"$UProject`" -log"), (New-Cim 11 'UnrealEditor.exe Other.uproject')) }; Processes = $None
       Method = 'CIM'; Holders = @(10); Unchecked = @() }
    @{ Name = 'CIM with no editor on the project'; Cim = { @(New-Cim 11 'UnrealEditor.exe Other.uproject') }; Processes = $None
       Method = 'CIM'; Holders = @(); Unchecked = @() }
    @{ Name = 'CIM editor without a readable command line'; Cim = { @(New-Cim 12 $null) }; Processes = $None
       Method = 'CIM'; Holders = @(); Unchecked = @() }
    @{ Name = 'without CIM, an editor holding a project DLL'; Cim = $NoCim; Processes = { @(New-Editor 20 @($EngineModule, $Plugin)) }
       Method = 'Modules'; Holders = @(20); Unchecked = @() }
    @{ Name = 'without CIM, an editor on another project'; Cim = $NoCim; Processes = { @(New-Editor 21 @($EngineModule)) }
       Method = 'Modules'; Holders = @(); Unchecked = @() }
    @{ Name = 'without CIM, a sibling directory sharing the prefix'; Cim = $NoCim
       Processes = { @(New-Editor 22 @([System.IO.Path]::Combine($Sibling, 'Binaries', 'Win64', 'UnrealEditor-DreamCityTestHost.dll'))) }
       Method = 'Modules'; Holders = @(); Unchecked = @() }
    @{ Name = 'without CIM, modules that cannot be read'; Cim = $NoCim; Processes = { @((New-Hidden 23), (New-Editor 24 @($Plugin))) }
       Method = 'Modules'; Holders = @(24); Unchecked = @(23) }
    @{ Name = 'without CIM or editors'; Cim = $NoCim; Processes = $None
       Method = 'Modules'; Holders = @(); Unchecked = @() }
)
foreach ($Case in $Cases) {
    $Found = Get-DreamCityEditorHolders -UProject $UProject -QueryCim $Case.Cim -QueryProcesses $Case.Processes
    $Same = $Found.Method -eq $Case.Method -and (@($Found.Holders) -join ',') -eq (@($Case.Holders) -join ',') -and
        (@($Found.Unchecked) -join ',') -eq (@($Case.Unchecked) -join ',')
    if (-not $Same) { throw "$($Case.Name): unexpected result $($Found | ConvertTo-Json -Compress)" }
    if ($Case.Method -eq 'Modules' -and -not $Found.CimError) { throw "$($Case.Name): the CIM failure must be kept" }
    Write-Output "PASS $($Case.Name)"
}

# The real queries, whichever this machine can use, answer without throwing.
$Real = Get-DreamCityEditorHolders -UProject $UProject
if ($Real.Method -notin @('CIM', 'Modules')) { throw "the real query answered $($Real | ConvertTo-Json -Compress)" }
Write-Output "PASS the real query answers by $($Real.Method)"
Write-Output "$($Cases.Count + 1) dcc editor-holder regressions passed."
