# UI smoke cases for the management window. Started by sim-pc.ps1 in the logged-in desktop session.
# Runs the exe in a scratch folder with its own config.json and drives the page over the DevTools
# protocol. Writes log.txt, and PASS or FAIL to result.txt, in RunDir.
param(
    [Parameter(Mandatory = $true)][ValidateSet('toggles', 'status', 'window', 'settings', 'move', 'stack', 'menu', 'choices')][string]$Case,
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

Add-Type -ReferencedAssemblies System.Drawing, System.Core -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Globalization;
using System.IO;
using System.IO.MemoryMappedFiles;
using System.Net;
using System.Net.Sockets;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Text;
using System.Threading;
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
    // left, top, width, height
    public static int[] Rect(IntPtr h)
    {
        IntPtr old = SetThreadDpiAwarenessContext((IntPtr)(-1));
        try { RECT r; GetWindowRect(h, out r); return new int[] { r.l, r.t, r.r - r.l, r.b - r.t }; }
        finally { SetThreadDpiAwarenessContext(old); }
    }
    // One of several equally high rows of a capture
    public static int[] Row(int[] px, int rows, int i)
    {
        int n = px.Length / rows;
        var row = new int[n];
        Array.Copy(px, i * n, row, 0, n);
        return row;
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
    // White or gray pixels, as in a name, between two lines of a capture
    public static int CountText(int[] px, int width, int top, int bottom)
    {
        int n = 0;
        for (int i = top * width; i < bottom * width; i++) { int r = px[i] >> 16 & 255, g = px[i] >> 8 & 255, b = px[i] & 255; if (r > 90 && Math.Abs(r - g) < 12 && Math.Abs(g - b) < 12) n++; }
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

    [DllImport("user32.dll")] static extern bool SetCursorPos(int x, int y);
    [DllImport("user32.dll")] static extern void mouse_event(uint flags, int dx, int dy, uint data, UIntPtr extra);
    [DllImport("user32.dll")] static extern void keybd_event(byte vk, byte scan, uint flags, UIntPtr extra);
    [DllImport("user32.dll")] static extern IntPtr SendMessage(IntPtr h, uint msg, IntPtr w, IntPtr l);
    [DllImport("user32.dll")] static extern bool PostThreadMessage(uint thread, uint msg, IntPtr w, IntPtr l);
    [DllImport("user32.dll")] static extern int GetMenuItemCount(IntPtr menu);
    [DllImport("user32.dll")] static extern uint GetMenuState(IntPtr menu, uint item, uint flags);
    [DllImport("user32.dll")] static extern bool GetMenuItemRect(IntPtr h, IntPtr menu, uint item, out RECT r);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetMenuString(IntPtr menu, uint item, StringBuilder s, int n, uint flags);
    [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();

    // Moves the real mouse. Physical pixels, so only from a DPI aware thread.
    static void Click(int x, int y)
    {
        SetCursorPos(x, y);
        Thread.Sleep(100);
        mouse_event(2, 0, 0, 0, UIntPtr.Zero);
        Thread.Sleep(50);
        mouse_event(4, 0, 0, 0, UIntPtr.Zero);
    }
    // A point in the window, in the coordinates of a process that isn't DPI aware
    public static void ClickIn(IntPtr h, int x, int y)
    {
        int width = Rect(h)[2];
        IntPtr old = SetThreadDpiAwarenessContext((IntPtr)(-4));
        try
        {
            RECT r;
            GetWindowRect(h, out r);
            double scale = (r.r - r.l) / (double)width;
            Click(r.l + (int)(x * scale), r.t + (int)(y * scale));
        }
        finally { SetThreadDpiAwarenessContext(old); }
    }
    public static void Escape()
    {
        keybd_event(0x1B, 0, 0, UIntPtr.Zero);
        keybd_event(0x1B, 0, 2, UIntPtr.Zero);
    }
    // As if the hotkey was pressed, without pressing keys that another program might take
    public static void PostHotkey(IntPtr anyWindowOfThread, int id)
    {
        int pid;
        PostThreadMessage(GetWindowThreadProcessId(anyWindowOfThread, out pid), 0x0312, (IntPtr)id, IntPtr.Zero);
    }

    static IntPtr MenuOf(IntPtr popup) { return SendMessage(popup, 0x01E1, IntPtr.Zero, IntPtr.Zero); }  // MN_GETHMENU
    // The items of an open menu window: text, with a * if checked and a - if disabled
    public static string[] MenuItems(IntPtr popup)
    {
        IntPtr menu = MenuOf(popup);
        var items = new string[Math.Max(0, GetMenuItemCount(menu))];
        for (uint i = 0; i < items.Length; i++)
        {
            var s = new StringBuilder(512);
            GetMenuString(menu, i, s, 512, 0x400);  // MF_BYPOSITION
            uint state = GetMenuState(menu, i, 0x400) & 0xFF;
            items[i] = s + ((state & 8) != 0 ? "*" : "") + ((state & 3) != 0 ? "-" : "");
        }
        return items;
    }
    public static void ClickMenuItem(IntPtr popup, int i)
    {
        IntPtr old = SetThreadDpiAwarenessContext((IntPtr)(-4));
        try
        {
            RECT r;
            if (!GetMenuItemRect(IntPtr.Zero, MenuOf(popup), (uint)i, out r)) throw new Exception("GetMenuItemRect failed");
            Click((r.l + r.r) / 2, (r.t + r.b) / 2);
        }
        finally { SetThreadDpiAwarenessContext(old); }
    }
}

// An empty window of another program, with a thread that answers its messages
public sealed class FakeWindow : IDisposable
{
    [StructLayout(LayoutKind.Sequential)] struct WNDCLASS { public uint style; public IntPtr proc; public int clsExtra, wndExtra; public IntPtr inst, icon, cursor, brush, menu; [MarshalAs(UnmanagedType.LPWStr)] public string name; }
    [StructLayout(LayoutKind.Sequential)] struct MSG { public IntPtr hwnd; public uint message; public IntPtr w, l; public uint time; public int x, y, extra; }
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode)] static extern IntPtr GetModuleHandle(string name);
    [DllImport("kernel32.dll", CharSet = CharSet.Ansi)] static extern IntPtr GetProcAddress(IntPtr module, string name);
    [DllImport("user32.dll", EntryPoint = "RegisterClassW")] static extern ushort RegisterClass(ref WNDCLASS c);
    [DllImport("user32.dll", EntryPoint = "CreateWindowExW", CharSet = CharSet.Unicode)] static extern IntPtr CreateWindowEx(uint ex, string cls, string title, uint style, int x, int y, int w, int h, IntPtr parent, IntPtr menu, IntPtr inst, IntPtr param);
    [DllImport("user32.dll", EntryPoint = "GetMessageW")] static extern int GetMessage(out MSG m, IntPtr h, uint min, uint max);
    [DllImport("user32.dll", EntryPoint = "DispatchMessageW")] static extern IntPtr DispatchMessage(ref MSG m);
    public IntPtr Hwnd;
    readonly Thread thread;

    public FakeWindow(string cls, int x, int y)
    {
        var made = new ManualResetEvent(false);
        thread = new Thread(() =>
        {
            var c = new WNDCLASS { proc = GetProcAddress(GetModuleHandle("user32.dll"), "DefWindowProcW"), brush = (IntPtr)6, name = cls };
            RegisterClass(ref c);
            Hwnd = CreateWindowEx(0x88, cls, cls, 0x90000000, x, y, 150, 100, IntPtr.Zero, IntPtr.Zero, IntPtr.Zero, IntPtr.Zero);  // topmost tool window, visible popup
            made.Set();
            MSG m;
            while (GetMessage(out m, IntPtr.Zero, 0, 0) > 0 && m.message != 0x8000) DispatchMessage(ref m);  // the window goes with the thread
        });
        thread.IsBackground = true;
        thread.Start();
        made.WaitOne();
        if (Hwnd == IntPtr.Zero) throw new Exception("could not create a window");
    }
    public void Dispose() { Win.PostMessage(Hwnd, 0x8000, IntPtr.Zero, IntPtr.Zero); thread.Join(2000); }
}

// An iRacing session as other programs see it, with only the values the overlay reads. The layout is
// in irsdk/irsdk_defines.h. Other iRacing tools running on this PC may react to it too.
public sealed class FakeSim : IDisposable
{
    const int YamlAt = 256, VarsAt = 1024, RowAt = 4096, Tick = 48;
    readonly MemoryMappedFile map;
    readonly MemoryMappedViewAccessor mem;
    readonly EventWaitHandle ready;
    readonly Timer timer;
    int vars = 0;
    bool ended = false;

    public FakeSim()
    {
        try { map = MemoryMappedFile.CreateNew("Local\\IRSDKMemMapFileName", 8192); }
        catch (IOException) { throw new Exception("there already is an iRacing session. Close iRacing and every iRacing tool, then try again"); }
        mem = map.CreateViewAccessor();
        ready = new EventWaitHandle(false, EventResetMode.AutoReset, "Local\\IRSDKDataValidEvent");

        AddVar("IsOnTrack", 1, 0);
        AddVar("IsOnTrackCar", 1, 1);
        AddVar("VelocityX", 4, 4);
        AddVar("VelocityY", 4, 8);
        AddVar("YawRate", 4, 12);
        AddVar("SteeringWheelAngle", 4, 16);
        mem.Write(RowAt + 4, 40f);
        mem.Write(RowAt + 8, 1f);
        mem.Write(RowAt + 12, 0.1f);
        mem.Write(RowAt + 16, 0.2f);
        SetOnTrack(true);

        byte[] yaml = Encoding.ASCII.GetBytes("---\nWeekendInfo:\n SubSessionID: 1\nDriverInfo:\n DriverCarIdx: 0\n DriverUserID: 1\n...\n");
        mem.WriteArray(YamlAt, yaml, 0, yaml.Length);

        // irsdk_header: ver, status, tickRate, sessionInfo update/length/offset, vars count/offset, buffer count/length, padding, varBuf[0]
        int[] header = { 2, 1, 60, 1, yaml.Length + 1, YamlAt, vars, VarsAt, 1, 20, 0, 0, 1, RowAt };
        mem.WriteArray(0, header, 0, header.Length);
        timer = new Timer(OnTick, null, 0, 16);
    }

    void AddVar(string name, int type, int offset)  // irsdk_bool = 1, irsdk_float = 4
    {
        int at = VarsAt + 144 * vars++;
        mem.Write(at, type);
        mem.Write(at + 4, offset);
        mem.Write(at + 8, 1);
        byte[] n = Encoding.ASCII.GetBytes(name);
        mem.WriteArray(at + 16, n, 0, n.Length);
    }

    void OnTick(object state)
    {
        lock (mem)
        {
            if (ended) return;
            mem.Write(Tick, mem.ReadInt32(Tick) + 1);
            ready.Set();
        }
    }

    // Off track, iRacing is only connected
    public void SetOnTrack(bool on)
    {
        lock (mem) { mem.Write(RowAt, on); mem.Write(RowAt + 1, on); }
    }

    public void Dispose()
    {
        lock (mem)
        {
            if (ended) return;
            ended = true;
            mem.Write(4, 0);  // programs that still have the mapping open see the session end
        }
        timer.Dispose();
        mem.Dispose();
        map.Dispose();
        ready.Dispose();
    }
}

// A team relay with any number of teammates driving at once. It sends in the background, because the
// app drops a teammate after a second without packets.
public sealed class FakeRelay : IDisposable
{
    public readonly string Key = Guid.NewGuid().ToString("N");  // throwaway
    public readonly int Port;
    readonly UdpClient udp = new UdpClient(new IPEndPoint(IPAddress.Loopback, 0));
    readonly HMACSHA256 hmac;
    readonly Dictionary<string, double> drivers = new Dictionary<string, double>();
    readonly Timer timer;
    long seq = DateTimeOffset.UtcNow.ToUnixTimeMilliseconds();
    IPEndPoint app;  // known from its keepalives
    int received = 0;
    bool closed = false;

    public FakeRelay()
    {
        Port = ((IPEndPoint)udp.Client.LocalEndPoint).Port;
        hmac = new HMACSHA256(Encoding.ASCII.GetBytes(Key));
        timer = new Timer(OnTick, null, 0, 50);
    }

    // Packets from the app so far
    public int Received { get { lock (drivers) return received; } }

    // Swing 0 draws straight lines, anything else moves them up and down
    public void Drive(string name, double swing) { lock (drivers) drivers[name] = swing; }
    public void Stop(string name) { lock (drivers) drivers.Remove(name); }

    void OnTick(object state)
    {
        lock (drivers)
        {
            if (closed) return;
            try
            {
                while (udp.Available > 0) { udp.Receive(ref app); received++; }
                if (app == null) return;
                foreach (var d in drivers)
                {
                    seq++;
                    double vy = 3 + d.Value * Math.Sin(seq * 0.3);
                    byte[] body = Encoding.UTF8.GetBytes("{\"v\":1,\"name\":\"" + d.Key.Replace("\\", "\\\\").Replace("\"", "\\\"") + "\",\"driving\":true,\"seq\":" + seq + ",\"ts\":1," +
                        "\"slip\":{\"VelocityX\":40,\"VelocityY\":" + vy.ToString("F4", CultureInfo.InvariantCulture) + ",\"YawRate\":0.1,\"SteeringWheelAngle\":0.2}," +
                        "\"geom\":{\"cg_to_front_axle_m\":1.3,\"cg_to_rear_axle_m\":1.4,\"steering_ratio\":14}}");
                    byte[] tag = hmac.ComputeHash(body);
                    var packet = new byte[tag.Length + body.Length];
                    tag.CopyTo(packet, 0);
                    body.CopyTo(packet, tag.Length);
                    udp.Send(packet, packet.Length, app);
                }
            }
            catch (SocketException) { }  // the app has exited
        }
    }

    public void Dispose()
    {
        lock (drivers) { closed = true; udp.Close(); }
        timer.Dispose();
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

# "No" in the message about the missing web view runtime
function Close-RuntimeMessage($p) {
    [void][Win]::PostMessage([Win]::Find($p.Id, '#32770')[0], 0x0111, [IntPtr]7, [IntPtr]::Zero)  # WM_COMMAND
    Wait-Until { [Win]::Find($p.Id, '#32770').Count -eq 0 } 3 'No closes the message'
}

function Switch-Move([string]$label) {
    [void](Invoke-Page "document.getElementById('move').click()")
    Wait-Text 'move' $label 3
}

# ---- Cases -------------------------------------------------------------------------------------

function Test-Toggles {
    Write-Config "{`"$Mine`":{`"enabled`":true}}"
    $p = Start-App
    Wait-Page
    $script:flip = [bool]$ForceFail
    Assert ((Get-Switch $Mine) -eq $true) 'my switch starts on'
    Wait-Text 'teammate' "Team sharing isn't set up on this PC" 2

    foreach ($round in 1, 2) {
        $want = -not (Get-Switch $Mine)
        [void](Invoke-Page "document.querySelector('[data-overlay=$Mine]').click()")
        Wait-Until { (Get-Enabled $Mine) -eq $want } 5 "clicking the switch saves enabled=$want"
        Start-Sleep -Milliseconds 1200  # past the page's own re-check
        Assert ((Get-Switch $Mine) -eq $want) "the switch stays at $want"
    }

    $c = Get-Content -Raw -Encoding UTF8 -Path $Config | ConvertFrom-Json
    $want = -not $c.$Mine.enabled
    $c.$Mine.enabled = $want
    Write-Config ($c | ConvertTo-Json -Depth 32)
    Wait-Until { (Get-Switch $Mine) -eq $want } 5 "editing config.json sets the switch to $want"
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
    $relay = New-Object FakeRelay
    try {
        Write-Config "{`"General`":{`"team_key`":`"$($relay.Key)`",`"team_name`":`"Smoke Driver`",`"relay_host`":`"127.0.0.1`",`"relay_port`":$($relay.Port)}}"
        $p = Start-App
        Wait-Page
        $script:flip = [bool]$ForceFail
        Wait-Text 'statusDetail' "Start iRacing and your overlay appears when you're on track" 2
        Wait-Text 'teammate' 'No teammate is driving' 2
        Wait-Until { $relay.Received -gt 0 } 5 'the app sends a keepalive to the relay'

        $name = "Zo$([char]0xEB) <b>Tester</b>"
        $relay.Drive($name, 0)
        Wait-Text 'teammate' "$name is driving now" 5
        $relay.Stop($name)
        Wait-Text 'teammate' 'No teammate is driving' 3  # packets have stopped
        Exit-App $p
    }
    finally { $relay.Dispose() }
}

