# Imports a Minecraft.Windows.exe into Ghidra (no auto-analysis: full analysis runs out of memory
# on these exes) and runs scripts/DumpCameraLite.java, which decompiles only what it's asked for.
#
# Usage:  .\run_ghidra.ps1 -Exe <path to Minecraft.Windows.exe> -Name <output folder> [-Extra ...]
# Output: re\<Name>\index.txt plus one .c file per decompiled function.
#
# Always: functions using the hurt / bob / camera-shake strings (+ their callees) and RTTI
# vftables of camera classes. -Extra adds (separate values with '/': the .bat splits on commas):
#   "field:0x630:hurt"                    functions reading [reg+0x630] then converting int->float
#   "consts:-14/14/32768/40/8000/200:3:hurt"  functions loading >= 3 of these float constants
#   "func:0x1453a1430/0x146f2f190:mine"   decompile these function addresses
#
# Example (current game, find the hurtcam again after an update):
#   .\run_ghidra.ps1 -Exe "C:\XboxGames\Minecraft for Windows_1\Content\Minecraft.Windows.exe" `
#       -Name current -Extra "consts:-14/14/32768/40/8000/200:3:hurtdeg"
param(
    [Parameter(Mandatory)] [string] $Exe,
    [Parameter(Mandatory)] [string] $Name,
    [string[]] $Extra = @(),
    [string] $Ghidra = "$env:USERPROFILE\Tools\ghidra_12.2_PUBLIC",
    [string] $Projects = "$env:USERPROFILE\Tools\ghidra_projects",
    [string] $MaxMem = "10G"
)

$jdk = Get-ChildItem "C:\Program Files\Eclipse Adoptium" -Directory -ErrorAction SilentlyContinue |
    Where-Object { $_.Name -match '^jdk-(\d+)' -and [int]$Matches[1] -ge 25 } |
    Sort-Object Name -Descending | Select-Object -First 1
if (-not $jdk) { throw "Ghidra 12.2 needs JDK 25+: none found under C:\Program Files\Eclipse Adoptium" }

$env:JAVA_HOME = $jdk.FullName
$env:PATH = "$($jdk.FullName)\bin;$env:PATH"
$env:GHIDRA_HEADLESS_MAXMEM = $MaxMem

# When started from a packaged app (e.g. the Claude desktop app) writes to AppData are redirected,
# and JDK 25 resolves that redirect for existing folders only, which breaks Ghidra's OSGi cache
# check. Keep Ghidra's settings/cache in a plain folder instead.
$ghidraHome = Join-Path (Split-Path $Ghidra) "ghidra_home"
$env:APPDATA = Join-Path $ghidraHome "Roaming"
$env:LOCALAPPDATA = Join-Path $ghidraHome "Local"
New-Item -ItemType Directory -Force $env:APPDATA, $env:LOCALAPPDATA | Out-Null

$out = Join-Path $PSScriptRoot $Name
New-Item -ItemType Directory -Force $out, $Projects | Out-Null
$argList = @("`"$Projects`"", "OldFeel_$Name", "-import", "`"$Exe`"", "-overwrite", "-noanalysis",
             "-scriptPath", "`"$PSScriptRoot\scripts`"", "-postScript", "DumpCameraLite.java", "`"$out`"") + $Extra

$t0 = Get-Date
"=== $Name start $t0 (JDK $($jdk.Name))"
$p = Start-Process -FilePath "$Ghidra\support\analyzeHeadless.bat" -ArgumentList $argList -NoNewWindow -Wait -PassThru `
        -RedirectStandardOutput "$out\ghidra.log" -RedirectStandardError "$out\ghidra.err.log"
"=== $Name done, exit $($p.ExitCode), took {0:N0} min" -f ((Get-Date) - $t0).TotalMinutes
Select-String -Path "$out\ghidra.log", "$out\ghidra.err.log" -Pattern 'DumpCameraLite:|^ERROR|Exception' |
    Select-Object -Last 5 | ForEach-Object { $_.Line }
