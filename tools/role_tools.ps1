function Invoke-RoleBuild {
    param([ValidateSet('anchor', 'tag')][string]$Role)

    $repoRoot = Split-Path -Parent $PSScriptRoot
    $buildDir = "build_$Role"
    $sdkconfig = Join-Path $repoRoot "$buildDir\sdkconfig"
    $baseDefaults = Join-Path $repoRoot 'sdkconfig.defaults'
    $roleDefaults = Join-Path $repoRoot "sdkconfig.$Role"

    Push-Location $repoRoot
    try {
        idf.py -B $buildDir -D "SDKCONFIG=$sdkconfig" -D "SDKCONFIG_DEFAULTS=$baseDefaults;$roleDefaults" build
        if ($LASTEXITCODE -ne 0) {
            throw "idf.py build failed for $Role (exit code $LASTEXITCODE)."
        }
    } finally {
        Pop-Location
    }
}

function Set-RoleConfig {
    param([ValidateSet('anchor', 'tag')][string]$Role)

    $repoRoot = Split-Path -Parent $PSScriptRoot
    $preset = "sdkconfig.$Role"
    Copy-Item -Path (Join-Path $repoRoot $preset) -Destination (Join-Path $repoRoot 'sdkconfig') -Force -ErrorAction Stop
    Write-Host "Applied $preset -> sdkconfig"
}