function Test-Window {
    Write-Config "{`"$Mine`":{`"enabled`":true}}"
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
    Wait-Until { (Get-VisibleOverlays $p).Count -eq 1 } 3 'Move & resize shows the overlay'
    [void][Win]::PostMessage($hwnd, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero)
    Wait-Until { -not (Test-PanelVisible $p) } 3 'the window can be closed during Move & resize'
    Start-Sleep -Seconds 1
    Assert ((Get-VisibleOverlays $p).Count -eq 1) 'the overlay stays'
    [void][Win]::PostMessage($hwnd, 0x8001, [IntPtr]::Zero, [IntPtr]::Zero)  # PANEL_WM_SHOW
    Wait-Page
    Wait-Text 'move' 'Done moving' 2
    Switch-Move 'Move & resize'
    Wait-Until { (Get-VisibleOverlays $p).Count -eq 0 } 3 'and goes away when it ends'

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
    Close-RuntimeMessage $p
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
    Wait-Until { (Get-Setting $Mine 'scroll_speed') -eq 0.55 } 3 'the speed is saved'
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
    # One overlay window with a stacked row: mine on top, the teammate's below it
    Write-Config "{`"$Mine`":{`"enabled`":true},`"StackedTeammates`":{`"Bert`":`"below`"}}"
    $p = Start-App
    Wait-Page
    $script:flip = [bool]$ForceFail
    Assert ((Get-VisibleOverlays $p).Count -eq 0) 'no overlay is showing'
    Switch-Move 'Done moving'
    Wait-Text 'moveHint' 'Drag an overlay to move it. Drag its bottom-right corner to resize it.' 2
    Wait-Until { (Get-VisibleOverlays $p).Count -eq 1 } 3 'the overlay appears'
    Assert ((Invoke-Page 'document.documentElement.scrollHeight <= innerHeight') -eq $true) 'the page fits the window'

    Start-Sleep -Seconds 4  # let the traces grow
    $hwnd = (Get-VisibleOverlays $p)[0]
    $a = [Win]::Capture($hwnd)
    Start-Sleep -Milliseconds 700
    $b = [Win]::Capture($hwnd)
    foreach ($i in 0, 1) {
        $row = [Win]::Row($b, 2, $i)
        $front = [Win]::CountTrace($row, $true); $rear = [Win]::CountTrace($row, $false); $diff = [Win]::CountDifferent([Win]::Row($a, 2, $i), $row)
        Assert ($front -gt 50 -and $rear -gt 50) "row $i draws both traces ($front and $rear pixels)"
        Assert ($diff -gt 50) "row $i is moving ($diff pixels changed)"
    }

    Assert ([Win]::Place($hwnd, 210, 130, 620, 310)) 'the overlay is moved and resized'
    Wait-Until { (Get-Setting $Mine 'window_pos_x') -eq 210 -and (Get-Setting $Mine 'window_pos_y') -eq 130 -and
                 (Get-Setting $Mine 'window_size_x') -eq 620 -and (Get-Setting $Mine 'window_size_y') -eq 155 } 3 'the place of my row is saved'
    Start-Sleep -Milliseconds 1000  # the save reloads the settings
    Assert ([Win]::IsWindowVisible($hwnd)) 'it stays visible after the reload'

    # The switch still works in this mode
    [void](Invoke-Page "document.getElementById('mine').click()")
    Wait-Until { (Get-VisibleOverlays $p).Count -eq 0 } 3 'switching the overlay off hides it'
    [void](Invoke-Page "document.getElementById('mine').click()")
    Wait-Rect $p '210 130 620 310' 'and on shows it again in the same place'

    Switch-Move 'Move & resize'
    Wait-Until { [Win]::Find($p.Id, 'overlay').Count -eq 0 } 3 'the overlay is gone'
    Exit-App $p
}

