# Compila comedero-rt en WSL y lo graba en la NUCLEO-L476RG por el ST-LINK desde Windows.
#
#   powershell -ExecutionPolicy Bypass -File tools\grabar.ps1            compila y graba
#   powershell -ExecutionPolicy Bypass -File tools\grabar.ps1 -SinCompilar
#
# No hace falta pasar el ST-LINK a WSL con usbipd: compila WSL y graba Windows
# con el STM32_Programmer_CLI que trajo la extension STM32 de VS Code.
# Para volver al firmware de Estructuras: en comedero-firmware, "pio run -t upload".
# Los horarios guardados se conservan: los dos usan la misma pagina de flash.
param(
    [switch]$SinCompilar,
    [string]$Distro = "Ubuntu-24.04",
    [string]$BuildDir = "~/zephyrproject/build-comedero-rt"
)
$ErrorActionPreference = "Stop"

$proyecto = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$wslProyecto = "/mnt/" + $proyecto.Substring(0, 1).ToLower() + ($proyecto.Substring(2) -replace '\\', '/')

if (-not $SinCompilar) {
    Write-Host "Compilando en WSL ($Distro)..."
    wsl -d $Distro -- bash -lc "source ~/zephyrproject/.venv/bin/activate && cd ~/zephyrproject && west build -b nucleo_l476rg -d $BuildDir '$wslProyecto'"
    if ($LASTEXITCODE -ne 0) { throw "La compilacion fallo" }
}

$hex = Join-Path $env:TEMP "comedero-rt.hex"
$wslHex = "/mnt/" + $hex.Substring(0, 1).ToLower() + ($hex.Substring(2) -replace '\\', '/')
wsl -d $Distro -- bash -lc "cp $BuildDir/zephyr/zephyr.hex '$wslHex'"
if ($LASTEXITCODE -ne 0) { throw "No encontre zephyr.hex en $BuildDir" }

$cli = Get-ChildItem "$env:LOCALAPPDATA\stm32cube\bundles\programmer\*\bin\STM32_Programmer_CLI.exe" |
    Sort-Object FullName -Descending | Select-Object -First 1
if ($null -eq $cli) { throw "No encontre STM32_Programmer_CLI (extension STM32 de VS Code)" }

Write-Host "Grabando con $($cli.FullName)..."
& $cli.FullName -c port=SWD -w $hex -v -rst
if ($LASTEXITCODE -ne 0) { throw "La grabacion fallo (cierra la depuracion de VS Code si esta abierta)" }

$com = Get-PnpDevice -PresentOnly | Where-Object { $_.FriendlyName -match 'STLink Virtual COM Port \((COM\d+)\)' } |
    ForEach-Object { $Matches[1] } | Select-Object -First 1
Write-Host "Listo. Consola en $com a 115200 8N1 (YAT o 'pio device monitor -p $com'); escribe 'ayuda'."
