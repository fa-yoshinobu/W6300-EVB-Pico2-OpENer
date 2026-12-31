<# Builds the W6300 firmware. No board is flashed.
   .\build.ps1                            DHCP, output in build
   .\build.ps1 -Address 192.168.250.100   fixed address, output in build-static
#>
param(
    [string]$Address,
    [string]$Mask = '255.255.255.0',
    [string]$Gateway # Default: .1 of the same /24 network.
)
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot

function Test-Address([string]$Text) {
    $ip = $null
    $Text -match '^\d{1,3}(\.\d{1,3}){3}$' -and [Net.IPAddress]::TryParse($Text, [ref]$ip)
}

if (-not (Get-Command west -ErrorAction SilentlyContinue)) { throw 'west was not found. See docs/build.md.' }
if (-not (Test-Path "$root\upstream\OpENer\source")) { throw 'Run: git submodule update --init' }

$output = "$root\build"
$options = @('-DEXTRA_CONF_FILE=')
if ($PSBoundParameters.ContainsKey('Address')) {
    if (-not $Gateway) { $Gateway = $Address -replace '\.\d+$', '.1' }
    foreach ($text in $Address, $Mask, $Gateway) { if (-not (Test-Address $text)) { throw "Not an IPv4 address: '$text'" } }
    $output = "$root\build-static"
    New-Item -ItemType Directory -Force $output | Out-Null
    $conf = "$output\address.conf"
    [IO.File]::WriteAllText($conf, "CONFIG_ADAPTER_DHCP=n`nCONFIG_ADAPTER_ADDRESS=`"$Address`"`nCONFIG_ADAPTER_MASK=`"$Mask`"`nCONFIG_ADAPTER_GATEWAY=`"$Gateway`"`n")
    $options = @("-DEXTRA_CONF_FILE=$($conf -replace '\\', '/')")
}

# west must run inside its workspace. The repository may be in it or beside it.
Push-Location $root
try {
    & west topdir 2>$null | Out-Null
    if ($LASTEXITCODE) {
        if (-not $env:ZEPHYR_BASE) { throw 'No west workspace. Run west init and west update, or set ZEPHYR_BASE. See docs/build.md.' }
        Set-Location (Split-Path $env:ZEPHYR_BASE)
    }
    & west build -b w6300_evb_pico2/rp2350a/m33_0 -d $output $root -- @options
    $code = $LASTEXITCODE
} finally { Pop-Location }
if ($code) { exit $code }
Write-Host "Created $output\zephyr\zephyr.uf2. No board was flashed."
exit 0