# Null puts the setting back to nobody stacked
function Set-Stack($stack) {
    $c = Get-Content -Raw -Encoding UTF8 -Path $Config | ConvertFrom-Json
    $c.PSObject.Properties.Remove('StackedTeammates')
    if ($stack) { $c | Add-Member 'StackedTeammates' $stack }
    Write-Config ($c | ConvertTo-Json -Depth 32)
}

function Wait-Rect($p, [string]$want, [string]$what) {
    Wait-Until { $o = Get-VisibleOverlays $p; $o.Count -eq 1 -and "$([Win]::Rect($o[0]))" -eq $want } 5 "$what ($want)"
}

# Which rows, from top to bottom, change within half a second
function Get-MovingRows($p, [int]$rows = 3) {
    $hwnd = (Get-VisibleOverlays $p)[0]
    $a = [Win]::Capture($hwnd)
    Start-Sleep -Milliseconds 500
    $b = [Win]::Capture($hwnd)
    return "$(0..($rows - 1) | Where-Object { [Win]::CountDifferent([Win]::Row($a, $rows, $_), [Win]::Row($b, $rows, $_)) -gt 0 })"
}

function Test-Stack {
    $relay = New-Object FakeRelay
    $sim = $null
    try {
        # Small and fast, so a row's history fills in about half a second. A section of the wrong type is ignored.
        Write-Config @"
{"General":{"team_key":"$($relay.Key)","team_name":"Smoke Driver","relay_host":"127.0.0.1","relay_port":$($relay.Port)},
 "$Mine":{"enabled":true,"scroll_speed":8,"background_col":[0,0,0,1],"window_pos_x":600,"window_pos_y":400,"window_size_x":200,"window_size_y":120},
 "StackedTeammates":[1]}
"@
        $a = "Zo$([char]0xEB)"; $b = 'Bert'
        $relay.Drive($a, 0)
        $relay.Drive($b, 0)
        $p = Start-App
        Wait-Page
        $script:flip = [bool]$ForceFail
        Assert ((Get-VisibleOverlays $p).Count -eq 0) 'no overlay is showing without iRacing'
        $sim = New-Object FakeSim
        Wait-Rect $p '600 400 200 120' 'on track the overlay appears, one row at the saved place'
        $sim.SetOnTrack($false)
        Wait-Until { (Get-VisibleOverlays $p).Count -eq 0 } 5 'with nobody stacked, leaving the track hides it'
        $sim.SetOnTrack($true)
        Wait-Rect $p '600 400 200 120' 'back on track it returns'

        Set-Stack @{ $a = 'above'; $b = 'below'; 'Bad' = 'left'; 'Worse' = 7 }
        Wait-Rect $p '600 280 200 360' 'one above and one below make three rows around mine'

        Start-Sleep -Milliseconds 1500  # let the histories fill
        $px = [Win]::Capture((Get-VisibleOverlays $p)[0])
        foreach ($i in 0..2) {
            $row = [Win]::Row($px, 3, $i)
            Assert ([Win]::CountTrace($row, $true) -gt 50 -and [Win]::CountTrace($row, $false) -gt 50) "row $i draws both traces"
        }
        Assert ((Get-MovingRows $p) -eq '') 'with steady data nothing moves'
        $relay.Drive($a, 2)
        Start-Sleep -Milliseconds 1500
        Assert ((Get-MovingRows $p) -eq '0') "only the top row follows the first teammate's data"
        $relay.Drive($a, 0)
        $relay.Drive($b, 2)
        Start-Sleep -Milliseconds 1500
        Assert ((Get-MovingRows $p) -eq '2') "only the bottom row follows the second teammate's data"

        $sim.SetOnTrack($false)
        Wait-Text 'status' 'iRacing connected' 3
        Wait-Text 'statusDetail' 'Your overlay is showing so you can watch your teammates' 1
        Start-Sleep -Milliseconds 1500
        Assert ((Get-MovingRows $p) -eq '2') 'off track the overlay stays and still follows the teammate'
        $row = [Win]::Row([Win]::Capture((Get-VisibleOverlays $p)[0]), 3, 1)
        $flat = [Win]::CountTrace($row, $false)
        Assert ($flat -gt 50 -and [Win]::CountDifferent([Win]::Row($px, 3, 1), $row) -gt 50) 'my own row is flat'
        $relay.Stop($b)
        Start-Sleep -Milliseconds 2500
        Assert ((Get-MovingRows $p) -eq '') 'a teammate who stops sending goes flat'
        Wait-Rect $p '600 280 200 360' 'and keeps the row'

        Switch-Move 'Done moving'
        Start-Sleep -Seconds 1
        Assert ((Get-MovingRows $p) -eq '1 2') 'in Move & resize the rows without data show moving samples'
        Assert ([Win]::Place((Get-VisibleOverlays $p)[0], 500, 200, 240, 450)) 'the window is moved and resized'
        Wait-Until { (Get-Setting $Mine 'window_size_y') -eq 150 } 3 'the saved height is one row'
        Assert ("$(Get-Setting $Mine 'window_pos_x') $(Get-Setting $Mine 'window_pos_y') $(Get-Setting $Mine 'window_size_x')" -eq '500 350 240') 'the saved place is my row'
        Start-Sleep -Milliseconds 1000  # the save reloads the settings
        Wait-Rect $p '500 200 240 450' 'the window stays as it was'
        Assert ((Get-Setting $Mine 'window_size_y') -eq 150) 'and the saved height too'
        Switch-Move 'Move & resize'

        $long = 'Maximilian von und zu Habsburg-L'  # 32 characters, the longest name there is
        $relay.Drive($long, 0)
        Set-Stack @{ $long = 'above'; $b = 'below' }
        Start-Sleep -Milliseconds 1500
        $px = [Win]::Capture((Get-VisibleOverlays $p)[0])
        Assert ([Win]::CountText($px, 240, 8, 32) -gt 50) 'a long name is shown'
        Assert ([Win]::CountText($px, 240, 34, 110) -eq 0) 'and does not wrap over the graph'

        $sim.SetOnTrack($true)
        Wait-Text 'status' 'On track' 3
        Set-Stack $null
        Wait-Rect $p '500 350 240 150' 'with nobody stacked only my row is left, in the same place'
        $sim.SetOnTrack($false)
        Wait-Until { (Get-VisibleOverlays $p).Count -eq 0 } 5 'and leaving the track hides it again'
        $sim.SetOnTrack($true)
        Wait-Until { (Get-VisibleOverlays $p).Count -eq 1 } 5 'on track it shows'
        $sim.Dispose()
        Wait-Until { (Get-VisibleOverlays $p).Count -eq 0 } 5 'ending the session hides it'
        Exit-App $p
    }
    finally { if ($sim) { $sim.Dispose() }; $relay.Dispose() }
}

