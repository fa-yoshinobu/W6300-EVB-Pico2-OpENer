param([ValidateSet(1, 10)][int]$TickMs = 10)

$src = 'upstream/OpENer/source/src'
$port = "$src/ports/MINGW"
$files = (Get-ChildItem "$src/cip/*.c","$src/enet_encap/*.c","$src/utils/*.c").FullName
$output = if ($TickMs -eq 10) { 'build-host' } else { 'build-host-1ms' }
New-Item -Type Directory -Force $output | Out-Null
cmake "-DOPENER_CONF_SOURCE=$port/sample_application" "-DOPENER_CONF_OUTPUT=$output" "-DOPENER_TICK_MS=$TickMs" -P cmake/host_tick.cmake
if ($LASTEXITCODE) { throw "OpENer timer configuration failed" }
gcc "-I$output" -std=gnu11 -Isrc "-I$src" "-I$src/cip" "-I$src/enet_encap" "-I$src/utils" "-I$src/ports" "-I$port" "-I$port/sample_application" -include tests/loopback.h -DRESTRICT=restrict -DPC_OPENER_ETHERNET_BUFFER_SIZE=2048 -DOPENER_CONSUMED_DATA_HAS_RUN_IDLE_HEADER tests/host.c src/application.c src/virtual_io.c "$src/ports/socket_timer.c" "$src/ports/generic_networkhandler.c" "$port/networkhandler.c" "$port/opener_error.c" @files -lws2_32 -o "$output/adapter.exe"
if ($LASTEXITCODE) { throw "host build failed" }
