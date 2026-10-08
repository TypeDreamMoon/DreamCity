#Requires -Version 7.0
$ErrorActionPreference = 'Stop'

# Read only the controller's result records and the command-line runner's actual completion summary. The editor
# echoes -TestExit on startup, so merely finding "Automation Test Queue Empty" cannot prove that tests finished.
function Get-DreamCityTestVerdict {
    [CmdletBinding()]
    param(
        [Parameter(Mandatory)]
        [int] $EditorExit,
        [AllowEmptyCollection()]
        [string[]] $Lines = @()
    )

    $Prefix = '^\s*(?:\[[^\]\r\n]*\])*\s*'
    $ResultPattern = $Prefix + 'LogAutomationController:\s+(?:Display|Error):\s+Test Completed\. Result=\{(?<State>[^}]+)\} Name=\{[^}]*\} Path=\{[^}]+\}\s*$'
    $CompletionPattern = $Prefix + 'LogAutomationCommandLine:\s+Display:\s+\.\.\.Automation Test Queue Empty (?<Count>\d+) tests performed\.\s*$'
    $Passed = 0
    $Failed = 0
    $Other = 0
    $LastResult = -1
    $CompletionLine = -1
    $Completions = [System.Collections.Generic.List[long]]::new()
    for ($Index = 0; $Index -lt $Lines.Count; ++$Index) {
        if ($Lines[$Index] -match $ResultPattern) {
            switch ($Matches.State) {
                'Success' { ++$Passed }
                'Fail' { ++$Failed }
                default { ++$Other }
            }
            $LastResult = $Index
        }
        if ($Lines[$Index] -match $CompletionPattern) {
            $Completions.Add([long] $Matches.Count)
            $CompletionLine = $Index
        }
    }

    $Reasons = [System.Collections.Generic.List[string]]::new()
    if ($EditorExit -ne 0) { $Reasons.Add("The editor exited with code $EditorExit.") }
    if ($Passed -eq 0) { $Reasons.Add('No successful test result was recorded. Check the filter and editor log.') }
    if ($Failed -gt 0) { $Reasons.Add("$Failed test(s) failed.") }
    if ($Other -gt 0) { $Reasons.Add("$Other test(s) ended without a Success or Fail result.") }
    $Completed = $Passed + $Failed + $Other
    $HasCompletion = $Completions.Count -eq 1
    $Expected = $null
    if (-not $HasCompletion) {
        $Reasons.Add('The log must contain one automation completion summary; an echoed -TestExit argument is not completion.')
    }
    else {
        $Expected = $Completions[0]
        if ($Expected -ne $Completed) {
            $Reasons.Add("The automation summary names $Expected tests, but $Completed completed result(s) were recorded.")
        }
        if ($CompletionLine -le $LastResult) { $Reasons.Add('Test results appeared after the automation completion summary.') }
    }

    [pscustomobject]@{
        Passed = $Passed
        Failed = $Failed
        Completed = $Completed
        Expected = $Expected
        HasCompletion = $HasCompletion
        Succeeded = $Reasons.Count -eq 0
        ExitCode = if ($EditorExit -ne 0) { $EditorExit } elseif ($Reasons.Count -gt 0) { 1 } else { 0 }
        Reasons = $Reasons.ToArray()
    }
}