# Open menu windows: the menu, then its open submenu
function Get-Menus($p) { return @([Win]::Find($p.Id, '#32768') | Where-Object { [Win]::IsWindowVisible($_) }) }

# Clicks the button in the lower left corner of my own row, which is 120 high here
function Open-Menu($p, [int]$rowsAbove) {
    $hwnd = (Get-VisibleOverlays $p)[0]
    [Win]::ClickIn($hwnd, 19, ($rowsAbove + 1) * 120 - 19)
    Wait-Until { (Get-Menus $p).Count -eq 1 } 3 'a click on the button opens the menu'
    return (Get-Menus $p)[0]
}

function Select-Position($p, $menu, [string]$item, [string]$position) {
    $i = [Array]::IndexOf([Win]::MenuItems($menu), $item)
    Assert ($i -ge 0) "the menu has '$item'"
    [Win]::ClickMenuItem($menu, $i)
    Wait-Until { (Get-Menus $p).Count -eq 2 } 3 'its submenu opens'
    $sub = Get-Menus $p | Where-Object { $_ -ne $menu }
    $j = [Array]::IndexOf(@('Off', 'Above', 'Below'), $position)
    $script:positions = "$([Win]::MenuItems($sub))"
    [Win]::ClickMenuItem($sub, $j)
    Wait-Until { (Get-Menus $p).Count -eq 0 } 3 "$position closes the menu"
}

