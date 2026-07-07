param(
    [string]$RedisHost = "127.0.0.1",
    [int]$Port = 6379
)

$client = New-Object System.Net.Sockets.TcpClient($RedisHost, $Port)
$stream = $client.GetStream()
$writer = New-Object System.IO.StreamWriter($stream)
$writer.AutoFlush = $true
$buffer = New-Object byte[] 4096

Write-Host "Connected to $RedisHost`:$Port. Type a command (e.g. PING, SET foo bar, GET foo). Type 'quit' to exit." -ForegroundColor Cyan

while ($true) {
    $cmd = Read-Host "redis"
    if ($cmd -eq "quit" -or $cmd -eq "exit") { break }
    if ([string]::IsNullOrWhiteSpace($cmd)) { continue }

    $writer.Write("$cmd`r`n")
    Start-Sleep -Milliseconds 200

    $response = ""
    while ($stream.DataAvailable) {
        $read = $stream.Read($buffer, 0, $buffer.Length)
        $response += [System.Text.Encoding]::ASCII.GetString($buffer, 0, $read)
    }
    if ($response) {
        Write-Host $response
    } else {
        Write-Host "(no response)" -ForegroundColor DarkGray
    }
}

$client.Close()
Write-Host "Disconnected."
