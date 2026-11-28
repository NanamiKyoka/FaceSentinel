$ErrorActionPreference = "Stop"

$keepalive = Get-CimInstance Win32_Process -Filter "Name = 'wsl.exe'" -ErrorAction SilentlyContinue |
    Where-Object { $_.CommandLine -like "*facesentinel_wsl_keepalive*" }
if (-not $keepalive) {
    Start-Process -FilePath "wsl.exe" -ArgumentList "-d", "Debian", "-u", "root", "--", "bash", "-c", "exec -a facesentinel_wsl_keepalive sleep infinity" -WindowStyle Hidden | Out-Null
    Start-Sleep -Milliseconds 500
}

wsl -d Debian -u root -- bash -c "service postgresql start && service mosquitto start && ss -tuln | grep -E '5432|1883'"
