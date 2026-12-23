# Launches the editor for this project with the MCP server on port 8002.
# Set UE_ROOT to your source-built engine (the folder that holds Engine\), e.g. $env:UE_ROOT = 'C:\UE\main'
if (-not $env:UE_ROOT) { Write-Host 'Set UE_ROOT to the engine root first'; exit 1 }
$Engine  = Join-Path $env:UE_ROOT 'Engine\Binaries\Win64\UnrealEditor.exe'
$Project = Join-Path (Split-Path $PSScriptRoot) 'SlimeCubeUE6.uproject'
$Port    = 8002
if (Get-NetTCPConnection -LocalPort $Port -State Listen -ErrorAction SilentlyContinue) { Write-Host "Port $Port is in use"; exit 1 }
$restore = Join-Path (Split-Path $PSScriptRoot) 'Saved\Autosaves\PackageRestoreData.json'
if (Test-Path $restore) { Remove-Item $restore -Force -Confirm:$false }
# -handleensurepercent=0: an engine ensure during play (mesh material replication, ue6-main ea66ea1) walks the stack, which can
#   take a minute the first time; Verse counts that as an infinite loop and stops the game. The ensure is still logged.
$a = @("`"$Project`"", '-ModelContextProtocolStartServer', "-ModelContextProtocolPort=$Port", '-log', '-culture=en', '-handleensurepercent=0',
       '-ExecCmds="Verse.DisableRollbackOnCompileFailure 1, au.MuteAudio 1"')
$p = Start-Process -FilePath $Engine -ArgumentList $a -PassThru
Write-Host ("editor PID {0}, MCP http://127.0.0.1:{1}/mcp" -f $p.Id, $Port)