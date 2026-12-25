# UI smoke cases for the management window. Started by sim-pc.ps1 in the logged-in desktop session.
# Runs the exe in a scratch folder with its own config.json and drives the page over the DevTools
# protocol. Writes log.txt, and PASS or FAIL to result.txt, in RunDir.
param(
    [Parameter(Mandatory = $true)][ValidateSet('toggles', 'status', 'window', 'settings', 'move')][string]$Case,
    [Parameter(Mandatory = $true)][string]$Exe,
    [Parameter(Mandatory = $true)][string]$RunDir,
    [switch]$ForceFail
)

$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'

$Work   = Join-Path $RunDir 'work'
$Config = Join-Path $Work 'config.json'
$AppLog = Join-Path ([IO.Path]::GetTempPath()) 'slide-guide-overlays.log'
$Port   = 9333
$Mine   = 'OverlaySlipAngleFrontRear'
$Mate   = 'OverlaySlipAngleRemote'
$script:started = @()

function Log([string]$text) { Add-Content -Path (Join-Path $RunDir 'log.txt') -Value $text -Encoding UTF8 }

function Assert([bool]$ok, [string]$what) {
    if ($script:flip) { $ok = -not $ok; $script:flip = $false; $what = "(forced to fail) $what" }
    if (-not $ok) { throw "assertion failed: $what" }
    Log "ok: $what"
}

