$ErrorActionPreference = 'Stop'
$toolsRoot = Split-Path -Parent $PSScriptRoot
$repoRoot = Split-Path -Parent $toolsRoot
$originalLocation = Get-Location
$originalExitCode = $global:LASTEXITCODE
$testState = @{}

function Assert-True {
    param([bool]$Condition, [string]$Message)
    if (-not $Condition) { throw $Message }
}

# Mock all external side effects; no IDF build or configuration writes.
function idf.py {
    $testState.buildArgs = @($args)
    $testState.buildLocation = (Get-Location).Path
    if ($testState.buildThrows) { throw 'mock launch failure' }
    $global:LASTEXITCODE = $testState.buildExitCode
}
function Copy-Item {
    [CmdletBinding()]
    param([string]$Path, [string]$Destination, [switch]$Force)
    $testState.copyArgs = @($Path, $Destination, $Force.IsPresent)
    if ($testState.copyFails) {
        $PSCmdlet.WriteError([System.Management.Automation.ErrorRecord]::new(
            [System.IO.IOException]::new('mock copy failure'),
            'MockCopyFailure', [System.Management.Automation.ErrorCategory]::WriteError, $Path))
    }
}
function Write-Host { $testState.messages += ($args -join ' ') }

try {
    Set-Location $PSScriptRoot
    $callerLocation = (Get-Location).Path
    foreach ($role in @('anchor', 'tag')) {
        foreach ($mode in @('success', 'native failure', 'launch failure')) {
            $testState.buildExitCode = 0
            if ($mode -eq 'native failure') { $testState.buildExitCode = 17 }
            $testState.buildThrows = $mode -eq 'launch failure'
            $caught = $null
            try { & (Join-Path $toolsRoot "build_$role.ps1") } catch { $caught = $_ }
            Assert-True (($null -ne $caught) -eq ($mode -ne 'success')) "$role $mode propagation"
            if ($mode -eq 'native failure') {
                Assert-True ($caught.ToString() -match 'exit code 17') 'Native exit code missing'
            }
            Assert-True ((Get-Location).Path -eq $callerLocation) 'Build cwd restoration'
            Assert-True ($testState.buildLocation -eq $repoRoot) 'Build cwd changed'
            $expected = @('-B', "build_$role", '-D',
                "SDKCONFIG=$(Join-Path $repoRoot "build_$role\sdkconfig")", '-D',
                "SDKCONFIG_DEFAULTS=$(Join-Path $repoRoot 'sdkconfig.defaults');$(Join-Path $repoRoot "sdkconfig.$role")", 'build')
            Assert-True (($testState.buildArgs -join '|') -eq ($expected -join '|')) 'Build CLI changed'
        }
        foreach ($fails in @($false, $true)) {
            $testState.copyFails = $fails
            $testState.messages = @()
            $caught = $null
            # Use the normal shell preference to expose nonterminating errors.
            $ErrorActionPreference = 'Continue'
            try { & (Join-Path $toolsRoot "use_${role}_config.ps1") } catch { $caught = $_ }
            finally { $ErrorActionPreference = 'Stop' }
            Assert-True (($null -ne $caught) -eq $fails) 'Copy failure propagation'
            Assert-True ((Get-Location).Path -eq $callerLocation) 'Config cwd changed'
            Assert-True ($testState.copyArgs[0] -eq (Join-Path $repoRoot "sdkconfig.$role")) 'Preset changed'
            Assert-True ($testState.copyArgs[1] -eq (Join-Path $repoRoot 'sdkconfig')) 'Destination changed'
            Assert-True $testState.copyArgs[2] 'Force missing'
            if ($fails) {
                Assert-True ($testState.messages.Count -eq 0) 'Failed copy printed success'
            } else {
                Assert-True ($testState.messages.Count -eq 1) 'Missing success message'
                Assert-True ($testState.messages[0] -eq "Applied sdkconfig.$role -> sdkconfig") 'Message changed'
            }
        }
    }
    Write-Output 'PASS: 10 mocked wrapper scenarios; CLI, failure handling, and cwd verified.'
} finally {
    Set-Location $originalLocation
    $global:LASTEXITCODE = $originalExitCode
}
