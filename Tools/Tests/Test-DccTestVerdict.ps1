#Requires -Version 7.0
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version 3.0

. (Join-Path (Split-Path -Parent $PSScriptRoot) 'TestVerdict.ps1')

$Pass = 'LogAutomationController: Display: Test Completed. Result={Success} Name={One} Path={DreamCity.One}'
$SecondPass = '[2026.10.08-10.00.00:001][ 42]LogAutomationController: Display: Test Completed. Result={Success} Name={Two} Path={DreamCity.Two}'
$Fail = 'LogAutomationController: Error: Test Completed. Result={Fail} Name={Two} Path={DreamCity.Two}'
$Done = 'LogAutomationCommandLine: Display: ...Automation Test Queue Empty 1 tests performed.'
$TwoDone = '[2026.10.08-10.00.00:002][ 43]LogAutomationCommandLine: Display: ...Automation Test Queue Empty 2 tests performed.'
$Cases = @(
    @{ Name = 'valid success'; Lines = @($Pass, $Done); EditorExit = 0; Exit = 0; Passed = 1; Failed = 0 }
    @{ Name = 'timestamped results and summary'; Lines = @($Pass, $SecondPass, $TwoDone); EditorExit = 0; Exit = 0; Passed = 2; Failed = 0 }
    @{ Name = 'crash after a pass'; Lines = @($Pass, 'LogWindows: Error: Fatal error!'); EditorExit = 3; Exit = 3; Passed = 1; Failed = 0 }
    @{ Name = 'crash after completed tests'; Lines = @($Pass, $Done); EditorExit = 3; Exit = 3; Passed = 1; Failed = 0 }
    @{ Name = 'no tests'; Lines = @(); EditorExit = 0; Exit = 1; Passed = 0; Failed = 0 }
    @{ Name = 'empty queue'; Lines = @('LogAutomationCommandLine: Display: ...Automation Test Queue Empty 0 tests performed.'); EditorExit = 0; Exit = 1; Passed = 0; Failed = 0 }
    @{ Name = 'failed test despite exit zero'; Lines = @($Pass, $Fail, $TwoDone); EditorExit = 0; Exit = 1; Passed = 1; Failed = 1 }
    @{ Name = 'incomplete run despite exit zero'; Lines = @($Pass); EditorExit = 0; Exit = 1; Passed = 1; Failed = 0 }
    @{ Name = 'TestExit command-line echo'; Lines = @('LogInit: Command Line: -TestExit="Automation Test Queue Empty"', $Pass); EditorExit = 0; Exit = 1; Passed = 1; Failed = 0 }
    @{ Name = 'completion text embedded in another log'; Lines = @($Pass, "LogInit: Command Line: $Done"); EditorExit = 0; Exit = 1; Passed = 1; Failed = 0 }
    @{ Name = 'success text embedded in another log'; Lines = @("LogInit: Command Line: $Pass", $Done); EditorExit = 0; Exit = 1; Passed = 0; Failed = 0 }
    @{ Name = 'missing result'; Lines = @($Pass, $TwoDone); EditorExit = 0; Exit = 1; Passed = 1; Failed = 0 }
    @{ Name = 'result after completion'; Lines = @($Done, $Pass); EditorExit = 0; Exit = 1; Passed = 1; Failed = 0 }
    @{ Name = 'multiple completion summaries'; Lines = @($Pass, $Done, $Done); EditorExit = 0; Exit = 1; Passed = 1; Failed = 0 }
    @{ Name = 'non-success result'; Lines = @($Pass, $Fail.Replace('Result={Fail}', 'Result={NotRun}'), $TwoDone); EditorExit = 0; Exit = 1; Passed = 1; Failed = 0 }
)
foreach ($Case in $Cases) {
    $Verdict = Get-DreamCityTestVerdict -EditorExit $Case.EditorExit -Lines $Case.Lines
    if ($Verdict.ExitCode -ne $Case.Exit -or $Verdict.Passed -ne $Case.Passed -or $Verdict.Failed -ne $Case.Failed -or $Verdict.Succeeded -ne ($Case.Exit -eq 0)) {
        throw "$($Case.Name): unexpected verdict $($Verdict | ConvertTo-Json -Compress)"
    }
    if (-not $Verdict.Succeeded -and $Verdict.Reasons.Count -eq 0) { throw "$($Case.Name): a failed verdict needs a reason" }
    Write-Output "PASS $($Case.Name)"
}
Write-Output "$($Cases.Count) dcc test-verdict regressions passed."