function Wait-Until([scriptblock]$test, [double]$seconds, [string]$what) {
    $deadline = (Get-Date).AddSeconds($seconds)
    $ok = $false
    while (-not $ok) {
        $ok = [bool](& $test)
        if (-not $ok) {
            if ((Get-Date) -ge $deadline) { break }
            Start-Sleep -Milliseconds 100
        }
    }
    Assert $ok $what
}

Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Runtime.InteropServices;
using System.Text;
public static class Win
{
    public delegate bool EnumProc(IntPtr hwnd, IntPtr l);
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int l, t, r, b; }
    [StructLayout(LayoutKind.Sequential)] public struct NOTIFYICONIDENTIFIER { public int cbSize; public IntPtr hWnd; public uint uID; public Guid guid; }
    [DllImport("user32.dll")] static extern bool EnumWindows(EnumProc p, IntPtr l);
    [DllImport("user32.dll")] static extern bool EnumChildWindows(IntPtr parent, EnumProc p, IntPtr l);
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out int pid);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetClassName(IntPtr h, StringBuilder s, int n);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetWindowText(IntPtr h, StringBuilder s, int n);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
    [DllImport("user32.dll")] public static extern uint GetDpiForWindow(IntPtr h);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint msg, IntPtr w, IntPtr l);
    [DllImport("shell32.dll")] static extern int Shell_NotifyIconGetRect(ref NOTIFYICONIDENTIFIER id, out RECT r);

    [DllImport("user32.dll")] static extern bool PrintWindow(IntPtr h, IntPtr dc, uint flags);
    [DllImport("user32.dll")] static extern bool GetWindowRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] static extern bool SetWindowPos(IntPtr h, IntPtr after, int x, int y, int w, int height, uint flags);
    [DllImport("user32.dll")] static extern IntPtr SetThreadDpiAwarenessContext(IntPtr context);

    // Overlay positions are in the coordinates of a process that isn't DPI aware
    public static bool Place(IntPtr h, int x, int y, int w, int height)
    {
        IntPtr old = SetThreadDpiAwarenessContext((IntPtr)(-1));
        try { return SetWindowPos(h, IntPtr.Zero, x, y, w, height, 0x0014); }  // SWP_NOZORDER | SWP_NOACTIVATE
        finally { SetThreadDpiAwarenessContext(old); }
    }
    public static int[] Capture(IntPtr h)
    {
        IntPtr old = SetThreadDpiAwarenessContext((IntPtr)(-1));
        try
        {
            RECT r;
            GetWindowRect(h, out r);
            using (var b = new Bitmap(r.r - r.l, r.b - r.t))
            {
                using (var g = Graphics.FromImage(b))
                {
                    IntPtr dc = g.GetHdc();
                    bool ok = PrintWindow(h, dc, 2);  // PW_RENDERFULLCONTENT
                    g.ReleaseHdc(dc);
                    if (!ok) throw new Exception("PrintWindow failed");
                }
                var px = new int[b.Width * b.Height];
                for (int y = 0; y < b.Height; y++) for (int x = 0; x < b.Width; x++) px[y * b.Width + x] = b.GetPixel(x, y).ToArgb();
                return px;
            }
        }
        finally { SetThreadDpiAwarenessContext(old); }
    }
    // Pixels of the front (orange) or rear (blue) trace, by default colors
    public static int CountTrace(int[] px, bool front)
    {
        int n = 0;
        foreach (int p in px) { int r = p >> 16 & 255, b = p & 255; if (front ? r > 150 && b < 80 : b > 150 && r < 100) n++; }
        return n;
    }
    public static int CountDifferent(int[] a, int[] b)
    {
        int n = Math.Abs(a.Length - b.Length);
        for (int i = 0; i < Math.Min(a.Length, b.Length); i++) if (a[i] != b[i]) n++;
        return n;
    }

    public static string ClassOf(IntPtr h) { var s = new StringBuilder(256); GetClassName(h, s, 256); return s.ToString(); }
    public static string TextOf(IntPtr h) { var s = new StringBuilder(2048); GetWindowText(h, s, 2048); return s.ToString(); }
    public static IntPtr[] Find(int pid, string cls)
    {
        var found = new List<IntPtr>();
        EnumWindows((h, l) => { int p; GetWindowThreadProcessId(h, out p); if (p == pid && ClassOf(h) == cls) found.Add(h); return true; }, IntPtr.Zero);
        return found.ToArray();
    }
    public static string ChildText(IntPtr parent)
    {
        var all = new StringBuilder();
        EnumChildWindows(parent, (h, l) => { all.AppendLine(TextOf(h)); return true; }, IntPtr.Zero);
        return all.ToString();
    }
    public static bool HasTrayIcon(IntPtr h, uint id)
    {
        var n = new NOTIFYICONIDENTIFIER { hWnd = h, uID = id };
        n.cbSize = Marshal.SizeOf(typeof(NOTIFYICONIDENTIFIER));
        RECT r;
        return Shell_NotifyIconGetRect(ref n, out r) >= 0;
    }
}
'@

# ---- The app -----------------------------------------------------------------------------------

function Write-Config([string]$json) { [IO.File]::WriteAllText($Config, $json, (New-Object Text.UTF8Encoding($false))) }

function Start-App {
    $p = New-Object System.Diagnostics.Process
    $p.StartInfo.FileName = $Exe
    $p.StartInfo.WorkingDirectory = $Work
    $p.StartInfo.UseShellExecute = $false  # inherits the environment set below
    [void]$p.Start()
    $script:started += $p
    Add-Content -Path (Join-Path $RunDir 'pids.txt') -Value $p.Id
    return $p
}

function Get-Panel($p) { return [Win]::Find($p.Id, 'SlideGuidePanel') | Select-Object -First 1 }

function Test-PanelVisible($p) { $h = Get-Panel $p; return $h -and [Win]::IsWindowVisible($h) }

# Every browser process that uses our data folder, not only direct children
function Get-Browsers { return @(Get-CimInstance Win32_Process -Filter "Name='msedgewebview2.exe'" | Where-Object { $_.CommandLine -like '*SlideGuideOverlays\WebView2*' }) }

# Null while the file is being written
function Get-Enabled([string]$overlay) {
    try { return (Get-Content -Raw -Encoding UTF8 -Path $Config | ConvertFrom-Json).$overlay.enabled } catch { return $null }
}

