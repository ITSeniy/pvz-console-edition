# Read counters for the test children only. UDP transport in this port is IPv4.
if (-not ('PvZTest.ProcessCounters' -as [type])) {
    Add-Type -TypeDefinition @"
using System;
using System.Runtime.InteropServices;
namespace PvZTest {
    public static class ProcessCounters {
        [DllImport("user32.dll")]
        public static extern uint GetGuiResources(IntPtr process, uint flags);

        [DllImport("iphlpapi.dll")]
        private static extern uint GetExtendedUdpTable(IntPtr table, ref int size,
            bool order, int family, int tableClass, int reserved);

        public static int UdpSockets(int pid) {
            // AF_INET, UDP_TABLE_OWNER_PID. Rows are address, port and PID.
            int size = 0;
            GetExtendedUdpTable(IntPtr.Zero, ref size, false, 2, 1, 0);
            if (size < 4) return -1;
            IntPtr table = Marshal.AllocHGlobal(size);
            try {
                if (GetExtendedUdpTable(table, ref size, false, 2, 1, 0) != 0) return -1;
                int count = Marshal.ReadInt32(table), sockets = 0;
                for (int i = 0; i < count; ++i)
                    if (Marshal.ReadInt32(table, 4 + 12 * i + 8) == pid) ++sockets;
                return sockets;
            } finally { Marshal.FreeHGlobal(table); }
        }
    }
}
"@
}

function Write-NetResourceSample {
    param([hashtable]$Processes, [string]$Path)
    foreach ($role in $Processes.Keys) {
        $p = $Processes[$role]
        $p.Refresh()
        if ($p.HasExited) { continue }
        try {
            $sample = [pscustomobject]@{
                timestamp = (Get-Date).ToString('yyyy-MM-dd HH:mm:ss.fff')
                role = $role
                pid = $p.Id
                private_bytes = $p.PrivateMemorySize64
                working_set = $p.WorkingSet64
                handles = $p.HandleCount
                threads = $p.Threads.Count
                gdi = [PvZTest.ProcessCounters]::GetGuiResources($p.Handle, 0)
                user = [PvZTest.ProcessCounters]::GetGuiResources($p.Handle, 1)
                udp = [PvZTest.ProcessCounters]::UdpSockets($p.Id)
            }
        } catch {
            if ($p.HasExited) { continue }
            throw
        }
        $sample | Export-Csv -Append -LiteralPath $Path
    }
}

# Repeat the second F9 sequence with the same timing on both machines.
# Alternate the profile fixture so a stale restore from the last cycle fails.
function Write-ReconnectReplay([string]$Name, [string]$Path, [int]$Cycles) {
    $source = Get-Content -LiteralPath "tests/replays/lobby_$Name.csv"
    $first = if ($Name -eq 'host') { 21 } else { 20 }
    $culture = [Globalization.CultureInfo]::InvariantCulture
    $rows = foreach ($line in $source) {
        $seconds, $event = $line -split ',', 2
        [pscustomobject]@{ time = [decimal]::Parse($seconds, $culture); event = $event }
    }
    $replay = @($rows | Where-Object time -LT $first)
    $repeat = @($rows | Where-Object { $_.time -ge $first -and $_.time -lt 33 })
    $extra = for ($index = 1; $index -lt $Cycles; $index++) {
        foreach ($row in $repeat) {
            $event = $row.event
            if ($event -eq '11,0,fixture_level' -and $index % 2 -eq 0) { $event = '7,0,fixture_level' }
            [pscustomobject]@{ time = $row.time + 16 * ($index - 1); event = $event }
        }
    }
    $replay += $extra
    $replay += [pscustomobject]@{ time = [decimal](16 * $Cycles + 4); event = '400,300,move' }
    $replay | ForEach-Object { $_.time.ToString($culture) + ',' + $_.event } |
        Set-Content -Encoding ascii -LiteralPath $Path
}
