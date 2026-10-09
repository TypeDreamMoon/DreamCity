#Requires -Version 7.0
$ErrorActionPreference = 'Stop'

# The editors that have the host project open: a build cannot replace the plugin DLLs they hold, and a second editor on
# the same project fights the first. Win32_Process gives each editor's command line, which names the .uproject. CIM is
# not always there -- in a shell that cannot load WMI's native client, Get-CimInstance throws while its type is
# initialized, which no -ErrorAction catches -- so without it an editor holds the project when it has loaded a module
# from inside the project's directory: the very DLLs a build replaces. A process whose modules cannot be read is
# reported as unchecked rather than taken for either.
function Get-DreamCityEditorHolders {
    [CmdletBinding()]
    param(
        [Parameter(Mandatory)]
        [string] $UProject,

        # What CIM and the process list return; the tests give their own.
        [scriptblock] $QueryCim = { Get-CimInstance Win32_Process -Filter "Name LIKE 'UnrealEditor%'" -ErrorAction Stop },
        [scriptblock] $QueryProcesses = { Get-Process -Name 'UnrealEditor*' -ErrorAction SilentlyContinue }
    )

    $FullProject = [System.IO.Path]::GetFullPath($UProject)
    $Holders = [System.Collections.Generic.List[int]]::new()
    $Unchecked = [System.Collections.Generic.List[int]]::new()
    $CimError = $null
    try {
        foreach ($Process in @(& $QueryCim)) {
            if ($Process.CommandLine -and $Process.CommandLine.IndexOf($FullProject, [System.StringComparison]::OrdinalIgnoreCase) -ge 0) {
                $Holders.Add([int] $Process.ProcessId)
            }
        }
        return [pscustomobject]@{ Method = 'CIM'; Holders = $Holders.ToArray(); Unchecked = $Unchecked.ToArray(); CimError = $null }
    }
    catch {
        $CimError = $_.Exception.Message
        $Holders.Clear()
    }

    # The directory with its separator, so a sibling such as <Host>2 does not count as inside <Host>.
    $Directory = [System.IO.Path]::TrimEndingDirectorySeparator([System.IO.Path]::GetDirectoryName($FullProject)) + [System.IO.Path]::DirectorySeparatorChar
    foreach ($Process in @(& $QueryProcesses)) {
        $Files = $null
        try {
            $Files = @($Process.Modules | ForEach-Object { $_.FileName })
        }
        catch {
            $Unchecked.Add([int] $Process.Id)
            continue
        }
        if (@($Files | Where-Object { $_ -and ([string] $_).StartsWith($Directory, [System.StringComparison]::OrdinalIgnoreCase) }).Count -gt 0) {
            $Holders.Add([int] $Process.Id)
        }
    }
    [pscustomobject]@{ Method = 'Modules'; Holders = $Holders.ToArray(); Unchecked = $Unchecked.ToArray(); CimError = $CimError }
}