# ---- The page, over the DevTools protocol ------------------------------------------------------

function Invoke-Page([string]$js) {
    $target = @(Invoke-RestMethod "http://127.0.0.1:$Port/json/list" -TimeoutSec 5) | ForEach-Object { $_ } |
        Where-Object { $_.type -eq 'page' -and $_.title -eq 'Slide Guide' } | Select-Object -First 1
    if (-not $target) { throw 'the page is not there' }
    $ws = New-Object System.Net.WebSockets.ClientWebSocket
    $cts = New-Object System.Threading.CancellationTokenSource 5000
    try {
        [void]$ws.ConnectAsync([Uri]$target.webSocketDebuggerUrl, $cts.Token).GetAwaiter().GetResult()
        $msg = @{ id = 1; method = 'Runtime.evaluate'; params = @{ expression = $js; returnByValue = $true } } | ConvertTo-Json -Depth 5 -Compress
        $bytes = [Text.Encoding]::UTF8.GetBytes($msg)
        [void]$ws.SendAsync((New-Object ArraySegment[byte] (, $bytes)), 'Text', $true, $cts.Token).GetAwaiter().GetResult()
        $buf = New-Object byte[] 65536
        $all = New-Object IO.MemoryStream
        do {
            $r = $ws.ReceiveAsync((New-Object ArraySegment[byte] (, $buf)), $cts.Token).GetAwaiter().GetResult()
            $all.Write($buf, 0, $r.Count)
        } until ($r.EndOfMessage)
        $reply = [Text.Encoding]::UTF8.GetString($all.ToArray()) | ConvertFrom-Json
        if ($reply.result.exceptionDetails) { throw "page error: $($reply.result.exceptionDetails.text)" }
        return $reply.result.result.value
    }
    finally { $ws.Dispose(); $cts.Dispose() }
}

function Get-Text([string]$id) { return Invoke-Page "document.getElementById('$id').textContent" }

function Wait-Text([string]$id, [string]$text, [double]$seconds) {
    Wait-Until { try { (Get-Text $id) -ceq $text } catch { $false } } $seconds "#$id says '$text'"
}

function Wait-Page { Wait-Text 'status' "iRacing isn't running" 20 }

function Get-Switch([string]$overlay) { return Invoke-Page "document.querySelector('[data-overlay=$overlay]').checked" }

function Exit-App($p) {
    [void](Invoke-Page "document.getElementById('exit').click()")
    Assert ($p.WaitForExit(8000)) 'Exit ends the process'
    Assert ($p.ExitCode -eq 0) 'the exit code is 0'
}

# What a user does: set the control, then the browser's change event
function Set-Control([string]$id, [string]$value) {
    [void](Invoke-Page "(() => { const e = document.getElementById('$id'); e.value = '$value'; e.dispatchEvent(new Event('change')); })()")
}

function Get-Value([string]$id) { return Invoke-Page "document.getElementById('$id').value" }

# Null while the file is being written
function Get-Setting([string]$section, [string]$key) {
    try { return (Get-Content -Raw -Encoding UTF8 -Path $Config | ConvertFrom-Json).$section.$key } catch { return $null }
}

function Get-VisibleOverlays($p) { return @([Win]::Find($p.Id, 'overlay') | Where-Object { [Win]::IsWindowVisible($_) }) }

function Switch-Move([string]$label) {
    [void](Invoke-Page "document.getElementById('move').click()")
    Wait-Text 'move' $label 3
}

# ---- Cases -------------------------------------------------------------------------------------

