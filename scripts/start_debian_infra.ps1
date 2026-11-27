$ErrorActionPreference = "Stop"
wsl -d Debian -u root -- bash -c "service postgresql start && service mosquitto start && ss -tuln | grep -E '5432|1883'"
