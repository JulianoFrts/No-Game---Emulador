<#
    Deploy-Servers.ps1 - reconstrói e reinicia os servidores sem perder o log.

      1. Se o contêiner existe, salva o log dele em ..\logs\snapshot-servers-<data-hora>[-rótulo].log
         (cobre o que foi escrito antes da gravação em arquivo e a troca de contêiner).
      2. docker compose build servers        (pule com -NoBuild)
      3. docker compose up -d servers
      4. Espera "servidores no ar" (até -TimeoutSeconds) e mostra o arquivo de log da nova subida.

    A cada subida os servidores gravam ..\logs\servers-<data-hora>.log (com data/hora, sem cores) e mantêm só os
    CABAL_LOG_KEEP mais recentes (20 por padrão). Os snapshot-*.log não entram na rotação: apague à mão quando quiser.

    Uso:  .\Deploy-Servers.ps1
          .\Deploy-Servers.ps1 -Label teste-guerra
          .\Deploy-Servers.ps1 -NoBuild -TimeoutSeconds 120
#>
[CmdletBinding()]
param(
    [string]$Label = '',
    [switch]$NoBuild,
    [int]$TimeoutSeconds = 240
)

$ErrorActionPreference = 'Continue'   # o docker escreve o progresso em stderr; o resultado vem de $LASTEXITCODE
[Console]::OutputEncoding = [Text.Encoding]::UTF8
Set-Location $PSScriptRoot
$logDir = Join-Path (Split-Path $PSScriptRoot -Parent) 'logs'
New-Item -ItemType Directory -Path $logDir -Force | Out-Null
$utf8 = New-Object Text.UTF8Encoding($false)

function Get-ServerLog([switch]$Timestamps) {
    $dockerArgs = @('compose', 'logs', '--no-log-prefix')
    if ($Timestamps) { $dockerArgs += '--timestamps' }
    $dockerArgs += 'servers'
    @(& docker @dockerArgs 2>&1 | ForEach-Object { $_.ToString() })
}

# 1. Cópia do log do contêiner atual
$existing = @(& docker compose ps -a -q servers 2>$null)
if ($existing.Count -gt 0 -and $existing[0]) {
    $lines = Get-ServerLog -Timestamps
    if ($lines.Count -gt 0) {
        $name = 'snapshot-servers-' + (Get-Date -Format 'yyyyMMdd-HHmmss')
        if ($Label) { $name += '-' + ($Label -replace '[^\w\-]', '_') }
        $file = Join-Path $logDir ($name + '.log')
        [IO.File]::WriteAllLines($file, [string[]]($lines -replace '\x1b\[[0-9;]*m', ''), $utf8)
        Write-Host ("Log do contêiner atual salvo: {0} ({1} linhas)" -f $file, $lines.Count) -ForegroundColor Cyan
    } else {
        Write-Host 'O contêiner atual não tem log para salvar.' -ForegroundColor DarkYellow
    }
} else {
    Write-Host 'Ainda não há contêiner dos servidores: nada a salvar.' -ForegroundColor DarkYellow
}

# 2 e 3. Build e subida
if (-not $NoBuild) {
    Write-Host 'Reconstruindo a imagem dos servidores...' -ForegroundColor Cyan
    & docker compose build servers
    if ($LASTEXITCODE -ne 0) { Write-Host 'O build falhou; os servidores antigos continuam como estavam.' -ForegroundColor Red; exit 1 }
}
Write-Host 'Subindo os servidores...' -ForegroundColor Cyan
& docker compose up -d servers
if ($LASTEXITCODE -ne 0) { Write-Host 'docker compose up falhou.' -ForegroundColor Red; exit 1 }

# 4. Espera ficar no ar
$deadline = (Get-Date).AddSeconds($TimeoutSeconds)
$ready = $false
$hostLog = $null
$out = @()
while ((Get-Date) -lt $deadline) {
    Start-Sleep -Seconds 3
    $out = Get-ServerLog
    if (-not $hostLog) {
        $m = $out | Select-String -Pattern 'gravando logs em (\S+)' | Select-Object -First 1
        if ($m) { $hostLog = Join-Path $logDir (Split-Path $m.Matches[0].Groups[1].Value -Leaf) }
    }
    if ($out -match 'servidores no ar') { $ready = $true; break }
    if ($out -match '\[entrypoint\] ERRO|um servidor terminou') { break }
}

if ($ready) {
    Write-Host 'Servidores no ar.' -ForegroundColor Green
    if ($hostLog -and (Test-Path $hostLog)) {
        Write-Host ("Gravando em: {0} ({1:N0} bytes até agora)" -f $hostLog, (Get-Item $hostLog).Length) -ForegroundColor Green
    } elseif ($hostLog) {
        Write-Host ("O contêiner diz que grava em {0}, mas o arquivo não apareceu na pasta logs." -f $hostLog) -ForegroundColor Yellow
    } else {
        Write-Host 'Aviso: não achei "gravando logs em" no log; veja se a pasta logs é gravável.' -ForegroundColor Yellow
    }
    exit 0
}
Write-Host 'Os servidores não ficaram no ar. Últimas linhas:' -ForegroundColor Red
$out | Select-Object -Last 15 | ForEach-Object { Write-Host "  $_" }
exit 1