function Test-Toggles {
    Write-Config "{`"$Mine`":{`"enabled`":true}}"  # the Teammate section is missing on purpose
    $p = Start-App
    Wait-Page
    $script:flip = [bool]$ForceFail
    Assert ((Get-Switch $Mine) -eq $true) 'my switch starts on'
    Assert ((Get-Switch $Mate) -eq $false) 'the teammate switch starts off'
    Wait-Text 'teammate' "Team sharing isn't set up on this PC" 2

    foreach ($o in $Mine, $Mate) {
        foreach ($round in 1, 2) {
            $want = -not (Get-Switch $o)
            [void](Invoke-Page "document.querySelector('[data-overlay=$o]').click()")
            Wait-Until { (Get-Enabled $o) -eq $want } 5 "clicking the $o switch saves enabled=$want"
            Start-Sleep -Milliseconds 1200  # past the page's own re-check
            Assert ((Get-Switch $o) -eq $want) "the $o switch stays at $want"
        }
    }

    foreach ($o in $Mine, $Mate) {
        $c = Get-Content -Raw -Encoding UTF8 -Path $Config | ConvertFrom-Json
        $want = -not $c.$o.enabled
        $c.$o.enabled = $want
        Write-Config ($c | ConvertTo-Json -Depth 32)
        Wait-Until { (Get-Switch $o) -eq $want } 5 "editing config.json sets the $o switch to $want"
    }
    # A broken config.json must not flood the log
    $good = Get-Content -Raw -Encoding UTF8 -Path $Config
    $want = -not (Get-Switch $Mine)
    Write-Config '{ broken'
    Start-Sleep -Seconds 3
    $errors = @(Get-Content $AppLog | Where-Object { $_ -like '*not valid JSON*' }).Count
    Assert ($errors -ge 1 -and $errors -le 4) "a broken config.json is reported about once a second ($errors times in 3 s)"
    $c = $good | ConvertFrom-Json
    $c.$Mine.enabled = $want
    Write-Config ($c | ConvertTo-Json -Depth 32)
    Wait-Until { (Get-Switch $Mine) -eq $want } 5 'a repaired config.json is loaded'

    $files = @(Get-ChildItem $Work -Recurse -Force | ForEach-Object { $_.Name })
    Assert ("$files" -eq 'config.json') "only config.json is in the settings folder ($files)"
    Exit-App $p
}

function Test-Status {
    $udp = New-Object System.Net.Sockets.UdpClient (New-Object System.Net.IPEndPoint ([System.Net.IPAddress]::Loopback, 0))
    $key = [Guid]::NewGuid().ToString('N')  # throwaway
    $relayPort = $udp.Client.LocalEndPoint.Port
    Write-Config "{`"General`":{`"team_key`":`"$key`",`"team_name`":`"Smoke Driver`",`"relay_host`":`"127.0.0.1`",`"relay_port`":$relayPort}}"
    $hmac = New-Object System.Security.Cryptography.HMACSHA256 (, [Text.Encoding]::ASCII.GetBytes($key))
    try {
        $p = Start-App
        Wait-Page
        $script:flip = [bool]$ForceFail
        Wait-Text 'statusDetail' "Start iRacing and your overlay appears when you're on track" 2
        Wait-Text 'teammate' 'No teammate is driving' 2

        # The app's keepalive says where to send
        $from = New-Object System.Net.IPEndPoint ([System.Net.IPAddress]::Any, 0)
        Wait-Until { $udp.Available -gt 0 } 5 'the app sends a keepalive to the relay'
        [void]$udp.Receive([ref]$from)

        $name = "Zo$([char]0xEB) <b>Tester</b>"
        $script:seq = [DateTimeOffset]::UtcNow.ToUnixTimeMilliseconds()
        $send = {
            $script:seq++
            $body = [Text.Encoding]::UTF8.GetBytes("{`"v`":1,`"name`":`"$name`",`"driving`":true,`"seq`":$($script:seq),`"ts`":1," +
                '"slip":{"VelocityX":40,"VelocityY":1,"YawRate":0.1,"SteeringWheelAngle":0.2},' +
                '"geom":{"cg_to_front_axle_m":1.3,"cg_to_rear_axle_m":1.4,"steering_ratio":14}}')
            $packet = [byte[]]($hmac.ComputeHash($body) + $body)
            [void]$udp.Send($packet, $packet.Length, $from)
        }
        Wait-Until { & $send; try { (Get-Text 'teammate') -ceq "$name is driving now" } catch { $false } } 5 'the teammate is named'
        Wait-Text 'teammate' 'No teammate is driving' 3  # packets have stopped
        Exit-App $p
    }
    finally { $udp.Close() }
}

