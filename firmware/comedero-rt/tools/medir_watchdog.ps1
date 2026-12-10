# Mide por el USB cuanto tarda la placa en reiniciarse cuando se cuelga un hilo
# (REQ-COM-04: menos de 1,5 s). No hace falta el analizador.
#
#   powershell -ExecutionPolicy Bypass -File tools\medir_watchdog.ps1
#
# Antes: comedero-rt grabado (tools\grabar.ps1) y la consola serie cerrada.
# En cada ronda manda "servir", espera 3 s, manda "colgar" y cronometra hasta que
# llega el primer mensaje del arranque. Ese tiempo incluye atender la orden, el
# arranque y el USB: es una cota por arriba del tiempo hasta el reinicio.
# OJO con los 12 V puestos: sirve comida de verdad. -Porciones 0 no mueve el motor.
param(
    [int]$Rondas = 5,
    [int]$Porciones = 20,
    [string]$Com = "",
    [string]$Salida = (Join-Path $PSScriptRoot "..\medicion\capturas\c6_watchdog_b_consola.log")
)
$ErrorActionPreference = "Stop"

if (-not $Com) {
    $Com = Get-PnpDevice -PresentOnly | Where-Object { $_.FriendlyName -match 'STLink Virtual COM Port \((COM\d+)\)' } |
        ForEach-Object { $Matches[1] } | Select-Object -First 1
}
if (-not $Com) { throw "No veo la Nucleo. Conecta el USB o indica el puerto con -Com COM9" }

$port = New-Object System.IO.Ports.SerialPort $Com, 115200, None, 8, One
$port.Open()

$reloj = [Diagnostics.Stopwatch]::StartNew()
$log = New-Object System.Text.StringBuilder
[void]$log.AppendLine("# medir_watchdog.ps1, $(Get-Date -Format 'yyyy-MM-dd HH:mm'). [ms] = reloj del PC al recibir.")

# Lee durante $ms, o hasta que aparezca $hasta. Devuelve el texto recibido.
function Read-Console([int]$ms, [string]$hasta = "") {
    $fin = $reloj.ElapsedMilliseconds + $ms
    $todo = ""
    while ($reloj.ElapsedMilliseconds -lt $fin) {
        $s = $port.ReadExisting()
        if ($s) {
            [void]$log.AppendLine("[$($reloj.ElapsedMilliseconds)] " + ($s -replace "`r", ""))
            $todo += $s
            if ($hasta -and $todo.Contains($hasta)) { break }
        }
        Start-Sleep -Milliseconds 1
    }
    return $todo
}

$tiempos = @()
try {
    [void](Read-Console 300)
    for ($i = 1; $i -le $Rondas; $i++) {
        if ($Porciones -gt 0) { $port.Write("servir $Porciones`r") }
        [void](Read-Console 3000)
        [void]$log.AppendLine("[$($reloj.ElapsedMilliseconds)] ##### ronda ${i}: colgar")
        $t0 = $reloj.ElapsedMilliseconds
        $port.Write("colgar`r")
        $r = Read-Console 5000 "Booting Zephyr"
        $dt = $reloj.ElapsedMilliseconds - $t0
        if (-not $r.Contains("Booting Zephyr")) { Write-Host "ronda ${i}: NO se reinicio en 5 s"; continue }
        # La causa puede llegar en el mismo paquete que el arranque
        if (-not $r.Contains("Reinicio por el watchdog")) { $r += Read-Console 3000 "Reinicio por el watchdog" }
        if (-not $r.Contains("Reinicio por el watchdog")) { Write-Host "ronda ${i}: se reinicio, pero no por el watchdog"; continue }
        $tiempos += $dt
        Write-Host "ronda ${i}: $dt ms"
        [void](Read-Console 1500)
        $port.Write("estado`r")
        [void](Read-Console 800)
    }
}
finally {
    $port.Close()
    if ($tiempos.Count -gt 0) {
        $peor = ($tiempos | Measure-Object -Maximum).Maximum
        $fin = "$($tiempos.Count) de $Rondas reinicios por el watchdog: $($tiempos -join ', ') ms. Peor $peor ms (limite 1500)"
        [void]$log.AppendLine("# $fin")
        Write-Host $fin
    }
    [IO.File]::WriteAllText([IO.Path]::GetFullPath($Salida), ($log.ToString() -replace "`r`n", "`n"), (New-Object Text.UTF8Encoding $false))
    Write-Host "Registro en $([IO.Path]::GetFullPath($Salida))"
}
