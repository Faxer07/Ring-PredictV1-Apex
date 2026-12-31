# Builds the Windows program and puts everything it needs into one folder:  pwsh desktop/build.ps1 FOLDER
# Needs Blood 0.0.29, Clang 16 or newer with lld-link, and the Visual Studio build tools.
param([Parameter(Mandatory)][string]$To)
$ErrorActionPreference = 'Stop'
$here = Split-Path $PSScriptRoot
$v2 = Join-Path (Split-Path $here) 'Ring_PredictV2'
New-Item -ItemType Directory -Force "$To/data" | Out-Null
$To = (Resolve-Path $To).Path
Push-Location $here
try {
    blood build rp.desk.program.main --opt 3 -o "$To/RingPredictor.exe"
    if ($LASTEXITCODE) { throw 'The program could not be built.' }
} finally { Pop-Location }
Copy-Item -Recurse -Force "$v2/resources/fonts", "$v2/resources/images" $To
Copy-Item -Force "$v2/resources/app.ico" $To
Copy-Item -Force "$v2/data/*" "$To/data"
Copy-Item -Force "$here/web/page/licenses.txt" $To