function Test-Window {
    Write-Config "{`"$Mate`":{`"enabled`":true}}"
    $before = Get-Date
    $p = Start-App
    Wait-Until { Test-PanelVisible $p } 10 'the window appears'
    Wait-Page
    $script:flip = [bool]$ForceFail
    $hwnd = Get-Panel $p
    Assert ([Win]::Find($p.Id, 'ConsoleWindowClass').Count -eq 0) 'there is no console window'
    Assert (-not (Get-CimInstance Win32_Process -Filter "ParentProcessId=$($p.Id) AND Name='conhost.exe'")) 'there is no console host'
    Assert ((Test-Path $AppLog) -and (Get-Item $AppLog).LastWriteTime -ge $before) 'the log is written to %TEMP%'
    Assert ([bool](Get-Browsers | Where-Object { $_.ParentProcessId -eq $p.Id })) 'the open window has a web view process'
    Assert ([Win]::HasTrayIcon($hwnd, 1)) 'the tray icon is there'
    Assert (-not [Win]::HasTrayIcon($hwnd, 77)) 'the tray icon check can fail'
    $dpr = Invoke-Page 'devicePixelRatio'
    Assert ([Math]::Abs($dpr - [Win]::GetDpiForWindow($hwnd) / 96) -lt 0.01) "the page scale matches the display ($dpr)"

    # Placing overlays doesn't need the window
    Switch-Move 'Done moving'
    Wait-Until { (Get-VisibleOverlays $p).Count -eq 2 } 3 'Move & resize shows both overlays'
    [void][Win]::PostMessage($hwnd, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero)
    Wait-Until { -not (Test-PanelVisible $p) } 3 'the window can be closed during Move & resize'
    Start-Sleep -Seconds 1
    Assert ((Get-VisibleOverlays $p).Count -eq 2) 'the overlays stay'
    [void][Win]::PostMessage($hwnd, 0x8001, [IntPtr]::Zero, [IntPtr]::Zero)  # PANEL_WM_SHOW
    Wait-Page
    Wait-Text 'move' 'Done moving' 2
    Switch-Move 'Move & resize'
    Wait-Until { (Get-VisibleOverlays $p).Count -eq 0 } 3 'and go away when it ends'

    foreach ($round in 1..3) {
        [void][Win]::PostMessage($hwnd, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero)  # WM_CLOSE
        Wait-Until { -not (Test-PanelVisible $p) } 3 "closing hides the window (round $round)"
        Wait-Until { (Get-Browsers).Count -eq 0 } 5 'no web view process is left'
        Assert (-not $p.HasExited) 'the app keeps running'
        Assert ([Win]::HasTrayIcon($hwnd, 1)) 'the tray icon stays'

        $second = Start-App
        Assert ($second.WaitForExit(5000) -and $second.ExitCode -eq 0) 'a second copy exits'
        Wait-Until { Test-PanelVisible $p } 5 'and shows the first one''s window'
        Wait-Page
    }
    $second = Start-App
    Assert ($second.WaitForExit(5000) -and $second.ExitCode -eq 0) 'a second copy exits while the window is open'
    Assert (Test-PanelVisible $p) 'and the window stays open'

    # Close right after opening: a web view that is still being created must not survive
    [void][Win]::PostMessage($hwnd, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero)
    [void][Win]::PostMessage($hwnd, 0x8001, [IntPtr]::Zero, [IntPtr]::Zero)  # PANEL_WM_SHOW
    [void][Win]::PostMessage($hwnd, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero)
    Start-Sleep -Seconds 1
    Wait-Until { (Get-Browsers).Count -eq 0 } 5 'closing while the page loads leaves no web view process'
    [void][Win]::PostMessage($hwnd, 0x8001, [IntPtr]::Zero, [IntPtr]::Zero)
    Wait-Page

    # A crashed web view comes back by itself
    $browser = Get-Browsers | Where-Object { $_.ParentProcessId -eq $p.Id } | Select-Object -First 1
    Stop-Process -Id $browser.ProcessId -Force
    Wait-Until { Get-Browsers | Where-Object { $_.ParentProcessId -eq $p.Id -and $_.ProcessId -ne $browser.ProcessId } } 10 'a crashed web view is recreated'
    Wait-Page

    Assert (-not (Get-ChildItem (Split-Path $Exe) -Filter '*.WebView2')) 'there is no browser data beside the exe'
    Exit-App $p
    Wait-Until { (Get-Browsers).Count -eq 0 } 5 'no web view process is left after Exit'

    # No runtime
    $env:WEBVIEW2_BROWSER_EXECUTABLE_FOLDER = Join-Path $RunDir 'no-runtime'
    $p = Start-App
    Wait-Until { [Win]::Find($p.Id, '#32770').Count -gt 0 } 10 'a missing runtime shows a message'
    $box = [Win]::Find($p.Id, '#32770')[0]
    Assert ([Win]::ChildText($box) -like '*WebView2*overlays and hotkeys still work*') 'it says what is missing and what still works'
    $hwnd = Get-Panel $p
    Assert ([Win]::HasTrayIcon($hwnd, 1)) 'the tray icon is there without the runtime'
    [void][Win]::PostMessage($box, 0x0111, [IntPtr]7, [IntPtr]::Zero)  # WM_COMMAND, No
    Wait-Until { [Win]::Find($p.Id, '#32770').Count -eq 0 } 3 'No closes the message'
    Start-Sleep -Seconds 1
    Assert (-not $p.HasExited) 'the app keeps running without the runtime'
    Assert ([Win]::Find($p.Id, '#32770').Count -eq 0) 'the message is shown once'
}

