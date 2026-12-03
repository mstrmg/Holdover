# One check round for the desert range on the PC (run in the desert worktree): build, optionally re-make materials
# and re-bake the ground, run the game's check pictures on the desert range (holdover.RangeShots 1, windowed
# 1920x1080, no sound), make a contact sheet in art/range/desert/<Name>.
# Usage: powershell -File desert_round.ps1 -Name r1 [-Build] [-Import] [-Materials] [-Bake]
# Follows the PC sharing rule: waits while another Unreal process or pc_busy.txt exists, writes pc_busy.txt while running.
param([string]$Name = "round", [switch]$Build, [switch]$Import, [switch]$Materials, [switch]$Bake)
$ErrorActionPreference = "Continue"
$Repo = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$Area = Split-Path -Parent $Repo
$Proj = Join-Path $Repo "Holdover\Holdover.uproject"
$Eng = "C:\Program Files\Epic Games\UE_5.8\Engine"
$Log = Join-Path $Repo "Holdover\Saved\Logs\Holdover.log"
$Shots = Join-Path $Repo "Holdover\Saved\Screenshots\range"
$Out = Join-Path $Area "art\range\desert\$Name"
$Busy = Join-Path $Area "pc_busy.txt"

$waited = 0
while ((Get-Process UnrealEditor*, UnrealBuildTool*, UnrealEditor-Cmd* -ErrorAction SilentlyContinue) -or (Test-Path $Busy)) {
    if ($waited -ge 1800) { Write-Output "ABORT: PC busy for 30 min"; if (Test-Path $Busy) { Get-Content $Busy }; exit 1 }
    Start-Sleep 30; $waited += 30
}
"desert range thread, $(Get-Date -Format s)" | Set-Content $Busy
try {
    if ($Build) {
        $r = & "$Eng\Build\BatchFiles\Build.bat" HoldoverEditor Win64 Development -Project="$Proj" -WaitMutex -NoHotReloadFromIDE 2>&1
        $r | Select-String -Pattern "error|Result:" | ForEach-Object { $_.Line }
        if (-not ($r -match "Result: Succeeded")) { Write-Output "ABORT: build failed"; exit 1 }
    }
    function Run-Script($s) {
        & "$Eng\Binaries\Win64\UnrealEditor-Cmd.exe" $Proj -run=pythonscript -script="$($Repo -replace '\\','/')/tools/unreal/$s.py" -unattended -nop4 -nosplash -NullRHI | Out-Null
        Select-String -Path $Log -Pattern "\[desert_|Error|Traceback" | Select-Object -Last 12 | ForEach-Object { $_.Line }
    }
    if ($Import) { Run-Script "import_desert_assets" }
    if ($Materials) { Run-Script "make_desert_materials" }
    if ($Bake) { Run-Script "build_desert_ground" }
    if (Test-Path $Shots) { Rename-Item $Shots ("range_prev_" + (Get-Date -Format "HHmmss")) }
    $t0 = Get-Date
    $p = Start-Process -FilePath "$Eng\Binaries\Win64\UnrealEditor.exe" -ArgumentList "`"$Proj`" /Engine/Maps/Entry?Range=Desert -game -windowed -ResX=1920 -ResY=1080 -nosound -ExecCmds=`"holdover.RangeShots 1`"" -PassThru
    if (-not $p.WaitForExit(2400000)) { Write-Output "game still running after 40 min, killing"; $p.Kill() }
    Write-Output ("game run {0:N0} s" -f ((Get-Date) - $t0).TotalSeconds)
    Select-String -Path $Log -Pattern "\[Holdover\] (Desert|Range shot)|Fatal" | ForEach-Object { $_.Line -replace '^.*\[Holdover\] ', '' } | Select-Object -Last 60
    Select-String -Path $Log -Pattern "Failed to compile Material|missing usage flag" | ForEach-Object { ($_.Line -replace '^.*LogMaterial: Warning: ', '') } | Select-Object -Unique -First 12
    New-Item -ItemType Directory -Force $Out | Out-Null
    Copy-Item "$Shots\*.png" $Out
    & powershell -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot "contact_sheet.ps1") $Out (Join-Path $Out "_sheet.jpg") 4 480
    Write-Output "pictures: $Out"
}
finally {
    Remove-Item $Busy -ErrorAction SilentlyContinue
}
