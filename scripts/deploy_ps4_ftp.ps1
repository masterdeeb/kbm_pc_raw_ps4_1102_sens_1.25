# PowerShell 1-Click PS4 11.02 GoldHEN FTP Deployment Script
# Target Console: 192.168.1.50:2121 | kbm_ps4 config: /data/GoldHEN/kbm_ps4.ini
param(
    [string]$Ps4Ip = "192.168.1.50",
    [int]$FtpPort = 2121
)

$ErrorActionPreference = "Stop"

function Upload-FtpFile($LocalPath, $RemotePath) {
    $uri = "ftp://${Ps4Ip}:${FtpPort}$RemotePath"
    Write-Host "Uploading $LocalPath -> $uri" -ForegroundColor Cyan
    $req = [System.Net.FtpWebRequest]::Create($uri)
    $req.Method = [System.Net.WebRequestMethods+Ftp]::UploadFile
    $req.UseBinary = $true
    $bytes = [System.IO.File]::ReadAllBytes($LocalPath)
    $req.ContentLength = $bytes.Length
    $stream = $req.GetRequestStream()
    $stream.Write($bytes, 0, $bytes.Length)
    $stream.Close()
    $resp = $req.GetResponse()
    $resp.Close()
}

Write-Host "=== PS4 11.02 KBM PC Raw Deployer ===" -ForegroundColor Green
Upload-FtpFile ".\config\kbm_pc_raw.ini" "/data/GoldHEN/kbm_pc_raw.ini"
Upload-FtpFile ".\config\kbm_ps4_override.ini" "/data/GoldHEN/kbm_ps4.ini"
Upload-FtpFile ".\config\plugins.ini" "/data/GoldHEN/plugins.ini"

if (Test-Path ".\kbm_pc_raw.prx") {
    Upload-FtpFile ".\kbm_pc_raw.prx" "/data/GoldHEN/plugins/kbm_pc_raw.prx"
    Write-Host "Done! Restart your game on PS4 11.02 to activate 1:1 PC mouse." -ForegroundColor Green
} else {
    Write-Warning "kbm_pc_raw.prx not built yet! Run GitHub Action (.github/workflows/build-prx.yml) or 'make' first, then re-run this script."
}