function Test-Settings {
    $original = @"
{"General":{"ui_edit_hotkey":"ctrl-shift-k","exit_hotkey":"ctrl-alt-w","team_vars":["Throttle","CarIdxLap[3]"],"relay_host":"127.0.0.1","relay_port":47999,"vr_move_step":0.02,"my_note":"keep"},
 "$Mine":{"enabled":true,"scroll_speed":3.5,"front_slip_col":[0.25,0.5,0.75,1],"toggle_hotkey":"ctrl-alt-s","cg_to_front_axle_m":1.21,"cg_to_rear_axle_m":1.52,"steering_ratio":11.5,"window_pos_x":123,"window_pos_y":45},
 "SomethingElse":{"a":[1,"two",null,true]}}
"@
    Write-Config $original
    $p = Start-App
    Wait-Page
    $script:flip = [bool]$ForceFail
    Wait-Until { (Get-Value 'speed') -eq '3.5' } 2 'a speed above 2 from the file is shown'
    Assert ((Invoke-Page "document.getElementById('speed').max") -eq '3.5') 'by a longer slider'
    Assert ((Invoke-Page "document.getElementById('vr').checked") -eq $true) 'VR starts on'
    Assert ((Get-Value 'name') -eq '') 'the name starts empty'

    Set-Control 'speed' '0.55'
    Wait-Until { (Get-Setting $Mine 'scroll_speed') -eq 0.55 -and (Get-Setting $Mate 'scroll_speed') -eq 0.55 } 3 'the speed is saved for both overlays'
    [void](Invoke-Page "document.getElementById('vr').click()")
    Wait-Until { (Get-Setting $Mine 'vr_enabled') -eq $false } 3 'VR off is saved'
    $name = "J$([char]0xF6)rg <b>"
    Set-Control 'name' "  $name "
    Wait-Until { (Get-Setting 'General' 'team_name') -ceq $name } 3 'the name is saved, trimmed'
    Wait-Until { (Get-Value 'name') -ceq $name } 3 'and shown trimmed'

    # A bad value changes nothing
    [void](Invoke-Page "chrome.webview.postMessage({ cmd: 'scrollSpeed', value: 99 })")
    Wait-Until { Select-String -Path $AppLog -SimpleMatch 'Ignored an invalid window command' -Quiet } 3 'an out-of-range speed is logged'
    Assert ((Get-Setting $Mine 'scroll_speed') -eq 0.55) 'and not saved'

    # The slider keeps DOM focus when the user switches to iRacing, but must still follow the app
    [void](Invoke-Page "(() => { document.hasFocus = () => false; const e = document.getElementById('speed'); e.focus(); e.value = '1.5'; })()")
    [void](Invoke-Page "document.getElementById('vr').click()")
    Wait-Until { (Get-Value 'speed') -eq '0.55' } 3 'the slider follows the app while another window has focus'
    [void](Invoke-Page "document.getElementById('vr').click()")
    Wait-Until { (Get-Setting $Mine 'vr_enabled') -eq $false } 3 'VR is off again'
    [void](Invoke-Page "delete document.hasFocus")

    # New state must not overwrite typing
    [void](Invoke-Page "(() => { const e = document.getElementById('name'); e.focus(); e.value = 'half a na'; })()")
    [void](Invoke-Page "document.getElementById('vr').click()")
    Wait-Until { (Get-Setting $Mine 'vr_enabled') -eq $true } 3 'VR on is saved'
    [void](Invoke-Page "document.getElementById('vr').click()")
    Wait-Until { (Get-Setting $Mine 'vr_enabled') -eq $false } 3 'VR off is saved again'
    Start-Sleep -Milliseconds 1200
    Assert ((Get-Value 'name') -ceq 'half a na') 'a name being typed is left alone'
    [void](Invoke-Page "document.getElementById('name').blur()")
    Wait-Until { (Get-Value 'name') -ceq $name } 3 'and follows the app again afterwards'
    Exit-App $p

    $p = Start-App
    Wait-Page
    Wait-Until { (Get-Value 'speed') -eq '0.55' } 3 'the speed is there after a restart'
    Assert ((Invoke-Page "document.getElementById('vr').checked") -eq $false) 'VR is still off'
    Assert ((Get-Value 'name') -ceq $name) 'the name is still there'

    $was = $original | ConvertFrom-Json
    $now = Get-Content -Raw -Encoding UTF8 -Path $Config | ConvertFrom-Json
    foreach ($section in $was.PSObject.Properties) {
        foreach ($kv in $section.Value.PSObject.Properties) {
            if ("$($section.Name).$($kv.Name)" -eq "$Mine.scroll_speed") { continue }
            # The app writes 0.5 as 0.50
            $a, $b = $kv.Value, $now.($section.Name).($kv.Name) | ForEach-Object { (ConvertTo-Json -Compress -InputObject $_) -replace '(\.\d*[1-9])0+(?=[,\]]|$)', '$1' }
            Assert ($a -ceq $b) "$($section.Name).$($kv.Name) is unchanged ($b)"
        }
    }

    Set-Control 'name' ''
    Wait-Until { (Get-Setting 'General' 'team_name') -ceq '' } 3 'the name can be cleared'
    Exit-App $p
}