function Test-Menu {
    $relay = New-Object FakeRelay
    $sim = $null; $iracing = $null; $other = $null
    try {
        Write-Config @"
{"General":{"team_key":"$($relay.Key)","team_name":"Smoke Driver","relay_host":"127.0.0.1","relay_port":$($relay.Port)},
 "$Mine":{"enabled":true,"scroll_speed":8,"background_col":[0,0,0,1],"window_pos_x":600,"window_pos_y":400,"window_size_x":200,"window_size_y":120},
 "StackedTeammates":{"Bert":"above"}}
"@
        $odd = "Zo$([char]0xEB) `"&\"
        $oddItem = "Stack Zo$([char]0xEB) `"&&\"
        $relay.Drive('Bert', 2)
        $relay.Drive($odd, 0)
        $sim = New-Object FakeSim
        $iracing = New-Object FakeWindow('SimWinClass', 40, 40)
        $other = New-Object FakeWindow('SlideGuideSmokeOther', 240, 40)
        $p = Start-App
        Wait-Text 'status' 'On track' 20
        Wait-Rect $p '600 280 200 240' 'on track, with one teammate above'
        Wait-Until { (Invoke-Page "document.querySelectorAll('#stack fieldset').length") -eq 3 } 5 'both teammates are heard from'
        $script:flip = [bool]$ForceFail

        $menu = Open-Menu $p 1
        $items = [Win]::MenuItems($menu)
        Assert (($items -join '|') -ceq "Stack Bert|$oddItem|Stack my relayed data") "the menu lists everyone ($($items -join '|'))"
        Assert ([Win]::GetForegroundWindow() -ne (Get-Panel $p)) 'the Slide Guide window stays behind the game'
        $before = $relay.Received
        $clock = [Diagnostics.Stopwatch]::StartNew()
        Start-Sleep -Milliseconds 1000
        $moving = Get-MovingRows $p 2
        Start-Sleep -Milliseconds ([Math]::Max(0, 3000 - $clock.ElapsedMilliseconds))
        $n = $relay.Received - $before
        Assert ((Get-Menus $p).Count -eq 1) 'the menu is still open after 3 s'
        Assert ($n -ge 40) "packets kept coming while it was open ($n)"
        Assert ($moving -eq '0') "and the teammate's row kept moving ($moving)"

        Select-Position $p $menu $oddItem 'Below'
        Assert ($script:positions -eq 'Off* Above Below') "Off was marked ($script:positions)"
        Wait-Until { (Get-Setting 'StackedTeammates' $odd) -eq 'below' } 3 'Below is saved'
        Wait-Rect $p '600 280 200 360' 'the overlay grows by a row'
        Wait-Until { [Win]::GetForegroundWindow() -eq $iracing.Hwnd } 2 'iRacing gets the focus back'
        Exit-App $p

        $p = Start-App
        Wait-Text 'status' 'On track' 20
        Wait-Rect $p '600 280 200 360' 'the choice survives a restart'
        [void][Win]::PostMessage((Get-Panel $p), 0x0010, [IntPtr]::Zero, [IntPtr]::Zero)  # WM_CLOSE
        Wait-Until { -not (Test-PanelVisible $p) } 3 'the window is closed'
        Select-Position $p (Open-Menu $p 1) $oddItem 'Off'
        Assert ($script:positions -eq 'Off Above Below*') "Below was marked ($script:positions)"
        Wait-Until { $c = Get-Content -Raw -Encoding UTF8 $Config | ConvertFrom-Json; $c.StackedTeammates.Bert -eq 'above' -and -not $c.StackedTeammates.$odd } 3 'Off removes the teammate from the settings'
        Wait-Rect $p '600 280 200 240' 'and from the overlay'
        Select-Position $p (Open-Menu $p 1) 'Stack my relayed data' 'Above'
        Wait-Until { (Get-Setting 'StackedTeammates' 'Smoke Driver') -eq 'above' } 3 'my own data can be stacked'
        Wait-Rect $p '600 160 200 360' 'above'

        $saved = Get-Content -Raw -Encoding UTF8 $Config
        [void](Open-Menu $p 2)
        [Win]::Escape()
        Wait-Until { (Get-Menus $p).Count -eq 0 } 3 'Esc closes the menu'
        Wait-Until { [Win]::GetForegroundWindow() -eq $iracing.Hwnd } 2 'and iRacing gets the focus back'
        $menu = Open-Menu $p 2
        [Win]::ClickIn((Get-VisibleOverlays $p)[0], 9, 331)  # the menu opened at the mouse and covers the rest of the button
        Wait-Until { (Get-Menus $p) -notcontains $menu } 3 'clicking the button again closes the menu'
        Start-Sleep -Milliseconds 500
        Assert ((Get-Menus $p).Count -eq 0) 'and does not open it again'
        [void](Open-Menu $p 2)
        [Win]::ClickIn($other.Hwnd, 75, 50)
        Wait-Until { (Get-Menus $p).Count -eq 0 } 3 'a click on another program closes the menu'
        Start-Sleep -Milliseconds 500
        Assert ([Win]::GetForegroundWindow() -eq $other.Hwnd) 'and that program keeps the focus'
        Assert ((Get-Content -Raw -Encoding UTF8 $Config) -ceq $saved) 'neither changes the settings'
        Assert (-not (Select-String -Path $AppLog -SimpleMatch 'window: could not' -Quiet)) 'closing a menu is not logged as a failure'

        [Win]::PostHotkey((Get-VisibleOverlays $p)[0], 0)  # Hotkey::UiEdit
        Start-Sleep -Milliseconds 500
        [void](Open-Menu $p 2)
        [Win]::Escape()
        Wait-Until { (Get-Menus $p).Count -eq 0 } 3 'the button works in Move & resize too'
        [Win]::PostHotkey((Get-VisibleOverlays $p)[0], 0)
        Start-Sleep -Milliseconds 500
        [void](Open-Menu $p 2)
        [Win]::PostHotkey((Get-VisibleOverlays $p)[0], 4)  # Hotkey::Exit
        Assert ($p.WaitForExit(8000)) 'the exit hotkey works while the menu is open'
        Assert ($p.ExitCode -eq 0) 'the exit code is 0'

        $env:WEBVIEW2_BROWSER_EXECUTABLE_FOLDER = Join-Path $RunDir 'no-runtime'
        $p = Start-App
        Wait-Until { [Win]::Find($p.Id, '#32770').Count -gt 0 } 10 'a missing runtime shows a message'
        Close-RuntimeMessage $p
        Wait-Rect $p '600 160 200 360' 'the overlay shows without the runtime'
        Select-Position $p (Open-Menu $p 2) 'Stack Bert' 'Below'
        Wait-Until { (Get-Setting 'StackedTeammates' 'Bert') -eq 'below' } 3 'the menu works without the runtime'
    }
    finally { foreach ($d in $sim, $iracing, $other, $relay) { if ($d) { $d.Dispose() } } }
}

