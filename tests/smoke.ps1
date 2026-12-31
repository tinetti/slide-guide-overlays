# UI smoke cases for the management window. Started by sim-pc.ps1 in the logged-in desktop session.
# Runs the exe in a scratch folder with its own config.json and drives the page over the DevTools
# protocol. Writes log.txt, and PASS or FAIL to result.txt, in RunDir.
param(
    [Parameter(Mandatory = $true)][ValidateSet('toggles', 'status', 'window', 'settings', 'move', 'palette', 'stacks', 'graphs', 'gear', 'metrics', 'lineup', 'menu', 'choices', 'reference', 'drivers', 'corners', 'side', 'widgets', 'vrlayer', 'vrstacks', 'zoom', 'layouts', 'layoutfile', 'import', 'coach', 'update', 'updateinstall')][string]$Case,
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
$Laps   = Join-Path $RunDir 'laps'  # for every config used with FakeSim, or its laps and sessions would go to the real folders
$Sessions = Join-Path $RunDir 'sessions'
$LapsSetting = '"laps_folder":' + (ConvertTo-Json $Laps) + ',"sessions_folder":' + (ConvertTo-Json $Sessions)
$RealSessions = Join-Path $env:LOCALAPPDATA 'SlideGuideOverlays\sessions'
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
            Start-Sleep -Milliseconds 25
        }
    }
    Assert $ok $what
}

$source = @'
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Imaging;
using System.Globalization;
using System.IO;
using System.IO.MemoryMappedFiles;
using System.Linq;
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
    [DllImport("user32.dll")] static extern int GetSystemMetrics(int index);
    // Width and height of the main screen, in the same coordinates
    public static int[] Screen()
    {
        IntPtr old = SetThreadDpiAwarenessContext((IntPtr)(-1));
        try { return new int[] { GetSystemMetrics(0), GetSystemMetrics(1) }; }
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
    static Bitmap Print(IntPtr h)
    {
        RECT r;
        GetWindowRect(h, out r);
        var b = new Bitmap(r.r - r.l, r.b - r.t);
        using (var g = Graphics.FromImage(b))
        {
            IntPtr dc = g.GetHdc();
            bool ok = PrintWindow(h, dc, 2);  // PW_RENDERFULLCONTENT
            g.ReleaseHdc(dc);
            if (!ok) throw new Exception("PrintWindow failed");
        }
        return b;
    }
    static int[] Pixels(Bitmap b)
    {
        var px = new int[b.Width * b.Height];
        BitmapData data = b.LockBits(new Rectangle(0, 0, b.Width, b.Height), ImageLockMode.ReadOnly, PixelFormat.Format32bppArgb);
        try { for (int y = 0; y < b.Height; y++) Marshal.Copy(data.Scan0 + y * data.Stride, px, y * b.Width, b.Width); }
        finally { b.UnlockBits(data); }
        return px;
    }
    // What both sides of the corner marker show in the middle, inside the frame of Move & resize: the color of the number in
    // the lowest quarter and the height of the white gear in its cog above it, like "green 140 gray 0". "none" and 0 if nothing
    public static string Marker(IntPtr a, IntPtr b)
    {
        int width = Rect(a)[2];
        return String.Join(" ", CaptureBoth(a, b).Select(px => Marker(px, width)));
    }
    // One side
    public static string Marker(int[] px, int width)
    {
        int height = px.Length / width, green = 0, gray = 0;
        var rows = new List<int>();
        for (int y = 5; y < height - 5; y++)
        {
            bool white = false;
            for (int x = width / 4; x < width * 3 / 4; x++)
            {
                int p = px[y * width + x], r = p >> 16 & 255, g = p >> 8 & 255, b = p & 255;
                if (y < height * 3 / 4) white |= Math.Min(r, Math.Min(g, b)) > 200;
                else if (g > 200 && r < 60 && b < 100) green++;
                else if (Math.Abs(r - 0xaa) < 8 && Math.Abs(g - 0xb2) < 8 && Math.Abs(b - 0xbd) < 8) gray++;
            }
            if (white) rows.Add(y);
        }
        return (green > 20 && gray > 20 ? "both" : green > 20 ? "green" : gray > 20 ? "gray" : "none") + " " + (rows.Count == 0 ? 0 : rows[rows.Count - 1] - rows[0] + 1);
    }
    // The same as soon as a gear shows on one side. Too short for Wait-Until. Captured again, because it can have begun between
    // the two sides.
    public static string WaitGear(IntPtr a, IntPtr b, int ms)
    {
        var watch = System.Diagnostics.Stopwatch.StartNew();
        while (watch.ElapsedMilliseconds < ms)
        {
            var is_ = Marker(a, b).Split(' ');
            if (is_[1] != "0" || is_[3] != "0") break;
        }
        return Marker(a, b);
    }
    public static void PutBelow(IntPtr h, IntPtr above) { SetWindowPos(h, above, 0, 0, 0, 0, 0x0013); }  // SWP_NOSIZE | SWP_NOMOVE | SWP_NOACTIVATE
    public static int[] Capture(IntPtr h) { return CaptureBoth(h, h, false)[0]; }
    // Two windows at almost the same time: reading the pixels is the slow part, and comes after both
    public static int[][] CaptureBoth(IntPtr a, IntPtr b) { return CaptureBoth(a, b, true); }
    static int[][] CaptureBoth(IntPtr a, IntPtr b, bool both)
    {
        IntPtr old = SetThreadDpiAwarenessContext((IntPtr)(-1));
        try
        {
            using (Bitmap first = Print(a), second = both ? Print(b) : null)
                return new int[][] { Pixels(first), both ? Pixels(second) : null };
        }
        finally { SetThreadDpiAwarenessContext(old); }
    }
    // One row of a stack with its border and the gray lines behind its graphs in black, so that they count for nothing.
    // The lines are where a row without a gear has them, as guideTop() in Rows.h.
    static int[] Inside(int[] px, int width)
    {
        var inside = (int[])px.Clone();
        int height = px.Length / width;
        var lines = new List<int>();
        foreach (double at in new double[] { 0.1, 0.5, 0.9 }) lines.Add(2 + (int)Math.Floor(1 + (1 - at) * (height - 6)));
        for (int y = 0; y < height; y++)
            for (int x = 0; x < width; x++)
                if (x < 2 || x >= width - 2 || y < 2 || y >= height - 2 || lines.Contains(y)) inside[y * width + x] = 0;
        return inside;
    }
    // Pixels of the front (orange) or rear (blue) trace, by default colors. Not the area between them, which has 75% of these.
    public static int CountTrace(int[] px, bool front)
    {
        int n = 0;
        foreach (int p in px) { int r = p >> 16 & 255, b = p & 255; if (front ? r > 200 && b < 80 : b > 200 && r < 100) n++; }
        return n;
    }
    // Center column of the newest stretch where a trace is at the very top, above the row's header (y 5 to 33).
    // -1 unless all of it is in the row. What: "brake", "rear" (slip), or those in the background: "brake behind", and
    // "slip behind", which is only the area under the rear slip. A row can show more than
    // one lap: over Remote Desktop, for example, there are only about 32 frames per second.
    public static int TopCenter(int[] px, int width, string what)
    {
        int first = -1, last = -1;
        for (int x = width - 1; x >= 0 && (first < 0 || first - x < 20); x--)
            for (int y = 0; y < 4; y++)
            {
                int p = px[y * width + x], r = p >> 16 & 255, g = p >> 8 & 255, b = p & 255;
                if (what == "brake" ? r > 200 && b < 80 : what == "rear" ? b > 200 && r < 100
                  : what == "brake behind" ? r > 60 && r < 140 && g < 60 && b < 70 : b > 45 && b < 80 && r < 40) { first = x; if (last < 0) last = x; }
            }
        // Cut off at an edge. The round corners hide a few columns there.
        return first < 8 || last > width - 9 ? -1 : (first + last) / 2;
    }
    // The newest column with an incident's line, which goes from top to bottom, or -1. Not its tag, which is lower.
    public static int IncidentAt(int[] px, int width)
    {
        int height = px.Length / width;
        for (int x = width - 8; x >= 8; x--)
        {
            int n = 0;
            for (int y = 4; y < height - 4; y++) { int p = px[y * width + x], g = p >> 8 & 255, b = p & 255; if ((p >> 16 & 255) > 230 && g > 25 && g < 70 && b > 25 && b < 70) n++; }
            if (n > (height - 8) * 0.7) return x;
        }
        return -1;
    }
    // The newest value of a row's brake line, in fifths: 0 to 5
    public static int BrakeLevel(int[] px, int width)
    {
        int height = px.Length / width, sum = 0, n = 0;
        for (int x = width - 14; x < width - 8; x++)
            for (int y = 2; y < height - 6; y++) { int p = px[y * width + x]; if ((p >> 16 & 255) > 200 && (p & 255) < 80) { sum += y; n++; } }
        return n == 0 ? 0 : (int)Math.Round(5 * (1 - ((double)sum / n - 2) / (height - 4)));
    }
    // White or gray pixels, as in a name, between two lines of a row
    public static int CountText(int[] px, int width, int top, int bottom)
    {
        px = Inside(px, width);
        int n = 0;
        for (int i = top * width; i < bottom * width; i++) { int r = px[i] >> 16 & 255, g = px[i] >> 8 & 255, b = px[i] & 255; if (r > 90 && Math.Abs(r - g) < 12 && Math.Abs(g - b) < 12) n++; }
        return n;
    }
    // The rightmost column with such pixels
    public static int TextRight(int[] px, int width, int top, int bottom)
    {
        px = Inside(px, width);
        for (int x = width - 1; x >= 0; x--)
            for (int y = top; y < bottom; y++) { int p = px[y * width + x], r = p >> 16 & 255, g = p >> 8 & 255, b = p & 255; if (r > 90 && Math.Abs(r - g) < 12 && Math.Abs(g - b) < 12) return x; }
        return -1;
    }
    // Pixels of about this color in the graph of one row: without its name, its menu button and values near zero
    public static int CountColor(int[] px, int width, int rgb, int tolerance)
    {
        px = Inside(px, width);
        int n = 0;
        for (int y = 34; y < px.Length / width - 10; y++)
            for (int x = 40; x < width; x++)
            {
                int p = px[y * width + x];
                if (Math.Abs((p >> 16 & 255) - (rgb >> 16 & 255)) <= tolerance && Math.Abs((p >> 8 & 255) - (rgb >> 8 & 255)) <= tolerance && Math.Abs((p & 255) - (rgb & 255)) <= tolerance) n++;
            }
        return n;
    }
    // The brightest pixel there
    public static int Brightest(int[] px, int width)
    {
        px = Inside(px, width);
        int most = 0;
        for (int y = 34; y < px.Length / width - 10; y++)
            for (int x = 40; x < width; x++) { int p = px[y * width + x]; most = Math.Max(most, Math.Max(p >> 16 & 255, Math.Max(p >> 8 & 255, p & 255))); }
        return most;
    }
    // A part of a capture
    public static int[] Crop(int[] px, int width, int x, int y, int w, int h)
    {
        var part = new int[w * h];
        for (int i = 0; i < h; i++) Array.Copy(px, (y + i) * width + x, part, i * w, w);
        return part;
    }
    // The gears of a strip along one line, "" where there is none, a line or a digit. The colors of gearColor().
    static string[] GearsAt(int[] px, int width, int y)
    {
        int[] colors = { 0x8a93a0, 0x769ecb, 0x5586be, 0x3f6fa6, 0x325985, 0x264364 };
        var gears = new string[width];
        for (int x = 0; x < width; x++)
        {
            int i = Array.FindIndex(colors, c => Near(px[y * width + x], c));
            gears[x] = i < 0 ? "" : i == 0 ? "N" : i.ToString();
        }
        return gears;
    }
    static bool Near(int p, int rgb) { return Math.Abs((p >> 16 & 255) - (rgb >> 16 & 255)) <= 3 && Math.Abs((p >> 8 & 255) - (rgb >> 8 & 255)) <= 3 && Math.Abs((p & 255) - (rgb & 255)) <= 3; }
    // From the oldest to the newest, like "4 2 3", and where each one after the first begins, like "120 201"
    public static string Gears(int[] px, int width, int y) { string starts; return Gears(px, width, y, out starts); }
    public static string GearStarts(int[] px, int width, int y) { string starts; Gears(px, width, y, out starts); return starts; }
    static string Gears(int[] px, int width, int y, out string starts)
    {
        var list = new List<string>();
        var at = new List<int>();
        string[] gears = GearsAt(px, width, y);
        for (int x = 0; x < width; x++)
        {
            if (gears[x] == "" || list.Count > 0 && list[list.Count - 1] == gears[x]) continue;
            if (list.Count > 0) at.Add(x > 0 && gears[x - 1] == "" ? x - 1 : x);  // the line is its first column
            list.Add(gears[x]);
        }
        starts = string.Join(" ", at);
        return string.Join(" ", list);
    }
    // Who a strip says was quickest along one line: "me", "B", or "" where there is no strip or a letter. The first two colors of DriverColors.
    public static string[] DriversAt(int[] px, int width, int y)
    {
        var drivers = new string[width];
        for (int x = 0; x < width; x++) { int p = px[y * width + x]; drivers[x] = Near(p, 0x4aa3ff) ? "me" : Near(p, 0xffb02e) ? "B" : ""; }
        return drivers;
    }
    // Everyone in it, from the oldest to the newest
    public static string Drivers(int[] px, int width, int y)
    {
        var list = new List<string>();
        foreach (string d in DriversAt(px, width, y)) if (d != "" && (list.Count == 0 || list[list.Count - 1] != d)) list.Add(d);
        return string.Join(" ", list);
    }
    // The colors of a strip for corners along one line, from the oldest to the newest, without what is narrower than a letter
    public static string Corners(int[] px, int width, int y)
    {
        var list = new List<string>();
        for (int from = 0, to; from < width; from = to)
        {
            int color = px[y * width + from] & 0xFFFFFF;
            for (to = from + 1; to < width && (px[y * width + to] & 0xFFFFFF) == color; to++) { }
            if (to - from > 8) list.Add(color == 0x22e04a ? "green" : color == 0xff3030 ? "red" : color == 0x7d8591 ? "gray" : color == 0x3c424b ? "none" : color == 0 ? "" : color.ToString("x6"));
        }
        return string.Join(" ", list.Where(c => c != ""));
    }
    // The strip for corners above a panel, from the first line of the picture: "its height, the height of its text"
    public static string CornerStrip(int[] px, int width, int height)
    {
        // Its colors are those of its first lines, above the text
        Func<int, int, bool> same = (x, y) => (px[y * width + x] & 0xFFFFFF) == (px[1 * width + x] & 0xFFFFFF);
        int first = -1, last = -1;
        // Where most columns end. In the others there is text, which can reach the end of a section.
        int end = Enumerable.Range(10, width - 20).Select(x => { int y = 1; while (y < height && same(x, y)) y++; return y; })
            .GroupBy(y => y).OrderByDescending(g => g.Count()).First().Key;
        for (int y = 1; y < end; y++)
            for (int x = 10, n = 0; x < width - 10; x++)
                if (!same(x, y) && ++n == 3) { if (first < 0) first = y; last = y; break; }
        return end + ", " + (first < 0 ? 0 : last - first + 1);
    }
    // Reference Side at the top of a picture, on black: "its height, how far right of the middle the chevrons are, where they point
    // and how many". "dash" instead of the last two. "nothing" is only its middle line, and "note" a reason instead of that.
    public static string Side(int[] px, int width, int height)
    {
        Func<int, int, int> at = (x, y) => px[y * width + x] & 0xFFFFFF;
        int end = 0, middle = width / 2;
        while (end < height && at(12, end) == 0) end++;
        if (end < 8) return "none";
        // Each is solid halfway down, and there its tip is. Further up its arms are behind that.
        Func<int, int[]> white = y => Enumerable.Range(2, width - 4).Where(x => at(x, y) == 0xffffff).ToArray();
        int[] tips = white(end / 2), arms = white(end / 4);
        if (tips.Length == 0) return end + (at(middle, 1) != 0 ? ", nothing" : Enumerable.Range(0, end * width).Any(i => (px[i] & 255) > 100) ? ", note" : ", empty");
        string place = end + ", " + (int)Math.Round(tips.Average() - middle) + ", ";
        if (arms.Length == 0) return place + "dash";
        // Where each begins: some are a column narrower than others, so the average of all columns can be off by more than an arm
        int[] tip = tips.Where(x => !tips.Contains(x - 1)).ToArray(), arm = arms.Where(x => !arms.Contains(x - 1)).ToArray();
        return place + (tip.Average() > arm.Average() ? "right " : "left ") + tip.Length;
    }
    // Columns with full throttle, in green
    public static int ThrottleBelow(int[] px, int width, int y)
    {
        int n = 0;
        for (int x = 10; x < width - 10; x++)
        {
            int p = px[y * width + x];
            if ((p >> 8 & 255) > 180 && (p & 255) < 110 && (p >> 16 & 255) < 110) n++;
        }
        return n;
    }
    // The columns of thin lines that are brighter than both sides
    public static string Lines(int[] px, int width, int y)
    {
        var at = new List<int>();
        for (int x = 2; x < width - 2; x++)
        {
            int r = px[y * width + x] >> 16 & 255;
            if (r - (px[y * width + x - 2] >> 16 & 255) > 40 && r - (px[y * width + x + 2] >> 16 & 255) > 40) at.Add(x);
        }
        return string.Join(" ", at);
    }
    // Compares the tint along one line with the gears in both strips: "white columns, pink columns, wrong ones".
    // second: columns for one second.
    public static int[] Tint(int[] px, int width, int y, int yMine, int yTheirs, double second)
    {
        string[] mine = GearsAt(px, width, yMine), theirs = GearsAt(px, width, yTheirs);
        var way = new int[width];
        for (int x = 0; x < width; x++)
        {
            if (x > 0 && mine[x] == "") mine[x] = mine[x - 1];
            int a, b;
            way[x] = int.TryParse(mine[x], out a) && int.TryParse(theirs[x], out b) ? Math.Sign(b - a) : 0;
        }
        var count = new int[3];
        for (int from = 0, to; from < width; from = to)
        {
            for (to = from + 1; to < width && way[to] == way[from]; to++) { }
            double seconds = (to - from) / second;
            if (way[from] != 0 && seconds < 0.4 && (from == 0 || seconds > 0.2)) continue;  // it may be either
            int want = seconds < 0.4 ? 0 : way[from];
            for (int x = from + 2; x < to - 2; x++)
            {
                int p = px[y * width + x];
                int got = Near(p, 0x333333) ? -1 : Near(p, 0x331327) ? 1 : Near(p, 0) ? 0 : 2;
                if (got == 2 && Near(px[y * width + x - 1], px[y * width + x + 1])) continue;  // the line of a gear change
                if (got != want) count[2]++;
                else if (got != 0) count[got < 0 ? 0 : 1]++;
            }
        }
        return count;
    }
    // The brightest pixel, as "rrggbb"
    public static string BrightestColor(int[] px)
    {
        int best = 0;
        foreach (int p in px) if ((p >> 16 & 255) + (p >> 8 & 255) + (p & 255) > (best >> 16 & 255) + (best >> 8 & 255) + (best & 255)) best = p;
        return (best & 0xFFFFFF).ToString("x6");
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
    [DllImport("user32.dll")] static extern int GetDlgCtrlID(IntPtr h);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern IntPtr SendMessage(IntPtr h, uint msg, IntPtr w, string l);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern IntPtr SendMessage(IntPtr h, uint msg, IntPtr w, StringBuilder l);
    // The box for the file name in a file dialog: 1148 to open, 1001 to save, 1152 for a folder
    static IntPtr FileBox(IntPtr picker)
    {
        IntPtr edit = IntPtr.Zero;
        EnumChildWindows(picker, (h, l) => { if (ClassOf(h) == "Edit" && (GetDlgCtrlID(h) == 1148 || GetDlgCtrlID(h) == 1001 || GetDlgCtrlID(h) == 1152)) edit = h; return true; }, IntPtr.Zero);
        return edit;
    }
    public static string TypedFile(IntPtr picker)
    {
        IntPtr edit = FileBox(picker);
        var typed = new StringBuilder(1024);
        if (edit != IntPtr.Zero) SendMessage(edit, 0x000D, (IntPtr)typed.Capacity, typed);  // WM_GETTEXT: GetWindowText can't read another process's edit box
        return typed.ToString();
    }
    // Types a path into a file dialog. False while it isn't ready.
    public static bool TypeFile(IntPtr picker, string path)
    {
        IntPtr edit = FileBox(picker);
        if (edit == IntPtr.Zero) return false;
        SendMessage(edit, 0x000C, IntPtr.Zero, path);  // WM_SETTEXT
        return TypedFile(picker) == path;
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
        Thread.Sleep(20);
        mouse_event(2, 0, 0, 0, UIntPtr.Zero);
        Thread.Sleep(20);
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
    // Moves the mouse to a point in the window. button: 0 = nothing more, 2 = then press it, 4 = release it
    public static void Mouse(IntPtr h, int x, int y, uint button) { Mouse(h, x, y, button, 30, 30); }
    // Milliseconds to wait after the move, and at the end
    public static void Mouse(IntPtr h, int x, int y, uint button, int moved, int end)
    {
        int width = Rect(h)[2];
        IntPtr old = SetThreadDpiAwarenessContext((IntPtr)(-4));
        try
        {
            RECT r;
            GetWindowRect(h, out r);
            double scale = (r.r - r.l) / (double)width;
            SetCursorPos(r.l + (int)(x * scale), r.t + (int)(y * scale));
            Thread.Sleep(moved);
            if (button != 0) mouse_event(button, 0, 0, 0, UIntPtr.Zero);
            Thread.Sleep(end);
        }
        finally { SetThreadDpiAwarenessContext(old); }
    }
    // Presses at one point in the window and releases at another
    public static void DragIn(IntPtr h, int x1, int y1, int x2, int y2)
    {
        Mouse(h, x1, y1, 2);
        int[] at = Rect(h);
        Mouse(h, x2, y2, 0);
        int[] now = Rect(h);  // the window moves along if this drags or resizes it
        for (var wait = Stopwatch.StartNew(); now.SequenceEqual(at) && wait.ElapsedMilliseconds < 100; now = Rect(h)) Thread.Sleep(5);
        Mouse(h, x2 + at[0] - now[0], y2 + at[1] - now[1], 4);
    }
    public static void Escape()
    {
        keybd_event(0x1B, 0, 0, UIntPtr.Zero);
        keybd_event(0x1B, 0, 2, UIntPtr.Zero);
    }
    // The real keys, with ctrl and shift held down
    public static void PressCtrlShift(byte vk)
    {
        foreach (byte key in new byte[] { 0x11, 0x10, vk }) keybd_event(key, 0, 0, UIntPtr.Zero);
        foreach (byte key in new byte[] { vk, 0x10, 0x11 }) keybd_event(key, 0, 2, UIntPtr.Zero);
    }
    public static void PressCtrl(byte vk)
    {
        foreach (byte key in new byte[] { 0x11, vk }) keybd_event(key, 0, 0, UIntPtr.Zero);
        foreach (byte key in new byte[] { vk, 0x11 }) keybd_event(key, 0, 2, UIntPtr.Zero);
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

// What the VR layer in iRacing reads, by the layout in VrShared.h
public sealed class VrSlot
{
    public int Index;
    public uint Generation, Frame, TexWidth, TexHeight;
    public string Texture;
    public float X, Y, Z, Width, Height;
    [DllImport("kernel32.dll")] static extern ulong GetTickCount64();

    // The slots that the layer would show. Opened anew each time: a handle would keep the memory alive after the app ends.
    public static VrSlot[] Showing()
    {
        var found = new List<VrSlot>();
        try
        {
            using (var map = MemoryMappedFile.OpenExisting("Local\\SlideGuideOverlaysVR", MemoryMappedFileRights.Read))
            using (var mem = map.CreateViewAccessor(0, 0, MemoryMappedFileAccess.Read))  // all of it: 9 slots, or 8 or 4 of an older version
                for (int i = 0; i < Math.Min(9, mem.Capacity / 1024); i++)
                {
                    int at = 1024 * i;
                    ulong beat = mem.ReadUInt64(at + 8), now = GetTickCount64();
                    if (mem.ReadUInt32(at) != 0x52565347 || mem.ReadUInt32(at + 4) != 1 || mem.ReadUInt32(at + 224) == 0 || beat == 0 || beat + 1000 < now) continue;
                    var name = new StringBuilder();
                    for (int c = 0; c < 96 && mem.ReadChar(at + 32 + 2 * c) != 0; c++) name.Append(mem.ReadChar(at + 32 + 2 * c));
                    found.Add(new VrSlot { Index = i, Frame = mem.ReadUInt32(at + 16), Generation = mem.ReadUInt32(at + 20), TexWidth = mem.ReadUInt32(at + 24), TexHeight = mem.ReadUInt32(at + 28), Texture = name.ToString(),
                        X = mem.ReadSingle(at + 228), Y = mem.ReadSingle(at + 232), Z = mem.ReadSingle(at + 236),
                        Width = mem.ReadSingle(at + 248), Height = mem.ReadSingle(at + 252) });
                }
        }
        catch (FileNotFoundException) { }
        return found.ToArray();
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
    public volatile int Clicks;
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
            while (GetMessage(out m, IntPtr.Zero, 0, 0) > 0 && m.message != 0x8000)  // the window goes with the thread
            {
                if (m.message == 0x0202) Clicks++;  // WM_LBUTTONUP
                DispatchMessage(ref m);
            }
        });
        thread.IsBackground = true;
        thread.Start();
        made.WaitOne();
        if (Hwnd == IntPtr.Zero) throw new Exception("could not create a window");
    }
    public void Dispose() { Win.PostMessage(Hwnd, 0x8000, IntPtr.Zero, IntPtr.Zero); thread.Join(2000); }
}

// The clock that the app's Clock.h reads: real time plus an offset. The offset only goes up, also when the app starts again,
// because both simulators keep running.
public static class TestClock
{
    // TestClockShared in Clock.h
    const int OffsetUs = 0, Step = 8, Seen = 12, Skipping = 16, Frames = 20;
    public static readonly string Name = "Local\\SlideGuideTestClock-" + Guid.NewGuid().ToString("N");
    static readonly MemoryMappedFile map = MemoryMappedFile.CreateNew(Name, 24);
    static readonly MemoryMappedViewAccessor mem = map.CreateViewAccessor(0, 24);
    static long offsetUs = 0;
    static int step = 0;
    // While this is set the timers of the simulators do nothing: Skip() runs them
    public static volatile bool Paused = false;

    public static double Offset { get { return Interlocked.Read(ref offsetUs) / 1e6; } }

    // Drives on for this long in steps of 1/60 s, without the app drawing. relay may be null. Returns a line for the log.
    public static string Skip(FakeSim sim, FakeRelay relay, double seconds)
    {
        // Its event wakes the app. Without it each step would take 16 ms.
        if (sim == null) throw new Exception("time can only be skipped with a simulated iRacing");
        int steps = (int)Math.Ceiling(seconds * 60 - 1e-6);
        long from = offsetUs;
        var all = Stopwatch.StartNew();
        double longest = 0;
        Paused = true;
        try
        {
            mem.Write(Skipping, 1);
            for (int i = 1; i <= steps; i++)
            {
                var one = Stopwatch.StartNew();
                Interlocked.Exchange(ref offsetUs, from + i * 1000000L / 60);
                if (i % 3 == 0 && relay != null) relay.Pass();  // each 50 ms, like its timer
                mem.Write(OffsetUs, offsetUs);
                Thread.MemoryBarrier();
                mem.Write(Step, ++step);
                Thread.MemoryBarrier();
                sim.Pass();
                Wait(() => mem.ReadInt32(Seen) == step, "the app doesn't follow the test clock (step " + i + " of " + steps + ")");
                longest = Math.Max(longest, one.Elapsed.TotalMilliseconds);
            }
        }
        finally
        {
            Thread.MemoryBarrier();
            mem.Write(Skipping, 0);
            Paused = false;
        }
        double took = all.Elapsed.TotalMilliseconds;
        int frames = mem.ReadInt32(Frames);
        Wait(() => mem.ReadInt32(Frames) - frames >= 2, "the app draws nothing after time was skipped");
        Thread.Sleep(50);  // until the desktop shows it
        return string.Format(CultureInfo.InvariantCulture, "skipped {0} s: {1} steps in {2:F0} ms, {3:F2} ms each, at most {4:F1}", seconds, steps, took, took / Math.Max(steps, 1), longest);
    }

    // Without sleeping, which would take longer than most steps
    static void Wait(Func<bool> done, string otherwise)
    {
        var clock = Stopwatch.StartNew();
        while (!done())
        {
            if (clock.ElapsedMilliseconds > 2000) throw new Exception(otherwise);
            Thread.Yield();
        }
    }
}

// Laps of 8 s for both simulators, by one clock. Between 0.40 and 0.50 a car slides and brakes fully.
public static class Lap
{
    static readonly Stopwatch Clock = Stopwatch.StartNew();
    // Seconds, with the time that was skipped
    public static double Now { get { return Clock.Elapsed.TotalSeconds + TestClock.Offset; } }
    public static double Pct(double seconds, double offset) { double p = seconds / 8 + offset; return p - Math.Floor(p); }
    public static bool Marked(double pct) { return pct >= 0.4 && pct < 0.5; }
    // iRacing's last lap time, 0.25 s after the line: none until a whole lap was driven since `start`
    public static float Last(double seconds, double start, double offset) { return Math.Floor((seconds - 0.25) / 8 + offset) - Math.Floor(start / 8 + offset) >= 2 ? 8 : 0; }
    // The rear slip is at the top of the graph in the marked stretch, and the front slip halfway
    public static float Slide(double pct) { return Marked(pct) ? 6 : 1; }  // m/s sideways at 40 m/s forward
    public static float Steer(double pct) { return Marked(pct) ? 1.2f : 0.2f; }
    public static float Brake(double pct) { return Marked(pct) ? 1 : 0; }
    // Mine and a teammate's: theirs is lower, then higher, and in between the same. They shift to 5th 0.1 s after me.
    // Each shift has 0.2 s of neutral first.
    static readonly double[] MyShifts = { 0, 0.3, 0.5, 0.75 }, TheirShifts = { 0, 0.7625 };
    static readonly int[] MyGears = { 4, 2, 3, 5 }, TheirGears = { 3, 5 };
    public static int Gear(double pct, bool mine)
    {
        double[] shifts = mine ? MyShifts : TheirShifts;
        int i = shifts.Length - 1;
        while (pct < shifts[i]) i--;
        return pct < shifts[i] + 0.025 ? 0 : (mine ? MyGears : TheirGears)[i];
    }
}

// Laps that differ: three corners with full throttle between them. Mine are 1 to 4: 1 to 3 are each the fastest in one
// corner, and 4 in all. Teammates drive b, which is even faster than 4 in the second corner, or c, the fastest of all.
// The brake says which lap it is, in fifths: b has 5 and c has 0. A car can do 0.15 laps/s at most.
public sealed class LapPlan
{
    const double ToLine = 0.4, Straight = 1.5;  // seconds: before the first lap, and of a straight
    static readonly double[] Ends = { 0.2, 0.35, 0.6, 0.75, 1 };
    static readonly double[][] Corners = { new double[] { 1.5, 2.8, 2.9 }, new double[] { 2.2, 2.0, 2.9 }, new double[] { 2.2, 2.8, 2.0 }, new double[] { 1.4, 1.9, 1.9 },
                                          new double[] { 2.2, 1.8, 2.9 }, new double[] { 1.4, 1.7, 1.7 } };
    readonly string laps;
    readonly double start;
    // At the time of At()
    public double Pct, SinceLine;
    public int Finished, Corner;    // whole laps so far; 1 to 3, with the straight after it
    public float Throttle, Brake, Last;
    public int Incidents;

    // Laps: like "123x". The last one is repeated, and x is lap 4 with an incident in the middle.
    public LapPlan(string laps, double start) { this.laps = laps; this.start = start; }

    static int Kind(char lap) { return lap == 'x' ? 3 : lap == 'b' ? 4 : lap == 'c' ? 5 : lap - '1'; }
    static double[] Parts(char lap) { double[] c = Corners[Kind(lap)]; return new double[] { c[0], Straight, c[1], Straight, c[2] }; }
    char Lap(int i) { return laps[Math.Min(i, laps.Length - 1)]; }

    public LapPlan At(double seconds)
    {
        double t = seconds - start - ToLine, before = 0;
        Finished = 0; Incidents = 0;
        double[] parts = Parts(Lap(0));
        if (t < 0) { Pct = 1 + t / 10; SinceLine = -1; }
        else
        {
            for (double all = parts.Sum(); t >= all; all = parts.Sum())
            {
                t -= all;
                before = all;
                if (Lap(Finished) == 'x') Incidents++;
                parts = Parts(Lap(++Finished));
            }
            SinceLine = t;
            int i = 0;
            while (t >= parts[i]) t -= parts[i++];
            double from = i == 0 ? 0 : Ends[i - 1];
            Pct = from + t / parts[i] * (Ends[i] - from);
            if (Lap(Finished) == 'x' && Pct >= 0.5) Incidents++;
        }
        // iRacing's last lap time comes 0.25 s after the line
        double previous = Finished >= 2 ? Parts(Lap(Finished - 2)).Sum() : 0;
        Last = (float)(SinceLine >= 0.25 ? before : previous);
        Corner = Pct < 0.3 ? 1 : Pct < 0.7 ? 2 : 3;  // a border is 0.5 s before the end of a straight
        Throttle = Pct >= Ends[0] && Pct < Ends[1] || Pct >= Ends[2] && Pct < Ends[3] ? 1 : 0.5f;
        int kind = Kind(Lap(Finished));
        Brake = (kind == 5 ? 0 : kind + 1) / 5f;
        return this;
    }
}

// Laps with three corners for the corner times: left, right, and left without braking. The line is in the middle of a straight.
// In lap 1 a corner takes 2 s and the lap 11 s. Lap 2 is 0.5 s faster in the first and 0.6 s slower in the second.
public sealed class CornerPlan
{
    static readonly double[] Usual = { 1, 2, 1.5, 2, 1.5, 2, 1 };    // seconds: straight, corner, straight...
    // At the time of At()
    public double Pct;
    public int Finished;            // whole laps so far
    public float Throttle, Brake, YawRate, Last;
    public int Gear;
    string laps;
    double lapStart;                // when the lap `lap` began, or would have after a reset
    int lap = 0;
    float before = 0;               // iRacing's last lap time in that lap

    // Laps: like "12". The last one is repeated.
    public CornerPlan(string laps, double start) { this.laps = laps; lapStart = start + 0.5; }

    double[] Parts(int i)
    {
        var parts = (double[])Usual.Clone();
        if (laps[Math.Min(i, laps.Length - 1)] == '2') { parts[1] -= 0.5; parts[3] += 0.6; }
        return parts;
    }

    public CornerPlan At(double seconds)
    {
        double t = seconds - lapStart, all = Usual.Sum();
        float last = before;
        Finished = lap;
        double[] parts = Parts(lap);
        int part = 0;
        double inPart = 0;
        if (t < 0) Pct = 1 + t / all;
        else
        {
            for (double time = parts.Sum(); t >= time; time = parts.Sum())
            {
                t -= time;
                // iRacing's last lap time comes 0.25 s after the line
                if (t >= 0.25) last = (float)time;
                parts = Parts(++Finished);
            }
            double from = 0;
            while (t >= parts[part]) { t -= parts[part]; from += Usual[part++]; }
            inPart = t / parts[part];
            Pct = (from + inPart * Usual[part]) / all;
        }
        bool corner = part % 2 == 1;
        Throttle = corner ? 0 : 1;
        Brake = corner && part != 5 && inPart >= 0.2 && inPart < 0.5 ? 1 : 0;
        YawRate = !corner ? 0 : part == 3 ? -0.3f : 0.3f;
        // Down to 4, 3 and 2 after the lift, through neutral, and up again before the exit. None is the number of its corner.
        int lowest = 4 - part / 2;
        Gear = !corner || inPart < 0.2 ? 5 : inPart < 0.25 ? 0 : inPart < 0.7 ? lowest : lowest + 1;
        Last = last;
        return this;
    }

    // Active Reset, as in John's recordings: the car is somewhere else from one row to the next and drives on there at once.
    // The time and the incident count go on, and the lap isn't another one. next: the laps from this one on
    public void Reset(double seconds, double pct, string next)
    {
        At(seconds);
        before = Last;
        lap = Finished;
        laps = new string('1', lap) + next;
        double[] parts = Parts(lap);
        double rest = pct * Usual.Sum();
        lapStart = seconds;
        for (int i = 0; rest > 0; rest -= Usual[i++]) lapStart -= Math.Min(1, rest / Usual[i]) * parts[i];
    }
}

// Laps around a circle to the left, of 10 s unless told otherwise, where speed, heading and position agree.
// The line with a radius of 100 m is the middle, and the car can drive beside it and point elsewhere than it goes.
public sealed class SidePlan
{
    const double Radius = 100, Change = 2;    // Change: seconds for going to another line
    readonly double LapTime;
    // At the time of At()
    public double Pct, Vx, Vy, YawNorth, YawRate;     // YawRate without what changing the line adds
    public int Finished;            // whole laps so far
    public float Last;
    double shift = 0;               // from the clock to the time in here, 0 at the first line
    double leftBefore = 0, left = 0, rightBefore = 0, right = 0, since = 0;
    double spot = 0, spotLeft = 0, spotRight = 0;   // for a reset, kept while the car doesn't change its line
    bool keep = false, reset = false;
    int rows = 0;

    // `meters` left of the middle from the start
    public SidePlan(double start, double lapTime, double meters) { shift = start + 0.5; LapTime = lapTime; leftBefore = left = meters; }

    double Part(double t) { return Math.Max(0, Math.Min(1, (t - since) / Change)); }

    public SidePlan At(double seconds)
    {
        double t = seconds - shift;
        Finished = Math.Max(0, (int)Math.Floor(t / LapTime));
        Pct = t / LapTime - Math.Floor(t / LapTime);
        Last = t >= LapTime + 0.25 ? (float)LapTime : 0;    // iRacing's last lap time comes 0.25 s after the line
        double part = Part(t), meters = leftBefore + (left - leftBefore) * part * part * (3 - 2 * part);
        double sideways = (left - leftBefore) * 6 * part * (1 - part) / Change;
        double pointing = (rightBefore + (right - rightBefore) * part) * Math.PI / 180;
        double along = 2 * Math.PI * (Radius - meters) / LapTime;
        double drift = Math.Atan2(sideways, along) + pointing, speed = Math.Sqrt(along * along + sideways * sideways);
        Vx = speed * Math.Cos(drift);
        Vy = speed * Math.Sin(drift);
        YawNorth = Math.PI / 2 - 2 * Math.PI * Pct + pointing;
        YawRate = 2 * Math.PI / LapTime;
        return this;
    }

    // To this many meters left of the middle, and degrees that the car points further right than the circle goes
    public void Drive(double seconds, double meters, double degrees)
    {
        double part = Part(seconds - shift);
        if (part < 1) throw new Exception("the car is still changing its line");
        leftBefore = left; rightBefore = right;
        left = meters; right = degrees;
        since = seconds - shift;
    }

    // Both happen in the fifth row while time is skipped. A reset has to go to exactly where the car was before, so the app has
    // to see the same rows. It can miss one while it still draws, and the first rows take longer.
    public void Keep() { keep = true; rows = 0; }
    public void Reset() { reset = true; rows = 0; }
    public void Row(double seconds)
    {
        if (++rows != 5) return;
        if (keep) { spot = seconds - shift; spotLeft = left; spotRight = right; }
        if (reset) { shift = seconds - spot; leftBefore = left = spotLeft; rightBefore = right = spotRight; }
        keep = reset = false;
    }
}

// A telemetry file with two laps of 20 and 19 s. The layout is in irsdk/irsdk_defines.h.
public static class Ibt
{
    public static void Write(string path)
    {
        string[] names = { "SessionTime", "LapDistPct", "LapLastLapTime", "VelocityX", "VelocityY", "YawRate", "SteeringWheelAngle", "Throttle", "Brake",
                           "LatAccel", "LongAccel", "OnPitRoad", "IsOnTrack", "IsOnTrackCar" };
        byte[] yaml = Encoding.ASCII.GetBytes("---\nWeekendInfo:\n TrackName: smoke ring\nDriverInfo:\n DriverCarIdx: 0\n Drivers:\n - CarIdx: 0\n   UserName: File Driver\n   CarPath: smokecar gt3\n...\n\0");
        using (var w = new BinaryWriter(File.Create(path)))
        {
            int varsAt = 144, yamlAt = varsAt + 144 * names.Length, rowsAt = yamlAt + yaml.Length;
            foreach (int i in new int[] { 2, 1, 60, 0, yaml.Length, yamlAt, names.Length, varsAt, 1, 8 * names.Length, 0, 0, 0, rowsAt }) w.Write(i);
            w.Write(new byte[varsAt - 56]);
            for (int i = 0; i < names.Length; i++)
            {
                w.Write(5); w.Write(8 * i); w.Write(1); w.Write(0);  // irsdk_double
                var name = new byte[128];
                Encoding.ASCII.GetBytes(names[i]).CopyTo(name, 0);
                w.Write(name);
            }
            w.Write(yaml);
            double[] ends = { 10, 30, 49, 69 };  // the first and last aren't whole laps
            for (int i = 0; i < 60 * 52; i++)
            {
                double t = i / 60.0;
                int lap = 0;
                while (t >= ends[lap]) lap++;
                double pct = lap == 0 ? 0.5 + t / 20 : (t - ends[lap - 1]) / (ends[lap] - ends[lap - 1]);
                double last = t >= 49.25 ? 19 : t >= 30.25 ? 20 : -1;
                foreach (double v in new double[] { t, pct, last, 40, 1, 0.1, 0.2, 0.5, 0.5, 5, 5, 0, 1, 1 }) w.Write(v);
            }
        }
    }
}

// A lap of 20 s as Garage 61 exports it. The file name says the rest.
public static class Garage61
{
    public static void Write(string path)
    {
        var text = new StringBuilder("Speed,LapDistPct,LatAccel,LongAccel,YawRate,SteeringWheelAngle,VelocityX,VelocityY,Throttle,Brake,PositionType\n");
        for (int i = 0; i <= 1200; i++)
            text.AppendFormat(System.Globalization.CultureInfo.InvariantCulture, "40,{0:F6},5,5,0.1,0.2,40,1,0.5,0.5,3\n", (i / 1200.0 + 0.0002) % 1);
        File.WriteAllText(path, text.ToString());
    }
}

// A saved lap for FakeSim's track and car, in the format of ReferenceLap.cpp. With my gears of Lap, or as older versions wrote it.
public static class LapFile
{
    public static void Write(string path, float time, bool gears) { Write(path, time, gears ? 2 : 1); }
    // version: 1 has no gears, 3 has all but the heading and the path
    public static void Write(string path, float time, int version)
    {
        bool gears = version >= 2;
        const int Bins = 8000;
        using (var w = new BinaryWriter(File.Create(path)))
        {
            w.Write(Encoding.ASCII.GetBytes("SGL" + version));
            w.Write(Bins);
            foreach (float v in new float[] { time, 1.3f, 1.4f, 14 }) w.Write(v);
            foreach (string text in new string[] { "Someone", "smoke track", "smokecar gt3" }) { w.Write((byte)text.Length); w.Write(Encoding.ASCII.GetBytes(text)); }
            if (version >= 3) { w.Write(0); w.Write(new byte[] { 1, 0, 0 }); }  // no session, clean, no times and no other sources
            for (int i = 0; i < Bins; i++) w.Write((byte)3);  // there, with inputs
            if (version >= 3) w.Write(new byte[Bins]);
            for (int i = 0; i < Bins; i++)
            {
                foreach (float v in new float[] { 40, 1, 0.1f, 0.2f, 0.5f, 0.5f, 5, 5, 0 }) w.Write(v);
                if (version >= 3) w.Write(0f);
            }
            for (int i = 0; gears && i < Bins; i++) w.Write((sbyte)Lap.Gear((i + 0.5) / Bins, true));
        }
    }
}

// An iRacing session as other programs see it, with only the values the overlay reads. The layout is
// in irsdk/irsdk_defines.h. Other iRacing tools running on this PC may react to it too.
public sealed class FakeSim : IDisposable
{
    // Like iRacing it writes each row to the next of a few buffers, and only then its tick. With one buffer the app could read
    // a row that is half written: a new time with an old position makes the next step look too fast, and the lap doesn't count.
    const int YamlAt = 256, VarsAt = 1024, RowAt = 4096, Tick = 48, RowSize = 72, Buffers = 3;
    readonly byte[] row = new byte[RowSize];  // the next one
    int tick = 0;
    readonly MemoryMappedFile map;
    readonly MemoryMappedViewAccessor mem;
    readonly EventWaitHandle ready;
    readonly Timer timer;
    // Otherwise Windows rounds the 16 ms up to 31. The real simulator is on time.
    [DllImport("winmm.dll")] static extern uint timeBeginPeriod(uint ms);
    [DllImport("winmm.dll")] static extern uint timeEndPeriod(uint ms);
    readonly Dictionary<string, int> offsets = new Dictionary<string, int>();
    int vars = 0;
    bool ended = false, lapping = false, shifting = false;
    double lappingSince;
    LapPlan plan;
    CornerPlan cornerPlan;
    SidePlan sidePlan;
    string swinging;  // this variable moves up and down around a value
    float middle, swing;

    public FakeSim() : this(1) { }

    // session: iRacing's number of it
    public FakeSim(int session)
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
        AddVar("LapDeltaToBestLap_OK", 1, 2);
        AddVar("OnPitRoad", 1, 3);
        AddVar("Throttle", 4, 20);
        AddVar("Brake", 4, 24);
        AddVar("LatAccel", 4, 28);
        AddVar("LongAccel", 4, 32);
        AddVar("LapDeltaToBestLap", 4, 36);
        AddVar("LapDistPct", 4, 40);
        AddVar("LapLastLapTime", 4, 44);
        AddVar("SessionTime", 5, 48);
        AddVar("DisplayUnits", 2, 56);  // 0, imperial
        AddVar("Gear", 2, 60);
        AddVar("PlayerCarMyIncidentCount", 2, 64);  // 0, or no lap would count
        AddVar("YawNorth", 4, 68);  // 0, or an optimum would be dropped at the next start
        SetGear(3);
        Set("VelocityX", 40);
        Set("VelocityY", 1);
        Set("YawRate", 0.1f);
        Set("SteeringWheelAngle", 0.2f);
        Set("LapDeltaToBestLap_OK", 1);
        Set("Throttle", 0.5f);
        Set("Brake", 0.5f);
        Set("LatAccel", 5);
        Set("LongAccel", 5);
        Set("LapDeltaToBestLap", 0.5f);
        Set("LapDistPct", -1);
        SetOnTrack(true);

        byte[] yaml = Encoding.GetEncoding(1252).GetBytes("---\nWeekendInfo:\n TrackName: smoke track\n TrackDisplayName: Smoke Track\n TrackConfigName: Full Course\n SubSessionID: " + session + "\nDriverInfo:\n DriverCarIdx: 0\n DriverUserID: 1\n Drivers:\n - CarIdx: 0\n   UserName: Smoke Driver\n   UserID: 1\n   CarPath: smokecar gt3\n   CarScreenName: Smoke C\u00e4r GT3\n...\n");
        mem.WriteArray(YamlAt, yaml, 0, yaml.Length);

        // irsdk_header: ver, status, tickRate, sessionInfo update/length/offset, vars count/offset, buffer count/length, padding,
        // then a varBuf for each buffer: tick, offset, padding
        for (int i = 0; i < Buffers; i++) mem.Write(Tick + 16 * i + 4, RowAt + 128 * i);
        Publish();
        int[] header = { 2, 1, 60, 1, yaml.Length + 1, YamlAt, vars, VarsAt, Buffers, RowSize };
        mem.WriteArray(0, header, 0, header.Length);
        timeBeginPeriod(1);
        timer = new Timer(OnTick, null, 0, 16);
    }

    void Publish()
    {
        tick++;
        int buffer = tick % Buffers;
        mem.WriteArray(RowAt + 128 * buffer, row, 0, RowSize);
        Thread.MemoryBarrier();
        mem.Write(Tick + 16 * buffer, tick);
    }

    void Put(int at, byte[] value) { value.CopyTo(row, at); }

    void AddVar(string name, int type, int offset)  // irsdk_bool = 1, irsdk_int = 2, irsdk_float = 4, irsdk_double = 5
    {
        int at = VarsAt + 144 * vars++;
        mem.Write(at, type);
        mem.Write(at + 4, offset);
        mem.Write(at + 8, 1);
        byte[] n = Encoding.ASCII.GetBytes(name);
        mem.WriteArray(at + 16, n, 0, n.Length);
        offsets[name] = offset;
    }

    // The bools are the first four bytes
    public void Set(string name, float value)
    {
        lock (mem)
        {
            int at = offsets[name];
            Put(at, at < 4 ? BitConverter.GetBytes(value != 0) : BitConverter.GetBytes(value));
        }
    }

    void SetInt(string name, int value) { lock (mem) Put(offsets[name], BitConverter.GetBytes(value)); }

    public void SetMetric() { SetInt("DisplayUnits", 1); }

    public void SetGear(int gear) { SetInt("Gear", gear); }

    // Lapping with the gears of Lap, instead of always the same one
    public void SetShifting() { lock (mem) shifting = true; }

    // Only one at a time: the previous one goes back to where it was
    public void Swing(string name, float by)
    {
        lock (mem)
        {
            if (swinging != null) Set(swinging, middle);
            swinging = name;
            swing = by;
            middle = BitConverter.ToSingle(row, offsets[name]);
        }
    }

    // Drives the laps of Lap, instead of having no position
    public void SetLapping(bool on) { lock (mem) { lapping = on; lappingSince = Lap.Now; if (!on) Set("LapDistPct", -1); } }

    // Drives the laps of a LapPlan, from just before the line
    public void SetPlan(string laps) { lock (mem) plan = new LapPlan(laps, Lap.Now); }

    // The same with the laps of a CornerPlan
    public void SetCornerPlan(string laps) { lock (mem) cornerPlan = new CornerPlan(laps, Lap.Now); }
    public CornerPlan Corners() { lock (mem) return cornerPlan.At(Lap.Now); }

    // And of a SidePlan
    public void SetSidePlan() { lock (mem) sidePlan = new SidePlan(Lap.Now, 10, 0); }
    public SidePlan Side() { lock (mem) return sidePlan.At(Lap.Now); }
    // For an Active Reset: where the car is now, and back to there. Both happen while time is skipped.
    public void KeepSide() { lock (mem) sidePlan.Keep(); }
    public void ResetSide() { lock (mem) sidePlan.Reset(); }
    public void DriveSide(double meters, double degrees) { lock (mem) sidePlan.Drive(Lap.Now, meters, degrees); }

    // Active Reset to a position, only with a CornerPlan
    public void Reset(double pct, string next) { lock (mem) cornerPlan.Reset(Lap.Now, pct, next); }

    // Where it is now
    public LapPlan Plan() { lock (mem) return plan.At(Lap.Now); }

    // Compares a strip of this many seconds, captured at `when`, with where the car was then: the second corner is B's, the
    // others are mine. "my columns, B's columns, wrong ones", without those near a border.
    public int[] CheckDrivers(int[] px, int width, int y, double duration, double when)
    {
        string[] drivers = Win.DriversAt(px, width, y);
        var count = new int[3];
        lock (mem)
            for (int x = 6; x < width - 6; x++)
            {
                double t = when - (width - 2 - x) * duration / (width - 4);
                bool theirs = plan.At(t).Corner == 2;
                if (plan.At(t - 0.3).Corner == 2 != theirs || plan.At(t + 0.3).Corner == 2 != theirs) continue;
                count[drivers[x] != (theirs ? "B" : "me") ? 2 : theirs ? 1 : 0]++;
            }
        return count;
    }

    void OnTick(object state) { if (!TestClock.Paused) Pass(); }

    // One row
    public void Pass()
    {
        lock (mem)
        {
            if (ended) return;
            if (swinging != null) Set(swinging, middle + swing * (float)Math.Sin(tick * 0.2));
            // One reading for the clock, the position and the lap time
            double seconds = Lap.Now;
            Put(offsets["SessionTime"], BitConverter.GetBytes(seconds));
            if (lapping)
            {
                double pct = Lap.Pct(seconds, 0);
                Set("LapLastLapTime", Lap.Last(seconds, lappingSince, 0));
                Set("LapDistPct", Math.Min((float)pct, 0.99999f));
                Set("VelocityY", Lap.Slide(pct));
                Set("SteeringWheelAngle", Lap.Steer(pct));
                Set("Brake", Lap.Brake(pct));
                if (shifting) SetGear(Lap.Gear(pct, true));
            }
            if (plan != null)
            {
                plan.At(seconds);
                Set("LapLastLapTime", plan.Last);
                Set("LapDistPct", Math.Min((float)plan.Pct, 0.99999f));
                Set("Throttle", plan.Throttle);
                Set("Brake", plan.Brake);
                SetInt("PlayerCarMyIncidentCount", plan.Incidents);
            }
            if (cornerPlan != null)
            {
                cornerPlan.At(seconds);
                Set("LapLastLapTime", cornerPlan.Last);
                Set("LapDistPct", Math.Min((float)cornerPlan.Pct, 0.99999f));
                Set("Throttle", cornerPlan.Throttle);
                Set("Brake", cornerPlan.Brake);
                Set("YawRate", cornerPlan.YawRate);
                SetGear(cornerPlan.Gear);
            }
            if (sidePlan != null)
            {
                if (TestClock.Paused) sidePlan.Row(seconds);
                sidePlan.At(seconds);
                Set("LapLastLapTime", sidePlan.Last);
                Set("LapDistPct", Math.Min((float)sidePlan.Pct, 0.99999f));
                Set("VelocityX", (float)sidePlan.Vx);
                Set("VelocityY", (float)sidePlan.Vy);
                Set("YawNorth", (float)sidePlan.YawNorth);
                Set("YawRate", (float)sidePlan.YawRate);
            }
            Publish();
            ready.Set();
        }
    }

    public void SetIncidents(int count) { SetInt("PlayerCarMyIncidentCount", count); }

    // Off track, iRacing is only connected
    public void SetOnTrack(bool on)
    {
        lock (mem) { Put(0, BitConverter.GetBytes(on)); Put(1, BitConverter.GetBytes(on)); }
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
        timeEndPeriod(1);
        mem.Dispose();
        map.Dispose();
        ready.Dispose();
    }
}

// A team relay with any number of teammates driving at once. It sends in the background, because the
// app drops a teammate after a second without packets. It refuses what the real one refuses (verify() and
// handle() in relay/src/lib.rs), but sends no echoes.
public sealed class FakeRelay : IDisposable
{
    public readonly string Key = Guid.NewGuid().ToString("N") + Guid.NewGuid().ToString("N");  // throwaway
    public readonly int Port;
    readonly UdpClient udp = new UdpClient(new IPEndPoint(IPAddress.Loopback, 0));
    readonly HMACSHA256 hmac;
    sealed class Driver { public bool Data; public string Channel, Version; public double Swing; public double? Offset; public double Shift, Since; public bool Gears; public LapPlan Plan; public SidePlan Side; public string Car; public int? Incidents; }
    readonly Dictionary<string, Driver> drivers = new Dictionary<string, Driver>();
    readonly Timer timer;
    long seq = DateTimeOffset.UtcNow.ToUnixTimeMilliseconds();
    IPEndPoint app;  // known from its keepalives
    int received = 0;
    bool closed = false;
    readonly Dictionary<string, long> lastSeq = new Dictionary<string, long>();
    readonly List<string> refused = new List<string>();

    public FakeRelay()
    {
        Port = ((IPEndPoint)udp.Client.LocalEndPoint).Port;
        hmac = new HMACSHA256(Encoding.ASCII.GetBytes(Key));
        timer = new Timer(OnTick, null, 0, 50);
    }

    // Packets from the app so far
    public int Received { get { lock (drivers) return received; } }

    // Swing 0 draws straight lines, anything else moves them up and down. Sends what older versions send.
    public void Drive(string name, double swing) { lock (drivers) drivers[name] = new Driver { Channel = "VelocityY", Swing = swing }; }
    // Newer versions send which one they are
    public void Drive(string name, double swing, string version) { lock (drivers) drivers[name] = new Driver { Channel = "VelocityY", Swing = swing, Version = version }; }
    // With inputs too. The channel is any key of "slip" or "inputs".
    public void DriveData(string name, string channel, double swing) { lock (drivers) drivers[name] = new Driver { Data = true, Channel = channel, Swing = swing }; }
    // The laps of Lap, this far ahead of the simulated session (in laps), with positions. The marked stretch is moved by `shift` laps.
    public void DriveLap(string name, double offset, double shift) { lock (drivers) drivers[name] = new Driver { Data = true, Offset = offset, Shift = shift, Since = Lap.Now }; }
    // The same with a teammate's gears of Lap. The ones above send none, like versions before there was one.
    public void DriveGears(string name, double offset) { lock (drivers) drivers[name] = new Driver { Data = true, Offset = offset, Gears = true, Since = Lap.Now }; }
    // The laps of a LapPlan in this car, from just before the line. Sends the car and the incidents, as only the newest versions do.
    public void DrivePlan(string name, string laps, string car) { lock (drivers) drivers[name] = new Driver { Data = true, Channel = "", Plan = new LapPlan(laps, Lap.Now), Car = car }; }
    // Laps of 9.5 s of a SidePlan, this far left of the middle. Only here the heading is sent, and agrees with speed and position.
    public void DriveSide(string name, double meters, string car) { lock (drivers) drivers[name] = new Driver { Data = true, Channel = "", Side = new SidePlan(Lap.Now, 9.5, meters), Car = car }; }
    // For DriveLap(), from now on
    public void SetIncidents(string name, int count) { lock (drivers) drivers[name].Incidents = count; }
    public void Stop(string name) { lock (drivers) drivers.Remove(name); }

    // Why packets from the app were refused, or empty
    public string Refused { get { lock (drivers) return string.Join("; ", refused); } }
    static string Quoted(string s) { return "\"" + s.Replace("\\", "\\\\").Replace("\"", "\\\"") + "\""; }

    void Send(string json)
    {
        byte[] body = Encoding.UTF8.GetBytes(json);
        byte[] tag = hmac.ComputeHash(body);
        var packet = new byte[tag.Length + body.Length];
        tag.CopyTo(packet, 0);
        body.CopyTo(packet, tag.Length);
        udp.Send(packet, packet.Length, app);
    }

    // The body, or null with the reason why the real relay would drop this packet
    Dictionary<string, object> Check(byte[] packet, out string why)
    {
        why = "size " + packet.Length;
        if (packet.Length < 33 || packet.Length > 1200) return null;
        why = "tag";
        byte[] tag = hmac.ComputeHash(packet, 32, packet.Length - 32);
        for (int i = 0; i < 32; i++) if (tag[i] != packet[i]) return null;
        why = "JSON";
        Dictionary<string, object> body;
        try
        {
            string json = new UTF8Encoding(false, true).GetString(packet, 32, packet.Length - 32);
            body = new System.Web.Script.Serialization.JavaScriptSerializer().DeserializeObject(json) as Dictionary<string, object>;
        }
        catch (ArgumentException) { return null; }  // also for text that isn't UTF-8
        if (body == null) return null;
        long version, number, time;
        object name;
        why = "v";
        if (!Whole(body, "v", out version) || version != 1) return null;
        why = "name";
        if (!body.TryGetValue("name", out name) || !(name is string)) return null;
        int chars = new StringInfo((string)name).String.Length;
        foreach (char c in (string)name) if (char.IsLowSurrogate(c)) chars--;
        if (chars < 1 || chars > 32) return null;
        why = "ts";
        if (body.ContainsKey("ts") && !Whole(body, "ts", out time)) return null;
        why = "seq";
        if (!Whole(body, "seq", out number)) return null;
        long last;
        why = "seq " + number + " isn't higher than the last";
        if (lastSeq.TryGetValue((string)name, out last) && number <= last) return null;
        lastSeq[(string)name] = number;
        return body;
    }

    static bool Whole(Dictionary<string, object> o, string key, out long number)
    {
        object v;
        number = 0;
        if (!o.TryGetValue(key, out v) || !(v is int || v is long)) return false;
        number = Convert.ToInt64(v);
        return number >= 0;
    }

    void FromApp(byte[] packet)
    {
        received++;
        string why;
        var body = Check(packet, out why);
        if (body == null) { refused.Add(why); return; }
    }

    void OnTick(object state) { if (!TestClock.Paused) Pass(); }

    // Takes what the app sent, and sends one packet for each teammate
    public void Pass()
    {
        lock (drivers)
        {
            if (closed) return;
            try
            {
                while (udp.Available > 0) FromApp(udp.Receive(ref app));
                if (app == null) return;
                foreach (var d in drivers)
                {
                    seq++;
                    // One reading for both the time and the position, or the speed between two packets would be off
                    double seconds = Lap.Now;
                    bool laps = d.Value.Offset.HasValue;
                    double pct = laps ? Lap.Pct(seconds, d.Value.Offset.Value) : 0;
                    double marks = laps ? Lap.Pct(seconds, d.Value.Offset.Value - d.Value.Shift) : 0;
                    string lap = !laps ? "" : "\"lap\":{\"pct\":" + pct.ToString("F6", CultureInfo.InvariantCulture) + ",\"track\":\"smoke track\",\"last\":" + Lap.Last(seconds, d.Value.Since, d.Value.Offset.Value).ToString("F1", CultureInfo.InvariantCulture) + ",\"pit\":false" + (d.Value.Incidents.HasValue ? ",\"inc\":" + d.Value.Incidents : "") + "},";
                    LapPlan plan = d.Value.Plan;
                    if (plan != null)
                    {
                        plan.At(seconds);
                        lap = "\"lap\":{\"pct\":" + Math.Min(plan.Pct, 0.999999).ToString("F6", CultureInfo.InvariantCulture) + ",\"track\":\"smoke track\",\"last\":" + plan.Last.ToString("F1", CultureInfo.InvariantCulture) +
                            ",\"pit\":false,\"car\":" + Quoted(d.Value.Car) + ",\"inc\":" + plan.Incidents + "},";
                    }
                    SidePlan side = d.Value.Side;
                    if (side != null)
                    {
                        side.At(seconds);
                        lap = "\"lap\":{\"pct\":" + Math.Min(side.Pct, 0.999999).ToString("F6", CultureInfo.InvariantCulture) + ",\"track\":\"smoke track\",\"last\":" + side.Last.ToString("F1", CultureInfo.InvariantCulture) +
                            ",\"pit\":false,\"car\":" + Quoted(d.Value.Car) + ",\"inc\":0},";
                    }
                    Func<string, double, string> field = (key, middle) => "\"" + key + "\":" +
                        (middle + (key == d.Value.Channel ? d.Value.Swing * Math.Sin(seq * 0.3) : 0)).ToString("F4", CultureInfo.InvariantCulture);
                    Send("{\"v\":1,\"name\":" + Quoted(d.Key) + ",\"driving\":true,\"seq\":" + seq + ",\"ts\":" + (long)(seconds * 1e6) + "," + (d.Value.Version == null ? "" : "\"app\":\"" + d.Value.Version + "\",") + lap +
                        "\"slip\":{" + field("VelocityX", side != null ? side.Vx : 40) + "," + field("VelocityY", side != null ? side.Vy : laps ? Lap.Slide(marks) : 3) + "," + field("YawRate", side != null ? side.YawRate : 0.1) + "," + field("SteeringWheelAngle", laps ? Lap.Steer(marks) : 0.2) + "}," +
                        (d.Value.Data ? "\"inputs\":{" + field("throttle", plan != null ? plan.Throttle : 0.5) + "," + field("brake", plan != null ? plan.Brake : laps ? Lap.Brake(marks) : 0.5) + "," + field("lat", 5) + "," + field("lon", 5) + "," + field("delta", 0.5) + (d.Value.Gears ? ",\"gear\":" + Lap.Gear(pct, false) : "") + (side != null ? ",\"heading\":" + side.YawNorth.ToString("F6", CultureInfo.InvariantCulture) : "") + "}," : "") +
                        "\"geom\":{\"cg_to_front_axle_m\":1.3,\"cg_to_rear_axle_m\":1.4,\"steering_ratio\":14}}");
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

// The releases page: answers one address with a signed manifest, one with a package if there is one, everything else with 404
public sealed class FakeUpdateServer : IDisposable
{
    public readonly int Port;
    public readonly string PublicKey;  // of a key for this run only
    readonly TcpListener listener = new TcpListener(IPAddress.Loopback, 0);
    readonly ECDsaCng key = new ECDsaCng(256);
    readonly object gate = new object();
    public readonly ManualResetEvent Go = new ManualResetEvent(true);  // while it isn't set, a package stops after the first half
    string body = "", packagePath = "";
    byte[] package;  // null: there is none
    int packageLength;
    int requests = 0;
    string userAgent = "";

    public FakeUpdateServer()
    {
        key.HashAlgorithm = CngAlgorithm.Sha256;
        PublicKey = Hex(key.Key.Export(CngKeyBlobFormat.EccPublicBlob), 8);  // after the magic and the length: X, Y
        listener.Start();
        Port = ((IPEndPoint)listener.LocalEndpoint).Port;
        var thread = new Thread(Serve);
        thread.IsBackground = true;
        thread.Start();
    }

    public int Requests { get { lock (gate) return requests; } }
    public string UserAgent { get { lock (gate) return userAgent; } }

    public void Offer(string version, bool goodSignature)
    {
        Sign(version, 1234567, new string('a', 64), goodSignature);
    }

    // With a package, which is sent as it is until Send()
    public void Offer(string version, byte[] content)
    {
        using (var sha = SHA256.Create()) Sign(version, content.Length, Hex(sha.ComputeHash(content), 0), true);
        lock (gate) packagePath = "/releases/download/v" + version + "/SlideGuideOverlays.msi";
        Send(content, content.Length);
    }

    // From now on this is sent instead of the signed package. length: the size that the server announces
    public void Send(byte[] content, int length) { lock (gate) { package = content; packageLength = length; } }

    void Sign(string version, int size, string sha256, bool goodSignature)
    {
        string json = "{\"version\":\"" + version + "\",\"size\":" + size + ",\"sha256\":\"" + sha256 + "\"}";
        string signature = Hex(key.SignData(Encoding.ASCII.GetBytes(json)), 0);  // r, s
        if (!goodSignature) json = json.Replace("1234567", "1234568");
        lock (gate) body = signature + "\n" + json;
    }

    static string Hex(byte[] b, int from) { return BitConverter.ToString(b, from).Replace("-", "").ToLowerInvariant(); }

    void Serve()
    {
        while (true)
        {
            try
            {
                using (var client = listener.AcceptTcpClient())
                {
                    client.ReceiveTimeout = client.SendTimeout = 5000;
                    var stream = client.GetStream();
                    var reader = new StreamReader(stream, Encoding.ASCII);
                    string request = reader.ReadLine(), line, agent = "";
                    while (!string.IsNullOrEmpty(line = reader.ReadLine()))
                        if (line.StartsWith("User-Agent: ", StringComparison.OrdinalIgnoreCase)) agent = line.Substring(12);
                    byte[] answer = null;
                    int length = 0, first = 0;
                    lock (gate)
                    {
                        requests++;
                        userAgent = agent;
                        if (request == "GET /releases/latest/download/update-msi.signed HTTP/1.1")
                        {
                            answer = Encoding.ASCII.GetBytes(body);
                            length = first = answer.Length;
                        }
                        else if (package != null && request == "GET " + packagePath + " HTTP/1.1")
                        {
                            answer = package;
                            length = packageLength;
                            first = answer.Length / 2;
                        }
                    }
                    byte[] head = Encoding.ASCII.GetBytes("HTTP/1.1 " + (answer != null ? "200 OK" : "404 Not Found") + "\r\nContent-Length: " + length + "\r\nConnection: close\r\n\r\n");
                    stream.Write(head, 0, head.Length);
                    if (answer == null) continue;
                    stream.Write(answer, 0, first);
                    if (first < answer.Length) Go.WaitOne(8000);  // less than the app's timeout
                    stream.Write(answer, first, answer.Length - first);
                }
            }
            catch (IOException) { }  // that client is gone
            catch (SocketException) { return; }  // stopped
            catch (InvalidOperationException) { return; }  // stopped between two clients, or disposed
        }
    }

    public void Dispose() { listener.Stop(); key.Dispose(); }
}

// A package that installs nothing and only runs a program. Per user, so Windows doesn't ask for administrator rights.
public static class TestMsi
{
    [DllImport("msi.dll", CharSet = CharSet.Unicode)] static extern uint MsiOpenDatabase(string path, IntPtr mode, out int db);
    [DllImport("msi.dll", CharSet = CharSet.Unicode)] static extern uint MsiDatabaseOpenView(int db, string sql, out int view);
    [DllImport("msi.dll")] static extern uint MsiViewExecute(int view, int record);
    [DllImport("msi.dll")] static extern uint MsiDatabaseCommit(int db);
    [DllImport("msi.dll")] static extern uint MsiCloseHandle(int h);
    [DllImport("msi.dll", CharSet = CharSet.Unicode)] static extern uint MsiGetSummaryInformation(int db, string path, uint count, out int info);
    [DllImport("msi.dll", CharSet = CharSet.Unicode)] static extern uint MsiSummaryInfoSetProperty(int info, uint id, uint type, int number, IntPtr time, string text);
    [DllImport("msi.dll")] static extern uint MsiSummaryInfoPersist(int info);

    static void Check(uint error) { if (error != 0) throw new Exception("msi.dll: error " + error); }

    public static void Create(string path, string program)
    {
        int db, view, info;
        Check(MsiOpenDatabase(path, (IntPtr)3, out db));  // a new file
        foreach (string sql in new[] {
            "CREATE TABLE `Property` (`Property` CHAR(72) NOT NULL, `Value` LONGCHAR NOT NULL PRIMARY KEY `Property`)",
            "CREATE TABLE `CustomAction` (`Action` CHAR(72) NOT NULL, `Type` SHORT NOT NULL, `Source` CHAR(72), `Target` CHAR(255) PRIMARY KEY `Action`)",
            "CREATE TABLE `InstallExecuteSequence` (`Action` CHAR(72) NOT NULL, `Condition` CHAR(255), `Sequence` SHORT PRIMARY KEY `Action`)",
            "INSERT INTO `Property` (`Property`, `Value`) VALUES ('ProductCode', '" + Guid.NewGuid().ToString("B").ToUpperInvariant() + "')",
            "INSERT INTO `Property` (`Property`, `Value`) VALUES ('ProductName', 'Slide Guide smoke test')",
            "INSERT INTO `Property` (`Property`, `Value`) VALUES ('ProductVersion', '1.0.0')",
            "INSERT INTO `Property` (`Property`, `Value`) VALUES ('ProductLanguage', '1033')",
            "INSERT INTO `Property` (`Property`, `Value`) VALUES ('Manufacturer', 'Slide Guide smoke test')",
            "INSERT INTO `Property` (`Property`, `Value`) VALUES ('PROGRAM', '" + program + "')",
            "INSERT INTO `CustomAction` (`Action`, `Type`, `Source`, `Target`) VALUES ('Run', 50, 'PROGRAM', '')",
            "INSERT INTO `InstallExecuteSequence` (`Action`, `Sequence`) VALUES ('Run', 100)" })
        {
            Check(MsiDatabaseOpenView(db, sql, out view));
            Check(MsiViewExecute(view, 0));
            MsiCloseHandle(view);
        }
        Check(MsiGetSummaryInformation(db, null, 4, out info));
        Check(MsiSummaryInfoSetProperty(info, 7, 30, 0, IntPtr.Zero, "x64;1033"));
        Check(MsiSummaryInfoSetProperty(info, 9, 30, 0, IntPtr.Zero, Guid.NewGuid().ToString("B").ToUpperInvariant()));
        Check(MsiSummaryInfoSetProperty(info, 14, 3, 200, IntPtr.Zero, null));
        Check(MsiSummaryInfoSetProperty(info, 15, 3, 10, IntPtr.Zero, null));  // no administrator rights needed
        Check(MsiSummaryInfoPersist(info));
        MsiCloseHandle(info);
        Check(MsiDatabaseCommit(db));
        MsiCloseHandle(db);
    }
}
'@

# Compiled once, not for each case. The hash in the name is of this source.
$sha = [Security.Cryptography.SHA256]::Create()
$hash = [BitConverter]::ToString($sha.ComputeHash([Text.Encoding]::UTF8.GetBytes($source))).Replace('-', '').Substring(0, 16).ToLower()
$sha.Dispose()
try {
    $helpers = Join-Path (Split-Path (Split-Path $Exe)) "smoke-$hash.dll"
    if (-not (Test-Path $helpers)) {
        Remove-Item (Join-Path (Split-Path $helpers) 'smoke-*.dll') -Force
        $new = Join-Path (Split-Path $helpers) 'smoke-new.dll'  # renamed when it is complete
        Add-Type -ReferencedAssemblies System.Drawing, System.Core, System.Web.Extensions -TypeDefinition $source -OutputAssembly $new -OutputType Library
        Move-Item $new $helpers
    }
    Add-Type -AssemblyName System.Drawing, System.Web.Extensions
    Add-Type -Path $helpers
}
catch {  # without a result the runner would wait for its whole time limit
    Log "FAIL: the test helpers: $_"
    Set-Content -Path (Join-Path $RunDir 'result.tmp') -Value 'FAIL' -Encoding Ascii
    Rename-Item -Path (Join-Path $RunDir 'result.tmp') -NewName 'result.txt'
    exit 1
}

# ---- The app -----------------------------------------------------------------------------------

function Write-Config([string]$json) { [IO.File]::WriteAllText($Config, $json, (New-Object Text.UTF8Encoding($false))) }

# Shared in every way: the app rewrites the file in place, and a reader must not stop it
function Read-Config {
    $file = New-Object IO.FileStream($Config, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]'ReadWrite, Delete')
    try { return (New-Object IO.StreamReader($file, [Text.Encoding]::UTF8)).ReadToEnd() }
    finally { $file.Dispose() }
}

# Tries again while the app is writing the file
function Get-ConfigJson {
    foreach ($try in 1..10) {
        $why = ''
        try { $c = Read-Config | ConvertFrom-Json } catch { $c = $null; $why = ": $_" }
        if ($c) { return $c }
        Start-Sleep -Milliseconds 10
    }
    throw "config.json can't be read or is empty$why"
}

# Drives on for this long in a fraction of the time, with the $sim and $relay of the case. The app adds its samples but draws
# nothing until the end. The page still gets its state each 250 ms of real time.
function Skip-Time([double]$seconds) {
    $before = Get-DroppedLaps
    Log ([TestClock]::Skip($sim, $relay, $seconds))
    $dropped = @(Get-DroppedLaps | Select-Object -Skip @($before).Count)
    if ($dropped) { throw "skipping time cost a lap: $($dropped -join ', ')" }
}

function Get-DroppedLaps { return Select-String -Path $AppLog -SimpleMatch "laps: a lap doesn't count" | ForEach-Object { $_.Line } }

# Like Wait-Until, but skips $by seconds between the tries, and $seconds in all
function Wait-Skipping([scriptblock]$test, [double]$seconds, [string]$what, [double]$by = 0.5) {
    $skipped = 0
    while (-not ($ok = [bool](& $test)) -and $skipped -lt $seconds) {
        Skip-Time $by
        $skipped += $by
    }
    Assert $ok $what
}

# vars: environment variables for the app only
function Start-App([hashtable]$vars = @{}) {
    Disconnect-Page
    $p = New-Object System.Diagnostics.Process
    $p.StartInfo.FileName = $Exe
    $p.StartInfo.WorkingDirectory = $Work
    $p.StartInfo.UseShellExecute = $false  # inherits the environment set below
    $p.StartInfo.EnvironmentVariables['SLIDE_GUIDE_TEST_VR_LAYER'] = '1'  # as if the VR layer is registered, whatever this PC has
    $p.StartInfo.EnvironmentVariables['SLIDE_GUIDE_TEST_CLOCK'] = [TestClock]::Name
    foreach ($name in $vars.Keys) { $p.StartInfo.EnvironmentVariables[$name] = $vars[$name] }
    [void]$p.Start()
    $script:started += $p
    Add-Content -Path (Join-Path $RunDir 'pids.txt') -Value $p.Id
    return $p
}

function Get-Panel($p) { return [Win]::Find($p.Id, 'SlideGuidePanel') | Select-Object -First 1 }

function Test-PanelVisible($p) { $h = Get-Panel $p; return $h -and [Win]::IsWindowVisible($h) }

# Every browser process that uses our data folder, not only direct children
function Get-Browsers { return @(Get-CimInstance Win32_Process -Filter "Name='msedgewebview2.exe'" | Where-Object { $_.CommandLine -like '*SlideGuideOverlays\WebView2*' }) }

# Null if the file is empty or damaged
function Get-Enabled([string]$overlay) {
    try { return (Get-ConfigJson).$overlay.enabled } catch { return $null }
}

# ---- The page, over the DevTools protocol ------------------------------------------------------

$script:page = $null   # the open connection, and the address it is for
$script:pageCall = 0

function Get-PageUrl {
    $target = @(Invoke-RestMethod "http://127.0.0.1:$Port/json/list" -TimeoutSec 5) | ForEach-Object { $_ } |
        Where-Object { $_.type -eq 'page' -and $_.title -eq 'Slide Guide' } | Select-Object -First 1
    if (-not $target) { throw 'the page is not there' }
    return $target.webSocketDebuggerUrl
}

function Connect-Page([string]$url, $cancel) {
    $ws = New-Object System.Net.WebSockets.ClientWebSocket
    $script:page = @{ Socket = $ws; Url = $url }
    [void]$ws.ConnectAsync([Uri]$url, $cancel).GetAwaiter().GetResult()
}

function Disconnect-Page {
    if ($script:page) { $script:page.Socket.Dispose() }
    $script:page = $null
}

# One call and its reply, on the open connection or on a new one to $url
function Send-Page([string]$js, [string]$url) {
    $cts = New-Object System.Threading.CancellationTokenSource 5000
    try {
        if (-not $script:page) { Connect-Page $url $cts.Token }
        $ws = $script:page.Socket
        $id = ++$script:pageCall
        $msg = @{ id = $id; method = 'Runtime.evaluate'; params = @{ expression = $js; returnByValue = $true } } | ConvertTo-Json -Depth 5 -Compress
        $bytes = [Text.Encoding]::UTF8.GetBytes($msg)
        [void]$ws.SendAsync((New-Object ArraySegment[byte] (, $bytes)), 'Text', $true, $cts.Token).GetAwaiter().GetResult()
        $buf = New-Object byte[] 65536
        do {  # until the reply to this call: the browser also sends events
            $all = New-Object IO.MemoryStream
            do {
                $r = $ws.ReceiveAsync((New-Object ArraySegment[byte] (, $buf)), $cts.Token).GetAwaiter().GetResult()
                if ($r.MessageType -eq 'Close') { throw 'the page closed the connection' }
                $all.Write($buf, 0, $r.Count)
            } until ($r.EndOfMessage)
            $reply = [Text.Encoding]::UTF8.GetString($all.ToArray()) | ConvertFrom-Json
        } until ($reply.id -eq $id)
        return $reply
    }
    catch { Disconnect-Page; throw }  # a late reply would be left in it
    finally { $cts.Dispose() }
}

function Invoke-Page([string]$js) {
    $kept = $script:page
    try { $reply = Send-Page $js $(if (-not $kept) { Get-PageUrl }) }
    catch {
        $failure = $_
        if (-not $kept) { throw }
        # The window may have been closed and opened again. Never sent twice to the same page: a click would count twice.
        $url = Get-PageUrl
        if ($url -ceq $kept.Url) { throw $failure }
        $reply = Send-Page $js $url
    }
    if ($reply.result.exceptionDetails) { throw "page error: $($reply.result.exceptionDetails.text)" }
    return $reply.result.result.value
}

function Get-Text([string]$id) { return Invoke-Page "document.getElementById('$id').textContent" }

function Wait-Text([string]$id, [string]$text, [double]$seconds) {
    Wait-Until { try { (Get-Text $id) -ceq $text } catch { $false } } $seconds "#$id says '$text'"
}

# Wait-Text, skipping time between the tries
function Wait-TextSkipping([string]$id, [string]$text, [double]$seconds, [double]$by = 0.5) {
    Wait-Skipping { try { (Get-Text $id) -ceq $text } catch { $false } } $seconds "#$id says '$text'" $by
}

# Skips to a position in a lap of 11 s of the CornerPlan. One long skip is much faster than looking for it with short ones.
function Skip-To($sim, [double]$pct) { Skip-Time (11 * (($pct - $sim.Corners().Pct + 1) % 1)) }

function Wait-Page { Wait-Text 'status' "iRacing isn't running" 20 }

function Get-Switch([string]$overlay) { return (Invoke-Page "document.querySelector('[data-overlay=$overlay]').textContent") -ceq 'Hide panels' }

function Exit-App($p) {
    if ($p.HasExited) { throw 'the app had already ended' }
    # The page can close before it answers. It counts as a failure only if the app stays open.
    try { [void](Invoke-Page "document.getElementById('exit').click()") } catch { if (-not $p.WaitForExit(8000)) { throw } }
    Disconnect-Page
    Assert ($p.WaitForExit(8000)) 'Exit ends the process'
    Assert ($p.ExitCode -eq 0) 'the exit code is 0'
}

# The real relay would drop these, and nothing else here would notice. Before Exit-App.
function Assert-Relay($relay) { Assert ($relay.Refused -eq '') "the relay refused nothing the app sent ($($relay.Refused))" }

# What a user does: set the control, then the browser's change event
function Set-Control([string]$id, [string]$value) {
    [void](Invoke-Page "(() => { const e = document.getElementById('$id'); e.value = '$value'; e.dispatchEvent(new Event('change')); })()")
}

# Like pasting: the page gets an "input" event at once, and "change" when the user leaves the field
function Enter-TeamKey([string]$text) {
    [void](Invoke-Page "(() => { const e = document.getElementById('key'); e.value = '$text'; for (const t of ['input', 'change']) e.dispatchEvent(new Event(t)); })()")
}

function Get-Value([string]$id) { return Invoke-Page "document.getElementById('$id').value" }

# Null if the file is empty or damaged
function Get-Setting([string]$section, [string]$key) {
    try { return (Get-ConfigJson).$section.$key } catch { return $null }
}

function Get-VisibleOverlays($p) { return @([Win]::Find($p.Id, 'overlay') | Where-Object { [Win]::IsWindowVisible($_) }) }

# "No" in the message about the missing web view runtime
function Close-RuntimeMessage($p) {
    [void][Win]::PostMessage([Win]::Find($p.Id, '#32770')[0], 0x0111, [IntPtr]7, [IntPtr]::Zero)  # WM_COMMAND
    Wait-Until { [Win]::Find($p.Id, '#32770').Count -eq 0 } 3 'No closes the message'
}

# The switch is disabled on a PC where the VR layer isn't registered
# Waits until the page has caught up with the settings: until then it may still set the switch back to an older value
function Switch-Vr {
    Wait-Until { $saved = (Get-Setting $Mine 'vr_enabled') -ne $false
        (Invoke-Page "state.vr === $("$saved".ToLower()) && document.getElementById('vr').checked === state.vr") -eq $true } 3 'the window shows the saved VR setting'
    [void](Invoke-Page "(() => { const e = document.getElementById('vr'); e.disabled = false; e.click(); })()")
}

function Switch-Move([string]$label) {
    [void](Invoke-Page "document.getElementById('move').click()")
    Wait-Text 'move' $label 3
}

# ---- The layout --------------------------------------------------------------------------------

# A stack for the settings. rect: "x y width height" of its anchor row. A panel is "slip me + speed mate1 / slip reference":
# its curves in front, then those behind, and " above gear me below cornerDelta me" for its strips. A live widget is "cornerList 320 260", with its size.
# Their ids are 11, 12... in stack 1, 21, 22... in stack 2.
function New-Stack([int]$id, [string]$rect, [string[]]$panels, [int]$top = 0) {
    $x, $y, $w, $h = $rect -split ' ' | ForEach-Object { [int]$_ }
    $next = 10 * $id
    $list = foreach ($text in $panels) {
        $next++
        if ($text -cmatch '^(corner\w+|referenceSide) (\d+) (\d+)$') { @{ id = $next; widget = $Matches[1]; w = [int]$Matches[2]; h = [int]$Matches[3] }; continue }
        $panel = @{ id = $next; front = @(); back = @() }
        $curves, $below = $text -split ' below ', 2
        $curves, $above = $curves -split ' above ', 2
        $front, $back = $curves -split ' / ', 2
        foreach ($row in @('front', $front), @('back', $back), @('above', $above), @('below', $below)) {
            if ($row[1]) { $panel[$row[0]] = @($row[1] -split ' \+ ' | ForEach-Object { $graph, $who = $_ -split ' '; @{ graph = $graph; who = $who } }) }
        }
        $panel
    }
    return @{ id = $id; x = $x; y = $y; w = $w; h = $h; top = $top; panels = @($list) }
}

# mates: who mate1 and mate2 are
function Get-LayoutJson([object[]]$stacks, [string[]]$mates = @()) { return ConvertTo-Json -InputObject @{ stacks = @($stacks); mates = @($mates) } -Depth 8 -Compress }

# The app reads its settings only when it starts, or when it gets this
function Load-Settings { [void](Invoke-Page "send({ cmd: 'loadSettings' })") }

# Replaces the layout in the settings, also in the app if it is running
function Set-Layout([object[]]$stacks, [string[]]$mates = @()) {
    $c = Get-ConfigJson
    $c.PSObject.Properties.Remove('Layout')
    $c | Add-Member Layout (Get-LayoutJson $stacks $mates | ConvertFrom-Json)
    Write-Config ($c | ConvertTo-Json -Depth 32)
    if ($script:started | Where-Object { -not $_.HasExited }) { Load-Settings }
}

# The saved panels as in New-Stack, but widgets without their sizes, "|" between them and "/" between stacks. Null if the file is empty or damaged.
function Get-Layout {
    function Get-Metrics($list, [string]$before = '') { if ($list) { return $before + (@($list | ForEach-Object { "$($_.graph) $($_.who)" }) -join ' + ') } }
    try {
        $c = Get-ConfigJson
        $stacks = foreach ($s in $c.Layout.stacks) {
            @($s.panels | ForEach-Object { "$($_.widget)$(Get-Metrics $_.front)$(Get-Metrics $_.back ' / ')$(Get-Metrics $_.above ' above ')$(Get-Metrics $_.below ' below ')" }) -join '|'
        }
        return @($stacks) -join '/'
    } catch { return $null }
}

# The saved teammates, as "Bert|"
function Get-Mates { return @(Get-Setting 'Layout' 'mates' | ForEach-Object { $_ }) -join '|' }

function Get-Stack([int]$id) { return Get-Setting 'Layout' 'stacks' | ForEach-Object { $_ } | Where-Object { $_.id -eq $id } }

# Everything that is saved about a stack, to see that it stays the same
function Get-StackText([int]$id) { return Get-Stack $id | ConvertTo-Json -Depth 8 -Compress }

function Get-SavedRect([int]$id) { $s = Get-Stack $id; return "$($s.x) $($s.y) $($s.w) $($s.h)" }

# The visible overlays' "x y width height"
function Get-Rects($p) { return @(Get-VisibleOverlays $p | ForEach-Object { "$([Win]::Rect($_))" } | Sort-Object) }

# These overlays and no others, in any order
function Wait-Rects($p, [string[]]$want, [string]$text) {
    $sorted = @($want | Sort-Object) -join '; '
    Wait-Until { (@(Get-Rects $p) -join '; ') -ceq $sorted } 5 "$text ($sorted)"
}

function Get-Overlay($p, [string]$rect) {
    $hwnd = Get-VisibleOverlays $p | Where-Object { "$([Win]::Rect($_))" -ceq $rect } | Select-Object -First 1
    if (-not $hwnd) { throw "no overlay at $rect, only at $((Get-Rects $p) -join '; ')" }
    return $hwnd
}

# Which of an overlay's rows, from top to bottom, change within half a second
function Get-MovingRows($hwnd, [int]$rows) {
    $a = [Win]::Capture($hwnd)
    Start-Sleep -Milliseconds 500
    $b = [Win]::Capture($hwnd)
    return "$(0..($rows - 1) | Where-Object { [Win]::CountDifferent([Win]::Row($a, $rows, $_), [Win]::Row($b, $rows, $_)) -gt 0 })"
}

function Click-Control([string]$id) { [void](Invoke-Page "document.getElementById('$id').click()") }

# A command that the page has no control for now
function Send-Ignored([string]$js, [string]$text) {
    $logged = @(Select-String -Path $AppLog -SimpleMatch 'Ignored an invalid window command').Count
    $saved = Read-Config
    [void](Invoke-Page "chrome.webview.postMessage($js)")
    Wait-Until { @(Select-String -Path $AppLog -SimpleMatch 'Ignored an invalid window command').Count -eq $logged + 1 } 3 "$text is ignored and logged"
    Assert ((Read-Config) -ceq $saved) 'and changes nothing'
}

function Test-Disabled([string]$id) { return Invoke-Page "document.getElementById('$id').disabled" }

# Adds metrics like 'yaw me' to a panel, as a drop on the page does, or removes them
function Add-Metrics([int]$panel, [string]$at, [string[]]$metrics) {
    foreach ($m in $metrics) { $graph, $who = $m -split ' '; [void](Invoke-Page "drop({ graph: '$graph', who: '$who' }, 0, '$at', $panel)") }
}
function Remove-Metrics([int]$panel, [string[]]$metrics) {
    foreach ($m in $metrics) { $graph, $who = $m -split ' '; [void](Invoke-Page "drop({ graph: '$graph', who: '$who' }, $panel, 'remove')") }
}

# What the page shows on its panels, as in Get-Layout but with names: "Slip Angle + Speed (Bert) / Brake|..."
function Get-Choices {
    return Invoke-Page @"
(() => {
    const row = (p, name, before) => { const all = [...p.querySelectorAll('.lane.' + name + ' .chip .name')]; return all.length ? before + all.map(e => e.textContent).join(' + ') : ''; };
    const panel = p => p.dataset.widget ?? row(p, 'front', '') + row(p, 'back', ' / ') + row(p, 'stripAbove', ' above ') + row(p, 'stripBelow', ' below ');
    return [...document.querySelectorAll('.stack')].map(s => [...s.querySelectorAll('.panel')].map(panel).join('|')).join('/');
})()
"@
}

# Everyone who can be teammate 1 or 2, with a - if they can't be chosen
function Get-People([int]$slot = 1) { return Invoke-Page "[...document.getElementById('person$slot').options].map(o => o.textContent + (o.disabled ? '-' : '')).join('|')" }

# As a user does: picks the option with this text
function Set-Choice([string]$id, [string]$text) {
    $js = "(() => { const e = document.getElementById('$id'); e.selectedIndex = [...e.options].findIndex(o => o.textContent === $(ConvertTo-Json $text)); e.dispatchEvent(new Event('change')); })()"
    [void](Invoke-Page $js)
}

# Makes a panel's first metric in front another one, by the page's own functions but without the mouse
function Set-Metric([int]$panel, [string]$graph, [string]$who) {
    [void](Invoke-Page "(() => { const old = panelsOf(state).find(p => p.id === $panel).front[0]; drop({ graph: '$graph', who: '$who' }, 0, 'back', $panel); drop(old, $panel, 'remove'); })()")
}

# Moves the real mouse to an element of the page, by default to its middle. button: as for [Win]::Mouse
# x and y: from its left and top, or from its right and bottom if negative
# moved and end: milliseconds to wait after the move, and at the end
function Move-To($p, [string]$selector, [int]$button = 0, [int]$x = 0, [int]$y = 0, [int]$moved = 30, [int]$end = 30) {
    $at = "(() => { const b = document.querySelector('$selector').getBoundingClientRect(), at = (d, from, to) => d > 0 ? from + d : d < 0 ? to + d : (from + to) / 2; return [at($x, b.left, b.right), at($y, b.top, b.bottom), innerWidth, innerHeight].map(Math.round).join(' '); })()"
    $spot = (Invoke-Page $at) -split ' ' | ForEach-Object { [int]$_ }
    $hwnd = Get-Panel $p
    $r = [Win]::Rect($hwnd)
    $border = [int](($r[2] - $spot[2]) / 2)
    $top = $r[3] - $spot[3] - $border  # the title bar
    [Win]::Mouse($hwnd, $spot[0] + $border, $spot[1] + $top, $button, $moved, $end)
}

# Scrolls the list until it shows these elements, as far as they fit
function Show-Elements([string[]]$selectors) {
    foreach ($s in $selectors) { [void](Invoke-Page "document.querySelector('$s').scrollIntoView({ block: 'nearest' })") }
}

# Drags a panel in the window with the real mouse, to the upper or lower edge of an element
function Move-PanelTo($p, [int]$panel, [string]$id, [bool]$lower) {
    Show-Elements "#panel-$panel"
    Move-To $p "#panel-$panel .plot" 2
    $toEdge = "(() => { const b = document.getElementById('$id').getBoundingClientRect(), e = document.getElementById('editor').getBoundingClientRect(), y = $(if ($lower) { 'b.bottom' } else { 'b.top' }); return '$id' === 'addStack' ? 0 : y > e.bottom - 40 ? -10 : y < e.top + 40 && document.getElementById('editor').scrollTop ? 10 : 0; })()"
    for ($i = 0; $i -lt 20 -and ($edge = Invoke-Page $toEdge); $i++) { Move-To $p '#editor' 0 0 $edge 100 50 }  # scrolls while it is there, by time
    Move-To $p "#$id" 0 0 $(if ($lower) { -4 } else { 4 })
    Move-To $p "#$id" 4 0 $(if ($lower) { -4 } else { 4 })
}

# ---- The panel menu ----------------------------------------------------------------------------

# Open menu windows: the menu, then its open submenu
function Get-Menus($p) { return @([Win]::Find($p.Id, '#32768') | Where-Object { [Win]::IsWindowVisible($_) }) }

# Clicks the button of a panel in the overlay at this rectangle. row: from 0 at the top. Rows are 120 high.
function Open-Menu($p, [string]$rect, [int]$row) {
    [Win]::ClickIn((Get-Overlay $p $rect), 19, ($row + 1) * 120 - 19)
    Wait-Until { (Get-Menus $p).Count -eq 1 } 3 "a click on the button of row $row opens its menu"
    return (Get-Menus $p)[0]
}

# Clicks a line of an open menu. $script:items has its lines. A disabled one is not found, because of the - after its text.
function Select-Item($menu, [string]$label) {
    $script:items = [Win]::MenuItems($menu)
    $i = [Array]::IndexOf(@($script:items | ForEach-Object { $_.TrimEnd('*') }), $label)
    Assert ($i -ge 0) "the menu has '$label' ($($script:items -join '|'))"
    [Win]::ClickMenuItem($menu, $i)
}

# Opens one submenu after the other, each from the one before. Returns the last one.
function Open-Submenu($p, $menu, [string[]]$path) {
    foreach ($label in $path) {
        $open = Get-Menus $p
        Select-Item $menu $label
        Wait-Until { (Get-Menus $p).Count -eq $open.Count + 1 } 3 'its submenu opens'
        $menu = Get-Menus $p | Where-Object { $open -notcontains $_ }
    }
    return $menu
}

# Chooses the last label of the path, in the submenus of the others. $script:items has its menu's lines.
function Select-Path($p, $menu, [string[]]$path) {
    if ($path.Count -gt 1) { $menu = Open-Submenu $p $menu $path[0..($path.Count - 2)] }
    Select-Item $menu $path[-1]
    Wait-Until { (Get-Menus $p).Count -eq 0 } 3 "$($path[-1]) closes the menu"
}

# The lines of a panel's menu, or of a submenu of it, without choosing one
function Get-MenuText($p, [string]$rect, [int]$row, [string[]]$path = @()) {
    $text = [Win]::MenuItems((Open-Submenu $p (Open-Menu $p $rect $row) $path)) -join '|'
    for ($n = $path.Count; $n -ge 0; $n--) {
        [Win]::Escape()
        Wait-Until { (Get-Menus $p).Count -eq $n } 3 'Esc closes the menu'
    }
    return $text
}

# ---- Cases -------------------------------------------------------------------------------------

function Test-Toggles {
    $one = '600 400 200 120'; $two = '100 100 220 100'
    Write-Config "{`"General`":{$LapsSetting},`"$Mine`":{`"enabled`":true},`"Layout`":$(Get-LayoutJson (New-Stack 1 $one 'slip me'), (New-Stack 2 $two 'speed me'))}"
    $p = Start-App
    Wait-Page
    $script:flip = [bool]$ForceFail
    Assert ((Get-Switch $Mine) -eq $true) 'my switch starts on'
    Wait-Text 'teammate' "Team sharing isn't set up: enter the team key in Settings" 2

    foreach ($round in 1, 2) {
        $want = -not (Get-Switch $Mine)
        [void](Invoke-Page "document.querySelector('[data-overlay=$Mine]').click()")
        Wait-Until { (Get-Enabled $Mine) -eq $want } 5 "clicking the switch saves enabled=$want"
        Start-Sleep -Milliseconds 1200  # past the page's own re-check
        Assert ((Get-Switch $Mine) -eq $want) "the switch stays at $want"
    }

    # The app doesn't watch its settings: it overwrites a change made to the file meanwhile
    $c = Get-ConfigJson
    $duration = Get-Value 'duration'
    $c.$Mine | Add-Member duration_s 5 -Force
    Write-Config ($c | ConvertTo-Json -Depth 32)
    Start-Sleep -Milliseconds 300  # a watcher would have loaded it by now
    $want = -not (Get-Switch $Mine)
    Click-Control 'mine'
    Wait-Until { (Get-Enabled $Mine) -eq $want } 3 'the switch still saves'
    Assert ((Get-Setting $Mine 'duration_s') -ne 5) 'and overwrites an edit made while the app runs'
    Assert ((Get-Value 'duration') -ceq $duration) 'which was never loaded'

    # What Set-Layout and other cases use
    $c.$Mine.enabled = -not $want
    Write-Config ($c | ConvertTo-Json -Depth 32)
    Load-Settings
    Wait-Until { (Get-Switch $Mine) -eq (-not $want) } 3 'the settings can be loaded again'
    Write-Config '{ broken'
    Load-Settings
    Wait-Until { Select-String -Path $AppLog -SimpleMatch 'not valid JSON' -Quiet } 3 'a damaged file is reported'
    Assert ((Get-Switch $Mine) -eq (-not $want)) 'and changes nothing'
    $want = -not $want

    # The switch and the real hotkey act on every stack
    $sim = New-Object FakeSim
    try {
        if ($want -eq $false) { Click-Control 'mine' }
        Wait-Rects $p @($one, $two) 'on track both stacks show'
        foreach ($how in 'the switch', 'the hotkey') {
            foreach ($rects in @(), @($one, $two)) {
                if ($how -eq 'the switch') { Click-Control 'mine' } else { [Win]::PressCtrlShift(0x53) }  # ctrl-shift-s
                Wait-Rects $p $rects "$how $(if ($rects) { 'brings both back in place' } else { 'hides both' })"
                Wait-Until { (Get-Enabled $Mine) -eq [bool]$rects } 3 'and saves it'
            }
        }

        # Only in VR: the windows hide, the headset still gets frames
        function Wait-Showing([int]$n, [string]$text) { Wait-Until { [VrSlot]::Showing().Count -eq $n } 3 $text }
        function Measure-Frames {
            $before = [VrSlot]::Showing()
            Start-Sleep -Milliseconds 1500
            $after = [VrSlot]::Showing()
            foreach ($i in 0, 1) { $after[$i].Frame - $before[$i].Frame }
        }
        Wait-Showing 2 'both are in VR'
        $both = Measure-Frames
        Click-Control 'monitors'
        Wait-Rects $p @() 'off the monitors both are gone'
        Wait-Until { (Get-Setting $Mine 'monitor_enabled') -eq $false } 3 'which is saved'
        Wait-Text 'statusDetail' $(if (Invoke-Page 'state.vrLayer.installed') { 'Your overlay is showing in VR only' } else { 'Your overlay is switched off for monitors and VR' }) 2
        Start-Sleep -Milliseconds 1500  # a stale heartbeat would hide them by now
        Wait-Showing 2 'they stay in VR'
        $only = Measure-Frames
        Assert (-not ($only | Where-Object { $_ -lt 80 -or $_ -gt 100 })) "at 60 frames a second ($only in 1.5 s, $both with the monitors)"
        [Win]::PressCtrlShift(0x53)
        Wait-Showing 0 'the hotkey hides them there too'
        [Win]::PressCtrlShift(0x53)
        Wait-Showing 2 'and shows them again'
        Assert ((Get-VisibleOverlays $p).Count -eq 0) 'but not on the monitors'
        Switch-Move 'Done moving'
        Wait-Rects $p @($one, $two) 'Move & resize shows them on the monitors'
        Switch-Move 'Move & resize'
        Wait-Rects $p @() 'only while it is on'
        Wait-Showing 2 'they are still in VR'
        Switch-Vr
        Wait-Showing 0 'without VR they are nowhere'
        Click-Control 'monitors'
        Wait-Rects $p @($one, $two) 'back on the monitors'
        Assert ([VrSlot]::Showing().Count -eq 0) 'and only there'
    }
    finally { $sim.Dispose() }

    $files = @(Get-ChildItem $Work -Recurse -Force | ForEach-Object { $_.Name })
    Assert ("$files" -eq 'config.damaged.json config.json') "only config.json and the damaged one are in the settings folder ($files)"
    Assert ((Get-Content (Join-Path $Work 'config.damaged.json') -Raw).Trim() -eq '{ broken') 'which was kept as it was'
    Exit-App $p
}

function Test-Status {
    $relay = New-Object FakeRelay
    try {
        Write-Config "{`"General`":{`"team_name`":`"Smoke Driver`",`"relay_host`":`"127.0.0.1`",`"relay_port`":$($relay.Port)}}"
        # My version, for comparing with the teammates'. These variables also switch the update check on: nobody answers on port 1.
        $p = Start-App @{
            SLIDE_GUIDE_TEST_VERSION = '2026.12.27.10'
            SLIDE_GUIDE_TEST_UPDATE_URL = 'http://127.0.0.1:1/releases'
            SLIDE_GUIDE_TEST_UPDATE_KEY = '1' * 128
        }
        Wait-Page
        $script:flip = [bool]$ForceFail
        Wait-Text 'statusDetail' "Start iRacing and your overlay appears when you're on track" 2

        # The team key, first with its last character missing
        Wait-Text 'teammate' "Team sharing isn't set up: enter the team key in Settings" 2
        Wait-Text 'keyStatus' 'Not set up' 2
        Click-Control 'tabSettings'
        Assert ((Invoke-Page "document.getElementById('key').type") -ceq 'password') 'the team key is masked'
        $short = $relay.Key.Substring(0, 63)
        Enter-TeamKey $short
        Wait-Text 'keyStatus' "That isn't a team key. Copy all 64 characters and paste them again." 2
        Assert ((Get-Value 'key') -eq '') 'a wrong key is not kept in the field'
        [void](Invoke-Page "chrome.webview.postMessage({ cmd: 'teamKey', value: '$short' })")
        Wait-Until { Select-String -Path $AppLog -SimpleMatch 'Ignored an invalid window command' -Quiet } 3 'the app refuses it too'
        Assert (-not (Get-Setting 'General' 'team_key')) 'it is not saved'
        Assert ($relay.Received -eq 0) 'nothing is sent without a key'
        Enter-TeamKey "  $($relay.Key) "
        Wait-Until { (Get-Setting 'General' 'team_key') -ceq $relay.Key } 3 'the key is saved, trimmed'
        Wait-Text 'keyStatus' 'Set up' 2
        Assert ((Get-Value 'key') -eq '') 'the field is empty again'
        Assert (-not (Select-String -Path $AppLog -SimpleMatch $relay.Key.Substring(0, 8) -Quiet)) 'no part of a key is in the log'
        Click-Control 'tabPanels'
        Wait-Text 'teammate' 'No teammate is driving' 2
        Wait-Until { $relay.Received -gt 0 } 5 'the app sends a keepalive to the relay'

        $name = "Zo$([char]0xEB) <b>Tester</b>"
        $relay.Drive($name, 0)
        Wait-Text 'teammate' "$name is driving now" 5
        $relay.Stop($name)
        Wait-Text 'teammate' 'No teammate is driving' 3  # packets have stopped
        Wait-Text 'outdated' "$name has an older version of Slide Guide" 2  # versions from before this field don't send one

        # One at a time: only once "is driving now" names a teammate has the app heard from them
        foreach ($mate in @(@('Same', '2026.12.27.10', "$name has"), @('Austin', '2026.12.27.9', "Austin and $name have"),
                            @('Pauly', '2026.12.27', "Austin, Pauly and 1 more have"), @('Austin', '2026.12.27.10', "Pauly and $name have"))) {
            $relay.Drive($mate[0], 0, $mate[1])
            Wait-Text 'teammate' "$($mate[0]) is driving now" 5
            Wait-Text 'outdated' "$($mate[2]) an older version of Slide Guide" 2
            $relay.Stop($mate[0])
            Wait-Text 'teammate' 'No teammate is driving' 3
        }
        Exit-App $p

        # Without a name of my own the app uses the iRacing name, and remembers it
        Write-Config "{`"General`":{`"team_key`":`"$($relay.Key)`",`"relay_host`":`"127.0.0.1`",`"relay_port`":$($relay.Port),$LapsSetting},`"Layout`":$(Get-LayoutJson (New-Stack 1 '600 400 200 120' 'slip me'))}"
        $p = Start-App
        Wait-Page
        Wait-Until { (Get-People) -ceq 'Nobody yet' } 3 'my name is unknown before the first session'
        $sim = New-Object FakeSim
        Wait-Until { (Get-Setting 'General' 'iracing_name') -ceq 'Smoke Driver' } 5 'the iRacing name is saved'
        Assert (-not (Get-Setting 'General' 'team_name')) 'and not as a name I chose'
        $sim.Dispose()
        Exit-App $p
        $p = Start-App
        Wait-Page
        Wait-Until { (Get-People) -ceq 'Nobody yet|Smoke Driver (relay)' } 5 'my name is known without iRacing after a restart'
        Assert-Relay $relay
        Exit-App $p
    }
    finally { if ($sim) { $sim.Dispose() }; $relay.Dispose() }
}

function Test-Window {
    Write-Config "{`"$Mine`":{`"enabled`":true},`"Layout`":$(Get-LayoutJson (New-Stack 1 '600 400 200 120' 'slip me'))}"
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

    # Its size: the default or what fits, then resized with the real mouse
    function Get-PageSize { return @((Invoke-Page "innerWidth + ' ' + innerHeight") -split ' ' | ForEach-Object { [int]$_ }) }
    # A pixel or two are lost in rounding on a scaled display
    function Test-Size([int[]]$a, [int[]]$b) { return [Math]::Abs($a[0] - $b[0]) -le 2 -and [Math]::Abs($a[1] - $b[1]) -le 2 }
    function Get-SavedSize { return @([int](Get-Setting 'General' 'window_w'), [int](Get-Setting 'General' 'window_h')) }
    $size = Get-PageSize
    $rect = [Win]::Rect($hwnd)
    $screen = @((Invoke-Page "screen.availWidth + ' ' + screen.availHeight") -split ' ' | ForEach-Object { [int]$_ })
    $room = @(($screen[0] - $rect[2] + $size[0]), ($screen[1] - $rect[3] + $size[1]))
    $default = @([Math]::Min(960, $room[0]), [Math]::Min(1000, $room[1]))
    Assert (Test-Size $size $default) "it opens at 960 x 1000 or what fits ($size, room for $room)"
    $x = $rect[2] - 3; $y = $rect[3] - 3  # the lower right corner
    [Win]::DragIn($hwnd, $x, $y, $x - 200, $y - 150)
    $want = @(($default[0] - 200), ($default[1] - 150))
    Wait-Until { Test-Size (Get-PageSize) $want } 3 "the mouse resizes it ($want)"
    Wait-Until { Test-Size (Get-SavedSize) $want } 3 'and that is saved'
    $size = Get-PageSize
    $saved = Read-Config
    $before = [Win]::Rect($hwnd)
    [Win]::DragIn($hwnd, 200, 15, 240, 45)
    Wait-Until { $now = [Win]::Rect($hwnd); [Math]::Abs($now[0] - $before[0] - 40) -le 2 -and [Math]::Abs($now[1] - $before[1] - 30) -le 2 } 3 'it can be moved'
    Start-Sleep -Milliseconds 300  # a wrong save would have been made by now
    Assert ((Test-Size (Get-PageSize) $size) -and (Read-Config) -ceq $saved) 'which changes no size and saves nothing'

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
        Assert (Test-Size (Get-PageSize) $size) 'in the same size'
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

    # The size after a restart, and the smallest one
    $p = Start-App
    Wait-Page
    Assert (Test-Size (Get-PageSize) $size) "after a restart it has its last size ($size)"
    $hwnd = Get-Panel $p
    $rect = [Win]::Rect($hwnd)
    [Win]::DragIn($hwnd, $rect[2] - 3, $rect[3] - 3, 100, 100)
    Wait-Until { Test-Size (Get-PageSize) 560, 600 } 3 'it gets no smaller than 560 x 600'
    Wait-Until { Test-Size (Get-SavedSize) 560, 600 } 3 'which is saved'
    Exit-App $p
    # From a larger screen
    $c = Get-ConfigJson
    $c.General.window_w = 9000; $c.General.window_h = 9000
    Write-Config ($c | ConvertTo-Json -Depth 32)
    $p = Start-App
    Wait-Page
    Assert (Test-Size (Get-PageSize) $room) "a size that doesn't fit is cut to the screen ($(Get-PageSize))"
    Exit-App $p
    Log 'suite window-size: ok'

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
 "$Mine":{"enabled":true,"scroll_speed":0.175,"scroll_speed_step":0.1,"front_slip_col":[0.25,0.5,0.75,1],"toggle_hotkey":"ctrl-alt-s","cg_to_front_axle_m":1.21,"cg_to_rear_axle_m":1.52,"steering_ratio":11.5,"window_pos_x":123,"window_pos_y":45},
 "SomethingElse":{"a":[1,"two",null,true]}}
"@
    Write-Config $original
    $p = Start-App
    Wait-Page
    $script:flip = [bool]$ForceFail
    Wait-Until { (Get-Value 'duration') -eq '76' } 2 'the old scroll speed becomes the time the first stack showed'
    Assert ((Invoke-Page "document.getElementById('duration').max") -eq '76') 'by a longer slider'
    Assert ((Get-Value 'durationValue') -eq '76') 'and as a number'
    Assert ((Invoke-Page "document.getElementById('vr').checked") -eq $true) 'VR starts on'
    Assert ((Get-Value 'name') -eq '') 'the name starts empty'

    $tabs = "['panels','settings'].map(id => document.getElementById(id).checkVisibility()).join('|')"
    Assert ((Invoke-Page $tabs) -ceq 'true|false') 'the window opens on the panels'
    Click-Control 'tabSettings'
    Assert ((Invoke-Page $tabs) -ceq 'false|true') 'and the other tab shows the settings'
    Assert ((Invoke-Page 'document.documentElement.scrollHeight <= innerHeight') -eq $true) 'which fit the window'

    Set-Control 'duration' '25'
    Wait-Until { (Get-Setting $Mine 'duration_s') -eq 25 } 3 'the time shown is saved'
    Wait-Until { (Get-Value 'durationValue') -eq '25' } 3 'and shown as a number'
    foreach ($old in 'scroll_speed', 'scroll_speed_step') { Assert ($null -eq (Get-Setting $Mine $old)) "$old is gone" }
    [void](Invoke-Page "(() => { const e = document.getElementById('duration'); e.value = '30'; e.dispatchEvent(new Event('input')); })()")
    Assert ((Get-Value 'durationValue') -eq '30') 'the number follows the slider while it is dragged'
    Assert ((Get-Setting $Mine 'duration_s') -eq 25) 'and nothing is saved until it is released'

    # Typing a time
    Set-Control 'durationValue' '90'
    Wait-Until { (Get-Setting $Mine 'duration_s') -eq 90 } 3 'a typed time beyond the slider is saved'
    Start-Sleep -Milliseconds 1200
    Assert ((Get-Value 'durationValue') -eq '90') 'and stays as typed'
    Set-Control 'durationValue' '999'
    Wait-Until { (Get-Setting $Mine 'duration_s') -eq 120 } 3 'a typed time that is too long becomes the longest'
    Assert ((Get-Value 'durationValue') -eq '120') 'and is shown'
    Set-Control 'durationValue' '0'
    Wait-Until { (Get-Setting $Mine 'duration_s') -eq 1 } 3 'one that is too short becomes the shortest'
    Set-Control 'durationValue' '25'
    Wait-Until { (Get-Setting $Mine 'duration_s') -eq 25 } 3 'the time is saved again'
    Set-Control 'durationValue' ''
    Wait-Until { (Get-Value 'durationValue') -eq '25' } 3 'an empty time goes back to the current one'
    Assert (-not (Select-String -Path $AppLog -SimpleMatch 'Ignored an invalid window command' -Quiet)) 'and sends nothing'
    Switch-Vr
    Wait-Until { (Get-Setting $Mine 'vr_enabled') -eq $false } 3 'VR off is saved'
    Assert ((Invoke-Page "document.getElementById('changingPedals').checked") -eq $true) 'only changing pedals are shown to begin with'
    Click-Control 'changingPedals'
    Wait-Until { (Get-Setting $Mine 'only_changing_pedals') -eq $false } 3 'showing them all the time is saved'
    $name = "J$([char]0xF6)rg <b>"
    Set-Control 'name' "  $name "
    Wait-Until { (Get-Setting 'General' 'team_name') -ceq $name } 3 'the name is saved, trimmed'
    Wait-Until { (Get-Value 'name') -ceq $name } 3 'and shown trimmed'

    # A bad value changes nothing
    [void](Invoke-Page "chrome.webview.postMessage({ cmd: 'duration', value: 999 })")
    Wait-Until { Select-String -Path $AppLog -SimpleMatch 'Ignored an invalid window command' -Quiet } 3 'an out-of-range time is logged'
    Assert ((Get-Setting $Mine 'duration_s') -eq 25) 'and not saved'

    # The slider keeps DOM focus when the user switches to iRacing, but must still follow the app
    [void](Invoke-Page "(() => { document.hasFocus = () => false; const e = document.getElementById('duration'); e.focus(); e.value = '45'; })()")
    Switch-Vr
    Wait-Until { (Get-Value 'duration') -eq '25' } 3 'the slider follows the app while another window has focus'
    Switch-Vr
    Wait-Until { (Get-Setting $Mine 'vr_enabled') -eq $false } 3 'VR is off again'
    [void](Invoke-Page "delete document.hasFocus")

    # New state must not overwrite typing
    [void](Invoke-Page "(() => { const e = document.getElementById('name'); e.focus(); e.value = 'half a na'; })()")
    Switch-Vr
    Wait-Until { (Get-Setting $Mine 'vr_enabled') -eq $true } 3 'VR on is saved'
    Switch-Vr
    Wait-Until { (Get-Setting $Mine 'vr_enabled') -eq $false } 3 'VR off is saved again'
    Start-Sleep -Milliseconds 1200
    Assert ((Get-Value 'name') -ceq 'half a na') 'a name being typed is left alone'
    # The browser sends no blur event while another window is in front, as it can be here. A user leaving the field always causes one.
    [void](Invoke-Page "(() => { const e = document.getElementById('name'), front = document.hasFocus(); e.blur(); if (!front) e.dispatchEvent(new Event('blur')); })()")
    Wait-Until { (Get-Value 'name') -ceq $name } 3 'and follows the app again afterwards'
    Exit-App $p

    $p = Start-App
    Wait-Page
    Wait-Until { (Get-Value 'duration') -eq '25' } 3 'the time shown is there after a restart'
    Assert ((Get-Value 'durationValue') -eq '25') 'also as a number'
    # This has failed once, for a reason that isn't known. NULL: Invoke-Page got no answer. True: the app's state was true too,
    # or only the checkbox. A page that opened before the app started is the one from before the restart.
    $checked = Invoke-Page "document.getElementById('vr').checked"
    if ($checked -ne $false) {
        $started = ([DateTimeOffset]$p.StartTime).ToUnixTimeMilliseconds()
        $page = try { Invoke-Page "'checkbox ' + document.getElementById('vr').checked + ', state.vr ' + (state && state.vr) + ', opened ' + Math.round(performance.timeOrigin - $started) + ' ms after the app started'" } catch { "$_" }
        $file = Get-Setting $Mine 'vr_enabled'
        Log "VR after the restart: the check got $(if ($null -eq $checked) { 'NULL' } else { $checked }); then the page: $page; the file: $(if ($null -eq $file) { 'NULL' } else { $file })"
    }
    Assert ($checked -eq $false) 'VR is still off'
    Assert ((Invoke-Page "document.getElementById('changingPedals').checked") -eq $false) 'pedals are still shown all the time'
    Assert ((Get-Value 'name') -ceq $name) 'the name is still there'

    $was = $original | ConvertFrom-Json
    $now = Get-ConfigJson
    foreach ($section in $was.PSObject.Properties) {
        foreach ($kv in $section.Value.PSObject.Properties) {
            if ("$($section.Name).$($kv.Name)" -like "$Mine.scroll_speed*") { continue }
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
    # Mine above a teammate's, with the anchor on mine, and another stack
    Write-Config "{`"$Mine`":{`"enabled`":true},`"Layout`":$(Get-LayoutJson (New-Stack 1 '200 300 800 200' 'slip me', 'slip mate1'), (New-Stack 2 '1100 300 300 150' 'brake me') 'Bert')}"
    $p = Start-App
    Wait-Page
    $script:flip = [bool]$ForceFail
    Assert ((Get-VisibleOverlays $p).Count -eq 0) 'no overlay is showing'
    Switch-Move 'Done moving'
    Wait-Text 'moveHint' 'Drag an overlay to move it. Drag its bottom-right corner to resize it.' 2
    Wait-Rects $p '200 300 800 400', '1100 300 300 150' 'both stacks appear'
    $fit = Invoke-Page 'document.documentElement.scrollHeight + " of " + innerHeight'
    Assert ((Invoke-Page 'document.documentElement.scrollHeight <= innerHeight') -eq $true) "the page fits the window ($fit)"
    $list = Invoke-Page "(() => { const e = document.getElementById('editor'); return [e.clientHeight, e.scrollHeight].join(' of '); })()"
    Assert ((Invoke-Page "document.getElementById('editor').clientHeight >= 230 && document.getElementById('importLap').getBoundingClientRect().bottom <= innerHeight") -eq $true) "only its list of panels scrolls ($list)"

    Start-Sleep -Seconds 4  # let the traces grow
    $hwnd = Get-Overlay $p '200 300 800 400'
    $a = [Win]::Capture($hwnd)
    Start-Sleep -Milliseconds 700
    $b = [Win]::Capture($hwnd)
    foreach ($i in 0, 1) {
        $row = [Win]::Row($b, 2, $i)
        $front = [Win]::CountTrace($row, $true); $rear = [Win]::CountTrace($row, $false); $diff = [Win]::CountDifferent([Win]::Row($a, 2, $i), $row)
        Assert ($front -gt 50 -and $rear -gt 50) "row $i draws both traces ($front and $rear pixels)"
        Assert ($diff -gt 50) "row $i is moving ($diff pixels changed)"
    }

    # Both saved in full, so that a later difference is a change
    Assert ([Win]::Place($hwnd, 200, 300, 802, 400)) 'the first stack is resized a little'
    Wait-Until { (Get-SavedRect 1) -eq '200 300 802 200' } 3 'which saves it'
    Start-Sleep -Milliseconds 1000
    $other = Get-StackText 2
    Assert ([Win]::Place($hwnd, 210, 130, 620, 310)) 'it is moved and resized'
    Wait-Until { (Get-SavedRect 1) -eq '210 130 620 155' } 3 'the place of its anchor row is saved'
    Wait-Rects $p '210 130 620 310', '1100 300 300 150' 'the other stack stayed'
    Assert ((Get-StackText 2) -ceq $other) "nothing else about the layout changed ($other)"

    $first = Get-StackText 1
    Assert ([Win]::Place((Get-Overlay $p '1100 300 300 150'), 900, 500, 320, 170)) 'the other stack is moved and resized'
    Wait-Until { (Get-SavedRect 2) -eq '900 500 320 170' } 3 'and saved'
    Start-Sleep -Milliseconds 1000
    Assert ((Get-StackText 1) -ceq $first) 'without changing the first'
    Assert ($null -eq (Get-Setting $Mine 'window_pos_x')) 'and no place is saved outside the layout'

    # The switch still works in this mode
    Click-Control 'mine'
    Wait-Until { (Get-VisibleOverlays $p).Count -eq 0 } 3 'switching the panels off hides them'
    Click-Control 'mine'
    Wait-Rects $p '210 130 620 310', '900 500 320 170' 'and on shows them again in the same places'

    Switch-Move 'Move & resize'
    Wait-Until { [Win]::Find($p.Id, 'overlay').Count -eq 0 } 3 'the overlays are gone'
    Exit-App $p
}

# Dragging metrics with the real mouse, and what the page says about it
function Test-Palette {
    $hint = 'Drag a metric onto a panel'
    Write-Config "{`"$Mine`":{`"enabled`":true},`"Layout`":$(Get-LayoutJson (New-Stack 1 '600 300 200 120' 'slip me', 'brake me'), (New-Stack 2 '900 300 200 120' 'speed me') 'Bert')}"
    $p = Start-App
    Wait-Page
    $script:flip = [bool]$ForceFail
    Wait-Text 'note' $hint 2
    # 62 is the bottom of a preview's graph and 3 its top
    $lines = 'M0 56.10H512 0.195|M0 32.50H512 0.65|M0 8.90H512 0.195'
    foreach ($id in 11, 21) {
        $is = Invoke-Page "[...document.querySelectorAll('#panel-$id .plot .guide')].map(e => e.getAttribute('d') + ' ' + e.getAttribute('opacity')).join('|')"
        Assert ($is -ceq $lines) "the preview of panel $id has the three lines ($is)"
    }
    $leftovers = "[!!drag, document.body.className, document.querySelectorAll('#ghost, .hit, .no, .source').length].join('|')"

    # want: the layout afterwards, or empty if nothing may change
    function Drag-Metric([string]$from, [string]$to, [string]$want, [string]$note, [string]$text) {
        $saved = Read-Config
        Show-Elements $from, $to
        Move-To $p $from 2 30
        Move-To $p $to
        Move-To $p $to 4
        Wait-Until { (Get-Text 'note') -ceq $note } 1 "$text`: '$note'"
        if ($want) {
            Wait-Until { (Get-Layout) -ceq $want } 3 "which is saved ($want)"
        } else {
            Start-Sleep -Milliseconds 400
            Assert ((Read-Config) -ceq $saved) 'which changes nothing'
        }
        Assert ((Invoke-Page $leftovers) -ceq 'false||0') 'and nothing is left of the drag'
    }

    # From the palette
    Drag-Metric '#new-g' '#front-11' 'slip me + g me|brake me/speed me' $hint 'to the foreground'
    Click-Control 'who-reference'
    Drag-Metric '#new-slip' '#front-11' 'slip me + g me / slip reference|brake me/speed me' 'Slip Angle (Reference) went to the background, because Slip Angle is already in the foreground' 'a clash'
    Click-Control 'who-mate1'
    Drag-Metric '#new-brake' '#back-11' 'slip me + g me / slip reference + brake mate1|brake me/speed me' $hint 'to the background'
    $before = Get-Layout
    $extra = 'speed me', 'g reference', 'delta me'
    Add-Metrics 11 'back' $extra
    Wait-Until { (Get-Layout) -ceq $before.Replace(' + brake mate1|', ' + brake mate1 + speed me + g reference + delta me|') } 3 'five in the background'
    Drag-Metric '#new-yaw' '#back-11' '' 'Full' 'a full background'
    Remove-Metrics 11 $extra
    Wait-Until { (Get-Layout) -ceq $before } 3 'and two again'
    Drag-Metric '#new-brake' '#back-11' '' 'Already here' 'one that is there'
    Click-Control 'who-me'
    Drag-Metric '#new-inputs' '#addAbove-1' 'inputs me|slip me + g me / slip reference + brake mate1|brake me/speed me' $hint 'to a new panel above'
    Drag-Metric '#new-delta' '#addBelow-2' 'inputs me|slip me + g me / slip reference + brake mate1|brake me/speed me|delta me' $hint 'to a new panel below'
    Drag-Metric '#new-yaw' '#new-g' '' $hint 'back to the palette'
    Drag-Metric '#new-yaw' '#addStack' 'inputs me|slip me + g me / slip reference + brake mate1|brake me/speed me|delta me/yaw me' $hint 'to a new stack'
    Wait-Text 'move' 'Done moving' 2
    Switch-Move 'Move & resize'

    # Between rows and panels
    Drag-Metric '#chip-11-g-me' '#back-12' 'inputs me|slip me / slip reference + brake mate1|brake me / g me/speed me|delta me/yaw me' $hint 'to another panel'
    Drag-Metric '#chip-12-g-me' '#front-12' 'inputs me|slip me / slip reference + brake mate1|brake me + g me/speed me|delta me/yaw me' $hint 'to the other row'
    Drag-Metric '#chip-11-slip-me' '#front-12' 'inputs me|slip reference / brake mate1|brake me + g me + slip me/speed me|delta me/yaw me' 'Slip Angle (Reference) moved to the foreground' 'the last one in front'
    Drag-Metric '#chip-12-g-me' '#palette' 'inputs me|slip reference / brake mate1|brake me + slip me/speed me|delta me/yaw me' 'G-Forces removed' 'to the palette'
    Drag-Metric '#chip-24-yaw-me' '#front-21' 'inputs me|slip reference / brake mate1|brake me + slip me/speed me + yaw me|delta me' $hint "a stack's only one"
    $layout = Get-Layout
    Assert ((Get-Choices) -ceq 'Inputs|Slip Angle (Reference) / Brake (Bert)|Brake + Slip Angle/Speed + Yaw Rate|Lap Delta') "the page shows the same ($(Get-Choices))"

    # During a drag
    $saved = Read-Config
    Show-Elements '#panel-12', '#panel-11'
    Move-To $p '#chip-11-brake-mate1' 2 30
    Move-To $p '#front-12'
    Assert ((Get-Text 'note') -ceq 'Drop it on the palette to remove it') 'it says how to remove it'
    Assert ((Invoke-Page "document.querySelector('#panel-12 .lane.back .spot').textContent") -ceq 'Drop in the background') 'and what a drop does'
    Wait-Until { (Invoke-Page "document.getElementById('front-12').classList.contains('hit')") -eq $true } 2 'the half under the mouse is marked'
    [Win]::Escape()
    Wait-Until { (Invoke-Page $leftovers) -ceq 'false||0' } 2 'Escape cancels'
    Move-To $p '#front-12' 4
    Wait-Text 'note' $hint 1
    Move-To $p '#chip-11-brake-mate1' 2 30
    Move-To $p '#chip-11-brake-mate1' 4 30
    Start-Sleep -Milliseconds 400
    Assert ((Read-Config) -ceq $saved) 'neither that nor a click changes anything'
    Move-To $p '#x-chip-11-brake-mate1' 2
    Move-To $p '#x-chip-11-brake-mate1' 4
    $layout = $layout.Replace(' / brake mate1', '')
    Wait-Until { (Get-Layout) -ceq $layout -and (Get-Text 'note') -ceq 'Brake (Bert) removed' } 3 'its button removes one'
    Exit-App $p

    $p = Start-App
    Wait-Page
    Wait-Until { (Get-Choices) -ceq 'Inputs|Slip Angle (Reference)|Brake + Slip Angle/Speed + Yaw Rate|Lap Delta' } 3 'after a restart all of it is there'
    Assert ((Get-Layout) -ceq $layout) 'as saved'

    # A list that is too long, and limits
    $five = 'slip me', 'slip me', 'slip me', 'slip me', 'slip me'
    Set-Layout (New-Stack 1 '100 100 200 120' $five), (New-Stack 2 '400 100 200 120' $five), (New-Stack 3 '700 100 200 120' $five), (New-Stack 4 '1000 100 200 120' 'g me')
    Wait-Until { (Invoke-Page "document.querySelectorAll('.panel').length") -eq 16 } 3 'four stacks'
    $full = Get-Layout
    Drag-Metric '#new-speed' '#addAbove-1' '' 'No more than 5 panels' 'a sixth panel'
    Drag-Metric '#new-speed' '#addStack' '' 'No more than 4 stacks' 'a fifth stack'
    [void](Invoke-Page "document.getElementById('editor').scrollTop = 0")
    Move-To $p '#new-speed' 2 30
    Move-To $p '#editor' 0 0 -10
    Wait-Until { (Invoke-Page "(() => { const e = document.getElementById('editor'); return e.scrollTop + e.clientHeight >= e.scrollHeight - 1; })()") -eq $true } 15 'the list scrolls to its end while the mouse is still'
    Move-To $p '#back-41'
    Move-To $p '#back-41' 4
    Wait-Until { (Get-Layout) -ceq "$full / speed me" } 3 'and the metric is dropped there'
    Exit-App $p
}

function Test-Stacks {
    $relay = New-Object FakeRelay
    $sim = $null
    $a = "Zo$([char]0xEB)"; $b = 'Bert'
    function Get-Rate {
        $before = $relay.Received
        $clock = [Diagnostics.Stopwatch]::StartNew()
        Start-Sleep -Seconds 3
        return [Math]::Round(($relay.Received - $before) / $clock.Elapsed.TotalSeconds, 1)
    }
    try {
        # No settings at all. The simulated car has no position, so no laps are written to the real folder.
        $sim = New-Object FakeSim
        $p = Start-App
        Wait-Text 'status' 'On track' 20
        $script:flip = [bool]$ForceFail
        Wait-Rects $p '40 40 1000 120' 'without settings one panel shows on track'
        Wait-Until { (Get-Choices) -ceq 'Slip Angle' } 3 'my slip angle'
        Assert ((Get-Text 'move') -ceq 'Move & resize') 'and Move & resize is off'
        Assert (Test-Disabled 'remove-1') "it can't be removed"

        # Small and fast, so a row's history fills in a second
        Write-Config @"
{"General":{"team_key":"$($relay.Key)","team_name":"Smoke Driver","relay_host":"127.0.0.1","relay_port":$($relay.Port),$LapsSetting},
 "$Mine":{"enabled":true,"duration_s":1,"background_col":[0,0,0,1]}}
"@
        Load-Settings
        $relay.Drive($a, 0)
        $relay.Drive($b, 0)
        Wait-Until { (Get-Text 'teammate') -like '* is driving now' } 5 'the settings are loaded'

        Switch-Move 'Done moving'
        [void][Win]::Place((Get-Overlay $p '40 40 1000 120'), 600, 400, 200, 120)
        Wait-Until { (Get-SavedRect 1) -eq '600 400 200 120' } 3 'it can be moved'
        Assert ((Get-Layout) -ceq 'slip me') 'which saves it'
        Start-Sleep -Milliseconds 500

        Click-Control 'addAbove-1'
        Wait-Rects $p '600 280 200 240' 'a panel above leaves the first where it was'
        Click-Control 'addBelow-1'
        Wait-Rects $p '600 280 200 360' 'and so does one below'
        Wait-Until { (Get-Layout) -ceq 'slip me|slip me|slip me' } 3 'all three are saved'
        Assert ((Get-SavedRect 1) -eq '600 400 200 120') 'the saved place is still that of the first panel'
        Wait-Until { (Get-Choices) -ceq 'Slip Angle|Slip Angle|Slip Angle' } 3 'the window shows them'
        Set-Choice 'person1' $a
        Set-Metric 2 'slip' 'mate1'
        Wait-Until { (Get-Layout) -ceq "slip mate1|slip me|slip me" -and (Get-Mates) -ceq "$a|" } 3 'the top one is for a teammate'
        Set-Choice 'person2' $b
        Set-Metric 3 'slip' 'mate2'
        Wait-Until { (Get-Layout) -ceq "slip mate1|slip me|slip mate2" -and (Get-Mates) -ceq "$a|$b" } 3 'the bottom one for another'
        Switch-Move 'Move & resize'

        $rect = '600 280 200 360'
        Skip-Time 1.5  # let the histories fill
        $px = [Win]::Capture((Get-Overlay $p $rect))
        foreach ($i in 0..2) {
            $row = [Win]::Row($px, 3, $i)
            Assert ([Win]::CountTrace($row, $true) -gt 50 -and [Win]::CountTrace($row, $false) -gt 50) "row $i draws both traces"
            Assert ([Win]::CountText($row, 200, 8, 32) -gt 50) "and has a name"
        }
        Assert ((Get-MovingRows (Get-Overlay $p $rect) 3) -eq '') 'with steady data nothing moves'
        $relay.Drive($a, 2)
        Skip-Time 1.5
        Assert ((Get-MovingRows (Get-Overlay $p $rect) 3) -eq '0') "only the top row follows the first teammate's data"
        $relay.Drive($a, 0)
        $relay.Drive($b, 2)
        Skip-Time 1.5
        Assert ((Get-MovingRows (Get-Overlay $p $rect) 3) -eq '2') "only the bottom row follows the second teammate's data"

        # A second stack
        $first = Get-StackText 1
        Click-Control 'addStack'
        Wait-Text 'move' 'Done moving' 3
        Wait-Until { (Get-VisibleOverlays $p).Count -eq 2 } 3 'a panel somewhere else gets its own window'
        Wait-Rects $p $rect, (Get-SavedRect 2) 'and the first stack stays'
        $x, $y, $w, $h = (Get-SavedRect 2) -split ' ' | ForEach-Object { [int]$_ }
        Assert ($x + $w -le 600 -or $x -ge 800 -or $y + $h -le 280 -or $y -ge 640) "they don't overlap ($x $y $w $h)"
        [void][Win]::Place((Get-Overlay $p "$x $y $w $h"), 900, 300, 220, 100)
        Wait-Until { (Get-SavedRect 2) -eq '900 300 220 100' } 3 'it is dragged on its own'
        Start-Sleep -Milliseconds 500
        Wait-Rects $p $rect, '900 300 220 100' 'and the first stack stays'
        Assert ((Get-StackText 1) -ceq $first) 'with the same settings'
        Switch-Move 'Move & resize'

        # Changes in the first stack don't touch the second
        $second = Get-StackText 2
        Click-Control 'up-3'
        Wait-Until { (Get-Layout) -ceq 'slip mate1|slip mate2|slip me/slip me' } 3 'a panel moves up'
        Skip-Time 1.5
        Assert ((Get-MovingRows (Get-Overlay $p $rect) 3) -eq '1') 'also on screen'
        Click-Control 'remove-1'
        Wait-Rects $p '600 280 200 240', '900 300 220 100' 'removing the last panel leaves the others in place'
        Click-Control 'remove-2'
        Wait-Rects $p '600 400 200 120', '900 300 220 100' 'and so does removing the first'
        Wait-Until { (Get-Layout) -ceq 'slip mate2/slip me' } 3 'both are saved'
        Assert ((Get-StackText 2) -ceq $second) "the second stack's settings are unchanged"

        # Off track
        $sim.SetOnTrack($false)
        Wait-Text 'statusDetail' 'Your overlay is showing so you can watch your teammates' 4
        Wait-Rects $p '600 400 200 120' 'off track the stack with a teammate stays, the other one hides'
        Skip-Time 1
        Assert ((Get-MovingRows (Get-Overlay $p '600 400 200 120') 1) -eq '0') 'and it still follows the teammate'
        $relay.Stop($b)
        Skip-Time 2.2
        Assert ((Get-MovingRows (Get-Overlay $p '600 400 200 120') 1) -eq '') 'a teammate who stops sending goes flat'
        Switch-Move 'Done moving'
        Wait-Rects $p '600 400 200 120', '900 300 220 100' 'Move & resize shows both'
        Start-Sleep -Milliseconds 500
        foreach ($r in '600 400 200 120', '900 300 220 100') { Assert ((Get-MovingRows (Get-Overlay $p $r) 1) -eq '0') "with moving samples ($r)" }
        Switch-Move 'Move & resize'
        Wait-Rects $p '600 400 200 120' 'and afterwards the second hides again'
        $sim.SetOnTrack($true)
        Wait-Rects $p '600 400 200 120', '900 300 220 100' 'on track both show'
        Exit-App $p

        $p = Start-App
        Wait-Text 'status' 'On track' 20
        Wait-Rects $p '600 400 200 120', '900 300 220 100' 'both are in the same places after a restart'

        $long = 'Maximilian von und zu Habsburg-L'  # 32 characters, the longest name there is
        $relay.Drive($long, 0)
        $four = '600 400 240 120', '900 400 240 120', '600 50 240 120', '900 50 240 120'
        Set-Layout (New-Stack 1 $four[0] 'slip mate1'), (New-Stack 2 $four[1] 'slip me'), (New-Stack 3 $four[2] 'speed me'), (New-Stack 4 $four[3] 'inputs me') $long
        Wait-Rects $p $four 'four stacks show'
        Skip-Time 1
        $px = [Win]::Capture((Get-Overlay $p $four[0]))
        Assert ([Win]::CountText($px, 240, 8, 32) -gt 50) 'a long name is shown'
        Assert ([Win]::CountText($px, 240, 34, 110) -eq 0) 'and does not wrap over the graph'
        $rate = Get-Rate
        Assert ($rate -ge 16) "teammates still get my data 20 times a second with four stacks ($rate)"

        foreach ($i in 1..3) {
            Click-Control "remove-$($i)1"
            Wait-Rects $p @($four | Select-Object -Skip $i) "removing the last panel of stack $i removes its window"
        }
        # Not my slip angle in the usual place: that would come back by itself
        Wait-Until { Test-Disabled 'remove-41' } 2 "the only panel left can't be removed"
        Send-Ignored "{ cmd: 'removePanel', panel: 41 }" 'removing it anyway'
        Assert ((Get-Layout) -ceq 'inputs me') 'it is still saved'
        Wait-Rects $p $four[3] 'and on screen'
        Exit-App $p

        $p = Start-App
        Wait-Text 'status' 'On track' 20
        Wait-Rects $p $four[3] 'also after a restart'
        Wait-Until { (Get-Choices) -ceq 'Inputs' } 3 'with its graph'
        Assert-Relay $relay
        Exit-App $p
    }
    finally { if ($sim) { $sim.Dispose() }; $relay.Dispose() }
}

# Every graph, in two stacks
$GraphHalves = @('slip', 'inputs', 'throttle', 'brake', 'steering'), @('speed', 'g', 'delta', 'yaw')

# iRacing's name, the packet's, how far it swings, the graphs that follow it, and those that may: speed depends on both
# velocities, and slip on steering and yaw rate too. All others must be flat. Last, the line or area that moves.
$GraphChannels = @(
    @('VelocityY', 'VelocityY', 2, 'slip', 'speed', 'slip'),
    @('VelocityX', 'VelocityX', 10, 'speed', 'slip', 'speed'),
    @('YawRate', 'YawRate', 0.3, 'yaw', 'slip', 'yaw'),
    @('SteeringWheelAngle', 'SteeringWheelAngle', 1, 'inputs steering', 'slip', 'steering'),
    @('Throttle', 'throttle', 0.3, 'inputs throttle', '', 'throttle'),
    @('Brake', 'brake', 0.3, 'inputs brake', '', 'brake'),
    @('LatAccel', 'lat', 5, 'g', '', 'side'),
    @('LongAccel', 'lon', 5, 'g', '', 'forward'),
    @('LapDeltaToBestLap', 'delta', 0.5, 'delta', '', 'delta')
)

# The graphs whose curve isn't flat, as "brake me". The first two overlays have the graphs of $GraphHalves for the first
# label, the others for the second.
function Get-MovingGraphs([object[]]$hwnds, [string[]]$labels) {
    $before = @{}
    foreach ($i in 0..3) { $before[$i] = [Win]::Capture($hwnds[$i]) }
    Start-Sleep -Milliseconds 100  # some 50 pixels at this scroll speed
    foreach ($i in 0..3) {
        $after = [Win]::Capture($hwnds[$i])
        $names = $GraphHalves[$i % 2]
        foreach ($j in 0..($names.Count - 1)) {
            if ([Win]::CountDifferent([Win]::Row($before[$i], $names.Count, $j), [Win]::Row($after, $names.Count, $j)) -gt 0) { "$($names[$j]) $($labels[$i -ge 2])" }
        }
    }
}

# Whether a pixel has this color, or almost
function Test-Near([int]$pixel, [int]$r, [int]$g, [int]$b) {
    return [Math]::Abs(($pixel -shr 16 -band 255) - $r) -le 6 -and [Math]::Abs(($pixel -shr 8 -band 255) - $g) -le 6 -and [Math]::Abs(($pixel -band 255) - $b) -le 6
}

# For every graph, my own row above a teammate's: both follow their channel and no other
function Test-Graphs {
    $relay = New-Object FakeRelay
    $sim = $null
    # The page must know too before the next click, or that click changes nothing
    function Switch-Pedals([bool]$only, [string]$text) {
        Click-Control 'changingPedals'
        Wait-Until { (Get-Setting $script:Mine 'only_changing_pedals') -eq $only -and (Invoke-Page 'state.changingPedals') -eq $only } 3 $text
    }
    function Get-SpeedLabel { return [Win]::CountText([Win]::Capture((Get-Overlay $p '600 280 200 120')), 200, 8, 32) }
    try {
        Write-Config @"
{"General":{"team_key":"$($relay.Key)","team_name":"Smoke Driver","relay_host":"127.0.0.1","relay_port":$($relay.Port),$LapsSetting},
 "$Mine":{"enabled":true,"duration_s":1,"background_col":[0,0,0,1],"show_target_zones":true,"green_zone_col":[0,1,0,1],"centerline_col":[0,1,0,1]}}
"@
        $sim = New-Object FakeSim
        $relay.DriveData('Bert', 'brake', 0)
        $p = Start-App
        Wait-Text 'status' 'On track' 20
        Wait-Text 'teammate' 'Bert is driving now' 5
        $script:flip = [bool]$ForceFail

        # Every graph at once: mine in the first two stacks, the teammate's in the others
        $halves = $GraphHalves
        $rects = '40 80 200 600', '280 80 200 480', '520 80 200 600', '760 80 200 480'
        $stacks = foreach ($i in 0..3) {
            $who = ('me', 'mate1')[$i -ge 2]
            New-Stack ($i + 1) ($rects[$i] -replace '\d+$', '120') @($halves[$i % 2] | ForEach-Object { "$_ $who" })
        }
        Set-Layout $stacks 'Bert'
        Wait-Rects $p $rects 'all graphs show, mine and the teammate''s'
        $hwnds = @($rects | ForEach-Object { Get-Overlay $p $_ })
        # The lines, right of the titles, and the border. Without slip, whose curves are then at the bottom. Older versions
        # had a green band, and its settings are still in the file.
        foreach ($name in 'VelocityY', 'YawRate', 'SteeringWheelAngle') { $sim.Set($name, 0) }
        Skip-Time 1.5
        foreach ($i in 0, 1) {
            $graph = $halves[$i][0]
            $row = [Win]::Crop([Win]::Capture($hwnds[$i]), 200, 0, 0, 200, 120)
            foreach ($line in @(14, 33), @(60, 111), @(105, 33)) {
                $y, $want = $line
                $wrong = @(160..195 | Where-Object { -not (Test-Near $row[$y * 200 + $_] $want $want $want) })
                Assert ($wrong.Count -eq 0) "$graph has a line of $want at $y"
                foreach ($beside in ($y - 1), ($y + 1)) { Assert (Test-Near $row[$beside * 200 + 190] 0 0 0) "and only there ($beside)" }
            }
            foreach ($y in 31, 88) { Assert (Test-Near $row[$y * 200 + 190] 0 0 0) "and none at 25 or 75% ($y)" }
            $green = @(0..119 | Where-Object { $c = $row[$_ * 200 + 190]; ($c -shr 8 -band 255) -gt ($c -shr 16 -band 255) + 20 -and ($c -shr 8 -band 255) -gt ($c -band 255) + 20 })
            Assert ($green.Count -eq 0) "and nothing green ($green)"
            foreach ($at in @(100, 0), @(100, 1), @(100, 118), @(100, 119), @(0, 50), @(1, 50), @(198, 50), @(199, 50)) {
                Assert (Test-Near $row[$at[1] * 200 + $at[0]] 211 216 220) "and an almost white border at $at"
            }
            Assert (-not (Test-Near $row[50 * 200 + 2] 211 216 220) -and -not (Test-Near $row[50 * 200 + 197] 211 216 220)) 'of two pixels'
        }
        $sim.Set('VelocityY', 1); $sim.Set('YawRate', 0.1); $sim.Set('SteeringWheelAngle', 0.2)
        foreach ($c in $GraphChannels) {
            $mine, $theirs, $by, $follow, $may, $null = $c
            $sim.Swing($mine, $by); $relay.DriveData('Bert', $theirs, $by)
            Skip-Time 1.2  # the curves of the channel before must have scrolled out as well
            $want = @($halves[0] + $halves[1] | Where-Object { $follow -split ' ' -ccontains $_ } | ForEach-Object { "$_ me"; "$_ mate" } | Sort-Object) -join '|'
            Wait-Until {
                $script:moving = @(Get-MovingGraphs $hwnds 'me', 'mate' | Sort-Object)
                (@($moving | Where-Object { -not $may -or $_ -cnotlike "$may *" }) -join '|') -ceq $want
            } 5 "only $follow$(if ($may) { " (and maybe $may)" }) follow $theirs"
        }

        # A released or fully pressed pedal has no line, unless that is switched off. Inputs always has them.
        Set-Layout (New-Stack 1 '600 280 200 120' 'throttle me', 'brake me', 'inputs me', 'steering me / brake me')
        Wait-Rects $p '600 280 200 480' 'the pedal rows'
        $hwnd = Get-Overlay $p '600 280 200 480'
        # Which rows look different with the setting on and off
        function Get-ChangedRows {
            Skip-Time 1.5  # the values before have scrolled out
            $on = [Win]::Capture($hwnd)
            Switch-Pedals $false 'pedals are shown all the time'
            Start-Sleep -Milliseconds 300
            $off = [Win]::Capture($hwnd)
            Switch-Pedals $true 'and only while they change'
            return "$(0..3 | Where-Object { [Win]::CountDifferent([Win]::Row($on, 4, $_), [Win]::Row($off, 4, $_)) -gt 0 })"
        }
        foreach ($case in @(1, 0, '0 1 3'), @(0.99, 0.01, '0 1 3'), @(0.97, 0.03, ''), @(0.5, 1, '1 3')) {
            $sim.Set('Throttle', $case[0]); $sim.Set('Brake', $case[1])
            $rows = Get-ChangedRows
            Assert ($rows -ceq $case[2]) "throttle $($case[0]) and brake $($case[1]): the setting hides rows '$($case[2])' ('$rows')"
        }

        # Shown all the time, a curve at 0 or 100% is inside the border
        Switch-Pedals $false 'pedals are shown all the time'
        $sim.Set('Throttle', 1); $sim.Set('Brake', 0)
        Skip-Time 1.5
        $px = [Win]::Capture($hwnd)
        foreach ($y in 2, 3) { Assert (Test-Near $px[$y * 200 + 150] 0x57 0xD1 0x47) "a throttle of 100% is all visible (line $y)" }
        foreach ($y in 116, 117) { Assert (Test-Near $px[(120 + $y) * 200 + 150] 0xD5 0x07 0x1E) "and so is a brake of 0% (line $y)" }

        # Round corners, also where two panels meet: the background is not in them
        $settings = Get-ConfigJson
        $settings.$script:Mine.background_col = 0, 0, 1, 0.7  # solid anyway
        Write-Config ($settings | ConvertTo-Json -Depth 32)
        Load-Settings
        Wait-Until { $script:blue = [Win]::Capture($hwnd); Test-Near $blue[45 * 200 + 150] 0 0 255 } 3 'the background is blue, and nothing shows through it'
        foreach ($y in 0, 119, 120, 239, 240, 479) {
            foreach ($x in 0, 1, 198, 199) { Assert (Test-Near $blue[$y * 200 + $x] 0 0 0) "but not the corner at $x $y" }
        }
        foreach ($y in 112, 127) { Assert (Test-Near $blue[$y * 200 + 150] 0 0 255) "inside it is (line $y)" }
        $settings.$script:Mine.background_col = 0, 0, 0, 1
        $settings.$script:Mine.only_changing_pedals = $true
        Write-Config ($settings | ConvertTo-Json -Depth 32)
        Load-Settings

        Set-Layout (New-Stack 1 '600 280 200 120' 'speed me')
        Wait-Rects $p '600 280 200 120' 'the speed row'
        Start-Sleep -Milliseconds 500
        $mph = Get-SpeedLabel
        Assert ($mph -gt 50 -and (Get-SpeedLabel) -eq $mph) "the speed label is steady ($mph pixels)"
        $sim.SetMetric()
        Wait-Until { (Get-SpeedLabel) -ne $mph } 3 'metric units change the speed label'

        # A teammate on an older version, whose slip still moves. Wide enough for the reasons.
        Set-Layout (New-Stack 1 '600 280 400 120' 'delta me', 'brake mate1', 'slip mate1') 'Bert'
        Wait-Rects $p '600 280 400 360' 'three rows'
        Start-Sleep -Milliseconds 700
        $hwnd = Get-Overlay $p '600 280 400 360'
        $new = [Win]::Capture($hwnd)
        $relay.Drive('Bert', 2)
        $sim.Set('LapDeltaToBestLap_OK', 0)
        Skip-Time 1.5
        Assert ((Get-MovingRows $hwnd 3) -eq '2') "an older version's brake row is flat, and the slip row isn't"
        $old = [Win]::Capture($hwnd)
        foreach ($i in 0, 1) {
            $a, $b = $new, $old | ForEach-Object { [Win]::CountText([Win]::Row($_, 3, $i), 400, 8, 32) }
            Assert ($b -gt $a + 50) "row $i says why it has no data ($a and $b pixels)"
        }
        Assert-Relay $relay
        Exit-App $p
    }
    finally { if ($sim) { $sim.Dispose() }; $relay.Dispose() }
}

# The gear strip, its box beside the panels, and what that does to the window and to VR
function Test-Gear {
    $relay = New-Object FakeRelay
    $sim = $null
    $screen = [Win]::Screen()
    $own = '600 300 448 256'; $others = '100 300 448 414'  # with the box. Strips of gears are 16 or 6 pixels high.
    $both = 272; $high = 142  # where the panel with two gears is among the others, and its height
    $front = 122; $back = 138  # lines in the two strips below a row of 120, above the digits
    $cycle = '4 2 3 5 4 2 3 5 4 2'
    # A panel with one strip of gears, without the box
    function Get-GearRow([string]$rect, [int]$row) { return [Win]::Crop([Win]::Capture((Get-Overlay $p $rect)), 448, 0, 136 * $row, 400, $(if ($rect -ceq $own) { 120 } else { 136 })) }
    function Get-VrPanel { return [VrSlot]::Showing() | Where-Object { $_.Index -eq 0 } }
    # 12.8 pixels high Consolas, from column 14
    function Wait-Title([int]$row, [string]$title, [string]$text) {
        $want = 14 + 7.04 * $title.Length
        Wait-Until { $script:end = [Win]::TextRight((Get-GearRow $others $row), 400, 10, 28); [Math]::Abs($end - $want) -lt 9 } 5 "$text`: '$title' (to column $([int]$want))"
    }
    try {
        New-Item -ItemType Directory -Path $Laps | Out-Null
        [LapFile]::Write((Join-Path $Laps 'smoke_track__smokecar_gt3.best.lap'), 7, $true)  # faster than the simulator's
        [LapFile]::Write((Join-Path $Laps 'smoke_track__smokecar_gt3.saved.lap'), 9, $false)
        $stacks = (New-Stack 1 '600 300 400 120' 'slip me', 'slip me'), (New-Stack 2 '100 300 400 120' 'throttle me below gear reference', 'throttle me below gear mate2', 'throttle me below gear me + gear mate1')
        $stacks[0].vr_width = 0.4; $stacks[0].vr_pos_x = 0.1; $stacks[0].vr_yaw = 0
        Write-Config @"
{"General":{"team_key":"$($relay.Key)","team_name":"Smoke Driver","relay_host":"127.0.0.1","relay_port":$($relay.Port),"text_screen":80,$LapsSetting},
 "$Mine":{"enabled":true,"vr_enabled":true,"duration_s":1,"background_col":[0,0.2,0,1]},
 "Layout":$(Get-LayoutJson $stacks 'B', 'C')}
"@
        $sim = New-Object FakeSim
        $p = Start-App
        Wait-Text 'status' 'On track' 20
        Wait-Rects $p '600 300 400 240', $others 'only the stack with gears has a box'
        $script:flip = [bool]$ForceFail

        # The box: with flat curves, so that all captures are the same. The background isn't black, as what is transparent is.
        Skip-Time 1.5
        $saved = Get-SavedRect 1
        $vr = Get-VrPanel
        $row = [Win]::Row([Win]::Capture((Get-Overlay $p '600 300 400 240')), 2, 1)
        Show-Elements '#new-gear', '#front-11'
        Move-To $p '#new-gear' 2 30
        Move-To $p '#front-11'
        Assert ((Invoke-Page "document.querySelector('#panel-11 .lane.front .spot').textContent") -ceq 'Gear goes above or below a panel') 'in the panel the page says where gears go'
        Move-To $p '#stripBelow-11'
        Assert ((Invoke-Page "document.querySelector('#stripBelow-11 .spot').textContent") -ceq 'Drop below the graph') 'and there what a drop does'
        Move-To $p '#stripBelow-11' 4
        Wait-Until { (Get-Layout) -clike 'slip me below gear me|slip me/*' } 3 'gear is dragged from the palette to below a panel'
        Wait-Rects $p $own, $others 'the window gets wider by the box and higher by the strip, and its left and top edges stay'
        Assert ((Get-SavedRect 1) -ceq $saved) "the saved place doesn't change"
        Skip-Time 1.2
        Assert ([Win]::CountDifferent((Get-GearRow $own 1), $row) -eq 0) "the other panel's curves are the same"
        $box = [Win]::Crop([Win]::Capture((Get-Overlay $p $own)), 448, 400, 0, 48, 256)
        Assert ([Win]::BrightestColor([Win]::Crop($box, 48, 0, 0, 48, 136)) -ceq 'ffffff') 'the box has a white number'
        Assert ([Win]::BrightestColor([Win]::Crop($box, 48, 0, 136, 48, 120)) -ceq '000000') 'and beside the panel without a gear there is nothing, not even the background'
        $now = Get-VrPanel
        Assert ([Math]::Abs($now.Width - 0.448) -lt 0.0005 -and [Math]::Abs($now.X - $vr.X - 0.024) -lt 0.0005 -and [Math]::Abs($now.Height - $vr.Height * 256 / 240) -lt 0.0005 -and [Math]::Abs($now.Y - $vr.Y + 0.0075) -lt 0.0005 -and [Math]::Abs($now.Z - $vr.Z - 0.0027) -lt 0.0005) "in VR the panel gets wider to the right, and downward, along its tilt ($($vr.Width) x $($vr.Height) at $($vr.X), $($now.Width) x $($now.Height) at $($now.X))"
        Assert ((Invoke-Page "[...document.querySelectorAll('#panel-11 .strips.below path')].filter(e => e.getAttribute('fill') === '#3f6fa6').length") -gt 0) "the editor's strip has the colors of the gears"

        # Resized by 10 pixels, and at the right edge of the screen
        Switch-Move 'Done moving'
        Assert ([Win]::Place((Get-Overlay $p $own), 600, 300, 458, 256)) 'the window is made wider'
        Wait-Until { (Get-SavedRect 1) -ceq '600 300 410 120' } 3 'which saves the panels without the box'
        $x = $screen[0] - 420
        Assert ([Win]::Place((Get-Overlay $p '600 300 458 256'), $x, 300, 448, 256)) 'it is put where the box leaves the screen'
        Wait-Until { (Get-SavedRect 1) -ceq "$x 300 400 120" } 3 'which saves that place'
        Wait-Rects $p "$($x - 48) 300 448 256", $others 'and the box goes to the left, where the panels stay'
        Wait-Until { [Win]::BrightestColor([Win]::Crop([Win]::Capture((Get-Overlay $p "$($x - 48) 300 448 256")), 448, 10, 20, 28, 60)) -ceq 'ffffff' } 2 'with the number'
        Wait-Until { [Math]::Abs((Get-VrPanel).X - $vr.X + 0.024) -lt 0.0005 } 2 'in VR too'
        # Only a new size is taken for the user's
        Assert ([Win]::Place((Get-Overlay $p "$($x - 48) 300 448 256"), 552, 300, 458, 256)) 'it is moved back, a bit wider'
        Wait-Until { (Get-SavedRect 1) -ceq '600 300 410 120' } 3 'which saves where the panels are, right of the box'
        Wait-Rects $p '600 300 458 256', $others 'and the box is on the right again'
        Assert ([Win]::Place((Get-Overlay $p '600 300 458 256'), 600, 300, 448, 256)) 'it gets its old size'
        Wait-Until { (Get-SavedRect 1) -ceq $saved } 3 'and is saved as before'
        Switch-Move 'Move & resize'

        # Laps with shifts
        $settings = Get-ConfigJson
        $settings.$Mine.background_col = 0, 0, 0, 1
        Write-Config ($settings | ConvertTo-Json -Depth 32)
        Load-Settings
        $relay.DriveGears('B', 0.1)
        $relay.DriveLap('C', 0.1, 0)
        $sim.SetShifting()
        $sim.SetLapping($true)
        Set-Control 'duration' '8'
        Wait-Text 'teammate' 'B is driving now' 5
        Wait-Until { (Get-Setting $Mine 'duration_s') -eq 8 } 3 'the panels show 8 seconds'
        [Win]::ClickIn((Get-Overlay $p $own), 19, 120 - 19)
        Wait-Until { (Get-Menus $p).Count -eq 1 } 3 'the menu button is in the panel, above the strip'
        Select-Path $p (Get-Menus $p)[0] 'Below the graph', 'Teammate 1 (B)', 'Gear'
        Wait-Until { (Get-Layout) -clike 'slip me below gear me + gear mate1|slip me/*' } 3 "and the menu adds a teammate's gear"
        $own = '600 300 448 262'
        Wait-Rects $p $own, $others 'whose strip is lower'
        Wait-Title 0 'Throttle, Gear (Reference, no gear in this lap)' 'a lap from an older version says why it has none'
        Assert ([Win]::Gears((Get-GearRow $others 0), 400, $front) -ceq '') 'and its strip is empty'
        Wait-Title 1 'Throttle, Gear (C, needs the new version)' 'so does a teammate'
        [void](Invoke-Page "send({ cmd: 'reference', preset: 'best' })")
        Wait-Title 0 'Throttle, Gear (Reference)' 'the best lap has gears'
        Skip-Time 9  # for a whole panel

        # Only the oldest gear can be a neutral: the one before it is out of the panel, so nothing says that it was a shift
        function Get-Shifts([string]$gears) { return $gears -creplace '^N ', '' }

        # Everything in one picture, for as long as I must drive to see each gear and each color of the teammate's number
        $numbers = @{}; $colors = @{}; $lines = 0; $white = 0; $pink = 0
        $driven = 0
        while ($driven -lt 16 -and ($numbers.Count -lt 4 -or $colors.Count -lt 3 -or $driven -lt 3)) {
            $all = [Win]::Capture((Get-Overlay $p $others))
            $row = [Win]::Crop($all, 448, 3, $both, 394, $high)  # inside the border
            $gears = Get-Shifts ([Win]::Gears($row, 394, $front))
            if (-not $cycle.Contains($gears) -or $gears.Length -lt 7) { throw "my strip has the gears $gears" }
            $theirs = Get-Shifts ([Win]::Gears($row, 394, $back))
            if ($theirs -cnotmatch '^(3 5( 3)?|5 3( 5)?)$') { throw "the teammate's strip has the gears $theirs" }
            $starts = [Win]::GearStarts($row, 394, $front)
            $found = [Win]::Lines($row, 394, 114)  # right above the border and below the menu button
            # One at the very edge has no two sides
            $wanted = @($starts -split ' ' | Where-Object { [int]$_ -ge 2 -and [int]$_ -lt 392 }) -join ' '
            if ($found -cne $wanted) { throw "gear changes at $starts, lines at $found" }
            $lines += @($found -split ' ').Count
            $tint = [Win]::Tint($row, 394, 42, $front, $back, 49.5)
            if ($tint[2] -gt 0) { throw "the tint is wrong in $($tint[2]) columns ($tint; mine $gears at $starts, theirs $theirs at $([Win]::GearStarts($row, 394, $back)))" }
            $white += $tint[0]; $pink += $tint[1]

            # The box has the gear of the strip's last column, beside the border, except right at a shift: then that is the line
            $edge = [Win]::Gears([Win]::Crop($all, 448, 397, $both, 1, $high), 1, $front)
            $number = [Win]::Crop($all, 448, 400, $both, 48, 85)
            if ($edge) {
                if (-not $numbers.ContainsKey($edge)) { $numbers[$edge] = $number }
                elseif ([Win]::CountDifferent($numbers[$edge], $number) -gt 0) { throw "the number of gear $edge isn't always the same" }
            }
            $color = [Win]::BrightestColor([Win]::Crop($all, 448, 400, $both + 90, 48, 42))
            $newest = '{0:x6}' -f ($all[($both + 42) * 448 + 397] -band 0xFFFFFF)
            $want = switch ($newest) { '333333' { 'ffffff' } '331327' { 'ff5fc4' } '000000' { 'gray' } default { '' } }
            $is = if ($color -cmatch '^([89a].)\1\1$') { 'gray' } else { $color }
            if ($want -and $is -cne $want) { throw "the teammate's number is $color where the tint is $newest" }
            if ($want) { $colors[$want] = $true }
            Skip-Time 0.3
            $driven += 0.3
        }
        Assert ($numbers.Count -eq 4) "the box has had my four gears ($($numbers.Keys))"
        $pictures = @($numbers.Values)
        foreach ($i in 0..2) { foreach ($j in ($i + 1)..3) { if ([Win]::CountDifferent($pictures[$i], $pictures[$j]) -lt 50) { throw 'two gears have the same number' } } }
        Log 'ok: and each has its own number'
        Assert ($lines -gt 5) "every change of my gear has a line in the panel above the strip, and the teammate's have none ($lines lines)"
        Assert ($white -gt 50 -and $pink -gt 50) "the panel is white where the teammate is in a lower gear and pink where it is higher ($white and $pink columns)"
        Assert ($colors.Count -eq 3) "and so is the teammate's number, otherwise faint ($($colors.Keys))"
        $row = Get-GearRow $others 0
        $gears = Get-Shifts ([Win]::Gears($row, 400, $front))
        Assert ($cycle.Contains($gears.Substring(0, 5))) "the reference lap has its gears ($gears)"

        # The tint has a slider
        function Get-Tinted {
            $row = [Win]::Crop([Win]::Capture((Get-Overlay $p $others)), 448, 3, $both, 394, $high)
            $tint = [Win]::Tint($row, 394, 42, $front, $back, 49.5)
            return $tint[0] + $tint[1]
        }
        Wait-Until { (Get-Tinted) -gt 50 } 5 'the panel has a tint'
        Set-Control 'gearTint' '0'
        Wait-Until { (Get-Setting 'General' 'gear_tint') -eq 0 -and (Get-Tinted) -eq 0 } 3 'at 0% it has none'
        Set-Control 'gearTint' '20'
        Wait-Until { (Get-Tinted) -gt 50 } 5 'and at 20% it is back'

        # Both panels of the first stack at the same time
        Wait-Skipping {
            $all = [Win]::Capture((Get-Overlay $p $own))
            $script:c = @(0, 1 | ForEach-Object { [Win]::TopCenter([Win]::Crop($all, 448, 0, $high * $_, 400, 120), 400, 'rear') })
            ($c | Measure-Object -Minimum).Minimum -ge 0
        } 10 'the marked stretch is in both panels of the other stack'
        Assert ([Math]::Abs($c[0] - $c[1]) -le 1) "in the same columns, with and without a gear ($c)"

        # Without gears it is as before
        [void](Invoke-Page "drop({ graph: 'gear', who: 'me' }, 11, 'remove')")
        Wait-Until { (Get-Layout) -clike 'slip me below gear mate1|*' } 3 'my gear is removed'
        [void](Invoke-Page "drop({ graph: 'gear', who: 'mate1' }, 11, 'remove')")
        Wait-Rects $p '600 300 400 240', $others 'without gears the window is as wide as before'
        Assert ((Get-SavedRect 1) -ceq $saved) 'and saved as before'
        Wait-Until { $now = Get-VrPanel; [Math]::Abs($now.Width - $vr.Width) -lt 0.0005 -and [Math]::Abs($now.X - $vr.X) -lt 0.0005 } 2 'also in VR'
        Assert-Relay $relay
        Exit-App $p
    }
    finally { if ($sim) { $sim.Dispose() }; $relay.Dispose() }
}

# Panels with several metrics: what draws, in which color, titles, and who keeps a panel visible. Then an old config.json.
function Test-Metrics {
    $relay = New-Object FakeRelay
    $sim = $null
    # On black. Slip is the area between its lines, 75% in front.
    $front = @{ slip = 0xBF6000, 0x2660BF; speed = 0xE6C243; yaw = 0xB08B61; steering = 0x999999; throttle = 0x57D147; brake = 0xD5071E; side = 0xB08CE6; forward = 0xE66EB2; delta = 0x30C6C0 }
    $back = @{ slip = 0x3C2611, 0x19263C; speed = 0x736121; yaw = 0x584531; steering = 0x696A6B; throttle = 0x3C6436; brake = 0x662129; side = 0x584673; forward = 0x733759; delta = 0x186360 }
    # The pixels of the least frequent of these colors in one row of an overlay
    function Measure-Color($hwnd, [int]$rows, [int]$row, [int[]]$colors, [int]$tolerance = 18) {
        $w = [Win]::Rect($hwnd)[2]
        $px = [Win]::Row([Win]::Capture($hwnd), $rows, $row)
        return ($colors | ForEach-Object { [Win]::CountColor($px, $w, $_, $tolerance) } | Measure-Object -Minimum).Minimum
    }
    function Wait-Color($hwnd, [int]$rows, [int]$row, [int[]]$colors, [string]$text) {
        Wait-Until { (Measure-Color $hwnd $rows $row $colors) -gt 10 } 5 $text
    }
    $e = "Zo$([char]0xEB)"
    try {
        Write-Config @"
{"General":{"team_key":"$($relay.Key)","team_name":"Smoke Driver","relay_host":"127.0.0.1","relay_port":$($relay.Port),$LapsSetting},
 "$Mine":{"enabled":true,"duration_s":1,"background_col":[0,0,0,1]}}
"@
        $sim = New-Object FakeSim
        $relay.DriveData('Bert', 'brake', 0)
        $p = Start-App
        Wait-Text 'status' 'On track' 20
        Wait-Text 'teammate' 'Bert is driving now' 5
        $script:flip = [bool]$ForceFail

        # Every graph in front, and behind something flat: there is no reference lap
        $rects = '40 80 200 600', '280 80 200 480', '520 80 200 600', '760 80 200 480'
        $stacks = foreach ($i in 0..3) {
            New-Stack ($i + 1) ($rects[$i] -replace '\d+$', '120') @($GraphHalves[$i % 2] | ForEach-Object { $(if ($i -ge 2) { 'throttle reference / ' }) + "$_ me" })
        }
        Set-Layout $stacks
        Wait-Rects $p $rects 'every graph shows, in front and behind'
        $hwnds = @($rects | ForEach-Object { Get-Overlay $p $_ })
        foreach ($c in $GraphChannels) {
            $name, $null, $by, $follow, $may, $line = $c
            $sim.Swing($name, $by)
            Skip-Time 1.2  # the values before have scrolled out
            $want = @($GraphHalves[0] + $GraphHalves[1] | Where-Object { $follow -split ' ' -ccontains $_ } | ForEach-Object { "$_ back"; "$_ front" } | Sort-Object) -join '|'
            Wait-Until {
                $script:moving = @(Get-MovingGraphs $hwnds 'front', 'back' | Sort-Object)
                (@($moving | Where-Object { -not $may -or $_ -cnotlike "$may *" }) -join '|') -ceq $want
            } 5 "only $follow$(if ($may) { " (and maybe $may)" }) follow $name, in front and behind"
            foreach ($i in 0..3) {
                $names = $GraphHalves[$i % 2]
                foreach ($j in 0..($names.Count - 1)) {
                    if ($follow -split ' ' -cnotcontains $names[$j]) { continue }
                    Wait-Color $hwnds[$i] $names.Count $j $(if ($i -ge 2) { $back[$line] } else { $front[$line] }) "$($names[$j]) has its $line color $(('in front', 'behind')[$i -ge 2])"
                }
            }
        }

        # The areas of slip, at a steady 2.5 and 1.2 degrees: 18 pixels between the lines
        $sim.Set('SteeringWheelAngle', 1); $sim.Swing('SteeringWheelAngle', 0)
        $solo = '40 80 200 120', '280 80 200 120', '520 80 200 120'
        $slips = (New-Stack 1 $solo[0] 'slip me'), (New-Stack 2 $solo[1] 'slip me / brake mate1'), (New-Stack 3 $solo[2] 'throttle reference / slip me')
        Set-Layout $slips 'Bert'
        Wait-Rects $p $solo 'three panels with slip'
        $hwnds = @($solo | ForEach-Object { Get-Overlay $p $_ })
        Skip-Time 1.5
        foreach ($i in 0, 1) { $n = Measure-Color $hwnds[$i] 1 0 $front.slip[0] 10; Assert ($n -gt 1500) "in front the area is at 75% (panel $i, $n pixels)" }
        $n = Measure-Color $hwnds[2] 1 0 $back.slip[0] 6
        Assert ($n -gt 1500) "behind at 25% ($n pixels)"
        $bright = [Win]::Brightest([Win]::Capture($hwnds[2]), 200)
        Assert ($bright -lt 80) "and there are no lines ($bright)"
        Set-Control 'slipFill' '0'
        Wait-Until { (Get-Setting 'General' 'slip_fill') -eq 0 -and (Measure-Color $hwnds[0] 1 0 $front.slip[0] 10) -lt 500 } 3 'at 0% the area is gone in front'
        Start-Sleep -Milliseconds 200  # that stack may be drawn later
        $n = Measure-Color $hwnds[2] 1 0 $back.slip[0] 6
        Assert ($n -gt 1500) "but not behind ($n pixels)"
        Set-Control 'slipFill' '75'
        Wait-Until { (Get-Setting 'General' 'slip_fill') -eq 75 -and (Measure-Color $hwnds[0] 1 0 $front.slip[0] 10) -gt 1500 } 3 'and it comes back'
        $c = Get-ConfigJson
        $c.$Mine | Add-Member show_balance_fill $false -Force
        Write-Config ($c | ConvertTo-Json -Depth 32)
        Load-Settings
        Wait-Until { (Measure-Color $hwnds[0] 1 0 $front.slip[0] 10) -lt 500 } 3 'switched off, the area is gone in front'
        Start-Sleep -Milliseconds 200  # that stack may be drawn later
        $n = Measure-Color $hwnds[2] 1 0 $back.slip[0] 6
        Assert ($n -gt 1500) "but not behind ($n pixels)"
        $c.$Mine.show_balance_fill = $true
        Write-Config ($c | ConvertTo-Json -Depth 32)

        # Five metrics, added as the window and the menu will
        $wide = '40 80 800 120'; $narrow = '40 280 200 120'
        Set-Layout (New-Stack 1 $wide 'slip me'), (New-Stack 2 $narrow 'slip me') 'Bert'
        Wait-Rects $p $wide, $narrow 'a wide and a narrow panel'
        foreach ($panel in 11, 21) {
            foreach ($m in @('speed', 'me', 'front'), @('throttle', 'me', 'front'), @('brake', 'mate1', 'back'), @('delta', 'mate1', 'back')) {
                [void](Invoke-Page "send({ cmd: 'dropMetric', graph: '$($m[0])', who: '$($m[1])', at: '$($m[2])', panel: $panel })")
            }
        }
        $five = 'slip me + speed me + throttle me / brake mate1 + delta mate1'
        Wait-Until { (Get-Layout) -ceq "$five/$five" } 3 'both have three metrics in front and two behind'
        $moreFront = 'g me', 'yaw me'; $moreBack = 'speed mate1', 'yaw mate1', 'slip mate1'
        Add-Metrics 11 'front' $moreFront
        Add-Metrics 11 'back' $moreBack
        $ten = 'slip me + speed me + throttle me + g me + yaw me / brake mate1 + delta mate1 + speed mate1 + yaw mate1 + slip mate1'
        Wait-Until { (Get-Layout) -ceq "$ten/$five" } 3 'there is room for five and five'
        Send-Ignored "{ cmd: 'dropMetric', graph: 'steering', who: 'me', at: 'front', panel: 11 }" 'a sixth in front'
        Send-Ignored "{ cmd: 'dropMetric', graph: 'g', who: 'mate1', at: 'back', panel: 11 }" 'a sixth behind'
        Remove-Metrics 11 ($moreFront + $moreBack)
        Wait-Until { (Get-Layout) -ceq "$five/$five" } 3 'and both have five metrics again'
        Send-Ignored "{ cmd: 'setMate', slot: 2, name: 'Bert' }" 'the same person as both teammates'
        $hwnds = @(Get-Overlay $p $wide; Get-Overlay $p $narrow)
        # One after the other, far enough to come out from behind those in front
        foreach ($t in @('VelocityY', 2, 'slip'), @('VelocityX', 10, 'speed'), @('Throttle', 0.3, 'throttle')) {
            $sim.Swing($t[0], $t[1])
            foreach ($i in 0, 1) { Wait-Color $hwnds[$i] 1 0 $front[$t[2]] "$($t[2]) draws among five metrics (panel $i)" }
        }
        foreach ($t in @('brake', 0.3), @('delta', 1.5)) {
            $relay.DriveData('Bert', $t[0], $t[1])
            foreach ($i in 0, 1) { Wait-Color $hwnds[$i] 1 0 $back[$t[0]] "$($t[0]) draws among five metrics (panel $i)" }
        }

        # Consolas has 8.8 pixels for each character
        $title = 'Slip Angle, Speed, Throttle / Brake (Bert, live), Lap Delta (Bert, live)'
        $px = [Win]::Capture($hwnds[0])
        $right = [Win]::TextRight($px, 800, 8, 32)
        Assert ([Math]::Abs($right - 15 - 8.8 * $title.Length) -le 10) "the wide panel's title is as long as all five names (to column $right)"
        $px = [Win]::Capture($hwnds[1])
        $right = [Win]::TextRight($px, 200, 8, 32); $upper = [Win]::TextRight($px, 200, 8, 18)
        Assert ($right -gt 170 -and $right -lt 195 -and $upper -lt $right - 4) "the narrow one's ends in an ellipsis at the edge (columns $right, and $upper above the dots)"
        # Where a line crosses another it can be gray for a few pixels; a second line of text has hundreds
        $n = [Win]::CountText($px, 200, 34, 100); $first = [Win]::CountText($px, 200, 8, 32)
        Assert ($n -lt $first / 5) "and does not wrap ($n gray pixels below its $first)"

        # A teammate leaves
        $relay.DriveData('Bert', 'brake', 0.3)
        Wait-Color $hwnds[0] 1 0 $back.brake "the teammate's brake is there"
        $sim.Swing('Throttle', 0.3)
        $relay.Stop('Bert')
        Skip-Time 2.2  # until they count as gone, and their curve has scrolled out
        Wait-Until { (Measure-Color $hwnds[0] 1 0 $back.brake) -eq 0 } 5 'it goes flat when the teammate leaves'
        Wait-Color $hwnds[0] 1 0 $front.throttle 'my throttle stays'
        Assert ((Get-MovingRows $hwnds[0] 1) -eq '0') 'and keeps moving'

        # Histories, over a time in which nothing scrolls out
        function Set-Duration([int]$seconds) {
            $c = Get-ConfigJson
            $c.$Mine.duration_s = $seconds
            Write-Config ($c | ConvertTo-Json -Depth 32)
        }
        Set-Duration 60
        Set-Layout (New-Stack 1 $wide 'brake mate1') 'Bert'
        Wait-Rects $p $wide 'one panel'
        $hwnd = Get-Overlay $p $wide
        $relay.DriveData('Bert', 'brake', 0.3)
        Wait-Color $hwnd 1 0 $front.brake "the teammate's brake is in front"
        $relay.Stop('Bert')
        [void](Invoke-Page "send({ cmd: 'dropMetric', graph: 'speed', who: 'me', at: 'front', panel: 11 })")
        [void](Invoke-Page "send({ cmd: 'dropMetric', graph: 'brake', who: 'mate1', from: 11, at: 'back', panel: 11 })")
        Wait-Until { (Get-Layout) -ceq 'speed me / brake mate1' } 3 'it is moved behind'
        Wait-Color $hwnd 1 0 $back.brake 'with the curve it had'
        [void](Invoke-Page "send({ cmd: 'setMate', slot: 1, name: 'Cleo' })")
        Wait-Until { (Measure-Color $hwnd 1 0 $back.brake) -eq 0 } 3 'which is gone at once for another person'
        Set-Duration 1

        # Off track
        $relay.DriveData('Bert', 'brake', 0.3)
        Set-Layout (New-Stack 1 $solo[0] 'slip me / brake mate1'), (New-Stack 2 $solo[1] 'speed me'), (New-Stack 3 $solo[2] 'slip me / speed mate2') 'Bert'
        Wait-Rects $p $solo 'three stacks'
        $sim.SetOnTrack($false)
        Wait-Rects $p $solo[0] 'off track the one with a teammate behind stays, also without the one for nobody'
        Wait-Color (Get-Overlay $p $solo[0]) 1 0 $back.brake 'with their brake'
        $sim.SetOnTrack($true)
        Wait-Rects $p $solo 'on track all are back'
        [void](Invoke-Page "send({ cmd: 'setMate', slot: 1, name: '' })")
        Wait-Until { (Get-Mates) -ceq '|' } 3 'nobody is the teammate'
        $sim.SetOnTrack($false)
        Wait-Rects $p @() 'and off track nothing shows'
        $sim.SetOnTrack($true)
        Exit-App $p

        # Settings from before, with three teammates and my own relayed data
        $old = '[{"id":1,"x":600,"y":280,"w":200,"h":120,"top":0,"panels":[{"id":11,"graph":"brake","who":"mate","name":"Smoke Driver"},{"id":12,"graph":"slip","who":"mate","name":"Bert","lined_up":"off"},{"id":13,"graph":"speed","who":"me"}]},' +
               '{"id":2,"x":900,"y":280,"w":200,"h":120,"top":0,"panels":[{"id":21,"graph":"g","who":"mate","name":"' + $e + '"},{"id":22,"graph":"yaw","who":"mate","name":"Cleo"},{"id":23,"graph":"slip","who":"reference"}]}]'
        $c = Get-ConfigJson
        $c.PSObject.Properties.Remove('Layout')
        $c | Add-Member Layout ("{`"stacks`":$old}" | ConvertFrom-Json)
        $json = $c | ConvertTo-Json -Depth 32
        Write-Config $json
        $places = '600 400 200 240', '900 280 200 240'
        $new = 'slip mate1|speed me/g mate2|slip reference'
        $p = Start-App
        Wait-Text 'status' 'On track' 20
        Wait-Rects $p $places 'old settings show the panels that fit, where they were'
        Assert ((Get-Layout) -ceq $new -and (Get-Mates) -ceq "Bert|$e") "and are saved in the new form ($(Get-Layout), $(Get-Mates))"
        Assert ([bool](Select-String -Path $AppLog -SimpleMatch 'layout: converted, left out panels for Cleo, Smoke Driver' -Quiet)) 'the log says what was left out'
        Wait-Until { (Get-Choices) -ceq "Slip Angle (Bert)|Speed/G-Forces ($e)|Slip Angle (Reference)" } 3 'the window shows them'
        Set-Metric 13 'throttle' 'me'
        $new = $new.Replace('speed me', 'throttle me')
        Wait-Until { (Get-Layout) -ceq $new } 3 'one is changed'
        Exit-App $p
        $p = Start-App
        Wait-Text 'status' 'On track' 20
        Wait-Rects $p $places 'after a restart they are the same'
        Assert ((Get-Layout) -ceq $new -and (Get-Mates) -ceq "Bert|$e") 'as saved'
        Assert (-not (Select-String -Path $AppLog -SimpleMatch 'layout: converted' -Quiet)) 'and nothing is converted again'
        Write-Config $json
        Load-Settings
        Wait-Until { (Get-Layout) -ceq 'slip mate1|speed me/g mate2|slip reference' } 3 'old settings that are loaded later are converted too'
        Assert-Relay $relay
        Exit-App $p
    }
    finally { if ($sim) { $sim.Dispose() }; $relay.Dispose() }
}

# For Test-LineUp and Test-Reference: my slip in one stack, and what to compare it with in another.
# Wide enough to tell the labels apart.
$MyRect = '600 400 400 120'; $OtherRow = '100 100 400 120'; $OtherRect = '100 100 400 240'

# A teammate half a lap behind and my best lap, both in front and behind, in another stack than my own row
function Test-LineUp {
    $relay = New-Object FakeRelay
    $sim = $null
    $all = '100 100 400 600'
    $rows = 'rear', 'rear', 'brake behind', 'slip behind', 'slip behind'
    $names = "the teammate's slip", "the reference lap's slip", "the teammate's brake behind", "the teammate's slip behind", "the reference lap's slip behind"
    $mates = 0, 2, 3; $laps = 1, 4
    # The center columns of the marked stretch in my row, then in the others
    function Get-AllCenters {
        $mine, $other = [Win]::CaptureBoth((Get-Overlay $p $MyRect), (Get-Overlay $p $all))
        return @([Win]::TopCenter($mine, 400, 'rear')) + @(0..4 | ForEach-Object { [Win]::TopCenter([Win]::Row($other, 5, $_), 400, $rows[$_]) })
    }
    function Wait-Centers([string]$text) { Wait-Skipping { $script:c = Get-AllCenters; ($c | Measure-Object -Minimum).Minimum -ge 0 } 20 $text }
    function Get-Label { return [Win]::CountText([Win]::Row([Win]::Capture((Get-Overlay $p $all)), 5, 0), 400, 8, 32) }
    function Wait-Moving([string]$text) { Wait-Until { (Get-MovingRows (Get-Overlay $p $all) 5) -match '0' } 10 $text }
    try {
        Write-Config @"
{"General":{"team_key":"$($relay.Key)","team_name":"Smoke Driver","relay_host":"127.0.0.1","relay_port":$($relay.Port),$LapsSetting},
 "$Mine":{"enabled":true,"duration_s":6.65,"background_col":[0,0,0,1],"only_changing_pedals":false},
 "Layout":$(Get-LayoutJson (New-Stack 1 $MyRect 'slip me'), (New-Stack 2 $OtherRow 'slip mate1', 'slip reference', 'throttle me / brake mate1', 'throttle me / slip mate1', 'throttle me / slip reference') 'B')}
"@
        $relay.DriveLap('B', -0.5, 0)
        $sim = New-Object FakeSim
        $sim.SetLapping($true)
        $p = Start-App
        Wait-Text 'status' 'On track' 20
        Wait-Text 'teammate' 'B is driving now' 5
        Wait-Rects $p $MyRect, $all 'my stack and the one to compare with'
        $script:flip = [bool]$ForceFail

        Wait-TextSkipping 'reference' 'Reference lap: My best lap 8.0' 25 1
        Skip-Time 6
        Wait-Centers 'the marked stretch is in every row'
        foreach ($i in 0..4) { Assert ([Math]::Abs($c[$i + 1] - $c[0]) -le 8) "$($names[$i]) is lined up with mine (columns $c)" }
        $linedUp = Get-Label

        # Changes around a panel keep its curve: an empty one would need up to a lap to show the stretch again
        Wait-Skipping { $script:c = Get-AllCenters; $c[0] -gt 200 -and $c[1] -gt 200 } 15 'the stretch has just passed'
        Click-Control 'down-21'
        Wait-Until { (Get-Layout) -clike 'slip me/slip reference|slip mate1|*' } 3 'the rows change places'
        Start-Sleep -Milliseconds 300
        $row = [Win]::Row([Win]::Capture((Get-Overlay $p $all)), 5, 1)
        $center = [Win]::TopCenter($row, 400, 'rear')
        Assert ($center -ge 0) "with their curves (column $center)"
        Click-Control 'up-21'
        Wait-Until { (Get-Layout) -clike 'slip me/slip mate1|slip reference|*' } 3 'and back'

        # The proof that the columns can tell: live, the teammate's stretch comes half a lap after mine, which fits in the window too
        $sim.Set('OnPitRoad', 1)
        Wait-Until { $script:live = Get-Label; $live -gt $linedUp + 50 } 3 "on pit road the label says it is live (from $linedUp pixels)"
        Wait-Moving 'and the row keeps moving'
        Skip-Time 4
        Wait-Centers 'the marked stretch is in every row on pit road too'
        foreach ($i in $mates) { Assert ([Math]::Abs($c[$i + 1] - $c[0]) -gt 40) "$($names[$i]) isn't lined up there (columns $c)" }
        foreach ($i in $laps) { Assert ([Math]::Abs($c[$i + 1] - $c[0]) -le 8) "$($names[$i]) still is" }
        $sim.Set('OnPitRoad', 0)
        Wait-Until { (Get-Label) -lt $live - 50 } 3 'back on track the label is as before'
        Skip-Time 4
        Wait-Centers 'the marked stretch is in every row again'
        foreach ($i in 0..4) { Assert ([Math]::Abs($c[$i + 1] - $c[0]) -le 8) "$($names[$i]) is lined up again (columns $c)" }
        Log 'suite lineup-metrics: ok'

        # Incidents: mine at once in the rows with a metric of mine, the teammate's when I get there, half a lap (4 s) later
        function Get-Incidents {
            $mine, $other = [Win]::CaptureBoth((Get-Overlay $p $MyRect), (Get-Overlay $p $all))
            $found = @([Win]::IncidentAt($mine, 400)) + @(0..4 | ForEach-Object { [Win]::IncidentAt([Win]::Row($other, 5, $_), 400) })
            return ($found | ForEach-Object { if ($_ -ge 0) { 'x' } else { '-' } }) -join ''
        }
        $relay.SetIncidents('B', 3)
        Skip-Time 1
        $found = Get-Incidents
        Assert ($found -ceq '------') "there are no marks before an incident ($found)"
        $sim.SetIncidents(4)
        Skip-Time 1
        Wait-Until { (Get-Incidents) -ceq 'x--xxx' } 3 'my incident is marked in all rows with a metric of mine'
        Skip-Time 7
        Wait-Until { (Get-Incidents) -ceq '------' } 3 'and scrolls out'
        $relay.SetIncidents('B', 5)
        Skip-Time 2
        Start-Sleep -Milliseconds 300
        $found = Get-Incidents
        Assert ($found -ceq '------') "the teammate's isn't marked before I get there ($found)"
        Skip-Time 3
        Wait-Until { (Get-Incidents) -ceq '-x----' } 3 'then it is, and only fainter where they are in the background'
        Skip-Time 7
        Wait-Until { (Get-Incidents) -ceq '------' } 3 'and scrolls out too'
        Log 'suite lineup-incidents: ok'

        $sim.SetOnTrack($false)
        Wait-Rects $p $all "off track only the teammate's stack stays"
        Wait-Until { $script:live = Get-Label; $live -gt $linedUp + 50 } 3 'and is live too'
        Wait-Moving 'and the row keeps moving'

        $relay.Drive('B', 2)
        Wait-Until { (Get-Label) -gt $live + 50 } 3 "an older version gets another label (from $live pixels)"
        Wait-Moving 'and its row moves'
        Assert-Relay $relay
        Exit-App $p
    }
    finally { if ($sim) { $sim.Dispose() }; $relay.Dispose() }
}

# Every action in the panels' menus, with the real mouse, and what isn't possible there. Stack 1 has three panels, stack 2 one.
function Test-Menu {
    $relay = New-Object FakeRelay
    $sim = $null; $iracing = $null; $other = $null
    $three = '600 200 200 360'; $five = '600 80 200 600'; $two = '900 200 200 120'
    function Wait-Layout([string]$want, [string]$text) { Wait-Until { (Get-Layout) -ceq $want } 3 "$text ($want)" }
    try {
        Write-Config @"
{"General":{"team_key":"$($relay.Key)","team_name":"Smoke Driver","relay_host":"127.0.0.1","relay_port":$($relay.Port),$LapsSetting},
 "$Mine":{"enabled":true,"duration_s":1,"background_col":[0,0,0,1]},
 "Layout":$(Get-LayoutJson (New-Stack 1 '600 200 200 120' 'slip me', 'slip mate1', 'g reference'), (New-Stack 2 $two 'speed me') 'Bert')}
"@
        $odd = "Zo$([char]0xEB) `"&\"
        $oddItem = "Zo$([char]0xEB) `"&&\"
        $graphs = 'Slip Angle|Inputs|Throttle|Brake|Steering|Speed|G-Forces|Lap Delta|Yaw Rate'
        $relay.Drive('Bert', 2)
        $relay.Drive($odd, 0)
        $sim = New-Object FakeSim
        $iracing = New-Object FakeWindow('SimWinClass', 40, 40)
        $other = New-Object FakeWindow('SlideGuideSmokeOther', 240, 40)
        $p = Start-App
        Wait-Text 'status' 'On track' 20
        Wait-Rects $p $three, $two 'both stacks'
        Wait-Until { (Get-People) -ceq "Nobody yet|Bert|$odd|Smoke Driver (relay)" } 5 'both teammates are heard from'
        $script:flip = [bool]$ForceFail

        # The middle panel's menu, and that nothing waits for it
        $menu = Open-Menu $p $three 1
        $items = [Win]::MenuItems($menu) -join '|'
        $adds = 'Add to foreground|Add to background|Above the graph|Below the graph|-'
        Assert ($items -ceq "Slip Angle (Bert)|$adds|Teammate 1 (Bert)|Teammate 2|-|Add above|Add below|Move up|Move down|New panel somewhere else|-|Live widgets|-|Reference lap|-|Remove") "a teammate's panel has every action ($items)"
        Assert ([Win]::GetForegroundWindow() -ne (Get-Panel $p)) 'the Slide Guide window stays behind the game'
        $before = $relay.Received
        $clock = [Diagnostics.Stopwatch]::StartNew()
        Start-Sleep -Milliseconds 1000
        $moving = Get-MovingRows (Get-Overlay $p $three) 3
        Start-Sleep -Milliseconds ([Math]::Max(0, 3000 - $clock.ElapsedMilliseconds))
        $n = $relay.Received - $before
        Assert ((Get-Menus $p).Count -eq 1) 'the menu is still open after 3 s'
        Assert ($n -ge 40) "packets kept coming while it was open ($n)"
        Assert ($moving -eq '1') "and the teammate's row kept moving ($moving)"

        # Who the teammates are
        Select-Path $p $menu 'Teammate 2', $oddItem
        Assert (($script:items -join '|') -ceq "Nobody yet*|Bert-|$oddItem|Smoke Driver (relay)") "everyone is listed, but Bert is the other one ($($script:items -join '|'))"
        Wait-Until { (Get-Mates) -ceq "Bert|$odd" } 3 'the second teammate is set'
        Wait-Until { [Win]::GetForegroundWindow() -eq $iracing.Hwnd } 2 'iRacing gets the focus back'

        # The metrics of the middle panel, up to 5 in the foreground and 5 in the background
        function Wait-Middle([string]$want, [string]$text) { Wait-Layout "slip me|$want|g reference/speed me" $text }
        function Assert-Middle([string[]]$path, [string]$want, [string]$text) {
            $items = Get-MenuText $p $three 1 $path
            Assert ($items -ceq $want) "$text ($items)"
        }
        $none = ($graphs -split '\|' | ForEach-Object { "$_-" }) -join '|'
        Assert-Middle 'Slip Angle (Bert)' 'Move to background-|Remove' 'the only metric has to stay in the foreground'
        Assert-Middle 'Add to foreground' "Me|Reference|Teammate 1 (Bert)|Teammate 2 ($oddItem)" 'a metric can be for four drivers'
        Assert-Middle ('Above the graph', 'Me') 'Gear|Corner Delta' 'my strips'
        Assert-Middle ('Below the graph', 'Reference') 'Gear' 'and that of another driver'
        Assert-Middle ('Add to background', 'Teammate 1 (Bert)') $graphs.Replace('Slip Angle', 'Slip Angle-') 'nor can it be added to the background'
        Select-Path $p (Open-Menu $p $three 1) 'Add to foreground', "Teammate 2 ($oddItem)", 'Brake'
        Assert (($script:items -join '|') -ceq $graphs.Replace('Slip Angle', 'Slip Angle-')) "a graph that is in the foreground can't be added there for another driver ($($script:items -join '|'))"
        Wait-Middle 'slip mate1 + brake mate2' 'a second metric in the foreground'
        Assert-Middle ('Add to foreground', 'Me') $graphs.Replace('Slip Angle', 'Slip Angle-').Replace('Inputs', 'Inputs-').Replace('Brake', 'Brake-') 'Inputs has the brake too'
        Select-Path $p (Open-Menu $p $three 1) 'Add to background', 'Me', 'Speed'
        Assert (($script:items -join '|') -ceq $graphs) "any graph can go to the background ($($script:items -join '|'))"
        Wait-Middle 'slip mate1 + brake mate2 / speed me' 'a metric in the background'
        Select-Path $p (Open-Menu $p $three 1) 'Add to background', 'Reference', 'Slip Angle'
        Wait-Middle 'slip mate1 + brake mate2 / speed me + slip reference' 'a second one there'
        Select-Path $p (Open-Menu $p $three 1) 'Add to foreground', 'Me', 'Throttle'
        Wait-Middle 'slip mate1 + brake mate2 + throttle me / speed me + slip reference' 'a third metric in the foreground'
        $items = Get-MenuText $p $three 1
        Assert ($items -clike "Slip Angle (Bert)|Brake ($oddItem)|Throttle|Speed, background|Slip Angle (Reference), background|$adds|*") "the menu begins with all five ($items)"
        $middle = Invoke-Page 'state.stacks[0].panels[1].id'
        $moreFront = 'g me', 'yaw me'; $moreBack = 'g reference', 'yaw reference', 'delta reference'
        Add-Metrics $middle 'front' $moreFront
        Add-Metrics $middle 'back' $moreBack
        Wait-Middle 'slip mate1 + brake mate2 + throttle me + g me + yaw me / speed me + slip reference + g reference + yaw reference + delta reference' 'five in each'
        Assert-Middle ('Add to foreground', 'Teammate 1 (Bert)') $none 'there is no room for a sixth one in the foreground'
        Assert-Middle ('Add to background', 'Reference') $none 'nor for a sixth one in the background'
        Assert-Middle 'Throttle' 'Move to background-|Remove' 'also not for one from the foreground'
        Assert-Middle 'Speed, background' 'Move to foreground-|Remove' 'or from the background'
        Remove-Metrics $middle ($moreFront + $moreBack)
        Wait-Middle 'slip mate1 + brake mate2 + throttle me / speed me + slip reference' 'the others are removed'
        Select-Path $p (Open-Menu $p $three 1) "Brake ($oddItem)", 'Remove'
        Wait-Middle 'slip mate1 + throttle me / speed me + slip reference' 'a metric is removed'
        Assert-Middle 'Slip Angle (Reference), background' 'Move to foreground-|Remove' "one that clashes there can't move to the foreground"
        Select-Path $p (Open-Menu $p $three 1) 'Speed, background', 'Move to foreground'
        Wait-Middle 'slip mate1 + throttle me + speed me / slip reference' 'a metric moves to the foreground'
        Select-Path $p (Open-Menu $p $three 1) 'Slip Angle (Bert)', 'Move to background'
        Wait-Middle 'throttle me + speed me / slip reference + slip mate1' 'and one to the background'
        Select-Path $p (Open-Menu $p $three 1) 'Throttle', 'Remove'
        Wait-Middle 'speed me / slip reference + slip mate1' 'one is left in the foreground'
        Select-Path $p (Open-Menu $p $three 1) 'Speed', 'Remove'
        Wait-Middle 'slip reference / slip mate1' 'without it, the first one in the background moves up'
        Select-Path $p (Open-Menu $p $three 1) 'Slip Angle (Reference)', 'Move to background'
        Wait-Middle 'slip mate1 / slip reference' 'and they change places'

        # Teammates again: nobody, and the user as the relay sends them back
        Select-Path $p (Open-Menu $p $three 1) "Teammate 2 ($oddItem)", 'Nobody yet'
        Assert (($script:items -join '|') -ceq "Nobody yet|Bert-|$oddItem*|Smoke Driver (relay)") "the current one was marked ($($script:items -join '|'))"
        Wait-Until { (Get-Mates) -ceq 'Bert|' } 3 'the second teammate is nobody again'
        Select-Path $p (Open-Menu $p $three 1) 'Add to background', 'Teammate 2', 'Brake'
        Wait-Middle 'slip mate1 / slip reference + brake mate2' 'metrics can be added for them all the same'
        Select-Path $p (Open-Menu $p $three 1) 'Teammate 1 (Bert)', 'Smoke Driver (relay)'
        Wait-Until { (Get-Mates) -ceq 'Smoke Driver|' } 3 'my relayed data can be the first teammate'
        $items = Get-MenuText $p $three 1
        Assert ($items -clike "Slip Angle (Smoke Driver)|Slip Angle (Reference), background|Brake (Teammate 2), background|$adds|Teammate 1 (Smoke Driver)|Teammate 2|-|*") "the menu has the names of the titles ($items)"
        Log 'suite menu-metrics: ok'

        # The ends of a stack, up to five panels
        $items = Get-MenuText $p $three 0
        Assert ($items -clike '*|Teammate 2|-|Add above|Add below|Move up-|Move down|New panel somewhere else|-|Live widgets|-|Reference lap|-|Remove') "the first panel can't move up ($items)"
        $items = Get-MenuText $p $three 2
        Assert ($items -clike '*|Teammate 2|-|Add above|Add below|Move up|Move down-|New panel somewhere else|-|Live widgets|-|Reference lap|-|Remove') "nor the last one down ($items)"
        Select-Path $p (Open-Menu $p $three 2) 'Add below'
        Wait-Layout 'slip me|slip mate1 / slip reference + brake mate2|g reference|slip me/speed me' 'Add below adds a panel below'
        Wait-Rects $p '600 200 200 480', $two 'without moving the others'
        Select-Path $p (Open-Menu $p '600 200 200 480' 0) 'Add above'
        Wait-Layout 'slip me|slip me|slip mate1 / slip reference + brake mate2|g reference|slip me/speed me' 'Add above adds one above'
        Wait-Rects $p $five, $two 'without moving the others either'
        $items = Get-MenuText $p $five 2
        Assert ($items -clike '*|Add above-|Add below-|Move up|Move down|New panel somewhere else|*') "a stack of five is full ($items)"
        Select-Path $p (Open-Menu $p $five 2) 'Move up'
        Wait-Layout 'slip me|slip mate1 / slip reference + brake mate2|slip me|g reference|slip me/speed me' 'Move up'
        Select-Path $p (Open-Menu $p $five 3) 'Move down'
        Wait-Layout 'slip me|slip mate1 / slip reference + brake mate2|slip me|slip me|g reference/speed me' 'Move down'
        Select-Path $p (Open-Menu $p $five 4) 'Remove'
        Wait-Rects $p '600 80 200 480', $two 'Remove leaves the others where they are'
        Select-Path $p (Open-Menu $p '600 80 200 480' 0) 'Slip Angle', 'Remove'
        Wait-Layout 'slip mate1 / slip reference + brake mate2|slip me|slip me/speed me' 'removing the only metric of a panel removes the panel too'
        Wait-Rects $p $three, $two 'the stack is back where it began'

        # What closes a menu, and what doesn't open one
        $saved = Read-Config
        [Win]::DragIn((Get-Overlay $p $three), 19, 101, 19, 221)
        Start-Sleep -Milliseconds 500
        Assert ((Get-Menus $p).Count -eq 0) 'pressing one button and releasing on another opens nothing'
        $menu = Open-Menu $p $three 1
        [Win]::ClickIn((Get-Overlay $p $three), 9, 211)  # the menu opened at the mouse and covers the rest of the button
        Wait-Until { (Get-Menus $p) -notcontains $menu } 3 'clicking the button again closes the menu'
        Start-Sleep -Milliseconds 500
        Assert ((Get-Menus $p).Count -eq 0) 'and does not open it again'
        $menu = Open-Menu $p $three 1
        [Win]::ClickIn((Get-Overlay $p $three), 19, 101)
        Wait-Until { (Get-Menus $p) -notcontains $menu } 3 "so does another panel's button"
        Start-Sleep -Milliseconds 500
        Assert ((Get-Menus $p).Count -eq 0) 'which does not open its own'
        [void](Open-Menu $p $three 1)
        [Win]::ClickIn($other.Hwnd, 75, 50)
        Wait-Until { (Get-Menus $p).Count -eq 0 } 3 'a click on another program closes the menu'
        Start-Sleep -Milliseconds 500
        Assert ([Win]::GetForegroundWindow() -eq $other.Hwnd) 'and that program keeps the focus'
        Assert ((Read-Config) -ceq $saved) 'none of it changes the settings'
        Assert (-not (Select-String -Path $AppLog -SimpleMatch 'window: could not' -Quiet)) 'closing a menu is not logged as a failure'

        # Any change to the settings places the overlays again, which must not put them over an open menu
        $menu = Open-Menu $p $three 0
        $c = $saved | ConvertFrom-Json
        $c.$Mine.duration_s = 7
        Write-Config ($c | ConvertTo-Json -Depth 32)
        Load-Settings
        Wait-Until { (Get-Value 'duration') -eq '7' } 3 'the settings are loaded while a menu is open'
        Select-Path $p $menu 'Add to foreground', 'Me', 'Throttle'
        Wait-Layout 'slip mate1 + throttle me / slip reference + brake mate2|slip me|slip me/speed me' 'a menu stays on top when the settings are loaded again'

        # The panel goes away while its menu is open
        $menu = Open-Menu $p $three 0  # panel 12: the new layout keeps 11
        Set-Layout (New-Stack 1 '600 200 200 120' 'slip me'), (New-Stack 2 $two 'speed me')
        Wait-Rects $p '600 200 200 120', $two 'the panel is removed'
        Select-Path $p $menu 'Remove'
        Wait-Until { Select-String -Path $AppLog -SimpleMatch 'Ignored an invalid window command' -Quiet } 3 'its command is ignored and logged'
        Assert ((Get-Layout) -ceq 'slip me/speed me') 'and removes nothing else'

        # New stacks, and Move & resize
        Select-Path $p (Open-Menu $p $two 0) 'New panel somewhere else'
        Wait-Text 'move' 'Done moving' 3
        Wait-Layout 'slip me/speed me/slip me' 'a panel somewhere else is a new stack'
        Wait-Rects $p '600 200 200 120', $two, (Get-SavedRect 3) 'with its own window'
        [void][Win]::Place((Get-Overlay $p (Get-SavedRect 3)), 900, 340, 200, 120)
        Wait-Until { (Get-SavedRect 3) -eq '900 340 200 120' } 3 'which can be moved'
        Select-Path $p (Open-Menu $p '900 340 200 120' 0) 'Add below'
        Wait-Rects $p '600 200 200 120', $two, '900 340 200 240' 'the menu works in Move & resize too'
        Select-Path $p (Open-Menu $p '900 340 200 240' 1) 'Add below'
        Wait-Rects $p '600 200 200 120', $two, '900 340 200 360' 'also on the second panel'
        Select-Path $p (Open-Menu $p '900 340 200 360' 1) 'New panel somewhere else'
        Wait-Layout 'slip me/speed me/slip me|slip me|slip me/slip me' "a middle panel's button doesn't start a drag, and adds a fourth stack"
        Wait-Rects $p '600 200 200 120', $two, '900 340 200 360', (Get-SavedRect 4) 'which gets its window'
        [void][Win]::Place((Get-Overlay $p (Get-SavedRect 4)), 600, 340, 200, 120)
        Wait-Until { (Get-SavedRect 4) -eq '600 340 200 120' } 3 'it is moved'
        $items = Get-MenuText $p '600 340 200 120' 0
        Assert ($items -clike '*|Add above|Add below|Move up-|Move down-|New panel somewhere else-|*') "there is no room for a fifth stack ($items)"
        Select-Path $p (Open-Menu $p '600 340 200 120' 0) 'Remove'
        Wait-Rects $p '600 200 200 120', $two, '900 340 200 360' 'removing its only panel removes the stack'
        Switch-Move 'Move & resize'

        # Without the Slide Guide window
        [void][Win]::PostMessage((Get-Panel $p), 0x0010, [IntPtr]::Zero, [IntPtr]::Zero)  # WM_CLOSE
        Wait-Until { -not (Test-PanelVisible $p) } 3 'the window is closed'
        Select-Path $p (Open-Menu $p '900 340 200 360' 2) 'Add to background', 'Reference', 'Yaw Rate'
        Wait-Layout 'slip me/speed me/slip me|slip me|slip me / yaw reference' 'the menu works without it'
        [void](Open-Menu $p $two 0)
        [Win]::PostHotkey((Get-Overlay $p $two), 4)  # Hotkey::Exit
        Assert ($p.WaitForExit(8000)) 'the exit hotkey works while the menu is open'
        Assert ($p.ExitCode -eq 0) 'the exit code is 0'

        $env:WEBVIEW2_BROWSER_EXECUTABLE_FOLDER = Join-Path $RunDir 'no-runtime'
        $c = Get-ConfigJson
        $c.General.team_key = ''
        Write-Config ($c | ConvertTo-Json -Depth 32)
        Set-Layout (New-Stack 1 '600 200 200 120' 'slip me') 'Bert'
        $p = Start-App
        Wait-Until { [Win]::Find($p.Id, '#32770').Count -gt 0 } 10 'a missing runtime shows a message'
        Close-RuntimeMessage $p
        Wait-Rects $p '600 200 200 120' 'the overlay shows without the runtime'
        $items = Get-MenuText $p '600 200 200 120' 0 'Slip Angle'
        Assert ($items -ceq 'Move to background-|Remove-') "the only metric of all can't be removed ($items)"
        $items = Get-MenuText $p '600 200 200 120' 0 'Teammate 1 (Bert)'
        Assert ($items -clike "Nobody yet|Bert[*]*|Team sharing isn't set up on this PC-") "without a team key the menu says so ($items)"
        Select-Path $p (Open-Menu $p '600 200 200 120' 0) 'Add to foreground', 'Me', 'Speed'
        Wait-Layout 'slip me + speed me' 'the menu works without the runtime'
        Select-Path $p (Open-Menu $p '600 200 200 120' 0) 'Slip Angle', 'Remove'
        Wait-Layout 'speed me' 'also to remove a metric'
        Select-Path $p (Open-Menu $p '600 200 200 120' 0) 'Add below'
        Wait-Layout 'speed me|slip me' 'also to add a panel'
        Wait-Rects $p '600 200 200 240' 'which shows'
        Select-Path $p (Open-Menu $p '600 200 200 240' 0) 'Remove'
        Wait-Layout 'slip me' 'also to remove a panel'
        Wait-Rects $p '600 320 200 120' 'which leaves the other one'
        $items = Get-MenuText $p '600 320 200 120' 0
        Assert ($items -clike '*|Remove-') "the only panel can't be removed ($items)"
        Assert-Relay $relay
    }
    finally { foreach ($d in $sim, $iracing, $other, $relay) { if ($d) { $d.Dispose() } } }
}

function Test-Choices {
    $relay = New-Object FakeRelay
    try {
        # Without a valid panel there is my slip angle. Hand edits can leave a section of the wrong type.
        $invalid = '{"stacks":[{"id":1,"panels":[]},{"id":2,"panels":[{"id":1,"graph":"fuel","who":"me"}]},3]}'
        $p = $null
        foreach ($layout in '{"stacks":[]}', $invalid, '[1]') {
            if ($p) { Exit-App $p }
            Write-Config "{`"General`":{`"team_key`":`"$($relay.Key)`",`"relay_host`":`"127.0.0.1`",`"relay_port`":$($relay.Port)},`"Layout`":$layout}"
            $p = Start-App
            Wait-Page
            Wait-Until { (Get-Choices) -ceq 'Slip Angle' } 3 "a layout of $layout shows my slip angle"
        }
        $script:flip = [bool]$ForceFail
        Assert ((Get-Text 'noMates') -ceq '') 'my own metrics are in the palette first'
        Click-Control 'who-mate1'
        Wait-Text 'noMates' 'No teammates heard from yet' 3
        Assert (Test-Disabled 'remove-1') "it can't be removed"
        Set-Metric 1 'speed' 'me'
        Wait-Until { (Get-Layout) -ceq 'speed me' } 3 'but its metric can be changed'
        Set-Metric 1 'speed' 'reference'
        Wait-Until { (Get-Layout) -ceq 'speed reference' } 3 'also to the reference lap'
        Wait-Until { (Get-Choices) -ceq 'Speed (Reference)' } 3 'as the page shows'
        Set-Layout @()
        Wait-Until { (Get-Choices) -ceq 'Slip Angle' } 5 'without panels in the file my slip angle is back'
        Assert ((Get-People) -ceq 'Nobody yet') 'nobody can be a teammate yet'
        $c = Get-ConfigJson
        $c.General | Add-Member team_name 'Smoke Driver' -Force  # saved as empty by now
        Write-Config ($c | ConvertTo-Json -Depth 32)
        Load-Settings
        Wait-Until { (Get-People) -ceq 'Nobody yet|Smoke Driver (relay)' } 5 'my relayed data is listed once my name is known'
        Set-Layout (New-Stack 1 '600 300 200 120' 'slip me'), (New-Stack 2 '900 300 200 120' 'slip mate1') 'Never Heard'
        Wait-Until { (Get-People) -ceq 'Nobody yet|Never Heard|Smoke Driver (relay)' } 5 'so is a saved teammate'
        Assert ((Get-Text 'noMates') -ceq 'No teammates heard from yet') 'but nobody was heard from'
        Switch-Move 'Done moving'
        $items = Get-MenuText $p '600 300 200 120' 0 @('Teammate 1 (Never Heard)')
        Assert ($items -clike '*|No teammates heard from yet-') "as a panel's menu says ($items)"
        Switch-Move 'Move & resize'

        $odd = "Zo$([char]0xEB) `"&\ <b>"
        $relay.Drive('Bert', 0)
        $relay.Drive($odd, 0)
        Set-Layout (New-Stack 1 '600 300 200 120' 'slip me + g mate1', 'slip me / brake mate1'), (New-Stack 2 '900 300 200 120' 'slip mate1', 'slip me')
        Wait-Until { (Get-People) -ceq "Nobody yet|Bert|$odd|Smoke Driver (relay)" } 5 'everyone heard from is listed'
        Wait-Text 'noMates' '' 1

        # The teammates, each in one place
        $panels = 'Slip Angle + G-Forces (WHO)|Slip Angle / Brake (WHO)/Slip Angle (WHO)|Slip Angle'
        $layout = Get-Layout
        Assert ((Get-Choices) -ceq $panels.Replace('WHO', 'Teammate 1')) "the page follows the file ($(Get-Choices))"
        Assert ((Get-Text 'who-mate1') -ceq 'Teammate 1' -and (Get-Value 'person1') -ceq '') 'nobody is teammate 1'
        foreach ($name in 'Bert', $odd) {
            Set-Choice 'person1' $name
            Wait-Until { (Get-Mates) -ceq "$name|" } 3 "teammate 1 is $name"
            Wait-Until { (Get-Choices) -ceq $panels.Replace('WHO', $name) -and (Get-Text 'who-mate1') -ceq "Teammate 1 ($name)" } 3 'on every panel, in front and behind'
        }
        Assert ((Invoke-Page "document.querySelectorAll('#panels b').length") -eq 0) 'and a name is never markup'
        $picks = "['pick1','pick2'].map(id => document.getElementById(id).checkVisibility()).join('|')"
        Assert ((Invoke-Page $picks) -ceq 'true|false') "their list is there with their metrics"
        Click-Control 'who-mate2'
        Assert ((Invoke-Page $picks) -ceq 'false|true') "and teammate 2's with those"
        Wait-Until { (Get-People 2) -ceq "Nobody yet|Bert|$odd-|Smoke Driver (relay)" } 3 'where teammate 1 cannot be chosen'
        Send-Ignored "{ cmd: 'setMate', slot: 2, name: state.mates[0] }" 'the same person twice'
        Set-Choice 'person2' 'Bert'
        Wait-Until { (Get-Mates) -ceq "$odd|Bert" -and (Get-People) -ceq "Nobody yet|Bert-|$odd|Smoke Driver (relay)" } 3 'teammate 2 is Bert, who now cannot be teammate 1'
        Assert ((Get-Choices) -ceq $panels.Replace('WHO', $odd)) 'the panels still show teammate 1'
        Set-Choice 'person1' 'Nobody yet'
        Wait-Until { (Get-Mates) -ceq '|Bert' -and (Get-Choices) -ceq $panels.Replace('WHO', 'Teammate 1') } 3 'and nobody when that is cleared'
        Assert ((Get-Layout) -ceq $layout) 'with the same metrics'
        Click-Control 'who-me'
        Assert ((Invoke-Page $picks) -ceq 'false|false') 'my own metrics have no such list'

        $ids = 'slip', 'inputs', 'throttle', 'brake', 'steering', 'speed', 'g', 'delta', 'yaw'
        $labels = 'Slip Angle', 'Inputs', 'Throttle', 'Brake', 'Steering', 'Speed', 'G-Forces', 'Lap Delta', 'Yaw Rate'
        Set-Layout (New-Stack 1 '600 300 200 120' 'slip me')
        foreach ($i in 8..0) {
            Set-Metric 11 $ids[$i] 'me'
            Wait-Until { (Get-Layout) -ceq "$($ids[$i]) me" } 3 "$($labels[$i]) is saved"
            Wait-Until { (Get-Choices) -ceq $labels[$i] } 1 'and shown'
        }
        Add-Metrics 11 'stripAbove' 'cornerDelta me', 'gear me'
        Add-Metrics 11 'stripBelow' 'gear me', 'gear reference'
        Wait-Until { (Get-Layout) -ceq 'slip me above cornerDelta me below gear me + gear reference' } 3 'strips go above and below it, and to the other side'
        Wait-Until { (Get-Choices) -ceq 'Slip Angle above Corner Delta below Gear + Gear (Reference)' } 1 'and are shown there'
        Click-Control 'x-chip-11-gear-me'
        Wait-Until { (Get-Layout) -ceq 'slip me above cornerDelta me below gear reference' } 3 'their buttons remove them'

        # Adding, moving and removing
        Set-Layout (New-Stack 1 '600 300 200 120' 'slip me', 'brake me')
        Wait-Until { (Get-Choices) -ceq 'Slip Angle|Brake' } 5 'one stack is left'
        $state = "['up-11','down-11','up-12','down-12'].map(id => document.getElementById(id).disabled).join('|')"
        Assert ((Invoke-Page $state) -ceq 'true|false|false|true') 'the first can only move down and the last only up'
        Assert (-not (Test-Disabled 'remove-11') -and -not (Test-Disabled 'remove-12')) 'either can be removed'
        Click-Control 'down-11'
        Wait-Until { (Get-Layout) -ceq 'brake me|slip me' } 3 'a panel moves down'
        Wait-Until { (Get-Choices) -ceq 'Brake|Slip Angle' -and (Invoke-Page $state) -ceq 'false|true|true|false' } 3 'in the page too'
        Click-Control 'up-11'
        Wait-Until { (Get-Layout) -ceq 'slip me|brake me' -and (Get-Choices) -ceq 'Slip Angle|Brake' } 3 'and up'

        # Dragging, also to another stack and to a new one
        Set-Layout (New-Stack 1 '600 300 200 120' 'slip me', 'brake me', 'g me'), (New-Stack 2 '900 300 200 120' 'speed me')
        Wait-Until { (Get-Choices) -ceq 'Slip Angle|Brake|G-Forces/Speed' } 5 'two stacks are shown'
        Move-PanelTo $p 11 'panel-13' $true
        Wait-Until { (Get-Layout) -ceq 'brake me|g me|slip me/speed me' } 3 'a panel is dragged to the end of its stack'
        Move-PanelTo $p 12 'panel-21' $false
        Wait-Until { (Get-Layout) -ceq 'g me|slip me/brake me|speed me' } 3 'and to another stack'
        Assert ((Get-Stack 2).panels[0].id -eq 12) 'as the same panel'
        Wait-Until { (Get-Choices) -ceq 'G-Forces|Slip Angle/Brake|Speed' } 2 'in the page too'
        Move-PanelTo $p 11 'addStack' $true
        Wait-Until { (Get-Layout) -ceq 'g me/brake me|speed me/slip me' } 3 'and to a new stack'
        Wait-Text 'move' 'Done moving' 2
        Switch-Move 'Move & resize'
        Send-Ignored "{ cmd: 'placePanel', panel: 11, at: 'new' }" 'splitting the only panel of a stack'
        Send-Ignored "{ cmd: 'placePanel', panel: 11, at: 'above', next: 99 }" 'placing next to a panel that is gone'
        Set-Layout (New-Stack 1 '600 300 200 120' 'slip me', 'brake me')
        Wait-Until { (Get-Choices) -ceq 'Slip Angle|Brake' } 5 'one stack is left again'

        Click-Control 'addAbove-1'
        Wait-Until { (Get-Layout) -ceq 'slip me|slip me|brake me' -and (Get-Stack 1).panels[0].id -eq 13 } 3 'Add above adds at the top'
        Wait-Until { (Get-Choices) -ceq 'Slip Angle|Slip Angle|Brake' } 2 'in the page too'
        Set-Metric 13 'speed' 'me'
        Wait-Until { (Get-Layout) -ceq 'speed me|slip me|brake me' } 3 'the new panel can be changed'
        Click-Control 'addBelow-1'
        Wait-Until { (Get-Layout) -ceq 'speed me|slip me|brake me|slip me' } 3 'Add below adds at the bottom'
        Wait-Until { (Get-Choices) -ceq 'Speed|Slip Angle|Brake|Slip Angle' } 2 'in the page too'
        Assert ((Test-Disabled 'addBelow-1') -eq $false) 'a fifth fits'
        Click-Control 'addBelow-1'
        Wait-Until { (Get-Layout) -ceq 'speed me|slip me|brake me|slip me|slip me' } 3 'and is added'
        Wait-Until { (Test-Disabled 'addAbove-1') -and (Test-Disabled 'addBelow-1') } 2 'after which both buttons are disabled'
        Send-Ignored "{ cmd: 'addPanel', at: 'below', panel: 11 }" 'a sixth panel'
        foreach ($n in 2..4) {
            Assert ((Test-Disabled 'addStack') -eq $false) "stack $n fits"
            Click-Control 'addStack'
            Wait-Until { (Invoke-Page "document.querySelectorAll('.stack').length") -eq $n } 3 'and is added'
        }
        Wait-Until { Test-Disabled 'addStack' } 2 'after which its button is disabled'
        Send-Ignored "{ cmd: 'addPanel', at: 'new' }" 'a fifth stack'
        Switch-Move 'Move & resize'
        Click-Control 'remove-12'
        Wait-Until { (Get-Layout) -ceq 'speed me|slip me|slip me|slip me/slip me/slip me/slip me' } 3 'a panel is removed'
        Wait-Until { -not (Test-Disabled 'addBelow-1') } 2 'and there is room again'
        Send-Ignored "{ cmd: 'removePanel', panel: 12 }" 'a panel that is gone'
        Send-Ignored "{ cmd: 'movePanel', panel: 13, up: true }" 'moving the first panel up'
        Send-Ignored "{ cmd: 'lineUp', panel: 11, on: false }" 'the Lined up box of an older window'
        Send-Ignored "{ cmd: 'setPanel', panel: 11, graph: 'brake', who: 'me' }" 'the lists of an older window'
        Send-Ignored "{ cmd: 'place', place: 'above1', graph: 'slip', who: 'me' }" 'the command of an older window'

        Set-Layout (New-Stack 1 '600 300 200 120' 'slip me', 'g mate2', 'brake left'), (New-Stack 2 '900 300 200 120' 'brake mate1') 'Bert', 'Never Heard'
        Wait-Until { (Get-Choices) -ceq 'Slip Angle|G-Forces (Never Heard)/Brake (Bert)' } 5 'edits to config.json show up, without what is invalid'
        Assert ((Get-People) -ceq "Nobody yet|Bert|Never Heard-|$odd|Smoke Driver (relay)") 'with a teammate never heard from'

        # New state must not touch a list that is in use
        Click-Control 'who-mate1'
        [void](Invoke-Page "(() => { document.hasFocus = () => true; const e = document.getElementById('person1'); e.focus(); e.selectedIndex = 0; window.first = e.options[0]; })()")
        Set-Layout (New-Stack 1 '600 300 200 120' 'slip me', 'g me'), (New-Stack 2 '900 300 200 120' 'speed mate1') 'Bert'
        Wait-Until { (Get-Choices) -clike '*/Speed (Bert)' -and (Get-People 2) -ceq "Nobody yet|Bert-|$odd|Smoke Driver (relay)" } 5 'a teammate never heard from is gone once nobody chose them'
        Assert ((Invoke-Page "(() => { const e = document.getElementById('person1'); return document.activeElement === e && e.selectedIndex === 0 && e.options[0] === window.first; })()") -eq $true) 'the list in use is left alone'
        [void](Invoke-Page "delete document.hasFocus; document.activeElement.blur()")
        Load-Settings
        Wait-Until { (Get-People) -ceq "Nobody yet|Bert|$odd|Smoke Driver (relay)" -and (Get-Value 'person1') -ceq 'Bert' } 3 'and follows the app again afterwards'

        Assert ((Get-Text 'reference') -ceq 'Finish a lap and your best one appears here') 'the window says how to get a reference lap'
        Set-Choice 'person2' 'Smoke Driver (relay)'
        Set-Metric 12 'g' 'mate2'
        Wait-Until { (Get-Layout) -ceq 'slip me|g mate2/speed mate1' -and (Get-Mates) -ceq 'Bert|Smoke Driver' } 3 'my relayed data is saved under my name'
        Set-Control 'name' 'New Name'
        Wait-Until { (Get-Layout) -ceq 'slip me|g mate2/speed mate1' -and (Get-Mates) -ceq 'Bert|New Name' } 5 'and follows my new name'
        Wait-Until { (Get-Choices) -ceq 'Slip Angle|G-Forces (New Name)/Speed (Bert)' -and (Get-People) -ceq "Nobody yet|Bert|$odd|New Name (relay)-" } 3 'which leaves nothing under the old one'
        Log 'suite choices-teammates: ok'
        Assert-Relay $relay
        Exit-App $p
    }
    finally { $relay.Dispose() }
}

# The reference lap's slip and brake in another stack than my own slip row, with the laps of LapPlan: each preset, chosen
# in the window and in a panel's menu. B first has an older version, whose laps count nowhere.
function Test-Reference {
    $relay = New-Object FakeRelay
    $sim = $null
    $stem = 'smoke_track__smokecar_gt3'
    $OtherBox = '100 100 448 272'
    function Get-Laps { return "$(Get-ChildItem $Laps -ErrorAction SilentlyContinue | Sort-Object Name | ForEach-Object { $_.Name.Replace("$stem.", '').Replace('.lap', '') })" }
    # One of the reference lap's rows. With the team optimum there is a box beside them, and a strip of 16 pixels below each.
    function Get-Row([int]$i) {
        if ((Get-Rects $p) -ccontains $OtherBox) { return [Win]::Crop([Win]::Capture((Get-Overlay $p $OtherBox)), 448, 0, 136 * $i, 400, 120) }
        return [Win]::Row([Win]::Capture((Get-Overlay $p $OtherRect)), 2, $i)
    }
    # The presets as the window lists them, the chosen one with a *
    function Get-Presets { return Invoke-Page "[...document.getElementById('preset').options].map(o => o.textContent + (o.selected ? '*' : '')).join('|')" }
    function Wait-Presets([string]$want, [string]$text) { Wait-Until { (Get-Presets) -ceq $want } 3 "$text ($want)" }
    # Laps: which one each corner of the reference is from, like "123"; 0 = the older B's and C's, 5 = the newer B's. Without a corner this waits
    # for the first or second: the optimum has the third from my best lap.
    function Wait-Row([string]$laps, [string]$text, [int]$corner = 0) {
        Wait-Skipping {
            $at = $sim.Plan().Corner
            ($at -eq $corner -or (-not $corner -and $at -ne 3)) -and "$([Win]::BrakeLevel((Get-Row 1), 400))" -ceq $laps[$at - 1]
        } 9 $text
    }
    function Wait-Reference([string]$label, [string]$laps) {
        Wait-Text 'reference' "Reference lap: $label" 3
        Wait-Row $laps "and the row has its corners ($laps)"
    }
    # A lap counts 2.5 s after the line, when an incident would be known. The page shows it up to 0.25 s of real time later, so
    # this skips to just before that and then in short steps.
    function Wait-NextLap([string]$label) {
        $at = $sim.Plan()
        $lap = [Math]::Max(1, $at.Finished + [int]($at.SinceLine -ge 2.3))
        while ($at.Finished -lt $lap) { Skip-Time 1.9; $at = $sim.Plan() }
        if ($at.SinceLine -lt 2.2) { Skip-Time (2.2 - $at.SinceLine) }
        Wait-TextSkipping 'reference' "Reference lap: $label" 2 0.1
        $since = $sim.Plan().SinceLine
        Assert ($since -gt 2.4 -and $since -lt 4.5) "right after the line, not before ($([Math]::Round($since, 1)) s)"
    }
    # 16 pixels high Consolas, from column 15
    function Wait-Title([string]$title, [string]$text) {
        $want = 15 + 8.8 * $title.Length
        Wait-Until { [Math]::Abs([Win]::TextRight((Get-Row 1), 400, 10, 28) - $want) -lt 9 } 3 "$text`: '$title'"
    }
    function Select-Reference([string]$label) { Select-Path $p (Open-Menu $p $OtherRect 0) 'Reference lap', $label }
    function Start-OnTrack {
        $p = Start-App
        Wait-Text 'status' 'On track' 20
        Wait-Rects $p $MyRect, $OtherRect 'my stack and the reference lap'
        return $p
    }
    try {
        Write-Config @"
{"General":{"team_key":"$($relay.Key)","team_name":"Smoke Driver","relay_host":"127.0.0.1","relay_port":$($relay.Port),$LapsSetting},
 "$Mine":{"enabled":true,"duration_s":6.65,"background_col":[0,0,0,1],"only_changing_pedals":false},
 "Layout":$(Get-LayoutJson (New-Stack 1 $MyRect 'slip me'), (New-Stack 2 $OtherRow 'slip reference', 'brake reference'))}
"@
        $relay.DriveLap('B', 0, 0.3)
        $sim = New-Object FakeSim
        $p = Start-OnTrack
        $sim.SetPlan('123x')
        Wait-Text 'teammate' 'B is driving now' 5
        $script:flip = [bool]$ForceFail
        # The pixels of a reference row's line that aren't at the bottom
        function Get-High([int]$i) { return [Win]::CountTrace((Get-Row $i)[0..(400 * 110 - 1)], $i -eq 1) }
        Switch-Move 'Done moving'
        Skip-Time 1.5
        foreach ($i in 0, 1) { $n = Get-High $i; Assert ($n -gt 50) "without a lap, reference row $i shows sample data in Move & resize ($n pixels)" }
        Switch-Move 'Move & resize'
        Start-Sleep -Milliseconds 300
        foreach ($i in 0, 1) { $n = Get-High $i; Assert ($n -eq 0) "and otherwise it is flat ($n pixels)" }
        Wait-Text 'reference' 'Finish a lap and your best one appears here' 1
        Wait-Presets 'My best lap (none yet)*|Saved lap (none yet)|Session best lap (none yet)|Session optimum (none yet)|All-time optimum (none yet)|Team best lap (none yet)|Team session optimum (none yet)|B''s optimum (none yet)' 'the window lists the presets'
        Assert ((Get-Laps) -eq '') 'there is no lap yet'

        # The first lap
        Wait-NextLap 'My best lap 10.2'
        Wait-Until { (Get-Laps) -ceq 'best optimum session-best session-optimum' } 2 'it is kept in every preset but the saved lap'
        Wait-Row '111' 'and is in the row'
        Set-Choice 'preset' 'Saved lap (none yet)'
        Wait-Text 'reference' 'Reference lap: Session optimum 10.2 (no Saved lap yet)' 3
        Wait-Title 'Brake (Reference, Session optimum)' "the panel's title also says what it shows instead"
        Set-Choice 'preset' 'Session optimum (10.2)'
        Wait-Text 'reference' 'Reference lap: Session optimum 10.2' 3
        Wait-Title 'Brake (Reference)' 'the title has no note any more'
        Assert ((Get-Setting 'General' 'reference') -ceq 'sessionOptimum') 'the choice is saved'

        # The next two laps, and then only faster ones with an incident
        Wait-NextLap 'Session optimum 9.4'
        Wait-NextLap 'Session optimum 8.5'
        Wait-Presets 'My best lap (10.0)|Saved lap (none yet)|Session best lap (10.0)|Session optimum (8.5)*|All-time optimum (8.5)|Team best lap: mine (10.0)|Team session optimum (8.5)|B''s optimum (none yet)' 'the optimum is faster than every lap'
        foreach ($i in 2, 3, 1) { Wait-Row '123' "corner $i is from lap $i" $i }

        # From the window
        Set-Choice 'preset' 'My best lap (10.0)'
        Wait-Reference 'My best lap 10.0' '333'
        Set-Choice 'preset' 'All-time optimum (8.5)'
        Wait-Reference 'All-time optimum 8.5' '123'
        Set-Choice 'preset' 'Session best lap (10.0)'
        Wait-Reference 'Session best lap 10.0' '333'

        # From a panel's menu
        Wait-Skipping { $at = $sim.Plan(); $at.Finished -ge 4 -and $at.SinceLine -gt 3 } 9 'the faster lap with an incident is over'
        Select-Reference 'Session optimum (8.5)'
        $last = "Use my last lap (8.2)|Use B's last lap (8.0)"
        Assert (($script:items -join '|') -ceq "My best lap (10.0)|Saved lap (none yet)|Session best lap (10.0)*|Session optimum (8.5)|All-time optimum (8.5)|Team best lap: mine (10.0)|Team session optimum (8.5)|B's optimum (none yet)|-|$last") "it changed nothing, and the menu has all presets ($($script:items -join '|'))"
        Wait-Reference 'Session optimum 8.5' '123'
        Select-Reference 'My best lap (10.0)'
        Wait-Reference 'My best lap 10.0' '333'
        Select-Reference 'All-time optimum (8.5)'
        Wait-Reference 'All-time optimum 8.5' '123'
        Select-Reference 'Session best lap (10.0)'
        Wait-Reference 'Session best lap 10.0' '333'

        # Saved laps
        Select-Reference 'Use my last lap (8.2)'
        Wait-Reference 'My lap 8.2' '444'
        Wait-Presets 'My best lap (10.0)|Saved lap: mine (8.2)*|Session best lap (10.0)|Session optimum (8.5)|All-time optimum (8.5)|Team best lap: mine (10.0)|Team session optimum (8.5)|B''s optimum (none yet)' 'saving a lap also chooses it'
        Select-Path $p (Open-Menu $p $MyRect 0) 'Reference lap', "Use B's last lap (8.0)"  # any panel's menu has it
        Wait-Reference 'B 8.0' '000'
        $five = 'best optimum saved session-best session-optimum'
        Assert ((Get-Laps) -ceq $five) 'there are five files'
        # B updates the app and drives the same car as me. C's is faster everywhere, but another car.
        $relay.DrivePlan('B', 'b', 'smokecar gt3')
        $relay.DrivePlan('C', 'c', 'smokecar gtp')
        Set-Choice 'preset' 'My best lap (10.0)'
        Wait-Reference 'My best lap 10.0' '333'
        Assert ((Get-Laps) -ceq $five) 'choosing another preset keeps the saved lap'
        Select-Reference 'Saved lap: B (8.0)'
        Wait-Reference 'B 8.0' '000'
        Set-Choice 'preset' 'Session optimum (8.5)'
        Wait-Reference 'Session optimum 8.5' '123'
        Set-Choice 'preset' 'Saved lap: B (8.0)'
        Wait-Reference 'B 8.0' '000'

        # The team's laps
        $own = 'My best lap (10.0)|Saved lap: B (8.0)|Session best lap (10.0)|Session optimum (8.5)|All-time optimum (8.5)'
        $want = "$($own.Replace('B (8.0)', 'B (8.0)*'))|Team best lap: C (7.8)|Team session optimum (8.3)|B's optimum (9.9)|C's optimum (7.8)"
        Wait-Skipping { (Get-Presets) -ceq $want } 15 "the team's laps are in, and none of them is mine ($want)" 1
        Set-Choice 'preset' 'Team session optimum (8.3)'
        Wait-Reference 'Team session optimum 8.3' '153'
        Wait-Row '153' "the second corner is B's, and nothing is C's" 2
        Select-Path $p (Open-Menu $p $MyRect 0) 'Reference lap', 'Team best lap: C (7.8)'  # its button isn't above a strip
        Wait-Reference 'Team best lap (C) 7.8' '000'
        Select-Reference "C's optimum (7.8)"
        Wait-Reference "C's optimum 7.8" '000'
        $relay.Stop('C')
        Set-Choice 'preset' "B's optimum (9.9)"
        Wait-Reference "B's optimum 9.9" '555'
        Assert ((Get-Presets) -ceq "$own|Team best lap: C (7.8)|Team session optimum (8.3)|B's optimum (9.9)*|C's optimum (7.8)") 'the window has B chosen, not C'
        Assert ((Get-Setting 'General' 'reference') -ceq 'mateOptimum' -and (Get-Setting 'General' 'reference_mate') -ceq 'B') 'the choice is saved with the name'
        Assert ((Get-Laps) -ceq $five) "the team's laps have no files"
        Exit-App $p

        $p = Start-OnTrack
        Wait-Text 'reference' "Reference lap: Session optimum 8.5 (no B's optimum yet)" 2
        Wait-Presets "$own|Team best lap: mine (10.0)|Team session optimum (8.5)|B's optimum (none yet)*" "after a restart all of mine is there, also the session's laps"
        Wait-Row '123' 'and in the row'
        $relay.DrivePlan('B', 'b', 'smokecar gt3')
        Wait-TextSkipping 'reference' "Reference lap: B's optimum 9.9" 16 1
        Wait-Row '555' 'and the row has its corners (555)'
        Log 'suite reference-team: ok'
        Set-Choice 'preset' 'Session optimum (8.5)'
        Wait-Until { (Get-Setting 'General' 'reference') -ceq 'sessionOptimum' } 3 'the choice is saved'
        Exit-App $p

        # Another iRacing session
        $sim.Dispose()
        $sim = New-Object FakeSim 2
        $p = Start-OnTrack
        Wait-Text 'reference' 'Reference lap: My best lap 10.0 (no Session optimum yet)' 2
        Wait-Title 'Brake (Reference, My best lap)' "the panel's title says so too"
        Wait-Presets "My best lap (10.0)|Saved lap: B (8.0)|Session best lap (none yet)|Session optimum (none yet)*|All-time optimum (8.5)|Team best lap (none yet)|Team session optimum (none yet)|B's optimum (none yet)" "a new session starts without laps of its own"
        $sim.SetPlan('4')
        Wait-NextLap 'Session optimum 8.2'
        $files = @(Get-ChildItem $Work -Recurse -Force | ForEach-Object { $_.Name })
        Assert ("$files" -eq 'config.json') "only config.json is in the settings folder ($files)"
        Assert-Relay $relay
        Exit-App $p
        Log 'suite reference-presets: ok'
    }
    finally { if ($sim) { $sim.Dispose() }; $relay.Dispose() }
}

# With the team optimum, who was quickest in each corner: the strip, the name in the box, and what that does to the window
function Test-Drivers {
    $relay = New-Object FakeRelay
    $sim = $null
    $narrow = '600 300 400 240'; $wide = '600 300 448 256'  # without and with the box and the strip
    $gear = '100 300 448 136'; $gearToo = '100 300 448 152'; $none = '100 500 400 120'    # always has a box, and never
    $seconds = 6
    $line = 122  # in the strip below a row of 120, above the names or the digits
    function Get-Pixels([string]$rect) { return [Win]::Capture((Get-Overlay $p $rect)) }
    # The first of a stack's rows, without the box
    function Get-First([string]$rect, [int]$width) { return [Win]::Crop((Get-Pixels $rect), $width, 0, 0, 400, 120) }
    try {
        New-Item -ItemType Directory -Path $Laps | Out-Null
        [LapFile]::Write((Join-Path $Laps 'smoke_track__smokecar_gt3.best.lap'), 12, $true)  # slower than all others
        $stacks = (New-Stack 1 '600 300 400 120' 'brake me', 'brake reference'), (New-Stack 2 '100 300 400 120' 'slip reference below gear me'), (New-Stack 3 $none 'slip me')
        Write-Config @"
{"General":{"team_key":"$($relay.Key)","team_name":"Smoke Driver","relay_host":"127.0.0.1","relay_port":$($relay.Port),"reference":"teamOptimum",$LapsSetting},
 "$Mine":{"enabled":true,"duration_s":$seconds,"background_col":[0,0,0,1]},
 "Layout":$(Get-LayoutJson $stacks)}
"@
        $sim = New-Object FakeSim
        $p = Start-App
        Wait-Text 'status' 'On track' 20
        $relay.DrivePlan('B', 'b', 'smokecar gt3')
        $script:flip = [bool]$ForceFail

        # Before anybody's lap
        Wait-Text 'reference' 'Reference lap: My best lap 12.0 (no Team session optimum yet)' 3
        Wait-Rects $p $narrow, $gear, $none 'with a substitute, only the panel with a gear has a box'
        Skip-Time 6.5  # until the curves are flat all the way
        $saved = Get-SavedRect 1
        $before = Get-First $narrow 400
        Assert ([Win]::Gears([Win]::Crop((Get-Pixels $gear), 448, 0, 0, 400, 136), 400, $line) -ceq '3') "the gear's strip is below its panel"

        # B's first lap counts. Nobody clicks anything.
        $want = @($wide, $gearToo, $none | Sort-Object) -join '; '
        Wait-Skipping { (@(Get-Rects $p) -join '; ') -ceq $want } 12 'the first team lap brings the box and a strip'
        Wait-Text 'reference' 'Reference lap: Team session optimum 9.9' 2
        Assert ((Get-SavedRect 1) -ceq $saved) "the saved place doesn't change"
        Assert ([Win]::CountDifferent((Get-First $wide 448), $before) -eq 0) 'and the panel without the reference looks the same, column by column'
        Assert ([Win]::BrightestColor([Win]::Crop((Get-Pixels $wide), 448, 400, 0, 48, 120)) -ceq '000000') 'with nothing beside it'
        Assert ([Win]::Gears([Win]::Crop((Get-Pixels $gearToo), 448, 0, 0, 400, 152), 400, $line) -ceq '3') "the gear's strip stays where it was"

        # Until I have a lap, all is B's
        $sim.SetPlan('13x')
        Skip-Time 2
        $all = Get-Pixels $wide
        Assert ([Win]::Drivers([Win]::Crop($all, 448, 0, 120, 400, 136), 400, $line) -ceq 'B') 'the strip has the color of B'
        Assert ([Win]::BrightestColor([Win]::Crop($all, 448, 400, 120, 48, 136)) -ceq 'ffb02e') 'and so has the name'
        [Win]::ClickIn((Get-Overlay $p $wide), 19, 240 - 19)
        Wait-Until { (Get-Menus $p).Count -eq 1 } 3 'the menu button is in the panel, above the strip'
        [Win]::Escape()
        Wait-Until { (Get-Menus $p).Count -eq 0 } 3 'and the menu closes'
        [Win]::Mouse((Get-Overlay $p $wide), 200, 60, 0)  # off the button: it is brighter under the mouse, also in the next case

        # My first lap takes over the first corner, and the second one the third
        Wait-TextSkipping 'reference' 'Reference lap: Team session optimum 8.3' 28 1
        Skip-Time ($seconds + 0.5)  # until all of the strip is from this optimum
        $colors = @{}; $mine = 0; $theirs = 0
        $driven = 0
        while ($driven -lt 12 -and ($colors.Count -lt 2 -or $driven -lt 3)) {
            $hwnd = Get-Overlay $p $wide  # first, because it takes a while
            $when = [Lap]::Now
            $all = [Win]::Capture($hwnd)
            $n = $sim.CheckDrivers([Win]::Crop($all, 448, 0, 120, 400, 136), 400, $line, $seconds, $when)
            if ($n[2] -gt 0) { throw "the strip is wrong in $($n[2]) columns ($n)" }
            $mine += $n[0]; $theirs += $n[1]
            $newest = '{0:x6}' -f ($all[(120 + $line) * 448 + 394] -band 0xFFFFFF)
            $name = [Win]::BrightestColor([Win]::Crop($all, 448, 400, 120, 48, 136))
            # A column is 15 ms, so the last ones can be from just before a border
            if ($name -cne $newest -and '{0:x6}' -f ($all[(120 + $line) * 448 + 397] -band 0xFFFFFF) -cne $name) { throw "the name is $name where the strip is $newest" }
            $colors[$name] = $true
            Skip-Time 0.3
            $driven += 0.3
        }
        Assert ($mine -gt 100 -and $theirs -gt 100) "the strip is mine in the first and third corner and B's in the second ($mine and $theirs columns)"
        Assert ("$($colors.Keys | Sort-Object)" -ceq '4aa3ff ffb02e') "and the name has the color of the corner where I am ($($colors.Keys))"

        # Below a gear
        $hwnd = Get-Overlay $p $gearToo  # first, because it takes a while
        $when = [Lap]::Now
        $all = [Win]::Capture($hwnd)
        $row = [Win]::Crop($all, 448, 0, 0, 400, 152)
        $n = $sim.CheckDrivers($row, 400, $line + 16, $seconds, $when)
        Assert ($n[0] -gt 50 -and $n[1] -gt 50 -and $n[2] -eq 0) "a panel with a gear has the same strip ($n)"
        Assert ([Win]::Gears($row, 400, $line) -ceq '3') "below the gear's"
        Assert ([Win]::BrightestColor([Win]::Crop($all, 448, 400, 15, 48, 60)) -ceq 'ffffff') 'its box has the number of the gear'
        $name = [Win]::BrightestColor([Win]::Crop($all, 448, 400, 104, 48, 30))
        Assert ($name -ceq '4aa3ff' -or $name -ceq 'ffb02e') "and below it the name ($name)"

        # Another preset, and back
        Set-Choice 'preset' 'My best lap (10.0)'
        Wait-Rects $p $narrow, $gear, $none 'with another preset the box is gone, and the strip too'
        Wait-Until { [Win]::Gears([Win]::Crop((Get-Pixels $gear), 448, 0, 0, 400, 136), 400, $line) -ceq '3' } 1 'only the gear has one'
        Set-Choice 'preset' 'Team session optimum (8.3)'
        Wait-Rects $p $wide, $gearToo, $none 'with the team optimum it is back'
        Wait-Until { [Win]::Drivers([Win]::Crop((Get-Pixels $wide), 448, 0, 120, 400, 136), 400, $line) -cne '' } 2 'with the strip'

        # Without a panel for the reference
        [void](Invoke-Page "drop({ graph: 'brake', who: 'reference' }, 12, 'remove')")
        Wait-Rects $p '600 300 400 120', $gearToo, $none 'without the reference in it, a stack has no box and no strip'
        Assert ((Get-SavedRect 1) -ceq $saved) 'and its place is still the same'
        Assert-Relay $relay
        Exit-App $p
    }
    finally { if ($sim) { $sim.Dispose() }; $relay.Dispose() }
}

# The corners of the reference lap and the rules for them
function Test-Corners {
    $sim = $null
    function Get-CornerLines { return @(Select-String -Path $AppLog -Pattern '^corners: ' | ForEach-Object { $_.Line }) }
    # Starts: in % of the lap
    function Wait-Corners([string]$text, [double[]]$starts) {
        Wait-Text 'cornerCount' $text 3
        Wait-Until {
            $got = @([regex]::Matches((Get-CornerLines | Select-Object -Last 1), '([\d.]+)%') | ForEach-Object { [double]$_.Groups[1].Value })
            $near = $got.Count -eq $starts.Count
            for ($i = 0; $near -and $i -lt $got.Count; $i++) { $near = [Math]::Abs($got[$i] - $starts[$i]) -lt 0.4 }
            $near
        } 1 "and they start at $starts %"
    }
    # What the list shows, from the log, which has each row when it changes: the reference, best, average and last
    function Get-ListLine([string]$pattern) { return (Select-String -Path $AppLog -Pattern "^corner list: $pattern" | Select-Object -Last 1).Line }
    # * = any time: the average depends on how many laps were driven meanwhile
    function Wait-ListRow([string]$row, [string]$want, [double]$seconds = 1) {
        $values = $want -split ' '
        Wait-Until {
            $got = ((Get-ListLine "${row}: ") -replace '^.*: ') -split ' '
            $got.Count -eq 4 -and $got -notcontains '-' -and -not (0..3 | Where-Object { $values[$_] -ne '*' -and [Math]::Abs([double]$got[$_] - [double]$values[$_]) -gt 0.021 })
        } $seconds "the list has $want in row $row"
    }
    # The last nine flashes, a lap's worth, by position. Each has the lowest gear of the reference in its corner.
    function Assert-Flashes([double[]]$want, [string]$text) {
        $got = @(Select-String -Path $AppLog -Pattern '^marker: corner (\d+), flash (\d) at ([\d.]+)%, gear (\S+)$' | Select-Object -Last 9 |
            ForEach-Object { $g = $_.Matches[0].Groups; [pscustomobject]@{ Is = "$($g[1].Value):$($g[2].Value)"; At = [double]$g[3].Value; Gear = $g[4].Value } } | Sort-Object At)
        $far = @(0..8 | Where-Object { $got.Count -ne 9 -or [Math]::Abs($got[$_].At - $want[$_]) -gt 0.4 })
        Assert ("$($got.Is)" -ceq '1:1 1:2 1:3 2:1 2:2 2:3 3:1 3:2 3:3' -and -not $far) "$text ($(@($got | ForEach-Object { "$($_.Is) $($_.At)%" }) -join ', '))"
        Assert ("$($got.Gear)" -ceq '4 4 4 3 3 3 2 2 2') "marker gear: it is the lowest of the reference in the corner ($($got.Gear))"
    }
    # Where the numbers 1 to 3 appeared last
    function Assert-Numbers([double[]]$want, [string]$text) {
        $got = @(Select-String -Path $AppLog -Pattern '^marker: number (\d) at ([\d.]+)%$' | Select-Object -Last 3 |
            ForEach-Object { $g = $_.Matches[0].Groups; [pscustomobject]@{ Is = $g[1].Value; At = [double]$g[2].Value } } | Sort-Object Is)
        # 99.9% is as near to 0 as 0.1%
        $far = @(0..2 | Where-Object { $got.Count -ne 3 -or [Math]::Abs([Math]::IEEERemainder($got[$_].At - $want[$_], 100)) -gt 0.5 })
        Assert ("$($got.Is)" -ceq '1 2 3' -and -not $far) "marker change: $text ($(@($got | ForEach-Object { "$($_.Is) $($_.At)%" }) -join ', '))"
    }
    $old = $null; $below = $null
    try {
        $wide = '600 284 400 136'; $low = '600 596 248 38'  # with the strips, and the box for the gear
        # The live widgets float where a new one goes
        $middle = [Math]::Floor(([Win]::Screen()[1] - 220) / 2)
        $list = "0 $([Math]::Max(0, $middle - 270)) 320 260"
        $markers = "0 $middle 220 220", "$([Win]::Screen()[0] - 220) $middle 220 220"
        $floating = @((New-Stack 5 $list 'cornerList 320 260'), (New-Stack 6 $markers[0] 'cornerMarkerLeft 220 220'), (New-Stack 7 $markers[1] 'cornerMarkerRight 220 220'))
        foreach ($i in 0..2) { $floating[$i].vr_pos_x = (-0.35, -0.45, 0.45)[$i] }
        $stacks = @((New-Stack 1 '600 300 400 120' 'throttle me above cornerDelta me'), (New-Stack 2 '600 600 200 30' 'throttle me above cornerDelta me below gear me'))
        $layout = Get-LayoutJson ($stacks + $floating)
        Write-Config "{`"General`":{$LapsSetting},`"$Mine`":{`"enabled`":true,`"duration_s`":8,`"only_changing_pedals`":false},`"Layout`":$layout}"
        $sim = New-Object FakeSim
        $p = Start-App
        Wait-Text 'status' 'On track' 20
        Wait-Rects $p (@($wide, $low, $list) + $markers) 'both stacks, the list and both sides of the marker'
        Wait-Slots '0 1 4 5 6' 'the live widgets have slots of their own in VR'
        Assert ((Get-Value 'cornerMarkerAt') -ceq 'lift' -and (Get-Value 'cornerFlash') -eq '333') 'it flashes at the lift, 333 ms apart, to begin with'
        Assert ((Invoke-Page "document.getElementById('cornerBell').checked") -eq $true -and $null -eq (Get-ConfigJson).General.corner_bell) 'with a bell'
        $top = Get-Overlay $p $wide; $bottom = Get-Overlay $p $low
        # Along the first lines of the strips, above the text
        function Get-Strip { return [Win]::Corners([Win]::Capture($top), 400, 1) }
        Assert ((Get-Strip) -ceq '') 'and an empty strip'
        Assert ((Get-Text 'cornerCount') -ceq 'No reference lap') 'without a lap there are no corners'
        foreach ($rule in @('cornerFull', '1000'), @('cornerOff', '300'), @('cornerBorder', '30')) { Assert ((Get-Value $rule[0]) -eq $rule[1]) "$($rule[0]) is $($rule[1]) to begin with" }
        # The marker has no corners yet
        $left = Get-Overlay $p $markers[0]; $right = Get-Overlay $p $markers[1]
        $is = [Win]::Marker($left, $right)
        Assert ($is -ceq 'none 0 none 0') "marker hidden: without a reference there is nothing to see ($is)"
        $sim.SetCornerPlan('12')
        $script:flip = [bool]$ForceFail
        Wait-Skipping { $sim.Corners().Finished -eq 1 } 14 'a lap was driven' 2
        Skip-Time 3
        # 30 m at 40 m/s are 0.75 s, of a lap of 11 s
        Wait-Corners '3 corners in the reference lap' 2.3, 34.1, 65.9

        # The strip in the first corner of the next lap, which is 0.5 s faster than the reference
        Wait-Skipping { $sim.Corners().Pct -gt 0.8 } 12 'most of another lap was driven' 1
        Wait-Skipping { $sim.Corners().Finished -eq 2 -and $sim.Corners().Pct -gt 0.035 } 4 'another lap was driven' 0.2
        Wait-Until { (Get-Strip) -clike '*red gray gray' } 0.4 'a corner begins as fast as the reference'
        $px = [Win]::Capture($top)
        # The strip is 16 pixels high, above a border of 2
        $last = '{0:x6}' -f ($px[15 * 400 + 370] -band 0xFFFFFF); $under = $px[18 * 400 + 370]
        Assert ($last -ceq '7d8591' -and ($under -shr 8 -band 255) -gt 180 -and ($under -band 255) -lt 110) "full throttle is right below the strip and the border ($last, $('{0:x6}' -f ($under -band 0xFFFFFF)))"
        Wait-Skipping { $sim.Corners().Pct -gt 0.27 } 4 'the car is in the corner' 0.2
        Wait-Until { (Get-Strip) -clike '*gray green' } 0.4 'all of its section is green'
        Assert ($sim.Corners().Pct -lt 0.34) 'before it ends'
        # The second one is 0.6 s slower, and the third the same
        Wait-Skipping { $sim.Corners().Pct -gt 0.78 } 8 'the car is in the third corner' 0.3
        Wait-Until { (Get-Strip) -ceq 'green red gray' } 0.5 "each corner has its color ($(Get-Strip))"
        $px = [Win]::Capture($bottom)
        $is = "$([Win]::Corners($px, 248, 1)), $([Win]::Gears([Win]::Crop($px, 248, 0, 0, 200, 38), 200, 36))"
        Assert ($is -clike 'green red gray, *4 5 3 4 5*') "a low row has it too, and a gear ($is)"

        # Their times, with the 0.75 s before the lift
        Wait-ListRow '1' '3.50 3.00 3.17 3.00'
        Wait-ListRow '3' '4.00 4.00 4.00 4.00'
        Wait-ListRow 'LAP' '11.00 11.00 11.05 11.10'
        # Bars: at the left and right end of a column, above the text. The car is in the third corner, which has none in LAST
        # until it is finished.
        $px = [Win]::Capture((Get-Overlay $p $list))
        function Get-Bars([int]$left, [int]$right) {
            return @(34, 63, 92 | ForEach-Object { $y = $_; $left, $right | ForEach-Object { '{0:x6}' -f ($px[$y * 320 + $_] -band 0xFFFFFF) } }) -join ' '
        }
        $is = Get-Bars 252 312
        Assert ($is -ceq '14843c 14843c c72121 c72121 171a1f 171a1f') "list bars: LAST has a full one for the best and the worst corner, and none for the current one ($is)"
        $is = Get-Bars 111 171
        Assert ($is -ceq '14843c 14843c 3e444e 171a1f 3e444e 171a1f') "list bars: BEST has short ones where it is as fast as the reference ($is)"
        $marked = @(45, 74, 102 | ForEach-Object { ($px[$_ * 320 + 4] -band 255) -gt 200 }) -join ' '
        Assert ($marked -ceq 'False False True') "with a mark at the current one ($marked)"

        # Three times as high: 42% of the 116 pixels inside the border. The low panel has 26.
        function Get-CornerStrip { return [Win]::CornerStrip([Win]::Capture($top), 400, 120) }
        function Get-PreviewStrip { return Invoke-Page "[...document.querySelectorAll('#panel-11 .strips.above path')].map(e => e.getAttribute('d')).find(d => d.startsWith('M0 0H170'))" }
        $usual = Get-CornerStrip; $usualText = [int]($usual -split ', ')[1]
        Assert ($usual -clike '16, *' -and $usualText -ge 6) "the strip has its usual height and text ($usual)"
        Assert ((Get-Value 'cornerSize') -eq '100' -and (Get-PreviewStrip) -ceq 'M0 0H170V9H0Z') 'which is 100%'
        Set-Control 'cornerSize' '300'
        Wait-Until { (Get-Setting 'General' 'corner_delta_size') -eq 300 } 3 'corner size saved: 300%'
        Wait-Until { (Get-CornerStrip) -clike '49, *' } 2 "corner size strip: it is three times as high"
        Wait-Rects $p (@('600 251 400 169', '600 589 248 45', $list) + $markers) 'corner size window: the windows get higher, and the panels stay where they are'
        $px = [Win]::Capture($top)
        $is = [Win]::CornerStrip($px, 400, 120)
        Assert ([int]($is -split ', ')[1] -ge 2 * $usualText) "corner size text: it is larger too ($usual, now $is)"
        $columns = [Win]::ThrottleBelow($px, 400, 51)
        Assert ($columns -gt 10) "corner size strip: full throttle is right below it ($columns columns)"
        $px = [Win]::Crop([Win]::Capture($bottom), 248, 0, 0, 200, 45)
        $is = "$([Win]::Gears($px, 200, 42)), $([Win]::Gears($px, 200, 40))"    # it is 4 pixels high, below a border of 2
        Assert ($is -cmatch '^[\d ]*3[\d ]*, $') "corner size gears: their strip is as high as before ($is)"
        Wait-Until { (Get-PreviewStrip) -ceq 'M0 0H170V27H0Z' } 3 'corner size preview: it has the same size'
        Set-Control 'cornerSizeValue' '1'
        Wait-Until { (Get-Setting 'General' 'corner_delta_size') -eq 100 -and (Get-CornerStrip) -clike '16, *' } 3 'corner size back: a typed one that is too small becomes 100%, as before'

        # Only the straight across the line takes 2 s
        Set-Control 'cornerFull' '1700'
        Wait-Until { (Get-Setting 'General' 'corner_full_ms') -eq 1700 } 3 'a longer full throttle is saved'
        Wait-Corners '1 corner in the reference lap' 2.3
        Assert ((Get-ListLine '\d+ rows') -ceq 'corner list: 2 rows') 'the list has a row for it and one for the lap'
        Set-Control 'cornerFull' '2500'
        Wait-Corners 'No corners found' @()
        Assert ((Get-Strip) -clike '*red gray*') 'the strip keeps what was driven'
        Assert ([bool](Get-ListLine 'No corners found')) 'the list says so too'
        Set-Control 'cornerFull' '1000'
        Set-Control 'cornerBorder' '999'
        Wait-Until { (Get-Setting 'General' 'corner_border_m') -eq 200 } 3 'a distance that is too long becomes the longest'
        Wait-Corners '3 corners in the reference lap' 90.9, 27.3, 59.1    # where their straights begin
        Set-Control 'cornerBorder' '0'
        Wait-Until { (Get-Setting 'General' 'corner_border_m') -eq 0 } 3 'and none is possible'
        Set-Control 'cornerOff' '2100'
        Wait-Until { (Get-Setting 'General' 'corner_off_ms') -eq 2000 } 3 'the time off throttle is saved'
        Set-Control 'cornerOff' ''
        Wait-Until { (Get-Value 'cornerOff') -eq '2000' } 3 'an empty one goes back to it'
        Send-Ignored "{ cmd: 'cornerRule', rule: 'off', value: 49 }" 'a rule outside its limits'

        # The car is somewhere else at once, and the app notices it
        Set-Control 'cornerOff' '300'
        Set-Control 'cornerBorder' '30'
        Wait-Corners '3 corners in the reference lap' 2.3, 34.1, 65.9
        Wait-ListRow '2' '3.50 3.50 3.90 4.10' 3     # a pass is clean 2.5 s after its end
        $sim.Reset(0.3, '1')
        Wait-Until { Get-DroppedLaps } 3 'a lap with an Active Reset does not count'
        Assert ([Math]::Abs($sim.Corners().Pct - 0.3) -lt 0.2) 'and the car drives on from there'
        Wait-Until { (Get-Strip) -clike '*none' } 1 'a corner without its start has no time'
        Wait-Skipping { $sim.Corners().Pct -gt 0.68 } 6 'through the second corner' 0.5
        Wait-ListRow '2' '3.50 3.50 * 3.50'
        Wait-ListRow '1' '3.50 3.00 * 3.00'
        Wait-ListRow 'LAP' '11.00 11.00 * 11.10'

        # The marker: in a lap of 11 s the lifts are at 1, 4.5 and 8 s, and the first two corners brake 0.4 s later
        Skip-Time 11.2
        Assert-Flashes 3.0, 6.1, 9.1, 34.9, 37.9, 40.9, 66.7, 69.7, 72.7 'the gear flashes three times, the last time at the lift'
        # 60 m are 1.5 s
        Assert-Numbers 95.5, 27.3, 59.1 'the number appears at twice the distance before the lift'
        function Get-Strikes { return @(Select-String -Path $AppLog -Pattern '^bell: (low|high), 50%$' | ForEach-Object { $_.Matches[0].Groups[1].Value }) }
        $strikes = Get-Strikes
        Assert ("$($strikes | Select-Object -Last 9 | Sort-Object)" -ceq 'high high high low low low low low low' -and "$($strikes -join ' ')" -clike '*low low high low low high*') "a bell rings with each, higher the last time ($strikes)"
        Set-Control 'bellVolume' '40'
        Wait-Until { (Get-Setting 'General' 'corner_bell_volume') -eq 40 -and (Select-String -Path $AppLog -Pattern '^bell: high, 40%$' -Quiet) } 3 'a change of the volume is saved and heard'
        Click-Control 'cornerBell'
        Wait-Until { (Get-Setting 'General' 'corner_bell') -eq $false } 3 'it can be switched off'
        function Get-Strikes { return @(Select-String -Path $AppLog -Pattern '^bell: ') }
        $strikes = @(Get-Strikes)
        Wait-Until { (Invoke-Page "document.getElementById('bellVolume').disabled") -eq $true } 3 'and then there is no volume to set'
        Set-Control 'cornerBorder' '20'
        Set-Control 'cornerMarkerAt' 'brake'
        Wait-Until { (Get-Setting 'General' 'corner_marker_at') -ceq 'brake' } 3 'the brake point can be chosen'
        Skip-Time 11.2
        Assert-Flashes 6.7, 9.7, 12.7, 38.5, 41.5, 44.5, 66.7, 69.7, 72.7 'then the last one is there, or at the lift where the reference does not brake'
        Assert-Numbers 0, 31.8, 63.6 'and follows the setting'
        Assert (@(Get-Strikes).Count -eq $strikes.Count) 'without a bell'
        Set-Control 'cornerBorder' '30'
        Set-Control 'cornerMarkerAt' 'lift'
        Set-Control 'cornerFlash' '99999'
        Wait-Until { (Get-Setting 'General' 'corner_flash_ms') -eq 2000 -and (Get-Setting 'General' 'corner_marker_at') -ceq 'lift' } 3 'the longest time between flashes is 2 s'
        # With 2 s the first flash of corner 1 would be exactly at the last one of corner 3, and rounding decides which one counts
        Set-Control 'cornerFlash' '1000'
        Wait-Until { (Get-Setting 'General' 'corner_flash_ms') -eq 1000 } 3 'and 1 s is possible'
        foreach ($turn in @('right', 0.409), @('left', 0.727)) {
            Skip-To $sim ($turn[1] - 0.04)
            Wait-Skipping { $at = $sim.Corners().Pct; $at -gt $turn[1] - 0.05 -and $at -lt $turn[1] - 0.01 } 14 'the car is before the corner' 0.2
            $want = $(if ($turn[0] -eq 'left') { 'green 0 gray 0' } else { 'gray 0 green 0' })
            $is = [Win]::Marker($left, $right)
            Assert ($is -ceq $want) "marker colors: the number is green on the $($turn[0]), where the corner goes, and gray on the other side ($is)"
            $is = [Win]::WaitGear($left, $right, 1000)
            $high = [int]($is -split ' ')[$(if ($turn[0] -eq 'left') { 1 } else { 3 })]
            Assert ($high -gt 120 -and $is -ceq ($want -replace '(?<=green )0', $high)) "marker side: the gear flashes only on the side of the turn ($is)"
        }
        # The last flash was at 72.7%, and the next corner's number comes at 90.9% with its first one
        Skip-To $sim 0.84
        Wait-Skipping { $at = $sim.Corners().Pct; $at -gt 0.83 -and $at -lt 0.87 } 14 'the car is between two corners' 0.2
        Wait-Until { [Win]::Marker($left, $right) -ceq 'none 0 none 0' } 1 'marker between corners: nothing shows after the last flash'
        Assert ($sim.Corners().Pct -lt 0.9) 'before the next number'
        Skip-To $sim 0.31
        Wait-Skipping { $at = $sim.Corners().Pct; $at -gt 0.3 -and $at -lt 0.34 } 14 'the car is before the next corner' 0.2
        Wait-Until { [Win]::Marker($left, $right) -clike 'g* g*' } 1 'and there its number shows'
        $sim.Set('OnPitRoad', 1)
        Wait-Until { [Win]::Marker($left, $right) -ceq 'none 0 none 0' } 1 'marker hidden: nothing shows on pit road'
        Assert ($sim.Corners().Pct -lt 0.5) 'also where a number would show'
        $sim.Set('OnPitRoad', 0)

        # The switches for the panels are for live widgets too
        Click-Control 'mine'
        Wait-Rects $p @() 'Hide panels hides them'
        Wait-Slots '' 'also in VR'
        Wait-Text 'mine' 'Show panels' 3
        Click-Control 'mine'
        Wait-Rects $p (@($wide, $low, $list) + $markers) 'and they come back'
        Click-Control 'monitors'
        Wait-Rects $p @() 'off the monitors'
        Wait-Slots '0 1 4 5 6' 'they are still in VR'
        Wait-Until { (Invoke-Page 'state.monitors') -eq $false } 3 'the page knows that they are off'
        Click-Control 'monitors'
        Wait-Rects $p (@($wide, $low, $list) + $markers) 'and back on them'
        Wait-Until { (Get-Setting $Mine 'monitor_enabled') -eq $true } 3 'which is saved'  # before the settings are replaced

        # With as many stacks as there can be. The keys reach it after them.
        $four = '700 100 240 60', '700 200 240 60', '700 300 240 60', '700 400 240 60'
        $stacks = @((New-Stack 1 $four[0] 'speed me'), (New-Stack 2 $four[1] 'g me'), (New-Stack 3 $four[2] 'yaw me'), (New-Stack 4 $four[3] 'brake me'))
        Set-Layout ($stacks + $floating)
        Wait-Rects $p ($four + $list + $markers) 'four stacks, the list and the marker'
        Wait-Slots '0 1 2 3 4 5 6' 'each has a slot'
        Switch-Move 'Done moving'
        $moved = '40 640 400 325'
        Assert ([Win]::Place((Get-Overlay $p $list), 40, 640, 400, 325)) 'the list is moved and resized'
        Wait-Until { (Get-SavedRect 5) -ceq $moved } 3 'which is saved'
        $item = (Get-Stack 5).panels[0]
        Assert ($item.w -eq 400 -and $item.h -eq 325) 'also as the size of the widget'
        function Get-SlotX([int]$slot) { return [Math]::Round(([VrSlot]::Showing() | Where-Object { $_.Index -eq $slot }).X, 3) }
        Assert ((Get-SlotX 4) -eq -0.35) "in VR it is left of the stacks ($(Get-SlotX 4) m)"
        foreach ($key in 5, 5, 5, 5, 101) { [Win]::PostHotkey((Get-Overlay $p $moved), $key) }  # Select four times, then right
        Wait-Until { (Get-SlotX 4) -eq -0.34 } 3 'the arrow keys move it when it is selected'

        # Another program's window under the marker, left of the list
        $left = Get-Overlay $p $markers[0]
        $below = New-Object FakeWindow 'SlideGuideTestBelow', 0, ($middle + 20)
        [Win]::PutBelow($below.Hwnd, $left)
        Assert ("$(Get-SlotX 5) $(Get-SlotX 6)" -ceq '-0.45 0.45') 'in VR the marker is on both sides'
        [Win]::ClickIn($left, 15, 70)
        Start-Sleep -Milliseconds 300  # or the key could come before the click
        [Win]::PostHotkey($left, 101)
        Wait-Until { (Get-SlotX 5) -eq -0.44 } 3 'a click selects one side of it'
        Assert ($below.Clicks -eq 0) 'which takes the mouse now'
        Switch-Move 'Move & resize'
        Wait-Until { [Math]::Abs((Get-Stack 5).vr_pos_x + 0.34) -lt 0.001 } 3 'which is saved too'
        [Win]::ClickIn($left, 15, 70)
        Wait-Until { $below.Clicks -eq 1 } 3 'outside of Move & resize clicks go through the marker'
        $below.Dispose(); $below = $null
        Exit-App $p

        # iRacing's layer still holds the shared memory of a version with four slots
        $old = [IO.MemoryMappedFiles.MemoryMappedFile]::CreateNew('Local\SlideGuideOverlaysVR', 4096)
        $p = Start-App
        Wait-Rects $p ($four + $moved + $markers) 'after a restart the list is where it was'
        Wait-Slots '0 1 2 3' 'without slots for the others, all stacks show in VR'
        Wait-Text 'listNote' 'Restart iRacing to see the corner list and marker in VR' 3
        Switch-Vr
        Wait-Text 'listNote' '' 3
        Switch-Vr
        Wait-Text 'listNote' 'Restart iRacing to see the corner list and marker in VR' 3
        Assert (@(Select-String -Path $AppLog -Pattern '^VR slot 4: ').Count -eq 1) 'and the log says it once'

        # Made-up numbers when not driving
        $sim.Dispose(); $sim = $null
        Wait-Rects $p @() 'without iRacing nothing shows'
        Switch-Move 'Done moving'
        Wait-Rects $p ($four + $moved + $markers) 'but in Move & resize it does'
        $is = [Win]::WaitGear((Get-Overlay $p $markers[0]), (Get-Overlay $p $markers[1]), 1000)
        Assert ($is -cmatch '^green (\d+) gray 0$' -and [int]$Matches[1] -gt 120) "marker sample: with a number on both sides and a gear on the left ($is)"
        Click-Control 'remove-51'
        Wait-Rects $p ($four + $markers) 'the list is removed'
        Wait-Text 'listNote' 'Restart iRacing to see the corner marker in VR' 3
        Exit-App $p
    }
    finally { if ($sim) { $sim.Dispose() }; if ($old) { $old.Dispose() }; if ($below) { $below.Dispose() } }
}

# The side of the reference, driven around a circle to the left. Pointing 6 degrees too far right needs 12 degrees/s more to the left.
function Test-Side {
    $sim = $null; $relay = New-Object FakeRelay
    function Get-Notes { return @(Select-String -Path $AppLog -Pattern '^reference side: (.*)$' | ForEach-Object { $_.Matches[0].Groups[1].Value }) }
    function Get-Side { return [Win]::Side([Win]::Capture($top), 400, 144) }
    # place: pixels right of the middle, which can be off by the error of the estimate. A row for 12 degrees/s has 8 chevrons.
    function Assert-Side([int]$place, [string]$chevrons, [string]$what) {
        $want = if ($chevrons -ceq 'dash') { 'dash' } else { "$chevrons [789]" }
        Wait-Until { (Get-Side) -cmatch "^24, (-?\d+), $want$" -and [Math]::Abs([int]$Matches[1] - $place) -le 12 } 0.5 "$what ($(Get-Side))"
    }
    try {
        New-Item -ItemType Directory -Path $Laps | Out-Null
        [LapFile]::Write((Join-Path $Laps 'smoke_track__smokecar_gt3.saved.lap'), 12, 3)
        $rect = '600 300 400 120'
        Write-Config "{`"General`":{`"reference`":`"saved`",`"team_key`":`"$($relay.Key)`",`"team_name`":`"Smoke Driver`",`"relay_host`":`"127.0.0.1`",`"relay_port`":$($relay.Port),$LapsSetting},`"$Mine`":{`"enabled`":true,`"duration_s`":2,`"only_changing_pedals`":false,`"background_col`":[0,0,0,1]},`"Layout`":$(Get-LayoutJson (New-Stack 1 $rect 'referenceSide me + throttle me'))}"
        $sim = New-Object FakeSim
        $sim.SetSidePlan()
        $p = Start-App
        Wait-Text 'status' 'On track' 20
        # From when it was a strip in a panel: 16 pixels high at 100%, and 150% was the usual size
        $window = '600 276 400 144'
        Wait-Rects $p $window 'it is above the panel, which stays where it was'
        $top = Get-Overlay $p $window
        $relay.DriveSide('B', 4, 'smokecar gt3')
        $script:flip = [bool]$ForceFail

        Wait-Until { (Get-Layout) -ceq 'referenceSide|throttle me' -and (Get-Setting 'General' 'reference_side_size') -eq 100 -and (Get-Stack 1).panels[0].h -eq 24 } 3 'side size: an older layout has it as a widget, as high as it was, and that is saved'
        Assert ((Get-SavedRect 1) -ceq $rect) 'and the panel has the same place'
        Wait-Until { (Get-Side) -ceq '24, note' -and (Get-Notes | Select-Object -Last 1) -ceq 'save or import a newer lap' } 3 'side noheading: with an SGL3 lap it says why it shows nothing'
        [void](Invoke-Page "send({ cmd: 'reference', preset: 'best' })")
        Wait-Until { (Get-Setting 'General' 'reference') -ceq 'best' } 3 'my best lap is the reference'

        # Its position is known only after the circle has turned. It points 6 degrees to the right.
        Wait-Skipping { $sim.Side().Finished -ge 1 } 12 'a lap was driven' 2     # it counts 2.5 s after the line
        $sim.DriveSide(0, 6)
        Wait-Skipping { (Get-Notes | Select-Object -Last 1) -ceq 'finding the position' } 4 'it becomes the reference' 0.3
        Assert-Side 0 'left' 'side unknown: chevrons in the middle right after the start'
        Wait-Skipping { (Get-Notes | Select-Object -Last 1) -ceq 'ok' } 5 'the position is known' 0.5

        # At 3 m they are in the middle of their half, 100 of 200 pixels, so 66 at 2 m
        $sim.DriveSide(2, 6)
        Skip-Time 2.2
        Assert-Side -66 'left' 'side left: the chevrons are on the left when I am left of the reference'
        $sim.DriveSide(2, -6)
        Skip-Time 2.2
        Assert-Side -66 'right' 'side turn: they point to where I have to turn, whatever the side'
        $sim.KeepSide()
        Skip-Time 0.15
        $sim.DriveSide(-2, -6)
        Skip-Time 2.2
        Assert-Side 66 'right' 'side right: they are on the right when I am right of the reference'
        $sim.DriveSide(-2, 0)
        Skip-Time 2.2
        Assert-Side 66 'dash' 'side dash: when I turn like the reference, a dash shows my side'

        # Back to where I was left of the reference. Skip-Time would complain about the lap.
        $notes = @(Get-Notes).Count; $dropped = @(Get-DroppedLaps).Count
        $sim.ResetSide()
        Log ([TestClock]::Skip($sim, $relay, 0.15))
        Assert-Side -66 'right' 'side reset: after an Active Reset the side is right at once'
        Assert (@(Get-DroppedLaps).Count -gt $dropped -and @(Get-Notes).Count -eq $notes) 'and the position was never unknown'

        # B's lap is 4 m left of the middle and I am 2 m left of it. I would be left of my own lap.
        [void](Invoke-Page "send({ cmd: 'reference', preset: 'teamBest' })")
        Wait-Text 'reference' 'Reference lap: Team best lap (B) 9.5' 3
        Assert-Side 66 'right' "side team: with a teammate's lap, my side of where they drove"

        Assert-Relay $relay
        Exit-App $p
    }
    finally { if ($sim) { $sim.Dispose() }; $relay.Dispose() }
}

# Strips above and below the panels: what they do to the window, and what they don't do to the curves. Then the live widgets,
# between panels and floating.
function Test-Widgets {
    $relay = New-Object FakeRelay
    $sim = $null; $old = $null
    # Without the box
    function Get-Part([string]$rect, [int]$top, [int]$height) { return [Win]::Crop([Win]::Capture((Get-Overlay $p $rect)), [int]($rect -split ' ')[2], 0, $top, 400, $height) }
    # The first line of a panel with full throttle in its middle
    function Get-Throttle($px) { return 0..119 | Where-Object { [Win]::ThrottleBelow($px, 400, $_) -gt 300 } | Select-Object -First 1 }
    try {
        New-Item -ItemType Directory -Path $Laps | Out-Null
        [LapFile]::Write((Join-Path $Laps 'smoke_track__smokecar_gt3.best.lap'), 12, $true)  # slower than B's
        # Without titles, because they have the names of the strips
        Write-Config @"
{"General":{"team_key":"$($relay.Key)","team_name":"Smoke Driver","relay_host":"127.0.0.1","relay_port":$($relay.Port),"reference":"teamOptimum",$LapsSetting},
 "$Mine":{"enabled":true,"duration_s":1,"background_col":[0,0,0,1],"only_changing_pedals":false,"show_text":false},
 "Layout":$(Get-LayoutJson (New-Stack 1 '600 300 400 120' 'throttle me', 'brake reference'))}
"@
        $sim = New-Object FakeSim
        $sim.Set('Throttle', 1)
        $p = Start-App
        Wait-Text 'status' 'On track' 20
        Wait-Rects $p '600 300 400 240' 'two panels without strips'
        Skip-Time 1.5
        $script:flip = [bool]$ForceFail
        $saved = Get-SavedRect 1
        $before = Get-Part '600 300 400 240' 0 120
        $line = Get-Throttle $before
        Assert ($line -in 2, 3) "full throttle is right below the panel's border (line $line)"

        # Both are 16 pixels high, and the gear brings the box
        Add-Metrics 11 'stripAbove' 'gear me'
        Wait-Rects $p '600 284 448 256' 'a strip above the first panel makes the window higher at the top'
        $first = [Win]::Gears((Get-Part '600 284 448 256' 0 16), 400, 2)
        Wait-Until { [Win]::Gears((Get-Part '600 284 448 256' 0 16), 400, 2) -ceq '3' } 1 "with my gear in it (at first '$first')"
        Add-Metrics 11 'stripAbove' 'cornerDelta me'
        Wait-Rects $p '600 268 448 272' 'and so does a second one'
        Assert ([Win]::Gears((Get-Part '600 268 448 272' 0 32), 400, 18) -ceq '3' -and (Get-SavedRect 1) -ceq $saved) 'widgets above: the newest strip is the outermost one, and the panels and what is saved stay'

        Add-Metrics 11 'stripBelow' 'gear me'
        Wait-Rects $p '600 284 448 272' 'the window grows at the bottom instead'
        Wait-Until { [Win]::Gears((Get-Part '600 284 448 272' 0 152), 400, 138) -ceq '3' } 3 'the gear moves below the panel'
        Wait-Until { (Get-Layout) -ceq 'throttle me above cornerDelta me below gear me|brake reference' } 3 'which is saved'
        Skip-Time 1.2
        $now = Get-Part '600 284 448 272' 16 120
        Assert ([Win]::Gears((Get-Part '600 284 448 272' 0 16), 400, 2) -ceq '') 'widgets below: a strip is on one side only, and the panel stays where it is'

        # 240 pixels without strips
        Assert ((Get-Throttle $now) -eq $line -and [Win]::CountDifferent($now, $before) -eq 0) "widgets height: the window is 32 pixels higher, and the panel with its curve looks the same as without strips (line $(Get-Throttle $now))"

        Add-Metrics 12 'stripBelow' 'gear reference'
        Wait-Rects $p '600 284 448 288' 'a gear below the second panel'
        $relay.DrivePlan('B', 'b', 'smokecar gt3')
        Wait-Skipping { "$(Get-Rects $p)" -ceq '600 284 448 304' } 20 "a team lap brings a strip that nobody added"
        $sim.SetPlan('13x')  # a place on the track, and with it a driver
        Skip-Time 2
        $px = Get-Part '600 284 448 304' 152 152
        Assert ([Win]::Drivers($px, 400, 138) -ceq 'B' -and [Win]::Drivers($px, 400, 122) -ceq '') 'widgets drivers: who was quickest is the lowest strip, below the gear'
        Assert ((Get-SavedRect 1) -ceq $saved) 'and what is saved stays'

        # The menu
        [Win]::ClickIn((Get-Overlay $p '600 284 448 304'), 19, 16 + 120 - 19)
        Wait-Until { (Get-Menus $p).Count -eq 1 } 3 'the button is in the panel, whatever is above it'
        Select-Path $p (Get-Menus $p)[0] 'Gear, below', 'Move above the graph'
        Wait-Until { (Get-Layout) -ceq 'throttle me above gear me + cornerDelta me|brake reference below gear reference' } 3 'the menu moves a strip'
        Wait-Rects $p '600 268 448 304' 'which grows the window at the other end'
        [Win]::ClickIn((Get-Overlay $p '600 268 448 304'), 19, 32 + 120 - 19)
        Wait-Until { (Get-Menus $p).Count -eq 1 } 3 'the button is still there'
        Select-Path $p (Get-Menus $p)[0] 'Below the graph', 'Me', 'Corner Delta'
        Wait-Until { (Get-Layout) -ceq 'throttle me above gear me below cornerDelta me|brake reference below gear reference' } 3 'and puts one on the other side'

        # Strips among the curves, as older versions saved them, and a panel with nothing else
        Set-Layout (New-Stack 1 '600 300 400 120' 'throttle me + gear me / cornerDelta me', 'gear reference')
        Wait-Rects $p '600 284 448 174' 'older strips go out of the panel, and a panel with only a gear gives it to the one above'
        Wait-Until { (Get-Choices) -ceq 'Throttle above Corner Delta below Gear + Gear (Reference)' } 3 'the corner delta is above it and the gears are below'

        # Settings from before the list and the marker were live widgets: two layouts, and only the list has a place
        $c = Get-ConfigJson
        $c.General.reference = 'best'
        $c.General | Add-Member corner_flash_ms 1000
        $c.PSObject.Properties.Remove('Layout')
        $one = Get-LayoutJson (New-Stack 1 '600 300 400 120' 'throttle me', 'brake me') | ConvertFrom-Json
        $two = Get-LayoutJson (New-Stack 1 '700 100 240 120' 'speed me') | ConvertFrom-Json
        $c | Add-Member Layout @{ stacks = $one.stacks; open = 1; saved = @(@{ id = 1; name = 'One'; stacks = $one.stacks }, @{ id = 2; name = 'Two'; stacks = $two.stacks }) }
        $c | Add-Member CornerList @{ enabled = $true; window_pos_x = 40; window_pos_y = 600 } -Force
        $c | Add-Member CornerMarker @{ enabled = $true } -Force
        $old = $c | ConvertTo-Json -Depth 32
        Write-Config $old
        # First without a place for the copy of the old settings: they stay, and the window says so
        $n = @(Get-ChildItem $Work -Filter 'config.before-widgets*.json').Count
        $blocked = Join-Path $Work "config.before-widgets$(if ($n) { "-$($n + 1)" }).json.tmp"
        [void](New-Item -ItemType Directory $blocked)
        Load-Settings
        Wait-Until { (Get-Text 'notSaved') -clike "Your changes aren't being saved*config.before-widgets.json*" } 3 'without a copy of the old settings the window says that nothing is saved'
        Assert ((Read-Config) -ceq $old) 'and they are as they were'
        Remove-Item $blocked
        Load-Settings
        Wait-Text 'notSaved' '' 3
        $middle = [Math]::Floor(([Win]::Screen()[1] - 220) / 2)
        $list = '40 600 320 260'; $left = "0 $middle 220 220"; $right = "$([Win]::Screen()[0] - 220) $middle 220 220"
        Wait-Rects $p '600 300 400 240', $list, $left, $right 'the list and the marker are where they were'
        $all = '/cornerList/cornerMarkerLeft/cornerMarkerRight'
        Wait-Until { (Get-Layout) -ceq "throttle me|brake me$all" } 3 'and in the layout'
        $c = Get-ConfigJson
        Assert (-not $c.CornerList.enabled -and -not $c.CornerMarker.enabled) 'their switches are off now'
        $copies = @(Get-ChildItem $Work -Filter 'config.before-widgets*.json')
        Assert (@($copies | Where-Object { [IO.File]::ReadAllText($_.FullName) -ceq $old }).Count -eq 1) 'and the settings from before are in a copy'
        $saved = Get-SavedStacks
        $c.CornerList.window_pos_x = 90
        Write-Config ($c | ConvertTo-Json -Depth 32)
        Load-Settings
        Start-Sleep -Milliseconds 300
        Assert ((Get-SavedStacks) -ceq $saved -and "$(Get-Rects $p)".Contains($list) -and
            @(Select-String -Path $AppLog -SimpleMatch 'layout: converted the corner list and marker').Count -eq 2) 'widgets convert: the old settings are converted once they can be saved, and change nothing after that'
        Wait-Slots '0 4 5 6' 'floating widgets have slots of their own in VR'

        # From the palette with the mouse
        Skip-Time 1.5
        $before = Get-Part '600 300 400 240' 120 120
        Show-Elements '#new-cornerList', '#panel-11'
        Move-To $p '#new-cornerList' 2
        Move-To $p '#panel-11' 0 0 -4
        Move-To $p '#panel-11' 4 0 -4
        $in = '600 300 400 500'
        Wait-Rects $p $in, $left, $right 'the stack grows by the list, whose own window is gone'
        Wait-Until { (Get-Layout) -ceq 'throttle me|cornerList|brake me/cornerMarkerLeft/cornerMarkerRight' } 3 'widgets drag: a drop between two panels puts it there'
        Assert (@(Get-ChildItem $Work -Filter 'config.before-widgets*.json').Count -eq $copies.Count) 'saving again makes no other copy'
        $px = Get-Part $in 0 500
        $edges = 0..399 | Where-Object { ($px[250 * 400 + $_] -band 255) -gt 200 }
        Assert ($edges[0] -eq 40 -and $edges[-1] -eq 359 -and [Win]::CountDifferent((Get-Part $in 380 120), $before) -eq 0) "widgets between: the list has its own width, in the middle ($($edges[0]) to $($edges[-1])), and the panel below it looks as before"
        Wait-Slots '0 5 6' 'its slot is free'

        # The menu, whose marks say where a widget is
        Select-Path $p (Open-Menu $p $in 0) 'Live widgets', 'Corner Marker Right', 'Below this panel'
        $in = '600 300 400 720'
        Wait-Rects $p $in, $left 'the menu puts the marker below the panel'
        $is = Get-MenuText $p $in 0 'Live widgets', 'Corner Marker Right'
        Assert ($is -ceq 'Above this panel|Below this panel*-|Floating|Off') "which is marked there, and can't be chosen ($is)"
        Select-Path $p (Open-Menu $p $in 0) 'Live widgets', 'Corner Marker Left', 'Off'
        Wait-Rects $p @($in) 'the other one goes'
        Wait-Until { (Get-Layout) -ceq 'throttle me|cornerMarkerRight|cornerList|brake me' } 3 'widgets menu: it adds and removes live widgets'
        Wait-Slots '0' 'and one slot is left for all of it'

        # With only the right side of the marker, in the stack. All laps are the same.
        $dropped = @(Get-DroppedLaps).Count
        $sim.SetCornerPlan('1')
        Wait-Until { @(Get-DroppedLaps).Count -gt $dropped } 3 'the lap that it was in ends'
        Wait-Skipping { $sim.Corners().Finished -eq 1 } 14 'a lap was driven' 2
        Skip-Time 3
        Wait-Until { Select-String -Path $AppLog -Pattern '^corners: 3, at 2\.' -Quiet } 3 'it is the reference'
        $flashes = @(Select-String -Path $AppLog -Pattern '^marker: corner').Count
        $rings = @(Select-String -Path $AppLog -Pattern '^bell: ').Count
        Skip-Time 11.5
        $flashes = @(Select-String -Path $AppLog -Pattern '^marker: corner').Count - $flashes
        $rung = @(Select-String -Path $AppLog -Pattern '^bell: (low|high)' | Select-Object -Skip $rings | ForEach-Object { $_.Matches[0].Groups[1].Value })
        Assert ($flashes -ge 9 -and $rung.Count -eq $flashes -and "$rung" -clike '*low low high low low high*') "widgets bell: with only the right marker it rings once with each flash ($rung)"
        # The other two above all of that: 56 pixels, and 19 instead of 24, because the stack is narrower than 512
        foreach ($widget in 'cornerTime', 'referenceSide') { [void](Invoke-Page "send({ cmd: 'placeWidget', widget: '$widget', at: 'above', next: 11 })") }
        $five = '600 225 400 795'
        Wait-Rects $p $five 'corner time and Reference Side go above the first panel'
        Skip-To $sim 0.36
        Wait-Skipping { $at = $sim.Corners().Pct; $at -gt 0.35 -and $at -lt 0.4 } 14 'the car is before a corner to the right' 0.2
        for ($i = 0; $i -lt 20; $i++) {
            $px = Get-Part $five 0 795
            $marker = [Win]::Marker([Win]::Crop($px, 400, 90, 195, 220, 220), 220)
            if ($marker -cmatch '^green [1-9]') { break }
        }
        # As fast as the reference: gray, with the number at the left and the difference at the right
        $time = [Win]::Crop($px, 400, 100, 0, 200, 56)
        $ink = @(foreach ($part in @(8, 40), @(60, 190)) { @($part[0]..$part[1] | Where-Object { $x = $_; 10..45 | Where-Object { ($time[$_ * 200 + $x] -band 0xFFFFFF) -ne ($time[2 * 200 + 100] -band 0xFFFFFF) } }).Count })
        $time = '{0:x6}' -f ($time[2 * 200 + 100] -band 0xFFFFFF)
        $side = [Win]::Side([Win]::Crop($px, 400, 0, 56, 400, 30), 400, 30)
        Assert ($time -ceq '7d8591' -and $ink[0] -ge 2 -and $ink[1] -gt 20 -and $side -cmatch '^19, -?\d+, ') "corner time has the number and the difference of this corner, and Reference Side its line ($time, $ink, $side)"
        foreach ($widget in 'referenceSide', 'cornerTime') { [void](Invoke-Page "send({ cmd: 'removePanel', panel: state.stacks[0].panels.find(p => p.widget === '$widget').id })") }
        Wait-Rects $p @($in) 'without them the others are where they were'
        $bars = "$(34, 63, 92 | ForEach-Object { '{0:x6}' -f ($px[(415 + $_) * 400 + 40 + 111] -band 0xFFFFFF) })"
        $times = (Select-String -Path $AppLog -Pattern '^corner list: 1: ' | Select-Object -Last 1).Line
        # The best times can be from the laps before, so their bars are gray or green
        Assert ($bars -cmatch '^((3e444e|14843c) ?){3}$' -and $times -cmatch ': 1: 3\.(4[89]|5[0-2]) [\d.]+ [\d.]+ 3\.(4[89]|5[0-2])$' -and [int]($marker -split ' ')[1] -gt 120) "widgets contents: in a stack all five show what they should, the list its bars and the marker its number and gear ($bars, $times, $marker)"

        # Out again
        Select-Path $p (Open-Menu $p $in 0) 'Live widgets', 'Corner Marker Right', 'Floating'
        $in = '600 300 400 500'
        Wait-Rects $p $in, $right 'the marker has a window of its own again'
        Wait-Text 'move' 'Done moving' 3
        Wait-Until { (Get-Layout) -ceq 'throttle me|cornerList|brake me/cornerMarkerRight' } 3 'widgets float: it is where a new one goes, and Move & resize is on'
        Wait-Slots '0 6' 'it has its slot in VR'
        $slot = [VrSlot]::Showing()[1]
        Assert ([Math]::Abs($slot.X - 0.45) -lt 0.001 -and [Math]::Abs($slot.Width - 0.22) -lt 0.001) "widgets vr: to the right of the stacks, as large as it was in the stack ($($slot.X), $($slot.Width) m)"
        Switch-Move 'Move & resize'

        # Only the stack with panels is zoomed, and nothing of that shows in VR, also with a strip
        Add-Metrics 11 'stripAbove' 'gear me'
        Wait-Rects $p '600 284 448 516', $right 'with a strip'
        function Get-Sizes { return @([VrSlot]::Showing() | ForEach-Object { '{0}:{1:0.0000} {2:0.0000} {3:0.0000} {4:0.0000}' -f $_.Index, $_.X, $_.Y, $_.Width, $_.Height }) -join '; ' }
        Start-Sleep -Milliseconds 200
        $sizes = Get-Sizes
        foreach ($zoom in @('25', 112, 129), @('200', 896, 1020)) {
            Set-Control 'zoomScreen' $zoom[0]
            Wait-Until { $all = @(Get-Rects $p); $all.Count -eq 2 -and $all -ccontains $right -and "$($all -join '; ') ".Contains(" $($zoom[1]) $($zoom[2])") } 3 "at $($zoom[0])% the stack has another size, and the floating widget not"
            Start-Sleep -Milliseconds 200
            Assert ((Get-Sizes) -ceq $sizes) "widgets zoom: in VR everything stays at $($zoom[0])% ($sizes)"
        }
        Set-Control 'zoomScreen' '100'

        # Each layout has its own
        Click-Control 'layout-2'
        Wait-Rects $p '700 100 240 120', $list, $left, $right 'widgets layouts: the other one still has them all'
        $id = (Get-Stack 2).panels[0].id
        Click-Control "remove-$id"
        Wait-Rects $p '700 100 240 120', $left, $right 'without the list'
        Wait-Undo $true 'which can be undone'
        Click-Control 'undoLayout'
        Wait-Rects $p '700 100 240 120', $list, $left, $right 'widgets undo: it comes back where it was'
        Click-Control 'layout-1'
        Wait-Rects $p '600 284 448 516', $right 'and the first layout is as it was'
        Assert-Relay $relay
        Exit-App $p

        # iRacing's layer still holds the shared memory of a version with eight slots
        Set-Layout (New-Stack 1 '600 300 400 120' 'throttle me'), (New-Stack 2 '40 500 512 24' 'referenceSide 512 24'), (New-Stack 3 '40 600 200 56' 'cornerTime 200 56'), (New-Stack 4 '40 700 320 260' 'cornerList 320 260')
        $old = [IO.MemoryMappedFiles.MemoryMappedFile]::CreateNew('Local\SlideGuideOverlaysVR', 8192)
        $p = Start-App
        Wait-Rects $p '600 300 400 120', '40 500 512 24', '40 600 200 56', '40 700 320 260' 'all show on screen'
        Wait-Text 'listNote' 'Restart iRacing to see the corner time in VR' 3
        Wait-Slots '0 4 7' 'widgets restart: after an update only the newest slot is missing, and the window says so'
        Exit-App $p
    }
    finally { if ($sim) { $sim.Dispose() }; if ($old) { $old.Dispose() }; $relay.Dispose() }
}

# The open file dialogs, and the question whether to replace a file
function Get-Pickers($p) { return @([Win]::Find($p.Id, '#32770') | Where-Object { [Win]::IsWindowVisible($_) }) }

# Opens a file dialog with a button of the page
function Open-Picker($p, [string]$button) {
    Click-Control $button
    Wait-Until { (Get-Pickers $p).Count -eq 1 } 10 "$button opens the file picker"
    return (Get-Pickers $p)[0]
}

function Push-Button($dialog, [int]$id) { [void][Win]::PostMessage($dialog, 0x0111, [IntPtr]$id, [IntPtr]::Zero) }  # 1: Open or Save, 2: Cancel

function Select-File($p, [string]$path, [string]$button) {
    $picker = Open-Picker $p $button
    Wait-Until { [Win]::TypeFile($picker, $path) } 10 'a file can be typed in'
    Push-Button $picker 1
    Wait-Until { (Get-Pickers $p).Count -eq 0 } 5 'the button closes the picker'
}

function Test-Import {
    function Click([string]$js) { [void](Invoke-Page "document.$js.click()") }
    function Get-LapList { return Invoke-Page "[...document.querySelectorAll('#importLaps li')].map(l => l.textContent).join('|')" }
    $saved = Join-Path $Laps 'smoke_ring__smokecar_gt3.saved.lap'
    $ibt = Join-Path $RunDir 'smoke file.ibt'
    $bad = Join-Path $RunDir 'bad.ibt'
    [Ibt]::Write($ibt)
    [IO.File]::WriteAllText($bad, 'not telemetry')
    Write-Config "{`"General`":{$LapsSetting}}"
    $p = Start-App
    Wait-Page
    $script:flip = [bool]$ForceFail
    Assert ((Invoke-Page "document.getElementById('import').hidden") -eq $true) 'nothing is imported to begin with'
    Assert ((Get-Text 'importLap') -ceq 'Import iRacing IBT') 'there is a button for .ibt files'
    Assert ((Get-Text 'importGarage61') -ceq 'Import Garage61 CSV') 'and one for Garage 61 files'

    $picker = Open-Picker $p 'importLap'
    Click "getElementById('importLap')"
    Start-Sleep -Milliseconds 500
    Assert ((Get-Pickers $p).Count -eq 1) 'a second click opens no second picker'
    Push-Button $picker 2
    Wait-Until { (Get-Pickers $p).Count -eq 0 } 5 'Cancel closes the picker'
    Assert ((Invoke-Page "document.getElementById('import').hidden") -eq $true) 'and imports nothing'

    Select-File $p $ibt 'importLap'
    Wait-Until { (Get-LapList) -ceq 'Lap 120.000Use|Lap 219.000fastestUse' } 5 'the window lists the laps in the file'
    Assert ((Get-Text 'importFile') -ceq "smokecar gt3 $([char]0xb7) smoke ring $([char]0xb7) File Driver") 'with the car, track and driver'
    Assert (-not (Test-Path $saved)) 'no lap is saved yet'
    Set-Choice 'preset' 'All-time optimum (none yet)'
    Wait-Until { (Get-Setting 'General' 'reference') -ceq 'optimum' } 3 'another preset is chosen'
    Click "querySelectorAll('#importLaps button')[1]"
    Wait-Text 'importStatus' 'Lap 2 is now the reference lap for this track and car' 3
    Assert (Test-Path $saved) "the lap is saved for the file's track and car, without iRacing"
    Assert ("$(Get-ChildItem $Laps | ForEach-Object { $_.Name })" -ceq (Split-Path $saved -Leaf)) 'and nothing else is'
    Wait-Until { (Get-Setting 'General' 'reference') -ceq 'saved' -and (Get-Value 'preset') -ceq '{"preset":"saved"}' } 3 'and the saved lap is chosen'

    Select-File $p $bad 'importLap'
    Wait-Text 'importStatus' "This isn't an iRacing telemetry file, or it is damaged" 5
    Assert ((Get-LapList) -eq '') 'a bad file has no laps'
    Click "getElementById('importClose')"
    Wait-Until { (Invoke-Page "document.getElementById('import').hidden") -eq $true } 3 'Close hides the import'

    # A Garage 61 file: saved for the session's track and car
    function Test-Use([string]$text, [bool]$enabled) {
        return (Invoke-Page "[...document.querySelectorAll('#importLaps button')].map(b => b.textContent + ' ' + !b.disabled).join('|')") -ceq "$text $($enabled.ToString().ToLower())"
    }
    $dot = [char]0xb7
    $driver = "J$([char]0xf6)rg Smoke"
    $car = "Smoke C$([char]0xe4)r GT3"
    $csvSaved = Join-Path $Laps 'smoke_track__smokecar_gt3.saved.lap'
    $csv = Join-Path $RunDir "Garage 61 - $driver - $car - Smoke Track (Full Course) - 00.20.000 - 01ABCDEFGHJKMNPQRSTVWXYZ00.csv"
    $other = Join-Path $RunDir "Garage 61 - Other Driver - $car - Smoke Track (Short) - 00.20.017 - 01ABCDEFGHJKMNPQRSTVWXYZ01.csv"
    [Garage61]::Write($csv)
    [Garage61]::Write($other)
    Select-File $p $csv 'importGarage61'
    Wait-Until { (Get-LapList) -ceq 'Lap 120.000fastestUse' } 5 'the window lists the lap in a Garage 61 file'
    Assert ((Get-Text 'importFile') -ceq $driver) 'with the driver'
    Assert ((Get-Text 'importNames') -ceq "File: Smoke Track (Full Course) $dot $car") 'and the track and car from its name'
    Assert ((Get-Text 'importStatus') -ceq 'Join a session with this track and car to use the lap.') 'it says that a session is needed'
    Assert (Test-Use 'Use' $false) 'and Use is disabled without one'
    $help = 'Use a lap as the reference lap for this track and car. It replaces a lap saved earlier.'
    $sim = New-Object FakeSim
    try {
        Wait-Until { Test-Use 'Use' $true } 20 'Use works once there is a session'
        Assert ((Get-Text 'importSession') -ceq "Session: Smoke Track (Full Course) $dot $car") "the session's track and car are shown"
        Assert ((Get-Text 'importStatus') -ceq $help) 'and there is no warning'
        Set-Choice 'preset' 'Session optimum (none yet)'
        Wait-Until { (Get-Setting 'General' 'reference') -ceq 'sessionOptimum' } 3 'another preset is chosen again'
        [void](Invoke-Page "send({ cmd: 'useImported', import: state.import.id, lap: 0, session: 'other__car' }); send({ cmd: 'useImported', import: state.import.id, lap: 0 })")
        Wait-Until { @(Select-String -Path $AppLog -SimpleMatch "Ignored a lap for a session that isn't the current one").Count -eq 2 } 3 'a command for another session, or none, is ignored and logged'
        Assert (-not (Test-Path $csvSaved)) 'and saves nothing'
        Assert ((Get-Setting 'General' 'reference') -ceq 'sessionOptimum') 'and leaves the choice alone'
        Click "querySelector('#importLaps button')"
        Wait-Text 'importStatus' 'Lap 1 is now the reference lap for this track and car' 3
        Assert (Test-Path $csvSaved) "the lap is saved for the session's track and car"
        Wait-Text 'reference' "Reference lap: $driver 20.0" 3
        Assert ((Get-Setting 'General' 'reference') -ceq 'saved') 'and is chosen'
        Log 'suite import-presets: ok'

        Select-File $p $other 'importGarage61'
        Wait-Text 'importStatus' 'This lap looks like it is from another track.' 5
        Assert (Test-Use 'Use anyway' $true) 'a lap from another track can still be used'
        Click "querySelector('#importLaps button')"
        Wait-Text 'importStatus' 'Lap 1 is now the reference lap for this track and car' 3
        Wait-Text 'reference' 'Reference lap: Other Driver 20.0' 3
    }
    finally { $sim.Dispose() }
    Wait-Until { Test-Use 'Use' $false } 20 'Use is disabled again after the session'
    Click "getElementById('importClose')"

    # The settings are still found where they were, and the app can end with the picker open
    Click "getElementById('mine')"
    Wait-Until { (Get-Enabled $Mine) -eq $false } 3 'settings are still saved in the same folder'
    [void](Open-Picker $p 'importLap')
    Exit-App $p

    $f = [IO.File]::ReadAllBytes($saved)
    Assert ([Math]::Abs([BitConverter]::ToSingle($f, 8) - 19) -lt 0.001) 'the saved lap has its time'
}

# Recording sessions
function Test-Coach {
    $clock = [Diagnostics.Stopwatch]::StartNew()
    $other = Join-Path $RunDir "other $([char]0xf6)"
    New-Item -ItemType Directory -Path $other | Out-Null
    function Get-Sessions([string]$folder = $Sessions) { return @(Get-ChildItem $folder -Filter '*.sgsession' -ErrorAction SilentlyContinue) }
    # The samples in a file of FakeSim's session. The app has it open.
    function Get-Samples($file) {
        $f = New-Object IO.FileStream($file.FullName, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]'ReadWrite, Delete')
        try { $bytes = New-Object byte[] $f.Length; [void]$f.Read($bytes, 0, $bytes.Length) } finally { $f.Dispose() }
        if ([Text.Encoding]::ASCII.GetString($bytes, 0, 4) -cne 'SGS1' -or [BitConverter]::ToInt32($bytes, 4) -ne 1) { throw "$file isn't of session 1" }
        $at = 28
        foreach ($i in 1..4) { $at += 1 + $bytes[$at] }  # the names
        if (($bytes.Length - $at) % 28) { throw "$file has part of a sample" }
        return ($bytes.Length - $at) / 28
    }
    Write-Config "{`"General`":{$LapsSetting}}"
    $sim = New-Object FakeSim
    try {
        $p = Start-App
        Wait-Text 'status' 'On track' 20
        $script:flip = [bool]$ForceFail
        $sim.SetLapping($true)
        Assert ((Invoke-Page "document.getElementById('recordSessions').checked") -eq $false) 'nothing is recorded to begin with'
        Assert ((Get-Text 'sessionsFolder') -ceq $Sessions) 'the folder is shown'
        Assert ((Get-Value 'sessionsMaxGb') -ceq '2') 'the limit is 2 GB'
        Skip-Time 1
        Click-Control 'recordSessions'
        Wait-Until { (Get-Setting 'General' 'record_sessions') -eq $true } 3 'the switch is saved'
        Assert (-not (Test-Path $Sessions)) 'there was no file before'
        Skip-Time 5
        Wait-Until { (Get-Sessions).Count -eq 1 } 5 'then there is a file'
        Assert ((Get-Sessions)[0].Name -cmatch '^\d{4}-\d\d-\d\d_\d\d-\d\d-\d\d__smoke_track__smokecar_gt3\.sgsession$') "named by the time, track and car ($((Get-Sessions)[0].Name))"
        Exit-App $p
        $first = Get-Samples (Get-Sessions)[0]
        Assert ($first -ge 295) "with the samples of that time ($first)"

        # iRacing goes on while the app restarts
        $p = Start-App
        Wait-Text 'status' 'On track' 20
        Assert ((Invoke-Page "document.getElementById('recordSessions').checked") -eq $true) 'it still records after a restart'
        Skip-Time 5
        Wait-Until { (Get-Samples (Get-Sessions)[0]) -ge $first + 295 } 5 'the session goes on in the same file'
        Assert ((Get-Sessions).Count -eq 1) 'which is still the only one'

        Set-Choice 'sessionsMaxGb' '20 GB'
        Wait-Until { (Get-Setting 'General' 'sessions_max_gb') -eq 20 } 3 'another limit is saved'
        Set-Choice 'sessionsMaxGb' 'No limit'
        Wait-Until { (Get-Setting 'General' 'sessions_max_gb') -eq 0 } 3 'also none'
        $picker = Open-Picker $p 'sessionsPick'
        Wait-Until { [Win]::TypeFile($picker, $other) } 10 'a folder can be typed in'
        Push-Button $picker 1
        Wait-Until { [Win]::TypedFile($picker) -cne $other } 5 'the button first goes to the folder'
        Push-Button $picker 1
        Wait-Until { (Get-Pickers $p).Count -eq 0 } 5 'and then chooses it'
        Wait-Until { (Get-Setting 'General' 'sessions_folder') -ceq $other } 3 'another folder is saved'
        Wait-Text 'sessionsFolder' $other 3
        Skip-Time 1
        Wait-Until { (Get-Sessions $other).Count -eq 1 } 5 'and gets the next file'
        Assert ((Get-Sessions).Count -eq 1) 'the first one stays where it was'
        Assert ((Invoke-Page "document.getElementById('import').hidden") -eq $true) 'a folder is no lap to import'
        Click-Control 'recordSessions'
        Wait-Until { (Get-Setting 'General' 'record_sessions') -eq $false } 3 'the switch can be turned off'
        Exit-App $p
        Log "after $([int]$clock.Elapsed.TotalSeconds) s"
    }
    finally { $sim.Dispose() }
}

# Never clicks the button: the scripts it starts ask for administrator rights
function Test-VrLayer {
    $key = Get-Item 'HKLM:\SOFTWARE\Khronos\OpenXR\1\ApiLayers\Implicit' -ErrorAction SilentlyContinue
    $registered = [bool]($key | ForEach-Object { $_.Property } | Where-Object {
        $_ -like '*XR_APILAYER_slideguide_overlay.json' -and $key.GetValueKind($_) -eq 'DWord' -and $key.GetValue($_) -eq 0 -and (Test-Path -LiteralPath $_ -PathType Leaf) })
    Log "registered on this PC: $registered"
    # Text, button, whether the button and the switch are disabled, and whether the switch is on
    $row = "(() => { const b = document.getElementById('vrLayerSet'), v = document.getElementById('vr'); return [document.getElementById('vrLayer').textContent, b.textContent, b.disabled, v.disabled, v.checked].join('|'); })()"

    Write-Config "{`"$Mine`":{`"enabled`":true,`"vr_enabled`":true}}"
    $p = Start-App @{ SLIDE_GUIDE_TEST_VR_LAYER = 'real' }
    Wait-Page
    $script:flip = [bool]$ForceFail
    $want = if ($registered) { 'VR support: installed|Remove|false|false|true' } else { 'VR support: not installed|Install|false|true|true' }
    $got = Invoke-Page $row
    Assert ($got -ceq $want) "the row matches the registration ($got)"

    # The app sends only changes, so what is set here stays
    foreach ($case in @(
        @('true', 'idle', 'VR support: installed|Remove|false|false|true'),
        @('false', 'idle', 'VR support: not installed|Install|false|true|true'),
        @('true', 'running', 'VR support: waiting for Windows...|Remove|true|false|true'),
        @('false', 'running', 'VR support: waiting for Windows...|Install|true|true|true'),
        @('true', 'unchanged', 'VR support: not changed|Remove|false|false|true'),
        @('false', 'unchanged', 'VR support: not changed|Install|false|true|true'),
        @('true', 'restart', 'VR support: installed, restart iRacing|Remove|false|false|true'),
        @('false', 'restart', 'VR support: not installed, restart iRacing|Install|false|true|true'))) {
        $installed, $status, $want = $case
        $got = Invoke-Page "state = { ...state, vrLayer: { installed: $installed, status: '$status' } }; render(); $row"
        Assert ($got -ceq $want) "installed=$installed, $status shows '$want' ($got)"
    }

    [void](Invoke-Page "chrome.webview.postMessage({ cmd: 'vrLayer' })")
    Wait-Until { Select-String -Path $AppLog -SimpleMatch 'Ignored an invalid window command: {"cmd":"vrLayer"}' -Quiet } 3 'a command without install is ignored'
    Assert ((Get-Setting $Mine 'vr_enabled') -eq $true) 'and VR stays on in the settings'
    Exit-App $p

    # Without the layer nothing is drawn for VR
    foreach ($layer in '1', '0') {
        $p = Start-App @{ SLIDE_GUIDE_TEST_VR_LAYER = $layer }
        Wait-Page
        Assert ((Invoke-Page 'state.vrLayer.installed') -eq ($layer -eq '1')) "the layer counts as registered: $layer"
        Switch-Move 'Done moving'
        Wait-Until { (Get-VisibleOverlays $p).Count -eq 1 } 5 'the panel shows on the monitor'
        Start-Sleep -Milliseconds 1000
        Assert ([VrSlot]::Showing().Count -eq [int]$layer) "and in $layer VR slots"
        Assert ([bool](Select-String -Path $AppLog -SimpleMatch 'VR slot 0: image' -Quiet) -eq ($layer -eq '1')) 'an image for VR is made only with the layer'
        Assert ((Invoke-Page 'state.vr') -eq $true) 'the switch keeps its value'
        Exit-App $p
    }
}

# The slots of the shared memory that show a stack: "slot:x y z"
function Get-VrPlaces {
    return @([VrSlot]::Showing() | ForEach-Object { [string]::Format([Globalization.CultureInfo]::InvariantCulture, '{0}:{1:0.00} {2:0.00} {3:0.00}', $_.Index, $_.X, $_.Y, $_.Z) }) -join '; '
}

function Wait-VrPlaces([string]$want, [string]$text) {
    Wait-Until { $script:places = Get-VrPlaces; $script:places -ceq $want } 5 "$text ($want)"
}

# Only which slots show
function Wait-Slots([string]$want, [string]$text) { Wait-Until { "$([VrSlot]::Showing() | ForEach-Object { $_.Index })" -ceq $want } 3 "$text ($want)" }

# Which picture is in each slot
function Get-VrTextures { return @([VrSlot]::Showing() | ForEach-Object { "$($_.Index):$($_.Generation) $($_.Texture)" }) }

# Every stack in VR has a slot of its own, and the keys move only the selected one
function Test-VrStacks {
    $rects = '100 100 240 120', '500 100 240 120', '900 100 240 120'
    $select = 5; $right = 101; $up = 102  # Hotkey ids in main.cpp
    function Send-Key([int]$id) { [Win]::PostHotkey((Get-VisibleOverlays $p)[0], $id) }
    # The left border, halfway up, where the outline of the selected stack is thicker than the usual one
    function Get-Marked {
        $marked = foreach ($rect in Get-Rects $p) {
            $x, $y, $w, $h = $rect -split ' ' | ForEach-Object { [int]$_ }
            $pixel = [Win]::Capture((Get-Overlay $p $rect))[[int]($h / 2) * $w + 4]
            if (($pixel -shr 16 -band 255) -gt 200 -and ($pixel -shr 8 -band 255) -in 90..170 -and ($pixel -band 255) -lt 60) { $rect }
        }
        return @($marked) -join '; '
    }

    Write-Config "{`"General`":{$LapsSetting},`"$Mine`":{`"enabled`":true,`"vr_enabled`":true,`"background_col`":[0,0,0,1]}}"
    $p = Start-App
    Wait-Page
    $script:flip = [bool]$ForceFail
    Switch-Move 'Done moving'
    Wait-Until { "$([VrSlot]::Showing() | ForEach-Object { $_.Index })" -ceq '0' } 5 'without a saved layout one stack shows in VR'

    $stacks = foreach ($i in 0..2) {
        $s = New-Stack ($i + 1) $rects[$i] 'speed me'
        $s.vr_pos_x = -0.4 + 0.4 * $i; $s.vr_pos_y = -0.1 * ($i + 1); $s.vr_pos_z = -0.5 - 0.1 * $i
        $s
    }
    Set-Layout $stacks
    Wait-Rects $p $rects 'three stacks show'
    Wait-VrPlaces '0:-0.40 -0.10 -0.50; 1:0.00 -0.20 -0.60; 2:0.40 -0.30 -0.70' 'each has a slot with its own place'
    $slots = [VrSlot]::Showing()
    Assert (@($slots | ForEach-Object { $_.Texture } | Sort-Object -Unique).Count -eq 3) "and its own texture ($($slots[0].Texture)...)"
    Start-Sleep -Milliseconds 1500
    $later = [VrSlot]::Showing()
    Assert ($later.Count -eq 3) 'they stay fresh'
    foreach ($i in 0..2) { Assert ($later[$i].Frame -gt $slots[$i].Frame + 10) "slot $i gets new frames ($($later[$i].Frame - $slots[$i].Frame) in 1.5 s)" }

    # Their images don't depend on the windows of 240 x 120, and their text has its own size
    function Get-VrImages { return "$([VrSlot]::Showing() | ForEach-Object { "$($_.TexWidth)x$($_.TexHeight)" })" }
    Assert ((Get-VrImages) -ceq '1000x500 1000x500 1000x500') "each image has 2500 pixels per meter ($(Get-VrImages))"
    Set-Control 'textScreen' '300'
    Set-Control 'textVr' '200'
    Wait-Until { Select-String -Path $AppLog -SimpleMatch 'VR slot 0: image 1000x500, text 32.0 px' -Quiet } 3 'the text in VR follows its slider'
    Set-Control 'zoomScreen' '50'
    Set-Control 'zoomVr' '50'
    Wait-Until { (Get-VrImages) -ceq '500x250 500x250 500x250' } 3 'the zoom in VR makes the images smaller'
    Wait-Until { Select-String -Path $AppLog -SimpleMatch 'VR slot 0: image 500x250, text 32.0 px' -Quiet } 3 'and leaves the text as it is'
    foreach ($id in 'textScreen', 'textVr', 'zoomScreen', 'zoomVr') { Set-Control $id '100' }
    Wait-Until { (Get-VrImages) -ceq '1000x500 1000x500 1000x500' } 3 'and back'
    Wait-Rects $p $rects 'on screen too'

    # The arrow keys move the first stack until another one is selected
    $saved = Read-Config
    Wait-Until { (Get-Marked) -ceq $rects[0] } 2 'the first stack is marked'
    Send-Key $right
    Wait-VrPlaces '0:-0.39 -0.10 -0.50; 1:0.00 -0.20 -0.60; 2:0.40 -0.30 -0.70' 'an arrow key moves the first stack only'
    [Win]::PressCtrlShift(0x4E)  # the real ctrl-shift-n
    Wait-Until { (Get-Marked) -ceq $rects[1] } 2 'the select key marks the second'
    Send-Key $right
    Wait-VrPlaces '0:-0.39 -0.10 -0.50; 1:0.01 -0.20 -0.60; 2:0.40 -0.30 -0.70' 'then it moves the second'
    Send-Key $select
    Send-Key $right
    Wait-VrPlaces '0:-0.39 -0.10 -0.50; 1:0.01 -0.20 -0.60; 2:0.41 -0.30 -0.70' 'then the third'
    Send-Key $select
    Send-Key $up
    Wait-VrPlaces '0:-0.39 -0.09 -0.50; 1:0.01 -0.20 -0.60; 2:0.41 -0.30 -0.70' 'and then the first again'
    [Win]::ClickIn((Get-Overlay $p $rects[2]), 120, 60)
    Wait-Until { (Get-Marked) -ceq $rects[2] } 2 'a click marks the third'
    Send-Key $up
    Wait-VrPlaces '0:-0.39 -0.09 -0.50; 1:0.01 -0.20 -0.60; 2:0.41 -0.29 -0.70' 'and the arrow keys move it'
    Assert ((Read-Config) -ceq $saved) 'nothing is saved yet'
    # As the latency log is, every 30 s on track. The nudges aren't in config.json yet.
    Add-Content -Path (Join-Path $Work 'telemetry-latency.log') -Value 'team: smoke'
    Start-Sleep -Milliseconds 1000
    Wait-VrPlaces '0:-0.39 -0.09 -0.50; 1:0.01 -0.20 -0.60; 2:0.41 -0.29 -0.70' 'another file written in the settings folder moves nothing back'

    # Without iRacing the overlays hide outside of this mode
    Switch-Move 'Move & resize'
    Wait-VrPlaces '' 'leaving the mode hides them'
    Wait-Until { "$(1..3 | ForEach-Object { $s = Get-Stack $_; '{0:0.00}/{1:0.00}' -f $s.vr_pos_x, $s.vr_pos_y })" -ceq '-0.39/-0.09 0.01/-0.20 0.41/-0.29' } 3 'and saves the three places'
    Switch-Move 'Done moving'
    $all = '0:-0.39 -0.09 -0.50; 1:0.01 -0.20 -0.60; 2:0.41 -0.29 -0.70'
    Wait-VrPlaces $all 'they return to the same slots and places'

    Switch-Vr
    Wait-VrPlaces '' 'turning VR off hides all'
    Wait-Rects $p $rects 'but not on the desktop'
    Switch-Vr
    Wait-VrPlaces $all 'and on shows them again'

    # Removing the selected one in the middle
    Send-Key $select
    Send-Key $select
    Wait-Until { (Get-Marked) -ceq $rects[1] } 2 'the second stack is marked'
    $before = Get-VrTextures
    Click-Control 'remove-21'
    Wait-VrPlaces '0:-0.39 -0.09 -0.50; 2:0.41 -0.29 -0.70' 'removing it hides only its slot'
    Assert (((Get-VrTextures) -join '; ') -ceq "$($before[0]); $($before[2])") 'the others keep their textures'
    Wait-Until { (Get-Marked) -ceq $rects[0] } 2 'the first stack is marked'

    # A new stack takes the free slot, is selected, and never reuses an old texture's name
    Click-Control 'addStack'
    Wait-Until { [VrSlot]::Showing().Count -eq 3 } 5 'a new stack shows in VR'
    $new = [VrSlot]::Showing()[1]
    Assert ($new.Index -eq 1 -and $new.Generation -gt [int]($before[1] -split '[: ]')[1]) "in the free slot, with a new texture ($($new.Texture))"
    $was = $new.X
    Send-Key $right
    Wait-Until { [Math]::Abs([VrSlot]::Showing()[1].X - $was - 0.01) -lt 0.001 } 3 'the arrow keys move the new one'
    Assert ((Get-VrPlaces) -clike '0:-0.39 -0.09 -0.50; 1:*; 2:0.41 -0.29 -0.70') 'and only that one'

    # The stack in slot 0 goes first: the others stay where they are
    $id = (Get-Setting 'Layout' 'stacks' | ForEach-Object { $_ } | Select-Object -Last 1).panels[0].id
    Click-Control 'remove-11'
    Wait-Until { "$([VrSlot]::Showing() | ForEach-Object { $_.Index })" -ceq '1 2' } 5 'removing the first stack leaves slots 1 and 2'
    Wait-Until { (Invoke-Page "!!document.getElementById('remove-$id') && !document.getElementById('remove-11')") -eq $true } 3 'and the page shows that'
    Click-Control "remove-$id"
    Wait-VrPlaces '2:0.41 -0.29 -0.70' 'then the new one'
    Wait-Until { (Get-Rects $p) -ceq $rects[2] } 3 'one stack is left'
    Start-Sleep -Milliseconds 500
    Assert ((Get-Marked) -ceq '') 'which needs no mark'
    Send-Key $right
    Wait-VrPlaces '2:0.42 -0.29 -0.70' 'and the arrow keys move it'
    Assert (Test-Disabled 'remove-31') "its only panel can't be removed"

    # A stack changes from panels to a widget and back
    Set-Layout (New-Stack 1 $rects[0] 'speed me', 'brake me'), (New-Stack 2 $rects[1] 'throttle me', 'cornerMarkerRight 220 220')
    Wait-Slots '0 1' 'two stacks with panels'
    Click-Control 'remove-21'
    Wait-Slots '0 6' 'without its panel a stack has the slot of its widget'
    [void](Invoke-Page "send({ cmd: 'placePanel', panel: 12, at: 'above', next: 22 })")
    Wait-Slots '0 1' 'and with a panel again one for stacks'
    Exit-App $p
}

# The zoom changes what shows, on screen and in VR, but nothing that is saved about the stacks
function Test-Zoom {
    $screen = [Win]::Screen()
    # The window of a stack at a zoom. rect: its saved row; top: of its first panel, from that row
    function Get-Zoomed([string]$rect, [int]$rows, [int]$top, [int]$percent) {
        function Round([double]$v) { return [int][Math]::Round($v, [MidpointRounding]::AwayFromZero) }
        $x, $y, $w, $h = $rect -split ' ' | ForEach-Object { [int]$_ }
        $rowH = Round ($h * $percent / 100)
        $left = Round ($screen[0] / 2 + ($x - $screen[0] / 2) * $percent / 100)
        $rowTop = Round ($screen[1] / 2 + ($y - $screen[1] / 2) * $percent / 100)
        return "$left $($rowTop + $top * $rowH) $(Round ($w * $percent / 100)) $($rows * $rowH)"
    }
    # All three. first: the saved row of the first one
    function Get-All([string]$first, [int]$percent) { return (Get-Zoomed $first 2 0 $percent), (Get-Zoomed '544 203 240 121' 1 0 $percent), (Get-Zoomed '901 157 240 121' 1 2 $percent) }
    function Get-Texts { return @(1..3 | ForEach-Object { Get-StackText $_ }) -join "`n" }
    function Get-Zooms { return Invoke-Page "state.zoomScreen + ' ' + state.zoomVr" }
    function Wait-Zooms([string]$want, [string]$text) { Wait-Until { (Get-Zooms) -ceq $want } 5 "$text ($want)" }
    # "slot:x y z width height"
    function Get-VrSizes { return @([VrSlot]::Showing() | ForEach-Object { [string]::Format([Globalization.CultureInfo]::InvariantCulture, '{0}:{1:0.000} {2:0.000} {3:0.000} {4:0.000} {5:0.000}', $_.Index, $_.X, $_.Y, $_.Z, $_.Width, $_.Height) }) -join '; ' }
    $plus = 0xBB; $minus = 0xBD; $add = 0x6B; $subtract = 0x6D  # VK_OEM_PLUS...

    Write-Config "{`"General`":{$LapsSetting},`"$Mine`":{`"enabled`":true,`"vr_enabled`":true}}"
    $p = Start-App
    Wait-Page
    $script:flip = [bool]$ForceFail
    # Two that touch, and one whose anchor row is above its only panel
    $stacks = (New-Stack 1 '301 203 243 121' 'slip me', 'speed me'), (New-Stack 2 '544 203 240 121' 'brake me'), (New-Stack 3 '901 157 240 121' 'g me' 2)
    $stacks[1].vr_pos_x = 0.4; $stacks[1].vr_pos_y = -0.05; $stacks[1].vr_pos_z = -0.7; $stacks[1].vr_width = 0.24  # its height follows its shape
    Set-Layout $stacks
    Switch-Move 'Done moving'
    Wait-Rects $p (Get-All '301 203 243 121' 100) 'three stacks show'
    Assert ((Get-Zooms) -ceq '100 100') 'without a zoom'

    # The text has a size of its own. At 100% it ends above line 36, at 200% most of it is below.
    function Get-LargeText { return [Win]::CountText([Win]::Capture((Get-Overlay $p '544 203 240 121')), 240, 36, 56) }
    $small = Get-LargeText
    Set-Control 'textScreen' '200'
    Wait-Until { (Get-Setting 'General' 'text_screen') -eq 200 } 3 'the slider saves the text size'
    $texts = Get-Texts  # in the app's own words, since it has saved them
    Wait-Until { (Get-LargeText) -gt $small + 150 } 3 "the text is larger ($small pixels before)"
    Wait-Rects $p (Get-All '301 203 243 121' 100) 'and the stacks are not'
    Set-Control 'textScreenValue' '100'
    Wait-Until { [Math]::Abs((Get-LargeText) - $small) -lt 100 } 3 'and back'
    Set-Control 'textVrValue' '999'
    Wait-Until { (Get-Setting 'General' 'text_vr') -eq 300 } 3 'a typed one that is too high becomes the highest'
    Set-Control 'textVrValue' '149.6'
    Wait-Until { (Get-Setting 'General' 'text_vr') -eq 150 -and (Get-Setting 'General' 'text_screen') -eq 100 } 3 'and one with decimals is rounded'
    Send-Ignored "{ cmd: 'textSize', where: 'vr', value: 49 }" 'a text size that is too small'
    Assert ((Get-Texts) -ceq $texts -and (Get-Zooms) -ceq '100 100') 'nothing about the stacks or the zoom has changed'

    # The title is between the gray lines, and too dark to count at 30%: a capture is the panel on black
    function Get-TitleText { return [Win]::CountText([Win]::Capture((Get-Overlay $p '544 203 240 121')), 240, 8, 28) }
    Assert ((Get-TitleText) -gt 50) 'the panel has a title'
    Click-Control 'showText'
    Wait-Until { (Get-Setting $Mine 'show_text') -eq $false -and (Get-TitleText) -eq 0 } 3 'the switch hides it'
    Click-Control 'showText'
    Wait-Until { (Get-Setting $Mine 'show_text') -eq $true -and (Get-TitleText) -gt 50 } 3 'and shows it again'
    Set-Control 'opacity' '30'
    Wait-Until { (Get-Setting 'General' 'opacity') -eq 30 -and (Get-TitleText) -eq 0 } 3 'the panels fade with their opacity'
    Set-Control 'opacityValue' '1'
    Wait-Until { (Get-Setting 'General' 'opacity') -eq 10 } 3 'but never disappear'
    Set-Control 'opacity' '100'
    Wait-Until { (Get-TitleText) -gt 50 } 3 'and come back'
    Set-Control 'gearTint' '0'
    Wait-Until { (Get-Setting 'General' 'gear_tint') -eq 0 -and (Get-Setting 'General' 'opacity') -eq 100 } 3 'the gear mismatch has an opacity of its own'
    Set-Control 'slipFill' '40'
    Wait-Until { (Get-Setting 'General' 'slip_fill') -eq 40 -and (Get-Setting 'General' 'opacity') -eq 100 } 3 'and so has the slip angle'
    Set-Control 'border' '30'
    Wait-Until { (Get-Setting 'General' 'border') -eq 30 -and (Get-Setting 'General' 'slip_fill') -eq 40 } 3 'and the border'
    Send-Ignored "{ cmd: 'opacity', where: 'panels', value: 9 }" 'an opacity that is too low'

    # A real drag, in one jump
    [Win]::DragIn((Get-Overlay $p '301 203 243 242'), 120, 60, 181, 97)
    $first = '362 240 243 121'
    Wait-Until { (Get-SavedRect 1) -ceq $first } 3 'a drag saves the new place'
    Start-Sleep -Milliseconds 500
    Wait-Rects $p (Get-All $first 100) 'and the stack stays where it was dropped'
    Wait-Undo $true 'it can be undone'
    Assert ((Get-SavedStacks 1) -ceq (Get-SavedStacks)) 'and is in the open layout'
    Load-Settings
    Wait-Undo $false 'until the settings are read again'

    # On screen, with the keys, out to the smallest and back
    $texts = Get-Texts
    $file = Read-Config
    $vr = Get-VrSizes
    Assert ($vr -clike '*1:0.400 -0.050 -0.700 0.240 0.121*') "a VR height of 0 is the shape of the saved row ($vr)"
    foreach ($i in 1..10) { [Win]::PressCtrl($minus) }
    Wait-Zooms '50 100' 'ctrl and - zooms out'
    Wait-Rects $p (Get-All $first 50) 'all stacks, around the middle of the screen'
    Assert ((Get-VrSizes) -ceq $vr) 'but not in VR'
    Assert ((Read-Config) -ceq $file) 'nothing is saved yet'
    foreach ($i in 1..7) { [Win]::PressCtrl($subtract) }
    Wait-Zooms '25 100' 'the number pad too, down to the smallest'
    Wait-Rects $p (Get-All $first 25) 'where they show smaller than they can be saved'
    Start-Sleep -Milliseconds 500
    Assert ((Get-VrSizes) -ceq $vr) 'still the same in VR'
    foreach ($i in 1..8) { [Win]::PressCtrl($add) }
    foreach ($i in 1..7) { [Win]::PressCtrl($plus) }
    Wait-Zooms '100 100' 'and back with +'
    Wait-Rects $p (Get-All $first 100) 'to exactly the same places'

    # In VR
    foreach ($i in 1..9) { [Win]::PressCtrlShift($minus) }
    [Win]::PressCtrlShift($subtract)
    Wait-Zooms '100 50' 'with shift they zoom in VR'
    Wait-Until { (Get-VrSizes) -clike '*1:0.200 -0.150 -0.700 0.120 0.061*' } 3 'around the default place, at the same distance'
    Wait-Rects $p (Get-All $first 100) 'and not on screen'
    [Win]::PressCtrlShift($add)
    [Win]::PressCtrlShift($plus)
    Wait-Zooms '100 60' 'and in again'
    Start-Sleep -Milliseconds 500
    Assert (Test-Disabled 'undoLayout') 'zooming is no change to the layout'

    Switch-Move 'Move & resize'
    Wait-Until { (Get-Setting 'General' 'zoom_vr') -eq 60 -and (Get-Setting 'General' 'zoom_screen') -eq 100 } 3 'leaving the mode saves both'
    Assert ((Get-Texts) -ceq $texts -and (Get-SavedStacks 1) -ceq (Get-SavedStacks)) 'and the stacks are saved as before'
    $file = Read-Config
    [Win]::PressCtrl($subtract)
    [Win]::PressCtrl($add)
    [Win]::PressCtrlShift($subtract)
    Start-Sleep -Milliseconds 800
    Assert ((Get-Zooms) -ceq '100 60' -and (Read-Config) -ceq $file) 'the keys do nothing outside of this mode'

    # In Settings
    Set-Control 'zoomScreen' '50'
    Wait-Until { (Get-Setting 'General' 'zoom_screen') -eq 50 } 3 'the slider saves the zoom at once'
    Wait-Until { (Get-Value 'zoomScreenValue') -eq '50' } 3 'and shows it as a number'
    Set-Control 'zoomVrValue' '999'
    Wait-Until { (Get-Setting 'General' 'zoom_vr') -eq 200 } 3 'a typed one that is too high becomes the highest'
    Set-Control 'zoomVrValue' '72.6'
    Wait-Until { (Get-Setting 'General' 'zoom_vr') -eq 73 } 3 'and one with decimals is rounded'
    Send-Ignored "{ cmd: 'zoom', where: 'screen', value: 24 }" 'a zoom that is too small'

    # Dragged and resized while zoomed
    Switch-Move 'Done moving'
    Wait-Rects $p (Get-All $first 50) 'the stacks show at that zoom'
    $others = (Get-StackText 2) + (Get-StackText 3)
    $x, $y, $w, $h = (Get-Zoomed $first 2 0 50) -split ' ' | ForEach-Object { [int]$_ }
    [Win]::DragIn((Get-Overlay $p "$x $y $w $h"), 60, 30, 91, 11)
    Wait-Until { $s = Get-Stack 1; [Math]::Abs($s.x - 424) -le 1 -and [Math]::Abs($s.y - 202) -le 1 } 3 'a drag at 50% is saved as twice that'
    Assert ((Get-Stack 1).w -eq 243 -and (Get-Stack 1).h -eq 121) 'with the size it had'
    Start-Sleep -Milliseconds 500
    Assert ((Get-Rects $p) -ccontains "$($x + 31) $($y - 19) $w $h") 'and the stack stays where it was dropped'
    $was = Get-SavedRect 1
    Assert ([Win]::Place((Get-Overlay $p "$($x + 31) $($y - 19) $w $h"), $x + 31, $y - 19, $w, 140)) 'it is made higher'
    Wait-Until { (Get-SavedRect 1) -ceq ($was -replace '\d+$', '140') } 3 'which changes only the height'
    Assert ((Get-StackText 2) + (Get-StackText 3) -ceq $others) 'the others are saved as before'
    Exit-App $p

    $p = Start-App
    Wait-Page
    Wait-Zooms '50 73' 'both are there after a restart'
    Assert ((Invoke-Page "state.textScreen + ' ' + state.textVr") -ceq '100 150') 'and so are the text sizes'
    Assert ((Invoke-Page "state.opacity + ' ' + state.gearTint + ' ' + state.slipFill + ' ' + state.border + ' ' + state.showText") -ceq '100 0 40 30 true') 'and the opacities'
    Exit-App $p
}

# The layouts on the page: "Practice*|Race", with * for the open one. Then the question, if there is one.
function Get-Bar {
    return Invoke-Page @"
(() => {
    const names = [...document.querySelectorAll('#layoutNames button')].map(b => b.textContent + (b.getAttribute('aria-pressed') === 'true' ? '*' : ''));
    const buttons = [...document.querySelectorAll('#ask button')].filter(b => !b.hidden).map(b => b.textContent);
    return names.join('|') + (document.getElementById('ask').hidden ? '' : ' ' + document.getElementById('askText').textContent + ' ' + buttons.join('/'));
})()
"@
}

function Wait-Bar([string]$want, [string]$text) { Wait-Until { (Get-Bar) -ceq $want } 3 "$text ($want)" }

# What is saved of a layout: its stacks. Without an id, the panels in use.
function Get-SavedStacks([int]$id = 0) {
    $stacks = if ($id) { (Get-Setting 'Layout' 'saved' | ForEach-Object { $_ } | Where-Object { $_.id -eq $id }).stacks } else { Get-Setting 'Layout' 'stacks' }
    return @($stacks | ForEach-Object { $_ } | ForEach-Object { $_ | ConvertTo-Json -Depth 8 -Compress }) -join ','
}

function Wait-Undo([bool]$on, [string]$text) { Wait-Until { (Test-Disabled 'undoLayout') -eq (-not $on) } 3 $text }

# Several layouts: switching, changing and Undo. Every change is kept at once, and nothing but Delete asks.
function Test-Layouts {
    $places = '100 100 240 120', '500 100 240 120'
    $select = 5; $right = 101  # Hotkey ids in main.cpp
    $clock = [Diagnostics.Stopwatch]::StartNew()
    $sim = $null
    $settings = "`"General`":{$LapsSetting},`"$Mine`":{`"enabled`":true,`"vr_enabled`":true,`"duration_s`":4,`"background_col`":[0,0,0,1]}"
    function Rename-Layout([string]$name) {
        Click-Control 'renameLayout'
        [void](Invoke-Page "document.getElementById('layoutName').value = '$name'")
        Click-Control 'renameOk'
    }
    function Send-Key([int]$id) { [Win]::PostHotkey((Get-VisibleOverlays $p)[0], $id) }
    function Open-Layout([int]$id, [string]$bar) {
        Click-Control "layout-$id"
        Wait-Bar $bar "one click opens layout $id"
    }
    # The panels in use and the copy in this layout, in the file
    function Wait-Kept([int]$id, [string]$rect, [string]$vrX, [string]$text) {
        Wait-Until {
            $s = Get-Stack 1
            (Get-SavedRect 1) -ceq $rect -and ('{0:0.00}' -f $s.vr_pos_x) -ceq $vrX -and (Get-SavedStacks) -ceq (Get-SavedStacks $id)
        } 3 "$text ($rect, $vrX)"
    }
    try {
        # From before a panel could have several metrics
        $old = '{"stacks":[{"id":1,"x":600,"y":300,"w":240,"h":120,"top":0,"panels":[{"id":11,"graph":"brake","who":"me"},{"id":12,"graph":"slip","who":"mate","name":"Bert","lined_up":"off"}]}]}'
        Write-Config "{$settings,`"Layout`":$old}"
        $p = Start-App
        Wait-Page
        $script:flip = [bool]$ForceFail
        Wait-Bar 'My layout*' 'one graph for each panel becomes a layout'
        Assert ((Get-Choices) -ceq 'Brake|Slip Angle (Bert)') "with the same panels ($(Get-Choices))"
        Assert ((Test-Disabled 'undoLayout') -and (Test-Disabled 'deleteLayout')) 'there is nothing to undo, and the only layout stays'

        # From before there were several layouts
        $stacks = foreach ($i in 0, 1) {
            $s = New-Stack ($i + 1) $places[$i] @('slip me', 'speed me')[$i]
            $s.vr_pos_x = -0.4 + 0.4 * $i; $s.vr_pos_y = -0.1; $s.vr_pos_z = -0.123
            $s
        }
        Set-Layout $stacks 'Bert'
        Wait-Until { (Get-Choices) -ceq 'Slip Angle/Speed' } 3 'panels with several metrics become a layout too'
        Assert ((Get-Bar) -ceq 'My layout*') 'with the same name'
        Rename-Layout ' Practice '
        Wait-Bar 'Practice*' 'it can be renamed'
        Wait-Until { @(Get-Setting 'Layout' 'saved' | ForEach-Object { $_ })[0].name -ceq 'Practice' } 3 'which is saved'
        Exit-App $p

        # From an older version, with changes to Race that were not saved in it
        $sim = New-Object FakeSim
        $race = New-Stack 1 '700 300 240 120' 'slip me', 'brake me'
        $race.vr_pos_x = 0.3; $race.vr_pos_y = -0.1; $race.vr_pos_z = -0.7
        $changed = New-Stack 1 '300 500 240 120' 'slip me'
        $changed.vr_pos_x = 0.2; $changed.vr_pos_y = -0.1; $changed.vr_pos_z = -0.7
        $c = Get-ConfigJson
        $c.Layout.saved = @($c.Layout.saved | ForEach-Object { $_ }) + @{ id = 2; name = 'Race'; stacks = @($race) }
        $c.Layout.open = 2
        $c.Layout.stacks = @($changed)
        Write-Config ($c | ConvertTo-Json -Depth 32)
        $practice = Get-SavedStacks 1
        $p = Start-App
        Wait-Text 'status' 'On track' 20
        Wait-Bar 'Practice|Race*' 'changes that an older version did not save'
        Wait-Rects $p '300 500 240 120' 'are still on screen'
        Wait-VrPlaces '0:0.20 -0.10 -0.70' 'and in VR'
        Assert (Test-Disabled 'undoLayout') 'and there is nothing to undo'
        Open-Layout 1 'Practice*|Race'
        Wait-Rects $p $places 'with its own panels'
        $practiceVr = '0:-0.40 -0.10 -0.12; 1:0.00 -0.10 -0.12'
        Wait-VrPlaces $practiceVr 'also in VR'
        Open-Layout 2 'Practice|Race*'
        Wait-Rects $p '300 500 240 120' 'the changes are in the layout now'
        Wait-Kept 2 '300 500 240 120' '0.20' 'also in the file'
        Assert ((Get-SavedStacks 1) -ceq $practice) 'and the other layout is as it was'

        # A new one, and deleting it
        Click-Control 'newLayout'
        Wait-Bar 'Practice|Race|New layout*' 'New opens a new one'
        Wait-Rects $p '40 40 1000 120' 'with only one panel on screen'
        Assert ((Get-Choices) -ceq 'Slip Angle') 'my slip angle'
        Assert ((Get-Mates) -ceq 'Bert|') 'the teammates stay'
        Rename-Layout 'Practice'
        Wait-Bar 'Practice|Race|Practice (2)*' 'a name in use gets a number'
        Click-Control 'deleteLayout'
        Wait-Bar 'Practice|Race|Practice (2)* Delete "Practice (2)"? Delete/Cancel' 'Delete asks'
        Click-Control 'askCancel'
        Wait-Bar 'Practice|Race|Practice (2)*' 'Cancel keeps it'
        Click-Control 'deleteLayout'
        Click-Control 'askYes'
        Wait-Bar 'Practice|Race*' 'Delete opens the one before it'
        Wait-Rects $p '300 500 240 120' 'with its panels'

        # A drag, with the real mouse
        Switch-Move 'Done moving'
        Start-Sleep -Milliseconds 300
        Assert (Test-Disabled 'undoLayout') 'Move & resize changes nothing by itself'
        Send-Ignored "{ cmd: 'undoLayout' }" 'Undo without a change'
        foreach ($again in $false, $true) {
            $x = if ($again) { 80 } else { 120 }  # twice at the same point would be a double-click
            [Win]::DragIn((Get-Overlay $p '300 500 240 120'), $x, 60, ($x + 61), 97)
            Wait-Kept 2 '361 537 240 120' '0.20' 'a dragged stack is kept in the layout'
            Wait-Undo $true 'and can be undone'
            if ($again) { break }
            Click-Control 'undoLayout'
            Wait-Rects $p '300 500 240 120' 'Undo moves it back'
            Wait-Kept 2 '300 500 240 120' '0.20' 'also in the file'
            Wait-Undo $false 'a drag is one step'
        }

        # The VR keys
        Send-Key $right
        Wait-VrPlaces '0:0.21 -0.10 -0.70' 'a key moves it in VR'
        Click-Control 'undoLayout'
        Wait-VrPlaces '0:0.20 -0.10 -0.70' 'Undo moves it back'
        Wait-Kept 2 '361 537 240 120' '0.20' 'without the drag before it'
        Send-Key $right
        Wait-VrPlaces '0:0.21 -0.10 -0.70' 'a key moves it again'
        Open-Layout 1 'Practice*|Race'
        Wait-Rects $p $places 'also in this mode'
        Wait-VrPlaces $practiceVr 'on screen and in VR'
        Assert (Test-Disabled 'undoLayout') 'another layout has nothing to undo'
        Wait-Until { $s = @(Get-Setting 'Layout' 'saved' | ForEach-Object { $_ })[1].stacks[0]; "$($s.x) $('{0:0.00}' -f $s.vr_pos_x)" -ceq '361 0.21' } 3 'the drag and the key are kept in the other one'

        foreach ($i in 1..3) { Send-Key $right }
        Wait-VrPlaces '0:-0.37 -0.10 -0.12; 1:0.00 -0.10 -0.12' 'three quick keys'
        Wait-Undo $true 'can be undone'
        Click-Control 'undoLayout'
        Wait-VrPlaces $practiceVr 'as one step'
        Wait-Undo $false 'the only one'
        Send-Key $right
        Start-Sleep -Milliseconds 1300  # real time, as the app measures it
        Send-Key $right
        Wait-VrPlaces '0:-0.38 -0.10 -0.12; 1:0.00 -0.10 -0.12' 'two keys with a pause'
        Wait-Undo $true 'can be undone too'
        Click-Control 'undoLayout'
        Wait-VrPlaces '0:-0.39 -0.10 -0.12; 1:0.00 -0.10 -0.12' 'one'
        Click-Control 'undoLayout'
        Wait-VrPlaces $practiceVr 'by one'
        Wait-Undo $false 'until nothing is left'
        Send-Key $select
        Send-Key $right
        Wait-VrPlaces '0:-0.40 -0.10 -0.12; 1:0.01 -0.10 -0.12' 'the second stack is moved'
        Wait-Undo $true 'which can be undone'
        Click-Control 'undoLayout'
        Wait-VrPlaces $practiceVr 'and is'
        Send-Key $right
        Wait-VrPlaces '0:-0.40 -0.10 -0.12; 1:0.01 -0.10 -0.12' 'it is still the selected one'
        Switch-Move 'Move & resize'
        Wait-Until { ('{0:0.00}' -f (Get-Stack 2).vr_pos_x) -ceq '0.01' -and (Get-SavedStacks) -ceq (Get-SavedStacks 1) } 3 'leaving the mode saves it, in the layout too'
        Log "after $([int]$clock.Elapsed.TotalSeconds) s"

        # On track
        $practiceVr = '0:-0.40 -0.10 -0.12; 1:0.01 -0.10 -0.12'
        Click-Control 'layout-2'
        Wait-Until { (Get-Rects $p) -join '; ' -ceq '361 537 240 120' -and (Get-VrPlaces) -ceq '0:0.21 -0.10 -0.70' } 1 'within a second only the other panels show, on screen and in VR'
        Wait-Bar 'Practice|Race*' 'the page shows it too'  # until then a click on the first layout does nothing
        Click-Control 'layout-1'
        Wait-Until { (Get-Rects $p) -join '; ' -ceq ($places -join '; ') -and (Get-VrPlaces) -ceq $practiceVr } 1 'and back'
        Wait-Bar 'Practice*|Race' 'without a question'

        # Panels. With steady data the curves stand still once they fill the panel.
        Wait-Until { (Get-MovingRows (Get-Overlay $p $places[0]) 1) -eq '' } 12 'the curves fill the panel'
        $window = Get-Overlay $p $places[0]
        $full = [Win]::Capture($window)
        Click-Control 'addBelow-1'
        Wait-Rects $p '100 100 240 240', $places[1] 'a panel is added'
        Wait-Undo $true 'which can be undone'
        Click-Control 'undoLayout'
        Wait-Rects $p $places 'and is'
        Wait-Undo $false 'in one step'
        Start-Sleep -Milliseconds 300
        $different = [Win]::CountDifferent($full, [Win]::Capture($window))
        Assert ((Get-Overlay $p $places[0]) -eq $window -and $different -lt 50) "in the same window, where the curves went on ($different pixels differ)"
        Click-Control 'remove-21'
        Wait-Rects $p $places[0] 'a stack is removed'
        Wait-Undo $true 'which can be undone'
        Click-Control 'undoLayout'
        Wait-Rects $p $places 'it is back'
        Wait-VrPlaces $practiceVr 'also in VR'
        Wait-Undo $false 'and nothing is left to undo'
        Assert ((Get-SavedStacks 1) -ceq (Get-SavedStacks)) 'in the file too'

        # A copy has the same ids
        Click-Control 'duplicateLayout'
        Wait-Bar 'Practice|Race|Practice (2)*' 'Duplicate opens the copy'
        Wait-Rects $p $places 'in the same place'
        $copy = Get-Overlay $p $places[0]
        Start-Sleep -Milliseconds 300
        $different = [Win]::CountDifferent($full, [Win]::Capture($copy))
        Assert ($copy -ne $window -and $different -gt 50) "with new curves ($different pixels differ)"
        Click-Control 'deleteLayout'
        Click-Control 'askYes'
        Wait-Bar 'Practice|Race*' 'it is deleted'
        Log "after $([int]$clock.Elapsed.TotalSeconds) s"

        # A change and a click right after each other, before the page knows about the change
        Open-Layout 1 'Practice*|Race'
        [void](Invoke-Page "send({ cmd: 'removePanel', panel: 21 }); document.getElementById('layout-2').click()")
        Wait-Bar 'Practice|Race*' 'a click right after a change switches'
        Open-Layout 1 'Practice*|Race'
        Wait-Rects $p $places[0] 'and the change is there'
        Assert (Test-Disabled 'undoLayout') 'from before the layout was opened, so without Undo'
        Open-Layout 2 'Practice|Race*'
        [void](Invoke-Page "document.getElementById('addAbove-1').click(); document.getElementById('duplicateLayout').click()")
        Wait-Bar 'Practice|Race|Race (2)*' 'Duplicate right after a change'
        Wait-Rects $p '361 417 240 240' 'has it in the copy'
        Open-Layout 2 'Practice|Race*|Race (2)'
        Wait-Rects $p '361 417 240 240' 'and in the first one'

        # Commands that open no other layout keep the steps
        Click-Control 'addBelow-1'
        Wait-Rects $p '361 417 240 360' 'a change'
        Wait-Undo $true 'can be undone'
        Rename-Layout 'Rain'
        Wait-Bar 'Practice|Rain*|Race (2)' 'the open layout is renamed'
        Assert (-not (Test-Disabled 'undoLayout')) 'and the change can still be undone'
        Rename-Layout 'Race'
        Wait-Bar 'Practice|Race*|Race (2)' 'it gets its name back'
        $copy = @(Get-Setting 'Layout' 'saved' | ForEach-Object { $_ })[2].id
        [void](Invoke-Page "send({ cmd: 'openLayout', layout: 2 }); send({ cmd: 'deleteLayout', layout: $copy })")
        Wait-Bar 'Practice|Race*' 'the open layout is opened again, and another one is deleted'
        Assert (-not (Test-Disabled 'undoLayout')) 'and the change can still be undone'
        Click-Control 'undoLayout'
        Wait-Rects $p '361 417 240 240' 'which works'
        Wait-Undo $false 'and it was the only step'

        # After a restart
        Click-Control 'addBelow-1'
        Wait-Rects $p '361 417 240 360' 'one more change'
        Wait-Undo $true 'that can be undone'
        $saved = Get-Setting 'Layout' 'saved' | ConvertTo-Json -Depth 12 -Compress
        Exit-App $p
        $p = Start-App
        Wait-Text 'status' 'On track' 20
        Wait-Bar 'Practice|Race*' 'after a restart all is as it was'
        Wait-Rects $p '361 417 240 360' 'also on screen'
        Wait-VrPlaces '0:0.21 -0.10 -0.70' 'and in VR'
        Assert (Test-Disabled 'undoLayout') 'but there is nothing to undo'
        Open-Layout 1 'Practice*|Race'
        Wait-Rects $p $places[0] 'the other layout has its changes too'
        Open-Layout 2 'Practice|Race*'
        Wait-Rects $p '361 417 240 360' 'and so has this one'
        Assert ((Get-Setting 'Layout' 'saved' | ConvertTo-Json -Depth 12 -Compress) -ceq $saved) 'the same as before in the file'

        # A damaged one between the others
        $c = Get-ConfigJson
        $c.Layout.saved = @($c.Layout.saved[0], @{ id = 9; name = 'Broken'; stacks = 'none' }, $c.Layout.saved[1])
        Write-Config ($c | ConvertTo-Json -Depth 32)
        Load-Settings
        Wait-Until { Select-String -Path $AppLog -SimpleMatch 'layouts: left out 1' -Quiet } 3 'a damaged layout is left out and logged'
        Wait-Bar 'Practice|Race*' 'and the others are kept'
        Exit-App $p
        Log "after $([int]$clock.Elapsed.TotalSeconds) s"
    }
    finally { if ($sim) { $sim.Dispose() } }
}

# Layouts to and from files, with the real dialogs. Not in the layouts case, because a case is stopped after 120 s.
function Test-LayoutFile {
    $file = Join-Path $RunDir 'my layout.sglayout'
    $sent = Join-Path $RunDir 'sent.sglayout'
    function Get-Saved { return @(Get-Setting 'Layout' 'saved' | ForEach-Object { $_ }) }
    function Write-Text([string]$path, [string]$text) { [IO.File]::WriteAllText($path, $text, (New-Object Text.UTF8Encoding($false))) }
    # Answers a dialog until it is gone. TDM_CLICK_BUTTON, for a task dialog, and WM_COMMAND, for a message box.
    function Answer-Replace($picker, [int]$id) {
        Wait-Until { (Get-Pickers $p).Count -eq 2 } 5 'it asks before it replaces a file'
        $question = Get-Pickers $p | Where-Object { $_ -ne $picker } | Select-Object -First 1
        [void][Win]::PostMessage($question, 0x0466, [IntPtr]$id, [IntPtr]::Zero)
        Push-Button $question $id
        Wait-Until { -not [Win]::IsWindowVisible($question) } 5 "button $id closes the question"
    }
    $stack = New-Stack 1 '100 100 240 120' 'slip me + speed mate1 / slip reference above gear me', 'brake me', 'cornerList 320 260', 'cornerTime 200 56'
    Write-Config "{`"$Mine`":{`"enabled`":true,`"vr_enabled`":false},`"Layout`":$(Get-LayoutJson @($stack) 'Bert')}"
    $p = Start-App
    Wait-Page
    $script:flip = [bool]$ForceFail
    Wait-Bar 'My layout*' 'there is one layout'
    Assert ((Get-Text 'layoutNote') -ceq '') 'and nothing to say about files'
    [void](Invoke-Page "send({ cmd: 'renameLayout', layout: 1, name: 'Race <b>v1.2' })")
    Wait-Bar 'Race <b>v1.2*' 'its name can look like markup'
    Click-Control 'remove-12'
    Wait-Undo $true 'it has a change'
    foreach ($id in 'exportLayout', 'importLayout') {
        Assert ((Invoke-Page "(() => { const b = document.getElementById('$id'); return document.getElementById('layoutMenu').hidden && !b.closest('#layoutMenu') && b.offsetParent !== null; })()") -eq $true) "$id is on the bar, outside the closed menu"
    }

    # Export
    $picker = Open-Picker $p 'exportLayout'
    Wait-Until { [Win]::TypedFile($picker) -clike 'Race bv1.2*' } 5 'the file name is that of the layout, without what Windows refuses'
    Log "suggested: $([Win]::TypedFile($picker))"
    Click-Control 'importLayout'
    Start-Sleep -Milliseconds 500
    Assert ((Get-Pickers $p).Count -eq 1) 'there is one dialog at a time'
    Push-Button $picker 2
    Wait-Until { (Get-Pickers $p).Count -eq 0 } 5 'Cancel closes it'
    Start-Sleep -Milliseconds 500
    Assert ((Get-Text 'layoutNote') -ceq '') 'and says nothing'
    Select-File $p $file 'exportLayout'
    Wait-Text 'layoutNote' 'Layout exported' 3
    $made = Get-Content -Raw -Encoding UTF8 $file | ConvertFrom-Json
    Assert ($made.slide_guide_layout -eq 2 -and $made.name -ceq 'Race <b>v1.2' -and $made.screen.Count -eq 2) "the file has the name and the screen ($($made.screen))"
    Assert (($made.stacks | ConvertTo-Json -Depth 8 -Compress) -ceq (Get-StackText 1)) 'and the panels in use, with the change'
    Assert ((Get-Content -Raw -Encoding UTF8 $file) -notlike '*Bert*') 'but no teammate'
    Assert (@(Get-ChildItem $RunDir -Filter '*.tmp').Count -eq 0) 'no temporary file is left'

    # Replacing a file
    Write-Text $file 'older'
    $picker = Open-Picker $p 'exportLayout'
    Wait-Until { [Win]::TypeFile($picker, $file) } 10 'the same file can be typed in'
    Push-Button $picker 1
    Answer-Replace $picker 7
    Assert ((Get-Content -Raw $file) -ceq 'older') 'No keeps it'
    Push-Button $picker 1
    Answer-Replace $picker 6
    Wait-Text 'layoutNote' 'Layout exported' 3
    Assert ((Get-Content -Raw -Encoding UTF8 $file | ConvertFrom-Json).name -ceq 'Race <b>v1.2') 'Yes replaces it'

    # Import
    Select-File $p $file 'importLayout'
    Wait-Text 'layoutNote' '"Race <b>v1.2 (2)" added' 3
    Assert ((Get-Bar) -ceq 'Race <b>v1.2*|Race <b>v1.2 (2)') 'it gets a free name and is not opened'
    Assert ((Invoke-Page "document.querySelectorAll('#layouts b').length") -eq 0) 'its name is only text'
    Assert (((Get-Saved)[1].stacks | ConvertTo-Json -Depth 8 -Compress) -ceq (Get-StackText 1)) 'it is saved with the same panels'
    Assert ((Get-Mates) -ceq 'Bert|') 'the teammates stay'
    $made.name = 'Wide'
    $made.screen = @(($made.screen[0] + 200), ($made.screen[1] + 100))
    Write-Text $sent ($made | ConvertTo-Json -Depth 8 -Compress)
    Select-File $p $sent 'importLayout'
    Wait-Text 'layoutNote' '"Wide" added' 3
    $s = (Get-Saved)[2].stacks[0]
    Assert ("$($s.x) $($s.y) $($s.w) $($s.h)" -ceq '0 50 240 120') "one from a larger screen is centered on this one ($($s.x) $($s.y) $($s.w) $($s.h))"
    $bar = Get-Bar
    foreach ($bad in @(
        @('{"slide_guide_layout":1,"name":"Ra', 'This layout file is damaged'),
        @('{"slide_guide_layout":3}', 'This layout was made by a newer version of Slide Guide'),
        @((Read-Config), "This isn't a Slide Guide layout"),
        @((' ' * 70000), 'This file is too large to be a layout'))) {
        Write-Text $sent $bad[0]
        Select-File $p $sent 'importLayout'
        Wait-Text 'layoutNote' $bad[1] 3
    }
    Assert ((Get-Bar) -ceq $bar) 'a file that is refused adds nothing'
    Assert ((Invoke-Page "document.getElementById('import').hidden") -eq $true) 'and is no lap'
    Click-Control 'undoLayout'
    Wait-Text 'layoutNote' '' 3
    Wait-Until { (Get-Stack 1).panels.Count -eq 4 } 3 'Undo still works after an import, and clears the message'
    Wait-Bar 'Race <b>v1.2*|Race <b>v1.2 (2)|Wide' 'the layouts stay'
    Click-Control 'layout-3'
    Wait-Until { (Get-SavedRect 1) -ceq '0 50 240 120' } 3 'an imported layout can be opened'

    # The settings are still found where they were
    Click-Control 'mine'
    Wait-Until { (Get-Enabled $Mine) -eq $false } 3 'settings are still saved in the same folder'

    # As many as there can be
    $c = Get-ConfigJson
    $c.Layout.saved = @(1..20 | ForEach-Object { @{ id = $_; name = "L$_"; stacks = $c.Layout.stacks } })
    Write-Config ($c | ConvertTo-Json -Depth 32)
    Load-Settings
    Wait-Until { (Invoke-Page 'state.layouts.length') -eq 20 } 3 'there are 20 layouts'
    Click-Control 'importLayout'
    Wait-Text 'layoutNote' 'Delete a layout first' 3
    Assert ((Get-Pickers $p).Count -eq 0) 'without asking for a file'

    # The app can end while it asks
    $picker = Open-Picker $p 'exportLayout'
    Wait-Until { [Win]::TypeFile($picker, $file) } 10 'a file that exists'
    $was = Get-Content -Raw -Encoding UTF8 $file
    Push-Button $picker 1
    Wait-Until { (Get-Pickers $p).Count -eq 2 } 5 'the question is open'
    Exit-App $p
    Assert ((Get-Content -Raw -Encoding UTF8 $file) -ceq $was) 'the file is as it was'
}

# The tray icon's menu, opened as Windows does on a right-click
function Open-TrayMenu($p) {
    [void][Win]::PostMessage((Get-Panel $p), 0x8003, [IntPtr](300 * 65536 + 300), [IntPtr]0x7B)  # WM_PANEL_TRAY, at x and y, WM_CONTEXTMENU
    Wait-Until { (Get-Menus $p).Count -eq 1 } 3 'the tray menu opens'
    return (Get-Menus $p)[0]
}

function Assert-TrayMenu($p, [string]$want) {
    $text = [Win]::MenuItems((Open-TrayMenu $p)) -join '|'
    [Win]::Escape()
    Wait-Until { (Get-Menus $p).Count -eq 0 } 3 'Esc closes it'
    Assert ($text -ceq $want) "it has $want ($text)"
}

# The one line in the log about the check. Only after Wait-Page: until then the log can be the previous start's.
function Wait-UpdateLog([string]$pattern) {
    Wait-Until { Select-String -Path $AppLog -Pattern '^update: ' -Quiet } 15 'the check ends'
    $lines = @(Get-Content $AppLog | Where-Object { $_ -like 'update: *' })
    Assert ($lines.Count -eq 1 -and $lines[0] -cmatch $pattern) "the log says $pattern ($($lines -join '; '))"
}

function Test-UpdateAsked { return (Invoke-Page "document.getElementById('updateAsk').hidden") -eq $false }

# Clicks Update, which checks again and then asks about this version
function Open-UpdateQuestion([string]$version) {
    Click-Control 'update'
    Wait-Until { Test-UpdateAsked } 5 'Update asks first'
    Assert ((Get-Text 'updateAskText') -ceq "Update from 2026.12.27 to $version`? The app closes and starts again.") "whether to install $version"
}

function Test-Update {
    $server = New-Object FakeUpdateServer
    try {
        $vars = @{
            SLIDE_GUIDE_TEST_VERSION = '2026.12.27'
            SLIDE_GUIDE_TEST_UPDATE_URL = "http://127.0.0.1:$($server.Port)/releases"
            SLIDE_GUIDE_TEST_UPDATE_KEY = $server.PublicKey
        }
        $clock = [Diagnostics.Stopwatch]::StartNew()

        Write-Config '{}'
        $server.Offer('2026.12.27.1', $true)
        $p = Start-App $vars
        Wait-Page
        Wait-UpdateLog '^update: 2026\.12\.27\.1 is available$'
        $script:flip = [bool]$ForceFail
        Wait-Text 'version' 'Version 2026.12.27 - 2026.12.27.1 is available' 3
        Assert ($server.Requests -eq 1) "the app asked once ($($server.Requests))"
        Assert ($server.UserAgent -ceq 'slide-guide-overlays') "and says only its name ($($server.UserAgent))"
        $menu = 'Open Slide Guide|Update to 2026.12.27.1...|Exit'
        Assert-TrayMenu $p $menu
        [void][Win]::PostMessage((Get-Panel $p), 0x0010, [IntPtr]::Zero, [IntPtr]::Zero)  # WM_CLOSE
        Wait-Until { -not (Test-PanelVisible $p) } 3 'the window is closed'
        # At once, while its web view is still ending: Windows can leave a window hidden that is shown again then
        Assert-TrayMenu $p $menu
        [Win]::ClickMenuItem((Open-TrayMenu $p), 1)
        Wait-Until { Test-PanelVisible $p } 5 'choosing the update opens the window'
        Wait-Page
        Wait-Text 'version' 'Version 2026.12.27 - 2026.12.27.1 is available' 3
        Exit-App $p
        Log "after $([int]$clock.Elapsed.TotalSeconds) s"

        $nothing = {
            Start-Sleep -Milliseconds 500  # the window gets its state 4 times a second
            Wait-Text 'version' 'Version 2026.12.27' 3
            Assert-TrayMenu $p 'Open Slide Guide|Exit'
            Exit-App $p
            Log "after $([int]$clock.Elapsed.TotalSeconds) s"
        }

        # Each click checks again, and says what it found
        $server.Offer('2026.12.27', $true)
        $p = Start-App $vars
        Wait-Page
        Wait-UpdateLog '^update: up to date$'
        Start-Sleep -Milliseconds 500
        Wait-Text 'version' 'Version 2026.12.27' 3
        Assert ((Test-Disabled 'update') -eq $false) 'Update can be clicked without a newer version'
        foreach ($i in 1, 2) {
            Click-Control 'update'
            Assert ((Get-Text 'version') -ceq 'Version 2026.12.27 - checking for updates...' -and (Test-Disabled 'update')) "click $i shows that it checks"
            Wait-Text 'version' 'Version 2026.12.27 - this is the newest version' 5
            Assert ($server.Requests -eq 2 + $i) "and asks the server once ($($server.Requests))"
        }
        Assert (-not (Test-UpdateAsked)) 'there is nothing to install'
        Assert-TrayMenu $p 'Open Slide Guide|Exit'
        $server.Offer('2026.12.27.2', $true)
        Open-UpdateQuestion '2026.12.27.2'
        Assert-TrayMenu $p 'Open Slide Guide|Update to 2026.12.27.2...|Exit'
        Click-Control 'updateNo'
        Assert (-not (Test-UpdateAsked) -and (Get-Text 'version') -ceq 'Version 2026.12.27 - 2026.12.27.2 is available') 'Not now installs nothing'
        [void](Invoke-Page "chrome.webview.postMessage({ cmd: 'installUpdate', version: '2026.12.27.3' })")
        Wait-Until { Select-String -Path $AppLog -SimpleMatch 'Ignored an update command: that version isn''t on offer' -Quiet } 3 'another version than the one found is not installed'
        $server.Offer('2026.12.28', $false)
        Click-Control 'update'
        Wait-Text 'version' "Version 2026.12.27 - couldn't check for updates, try again later" 5
        Assert (-not (Test-UpdateAsked)) 'a wrong signature is not offered'
        Assert-TrayMenu $p 'Open Slide Guide|Update to 2026.12.27.2...|Exit'
        $server.Offer('2026.12.27', $true)
        Click-Control 'update'
        Wait-Text 'version' 'Version 2026.12.27 - this is the newest version' 5
        Assert-TrayMenu $p 'Open Slide Guide|Exit'
        Exit-App $p
        $requests = $server.Requests

        $server.Offer('2026.12.28', $false)
        $p = Start-App $vars
        Wait-Page
        Wait-UpdateLog '^update: check failed: the signature doesn''t match$'
        . $nothing
        Assert ($server.Requests -eq $requests + 1) "one request for a start ($($server.Requests))"

        # Switched off, with an update that would be offered
        $server.Offer('2026.12.28', $true)
        Write-Config '{"General":{"check_updates":false}}'
        $p = Start-App $vars
        Wait-Page
        Wait-UpdateLog '^update: not checking: check_updates is off in config\.json$'
        Start-Sleep -Milliseconds 500
        Wait-Text 'version' 'Version 2026.12.27' 3
        Assert ($server.Requests -eq $requests + 1) 'the server got no request'
        Open-UpdateQuestion '2026.12.28'
        Assert ($server.Requests -eq $requests + 2) 'but a click checks'
        Exit-App $p

        $server.Dispose()
        Write-Config '{}'
        $p = Start-App $vars
        Wait-Page
        Wait-UpdateLog '^update: check failed: can''t reach the server \(error \d+\)$'
        . $nothing
    }
    finally { $server.Dispose() }
}

# The app that an update starts again
function Wait-Restarted {
    Wait-Until { @(Get-Process -Name 'slide-guide-overlays' -ErrorAction SilentlyContinue).Count -eq 1 } 15 'the app is started again'
    $p = Get-Process -Name 'slide-guide-overlays'
    [void]$p.Handle  # else its exit code isn't known later
    $script:started += $p
    Add-Content -Path (Join-Path $RunDir 'pids.txt') -Value $p.Id
    Assert ($p.Path -eq $Exe) "from where it was ($($p.Path))"
    Disconnect-Page
    Wait-Page
    return $p
}

# Slide Guide itself isn't installed: a package that only runs a small program takes its place
function Test-UpdateInstall {
    $marker  = Join-Path $RunDir 'started.txt'
    $folder  = Join-Path $env:LOCALAPPDATA 'SlideGuideOverlays\update'  # the real one: the app has no setting for it
    $package = Join-Path $folder 'SlideGuideOverlays.msi'
    $program = Join-Path $RunDir 'package.exe'
    Add-Type -OutputAssembly $program -OutputType WindowsApplication -TypeDefinition @"
public static class Package
{
    public static void Main()
    {
        string app = System.Diagnostics.Process.GetProcessesByName("slide-guide-overlays").Length == 0 ? "closed" : "running", file = "open";
        try { System.IO.File.Open(@"$package", System.IO.FileMode.Open, System.IO.FileAccess.Write, System.IO.FileShare.ReadWrite | System.IO.FileShare.Delete).Dispose(); }
        catch (System.IO.IOException) { file = "locked"; }
        System.IO.File.WriteAllText(@"$marker", "app " + app + ", package " + file);
    }
}
"@
    $msi = Join-Path $RunDir 'package.msi'
    [TestMsi]::Create($msi, $program)
    $good = New-Object byte[] (1MB)  # zeros after a package's end do no harm, and half of it arrives as whole pieces
    [IO.File]::ReadAllBytes($msi).CopyTo($good, 0)
    $changed = [byte[]]$good.Clone()
    $changed[$changed.Length - 1] = 1
    $short = New-Object byte[] ($good.Length - 1)
    [Array]::Copy($good, $short, $short.Length)
    $long = New-Object byte[] ($good.Length + 1)
    $good.CopyTo($long, 0)

    function Get-UpdateLog { return @(Get-Content $AppLog | Where-Object { $_ -like 'update: *' }) }
    # Installs the update, which fails with this text, and can be tried again after it
    function Assert-Fails([string]$what, [string]$text, [string]$logged) {
        Open-UpdateQuestion '2026.12.28'
        $lines = (Get-UpdateLog).Count
        Click-Control 'updateYes'
        Wait-Until { (Get-UpdateLog).Count -eq $lines + 2 } 12 "$what`: the download starts and ends"
        $last = (Get-UpdateLog)[-1]
        Assert ($last -cmatch "^update: $([regex]::Escape($text))$logged`$") "the log says why ($last)"
        Wait-Text 'version' "Version 2026.12.27 - $text" 3
        Wait-Until { (Test-Disabled 'update') -eq $false } 3 'Update can be clicked again'
        Assert (-not $p.HasExited -and -not (Test-Path $marker)) 'the app is still running and nothing was started'
    }

    $server = New-Object FakeUpdateServer
    $sim = $null
    try {
        $vars = @{
            SLIDE_GUIDE_TEST_VERSION = '2026.12.27'
            SLIDE_GUIDE_TEST_UPDATE_URL = "http://127.0.0.1:$($server.Port)/releases"
            SLIDE_GUIDE_TEST_UPDATE_KEY = $server.PublicKey
        }
        $clock = [Diagnostics.Stopwatch]::StartNew()
        $offered = 'Version 2026.12.27 - 2026.12.28 is available'
        $close = "$offered, close iRacing to update"

        Write-Config "{`"General`":{$LapsSetting}}"
        $server.Offer('2026.12.28', $good)
        $p = Start-App $vars
        Wait-Page
        Wait-UpdateLog '^update: 2026\.12\.28 is available$'
        Wait-Text 'version' $offered 3
        $script:flip = [bool]$ForceFail
        Assert ((Invoke-Page "(() => { const b = document.getElementById('update'); return b.hidden || b.disabled; })()") -eq $false) 'there is an Update button'

        # iRacing starts during the download. Only one session for each start of the app, which keeps its memory open.
        [void]$server.Go.Reset()
        Open-UpdateQuestion '2026.12.28'
        Click-Control 'updateYes'
        Wait-Text 'version' 'Version 2026.12.27 - downloading 2026.12.28... 50%' 5
        Assert (Test-Disabled 'update') 'Update is disabled during the download'
        [void](Invoke-Page "chrome.webview.postMessage({ cmd: 'checkUpdate' })")
        Wait-Until { Select-String -Path $AppLog -SimpleMatch 'Ignored an update check: an update is being downloaded' -Quiet } 3 'and a check is ignored'
        [void](Invoke-Page "chrome.webview.postMessage({ cmd: 'installUpdate', version: '2026.12.28' })")
        Wait-Until { Select-String -Path $AppLog -SimpleMatch 'Ignored an update command: that version isn''t on offer, or it is being downloaded' -Quiet } 3 'a second command is ignored'
        $sim = New-Object FakeSim
        Wait-Text 'status' 'On track' 5
        [void]$server.Go.Set()
        Wait-Text 'version' $close 5
        Click-Control 'update'
        Wait-Until { (Test-Disabled 'update') -eq $false } 5 'Update still checks while iRacing runs'
        Assert ((Get-Text 'version') -ceq $close -and -not (Test-UpdateAsked)) 'and only says what to do'
        [void](Invoke-Page "chrome.webview.postMessage({ cmd: 'installUpdate', version: '2026.12.28' })")
        Wait-Until { Select-String -Path $AppLog -SimpleMatch 'Ignored an update command: iRacing is running' -Quiet } 3 'the command is ignored then'
        $sim.Dispose()
        Wait-Text 'version' $offered 5
        Assert ((Test-Disabled 'update') -eq $false) 'and can be clicked after it'
        Assert (-not $p.HasExited -and -not (Test-Path $marker)) 'the finished download was not started'
        Assert ($server.Requests -eq 4) "and nothing else was downloaded ($($server.Requests))"

        $server.Send($null, 0)
        Assert-Fails 'no such file' 'the download failed' ': the server answered 404'
        $server.Send($changed, $changed.Length)
        Assert-Fails 'one byte changed' 'the download was damaged' ': its checksum is wrong'
        $server.Send($short, $short.Length)
        Assert-Fails 'one byte missing' 'the download was damaged' ': it has \d+ bytes, not \d+'
        $server.Send($short, $good.Length)
        Assert-Fails 'cut off' 'the download was damaged' ': it has \d+ bytes, not \d+'  # WinHTTP doesn't say that less came than announced
        $server.Send($long, $long.Length)
        Assert-Fails 'one byte more' 'the download was damaged' ': it is longer than signed'
        Log "after $([int]$clock.Elapsed.TotalSeconds) s"

        $server.Send($good, $good.Length)
        Open-UpdateQuestion '2026.12.28'
        Click-Control 'updateYes'
        Assert ($p.WaitForExit(10000)) 'with a good package the app exits'
        Assert ($p.ExitCode -eq 0) 'the exit code is 0'
        Wait-Until { Test-Path $marker } 15 'Windows Installer runs the package'
        $p = Wait-Restarted
        $found = [IO.File]::ReadAllText($marker)
        Assert ($found -ceq 'app closed, package locked') "after the app closed, and nobody could change the package ($found)"
        Remove-Item $marker
        Wait-UpdateLog '^update: 2026\.12\.28 is available$'
        Assert (Test-Path $Config) 'with the same settings folder'
        Assert (-not (Test-Path $package)) 'and it deletes the package'
        Exit-App $p
        Log "after $([int]$clock.Elapsed.TotalSeconds) s"

        # Signed, but not a package: like any failed or declined installation, the old version starts again
        $server.Offer('2026.12.28', [Text.Encoding]::ASCII.GetBytes('not a package'))
        $p = Start-App $vars
        Wait-Page
        Wait-UpdateLog '^update: 2026\.12\.28 is available$'
        Assert (-not (Test-Path $folder)) 'the next start leaves nothing of an update'
        Wait-Text 'version' $offered 3
        Open-UpdateQuestion '2026.12.28'
        Click-Control 'updateYes'
        Assert ($p.WaitForExit(10000)) 'the app exits'
        $p = Wait-Restarted
        Wait-Text 'version' $offered 5
        Assert ((Test-Disabled 'update') -eq $false) 'and Update can be clicked again'
        Exit-App $p
        Log "after $([int]$clock.Elapsed.TotalSeconds) s"
    }
    finally {
        if ($sim) { $sim.Dispose() }
        $server.Dispose()
        Remove-Item $package, (Join-Path $folder 'slide-guide-updater.exe') -Force -ErrorAction SilentlyContinue
        try { [IO.Directory]::Delete($folder) } catch { }  # only if it is empty
    }
}

# ---- Run ---------------------------------------------------------------------------------------

# The names, sizes and times of the user's real sessions, which no case may change
function Get-RealSessions { return @(Get-ChildItem $RealSessions -Force -ErrorAction SilentlyContinue | ForEach-Object { "$($_.Name) $($_.Length) $($_.LastWriteTimeUtc.Ticks)" }) -join '|' }

$result = 'FAIL'
$real = Get-RealSessions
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
        'palette' { Test-Palette }
        'stacks'  { Test-Stacks }
        'graphs'  { Test-Graphs }
        'gear'    { Test-Gear }
        'metrics' { Test-Metrics }
        'lineup'  { Test-LineUp }
        'menu'    { Test-Menu }
        'choices' { Test-Choices }
        'reference' { Test-Reference }
        'drivers' { Test-Drivers }
        'corners' { Test-Corners }
        'side' { Test-Side }
        'widgets' { Test-Widgets }
        'vrlayer' { Test-VrLayer }
        'vrstacks' { Test-VrStacks }
        'zoom' { Test-Zoom }
        'layouts' { Test-Layouts }
        'layoutfile' { Test-LayoutFile }
        'import' { Test-Import }
        'coach' { Test-Coach }
        'update' { Test-Update }
        'updateinstall' { Test-UpdateInstall }
        default { throw "no test for $Case" }
    }
    if ((Get-RealSessions) -cne $real) { throw "the real sessions changed: $RealSessions" }
    $result = 'PASS'
}
catch {
    Log "FAIL: $_ (line $($_.InvocationInfo.ScriptLineNumber))"
    if (Test-Path $AppLog) { Log '--- app log'; Get-Content $AppLog | Select-Object -Last 15 | ForEach-Object { Log $_ } }
}
finally {
    foreach ($p in $script:started) { if (-not $p.HasExited) { $p.Kill(); [void]$p.WaitForExit(5000) } }
    if ($Case -eq 'updateinstall') {  # an update may have started the app again just now
        Get-Process -Name 'slide-guide-overlays' -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq $Exe } | Stop-Process -Force
    }
    # Renamed into place so the runner never reads a half-written result
    Set-Content -Path (Join-Path $RunDir 'result.tmp') -Value $result -Encoding Ascii
    Rename-Item -Path (Join-Path $RunDir 'result.tmp') -NewName 'result.txt'
}
