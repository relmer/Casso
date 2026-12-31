<#
.SYNOPSIS
    Sends and receives text over one TCP connection, for testing Casso's
    serial connectors without Ncat.

.DESCRIPTION
    With -Connect, connects to that host. Without it, waits on -Port for one
    connection. Received bytes are printed as ASCII; each key typed is sent
    as it is pressed, with Enter sent as CR. Telnet is not handled, so turn
    Telnet off on the connector under test.

    Dial-out test: run `.\TcpChat.ps1 -Port 6401`, then send
    `ATDT 127.0.0.1:6401` from the emulated machine.

    Incoming call test: allow incoming calls on the modem, run
    `.\TcpChat.ps1 -Connect 127.0.0.1 -Port 6400`, and answer the RING with
    ATA.

.PARAMETER Port
    The port to wait on, or to connect to with -Connect.

.PARAMETER Connect
    The host to connect to. Omit to wait for a connection instead.
#>

param (
    [int]    $Port = 6401,
    [string] $Connect
)

if ($Connect)
{
    $client = [System.Net.Sockets.TcpClient]::new($Connect, $Port)
    "Connected to ${Connect}:$Port. Ctrl+C to quit."
}
else
{
    $listener = [System.Net.Sockets.TcpListener]::new([System.Net.IPAddress]::Any, $Port)
    $listener.Start()
    "Waiting on port $Port. Ctrl+C to quit."

    #  AcceptTcpClient blocks Ctrl+C, so poll for the connection instead.
    try
    {
        while (-not $listener.Pending())
        {
            Start-Sleep -Milliseconds 100
        }

        $client = $listener.AcceptTcpClient()
    }
    finally
    {
        $listener.Stop()
    }

    "Connection from $($client.Client.RemoteEndPoint). Ctrl+C to quit."
}

$stream = $client.GetStream()
$buffer = [byte[]]::new(4096)

try
{
    while ($client.Connected)
    {
        if ($stream.DataAvailable)
        {
            $count = $stream.Read($buffer, 0, $buffer.Length)

            if ($count -eq 0)
            {
                break
            }

            [Console]::Write([System.Text.Encoding]::ASCII.GetString($buffer, 0, $count))
        }
        elseif ([Console]::KeyAvailable)
        {
            $key  = [Console]::ReadKey($true)

            if ($key.Key -eq 'C' -and ($key.Modifiers -band [ConsoleModifiers]::Control))
            {
                break
            }

            $char = if ($key.Key -eq 'Enter') { "`r" } else { [string] $key.KeyChar }
            $out  = [System.Text.Encoding]::ASCII.GetBytes($char)

            $stream.Write($out, 0, $out.Length)
            [Console]::Write($(if ($char -eq "`r") { "`n" } else { $char }))
        }
        elseif ($client.Client.Poll(0, 'SelectRead') -and $client.Client.Available -eq 0)
        {
            break
        }
        else
        {
            Start-Sleep -Milliseconds 10
        }
    }
}
finally
{
    $client.Close()
    "`nDisconnected."
}