# The page's rows as "name=position", in order
function Get-Choices {
    return Invoke-Page "[...document.querySelectorAll('#stack fieldset')].map(f => f.querySelector('legend').firstChild.textContent + '=' + (f.querySelector(':checked') || {}).value).join('|')"
}

function Set-Choice([int]$row, [string]$pos) { [void](Invoke-Page "document.querySelectorAll('#stack fieldset')[$row].querySelector('[value=$pos]').click()") }

function Test-Choices {
    $relay = New-Object FakeRelay
    try {
        # Hand edits can leave a section of the wrong type
        Write-Config "{`"General`":{`"team_key`":`"$($relay.Key)`",`"relay_host`":`"127.0.0.1`",`"relay_port`":$($relay.Port)},`"StackedTeammates`":[1]}"
        $p = Start-App
        Wait-Page
        $script:flip = [bool]$ForceFail
        Wait-Text 'noMates' 'No teammates heard from yet' 3
        $c = Get-Content -Raw -Encoding UTF8 $Config | ConvertFrom-Json
        $c.General | Add-Member team_name 'Smoke Driver'
        Write-Config ($c | ConvertTo-Json -Depth 32)
        Wait-Until { (Get-Choices) -ceq 'My relayed data=off' } 5 'my own data is listed once my name is known'
        Wait-Text 'noMates' '' 1

        $odd = "Zo$([char]0xEB) `"&\ <b>"
        $relay.Drive('Bert', 0)
        $relay.Drive($odd, 0)
        Wait-Until { (Get-Choices) -ceq "Bert=off|$odd=off|My relayed data=off" } 5 'everyone heard from is listed'

        $names = 'Bert', $odd, 'Smoke Driver'
        foreach ($i in 0..2) {
            foreach ($pos in 'above', 'below', 'off') {
                Set-Choice $i $pos
                Wait-Until { $v = Get-Setting 'StackedTeammates' $names[$i]; $(if ($pos -eq 'off') { $null -eq $v -and (Get-Setting 'General' 'team_name') } else { $v -ceq $pos }) } 3 "$($names[$i]) $pos is saved"
            }
        }

        Set-Stack @{ 'Bert' = 'below'; $odd = 'left'; 'Never Heard' = 'above' }
        Wait-Until { (Get-Choices) -ceq "Bert=below|Never Heard=above|$odd=off|My relayed data=off" } 5 'edits to config.json show up, with teammates never heard from'
        # New state must not rebuild a row that is in use
        [void](Invoke-Page "document.querySelector('#stack fieldset [value=above]').focus()")
        Set-Stack @{ 'Bert' = 'above'; 'Never Heard' = 'below' }
        Wait-Until { (Get-Choices) -ceq "Bert=above|Never Heard=below|$odd=off|My relayed data=off" } 5 'and again'
        Assert ((Invoke-Page "document.activeElement.value + document.activeElement.name") -eq 'abovestack0') 'the focus stays on the choice'
        Set-Choice 1 'off'
        Wait-Until { (Get-Choices) -ceq "Bert=above|$odd=off|My relayed data=off" } 3 'a teammate never heard from is gone once switched off'

        Set-Choice 2 'below'
        Wait-Until { (Get-Setting 'StackedTeammates' 'Smoke Driver') -eq 'below' } 3 'my own data is stacked'
        Set-Control 'name' 'New Name'
        Wait-Until { (Get-Setting 'StackedTeammates' 'New Name') -eq 'below' } 5 'my row follows my new name'
        Wait-Until { (Get-Choices) -ceq "Bert=above|$odd=off|My relayed data=below" } 3 'and leaves nothing under the old one'

        [void](Invoke-Page "chrome.webview.postMessage({ cmd: 'stack', name: 'Bert', pos: 'left' })")
        Wait-Until { Select-String -Path $AppLog -SimpleMatch 'Ignored an invalid window command' -Quiet } 3 'an invalid position is logged'
        Assert ((Get-Setting 'StackedTeammates' 'Bert') -eq 'above') 'and not saved'
        Exit-App $p
    }
    finally { $relay.Dispose() }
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
        'stack'   { Test-Stack }
        'menu'    { Test-Menu }
        'choices' { Test-Choices }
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