function Test-Move {
    Write-Config "{`"$Mine`":{`"enabled`":true},`"$Mate`":{`"enabled`":true}}"
    $p = Start-App
    Wait-Page
    $script:flip = [bool]$ForceFail
    Assert ((Get-VisibleOverlays $p).Count -eq 0) 'no overlay is showing'
    Switch-Move 'Done moving'
    Wait-Text 'moveHint' 'Drag an overlay to move it. Drag its bottom-right corner to resize it.' 2
    Wait-Until { (Get-VisibleOverlays $p).Count -eq 2 } 3 'both overlays appear'
    Assert ((Invoke-Page 'document.documentElement.scrollHeight <= innerHeight') -eq $true) 'the page fits the window'

    Start-Sleep -Seconds 4  # let the traces grow
    foreach ($hwnd in Get-VisibleOverlays $p) {
        $title = [Win]::TextOf($hwnd)
        $a = [Win]::Capture($hwnd)
        Start-Sleep -Milliseconds 700
        $b = [Win]::Capture($hwnd)
        $front = [Win]::CountTrace($b, $true); $rear = [Win]::CountTrace($b, $false); $diff = [Win]::CountDifferent($a, $b)
        Assert ($front -gt 50 -and $rear -gt 50) "$title draws both traces ($front and $rear pixels)"
        Assert ($diff -gt 50) "$title is moving ($diff pixels changed)"
    }

    foreach ($o in $Mine, $Mate) {
        $hwnd = Get-VisibleOverlays $p | Where-Object { [Win]::TextOf($_) -eq $o }
        Assert ([Win]::Place($hwnd, 210, 130, 620, 310)) "$o is moved and resized"
        Wait-Until { (Get-Setting $o 'window_pos_x') -eq 210 -and (Get-Setting $o 'window_pos_y') -eq 130 -and
                     (Get-Setting $o 'window_size_x') -eq 620 -and (Get-Setting $o 'window_size_y') -eq 310 } 3 'its place is saved'
        Start-Sleep -Milliseconds 1000  # the save reloads the settings
        Assert ([Win]::IsWindowVisible($hwnd)) 'it stays visible after the reload'
    }

    # The switches still work in this mode
    [void](Invoke-Page "document.getElementById('mate').click()")
    Wait-Until { (Get-VisibleOverlays $p).Count -eq 1 } 3 'switching the teammate overlay off hides it'
    [void](Invoke-Page "document.getElementById('mate').click()")
    Wait-Until { (Get-VisibleOverlays $p).Count -eq 2 } 3 'and on shows it again'
    Assert ((Get-Setting $Mate 'window_pos_x') -eq 210) 'in the same place'

    Switch-Move 'Move & resize'
    Wait-Until { [Win]::Find($p.Id, 'overlay').Count -eq 0 } 3 'both overlays are gone'
    Exit-App $p
}

# ---- Run ---------------------------------------------------------------------------------------

$result = 'FAIL'
try {
    New-Item -ItemType Directory -Path $Work | Out-Null
    # Checked again here: something may have started during the build
    if (Get-Process -Name 'iRacingSim*', 'slide-guide-overlays*' -ErrorAction SilentlyContinue) { throw 'iRacing or Slide Guide Overlays is running' }
    $env:WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS = "--remote-debugging-port=$Port --remote-allow-origins=*"
    $script:flip = $false
    switch ($Case) {
        'toggles' { Test-Toggles }
        'status'  { Test-Status }
        'window'  { Test-Window }
        'settings' { Test-Settings }
        'move'    { Test-Move }
    }
    $result = 'PASS'
}
catch {
    Log "FAIL: $_ (line $($_.InvocationInfo.ScriptLineNumber))"
    if (Test-Path $AppLog) { Log '--- app log'; Get-Content $AppLog | Select-Object -Last 15 | ForEach-Object { Log $_ } }
}
finally {
    foreach ($p in $script:started) { if (-not $p.HasExited) { $p.Kill(); [void]$p.WaitForExit(5000) } }
    # Renamed into place so the runner never reads a half-written result
    Set-Content -Path (Join-Path $RunDir 'result.tmp') -Value $result -Encoding Ascii
    Rename-Item -Path (Join-Path $RunDir 'result.tmp') -NewName 'result.txt'
}
