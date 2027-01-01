# Installs the bundle on this computer, opens the map a few times, and prints its log and a small picture. The last run
# crashes on purpose, and the one after it must show the log of that.
param([string] $Folder, [switch] $NoMouse)
$ErrorActionPreference = 'Stop'
Import-Certificate -FilePath "$Folder\Cartograph.cer" -CertStoreLocation Cert:\LocalMachine\TrustedPeople | Out-Null
Add-AppxPackage -Path (Resolve-Path "$Folder\Cartograph.appxbundle")
$app = Get-AppxPackage Cartograph.App
"installed $($app.PackageFullName)"
$logs = "$env:LOCALAPPDATA\Packages\$($app.PackageFamilyName)\LocalState\logs"
Add-Type -TypeDefinition @'
using System; using System.Runtime.InteropServices;
[ComImport, Guid("2e941141-7f97-4756-ba1d-9decde894a3d"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface IManager { [PreserveSig] int ActivateApplication([MarshalAs(UnmanagedType.LPWStr)] string id, [MarshalAs(UnmanagedType.LPWStr)] string args, int options, out uint pid); }
public static class Launcher {
  public static uint Start(string id, string args) {
    var m = (IManager)Activator.CreateInstance(Type.GetTypeFromCLSID(new Guid("45BA127D-10A8-46EA-8AB7-56EA9078943C")));
    uint pid; Marshal.ThrowExceptionForHR(m.ActivateApplication(id, args, 0, out pid)); return pid;
  }
}
'@
Add-Type -TypeDefinition 'using System.Runtime.InteropServices; public static class Mouse { [DllImport("user32.dll")] public static extern void mouse_event(int flags, int dx, int dy, int data, int extra); }'
Add-Type -TypeDefinition @'
using System; using System.Collections.Generic; using System.ComponentModel; using System.Runtime.InteropServices; using System.Threading;
// A touch screen with up to ten fingers. Every call tells Windows about all fingers, as a real one does.
public static class Touch {
  [StructLayout(LayoutKind.Sequential)] struct P { public int X, Y; }
  [StructLayout(LayoutKind.Sequential)] struct R { public int L, T, R_, B; }
  [StructLayout(LayoutKind.Sequential)] struct Pointer {
    public uint Type, Id, Frame, Flags; public IntPtr Device, Window; public P At, Himetric, Raw, RawHimetric;
    public uint Time, History; public int Data; public uint Keys; public ulong Counter; public int Button;
  }
  [StructLayout(LayoutKind.Sequential)] struct Info {
    public Pointer Pointer; public uint TouchFlags, Mask; public R Contact, RawContact; public uint Orientation, Pressure;
  }
  [DllImport("user32.dll", SetLastError = true)] static extern bool InitializeTouchInjection(uint count, uint feedback);
  [DllImport("user32.dll", SetLastError = true)] static extern bool InjectTouchInput(uint count, [In] Info[] contacts);
  static SortedDictionary<uint, P> fingers = new SortedDictionary<uint, P>();
  static void Send(uint changed, uint flags) {
    var list = new List<Info>();
    foreach (var f in fingers) {
      var i = new Info { Pointer = new Pointer { Type = 2, Id = f.Key, Flags = f.Key == changed ? flags : 0x20006, At = f.Value }, Mask = 1, Orientation = 90, Pressure = 32000 };
      i.Contact = new R { L = f.Value.X - 2, R_ = f.Value.X + 2, T = f.Value.Y - 2, B = f.Value.Y + 2 };
      list.Add(i);
    }
    if (!InjectTouchInput((uint)list.Count, list.ToArray())) throw new Win32Exception();
    Thread.Sleep(8);
  }
  public static void Start() { if (!InitializeTouchInjection(10, 3)) throw new Win32Exception(); }
  public static void Down(uint id, int x, int y) { fingers[id] = new P { X = x, Y = y }; Send(id, 0x10006); }
  public static void Move(uint id, int x, int y) { fingers[id] = new P { X = x, Y = y }; Send(id, 0x20006); }
  public static void Up(uint id) { Send(id, 0x40000); fingers.Remove(id); }
  // Two fingers go from one place to another in 40 steps.
  public static void Two(int ax, int ay, int bx, int by, int ax2, int ay2, int bx2, int by2) {
    Down(0, ax, ay); Down(1, bx, by);
    for (int i = 1; i <= 40; i++) { Move(0, ax + (ax2 - ax) * i / 40, ay + (ay2 - ay) * i / 40); Move(1, bx + (bx2 - bx) * i / 40, by + (by2 - by) * i / 40); }
    Up(0); Up(1);
  }
  // Three fingers swipe together. When the system takes them away, all go at once and are marked as canceled.
  public static void Three(int y, int y2, bool taken) {
    for (uint f = 0; f < 3; f++) Down(f, 450 + (int)f * 90, y);
    for (int i = 1; i <= 20; i++) for (uint f = 0; f < 3; f++) Move(f, 450 + (int)f * 90, y + (y2 - y) * i / 20);
    for (uint f = 0; f < 3; f++) { Send(f, taken ? 0x48000u : 0x40000u); fingers.Remove(f); }
  }
  // Up to five fingers that come, go and run about without any sense.
  public static int Storm(int steps) {
    var r = new Random(1); int most = 0;
    for (int i = 0; i < steps; i++) {
      uint id = (uint)r.Next(5); int x = r.Next(340, 820), y = r.Next(160, 600);
      if (!fingers.ContainsKey(id)) { if (r.Next(4) == 0) Down(id, x, y); }
      else if (r.Next(12) == 0) Up(id);
      else { var p = fingers[id]; Move(id, p.X + Math.Max(-25, Math.Min(25, x - p.X)), p.Y + Math.Max(-25, Math.Min(25, y - p.Y))); }
      most = Math.Max(most, fingers.Count);
    }
    foreach (var id in new List<uint>(fingers.Keys)) Up(id);
    return most;
  }
}
'@
Add-Type -TypeDefinition @'
using System; using System.Runtime.InteropServices;
public static class Frame {
  [StructLayout(LayoutKind.Sequential)] public struct R { public int L, T, R_, B; }
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern IntPtr FindWindow(string type, string title);
  [DllImport("user32.dll")] static extern bool GetWindowRect(IntPtr window, out R r);
  [DllImport("user32.dll")] static extern bool SetWindowPos(IntPtr window, IntPtr after, int x, int y, int w, int h, uint flags);
  // Puts the app's window into the corner of the screen and says where its edges are.
  public static R Place() { var w = FindWindow("ApplicationFrameWindow", "Cartograph"); SetWindowPos(w, IntPtr.Zero, 0, 0, 0, 0, 5); System.Threading.Thread.Sleep(500); R r; GetWindowRect(w, out r); return r; }
}
'@
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
$failed = $false
if ($NoMouse) { 'The mouse is not tested here.' }
foreach ($case in @(
	@{ name = 'flat'; args = 'map log dark open view=51.0504,13.7373,14.3,0,0'; rests = $true },
	@{ name = 'basic'; args = 'map log basic view=51.0504,13.7373,15.6,35,50' },
	@{ name = 'light'; args = 'map log light basic view=51.0504,13.7373,13.2,0,0'; moves = $true },
	@{ name = 'touch'; args = 'map log view=51.0504,13.7373,13,0,0'; touches = $true },
	@{ name = 'phone'; args = 'map log dark size=360,640 view=51.0504,13.7373,15.2,30,45'; drags = $true },
	@{ name = 'small phone'; args = 'map log light size=320,533 view=51.0504,13.7373,13.5,0,0' },
	@{ name = 'chips'; args = 'map log dark size=360,640 show=food here=51.0506,13.7376,60,40 view=51.0504,13.7373,16,0,0'; taps = $true },
	@{ name = 'pin'; args = 'map log light size=320,533 show=stops view=51.0504,13.7373,15,0,0'; holds = $true },
	@{ name = 'search'; args = 'map log dark size=360,640 view=51.0504,13.7373,15.5,0,0 find=frauenkirche'; searches = $true },
	@{ name = 'crash'; args = 'map crash'; crashes = $true },
	@{ name = 'report'; args = ''; reports = $true })) {
	$id = 0
	# An app that ends during its launch gives an error here.
	try { $id = [Launcher]::Start("$($app.PackageFamilyName)!App", $case.args) } catch { if (-not $case.crashes) { throw } }
	Start-Sleep $(if ($case.crashes -or $case.reports) { 5 } else { 8 })
	if ($case.touches -and -not $NoMouse) {
		[Touch]::Start()
		[Touch]::Two(520, 400, 620, 400, 420, 400, 720, 400) # apart: zooms in
		Start-Sleep 1
		[Touch]::Two(500, 300, 640, 300, 500, 500, 640, 500) # down together: tilts back, which a flat map cannot
		[Touch]::Two(500, 500, 640, 500, 500, 300, 640, 300) # up together: tilts
		Start-Sleep 1
		[Touch]::Two(470, 400, 670, 400, 570, 300, 570, 500) # a quarter turn
		Start-Sleep 1
		$manager = (Get-Process dwm).Id
		foreach ($taken in $false, $true) { [Touch]::Three(560, 220, $taken); [Touch]::Three(220, 560, $taken) }
		"window manager: $manager before three fingers, $((Get-Process dwm).Id) after"
		if ("$manager" -ne "$((Get-Process dwm).Id)") { $failed = $true }
		"fingers at once: $([Touch]::Storm(900))"
		Start-Sleep 3
		[Touch]::Down(0, 500, 300); foreach ($i in 1..20) { [Touch]::Move(0, 500 + $i * 5, 300 + $i * 5) }; Start-Sleep -Milliseconds 90; [Touch]::Up(0)
		Start-Sleep 3
	}
	if ($case.rests) {
		# A map that nobody touches must draw nothing.
		$frames = { [regex]::Matches((Get-ChildItem $logs | Sort-Object Name | Select-Object -Last 1 | Get-Content -Raw -Encoding UTF8), 'rest: ').Count }
		$before = & $frames; Start-Sleep 4; $after = & $frames
		"rests: $before before, $after after"
		if ($before -ne $after) { $failed = $true }
	}
	if ($case.drags -and -not $NoMouse) {
		# Lays the map flat with the compass, pulls the sheet up by its head, and saves the view.
		$r = [Frame]::Place(); $x = [int](($r.L + $r.R_) / 2); $y = $r.B - 100 # the head, above the chips
		"window: $($r.L) $($r.T) $($r.R_) $($r.B)"
		[Touch]::Start()
		[Touch]::Down(0, $r.R_ - 46, $r.T + 67); [Touch]::Up(0)
		Start-Sleep 2
		[Touch]::Down(0, $x, $y); foreach ($i in 1..25) { [Touch]::Move(0, $x, $y - $i * 12) }; [Touch]::Up(0)
		Start-Sleep 2
		[Touch]::Down(0, $r.R_ - 70, $r.B - 353); [Touch]::Up(0)
		Start-Sleep 2
	}
	if ($case.taps -and -not $NoMouse) {
		# Taps its way over the map until it meets a place.
		$r = [Frame]::Place(); [Touch]::Start()
		foreach ($y in 200, 240, 280, 320, 360) { foreach ($x in 60, 120, 180, 240) {
			if ((Get-ChildItem $logs | Sort-Object Name | Select-Object -Last 1 | Get-Content -Raw -Encoding UTF8) -match 'a place tapped') { break }
			[Touch]::Down(0, $r.L + $x, $r.T + $y); [Touch]::Up(0); Start-Sleep -Milliseconds 600
		} }
		Start-Sleep 1
	}
	if ($case.holds -and -not $NoMouse) {
		# Holds a finger, presses Measure, and taps two more places.
		$r = [Frame]::Place(); [Touch]::Start()
		[Touch]::Down(0, $r.L + 100, $r.T + 200); foreach ($i in 1..8) { Start-Sleep -Milliseconds 100; [Touch]::Move(0, $r.L + 100, $r.T + 200) }; [Touch]::Up(0)
		Start-Sleep 1
		[Touch]::Down(0, $r.L + 200, $r.B - 42); [Touch]::Up(0)
		Start-Sleep 1
		foreach ($p in @(230, 260), @(150, 330)) { [Touch]::Down(0, $r.L + $p[0], $r.T + $p[1]); [Touch]::Up(0); Start-Sleep -Milliseconds 700 }
		Start-Sleep 1
	}
	if ($case.moves -and -not $NoMouse) {
		# Drags the map with a flick, then zooms in with the wheel: 4 notches are two zoom levels.
		[Windows.Forms.Cursor]::Position = '500,420'
		[Mouse]::mouse_event(2, 0, 0, 0, 0)
		foreach ($i in 1..30) { [Mouse]::mouse_event(1, -6, -3, 0, 0); Start-Sleep -Milliseconds 15 }
		[Mouse]::mouse_event(4, 0, 0, 0, 0)
		Start-Sleep -Milliseconds 2500
		foreach ($i in 1..4) { [Mouse]::mouse_event(0x800, 0, 0, 120, 0); Start-Sleep -Milliseconds 60 }
		Start-Sleep 4
	}
	$alive = if ($id) { Get-Process -Id $id -ErrorAction SilentlyContinue }
	"== $($case.name), running: $([bool]$alive)"
	$log = Get-ChildItem $logs | Sort-Object Name | Select-Object -Last 1
	$text = if ($log) { Get-Content $log.FullName -Raw -Encoding UTF8 } else { '' }
	$text
	if ($case.moves -and -not $NoMouse -and $text -notmatch 'zoom 15\.20') { 'The wheel did not zoom the map.'; $failed = $true }
	if ($case.drags -and -not $NoMouse -and ($text -notmatch 'the sheet opens' -or $text -notmatch 'a place saved' -or $text -notmatch 'rest: .* turned -?0, tilted 0')) { 'The sheet, the button or the compass did not work.'; $failed = $true }
	if ($case.touches -and -not $NoMouse) {
		$rests = [regex]::Matches($text, 'rest: .* zoom ([\d.]+), turned (-?\d+), tilted (\d+)')
		$zoomed = $rests | Where-Object { [double] $_.Groups[1].Value -gt 14 -and [int] $_.Groups[2].Value -eq 0 }
		$tilted = $rests | Where-Object { [int] $_.Groups[3].Value -gt 10 }
		$turned = $rests | Where-Object { [Math]::Abs([int] $_.Groups[2].Value) -gt 60 }
		# After the storm one finger must still move the map.
		$end = $text.Substring([Math]::Max(0, $text.LastIndexOf('touch: 1 down')))
		$moves = $end -match 'touch: up, gesture 1, 0 left' -and $end -match 'rest: frame \d+, (\d+) frames' -and [int] $Matches[1] -gt 5
		"zooms: $([bool]$zoomed), tilts: $([bool]$tilted), turns: $([bool]$turned), moves after the storm: $moves"
		if (-not ($zoomed -and $tilted -and $turned -and $moves)) { $failed = $true }
	}
	if ($case.taps -and -not $NoMouse -and $text -notmatch 'a place tapped') { 'No tap met a place.'; $failed = $true }
	if ($case.holds -and -not $NoMouse -and ($text -notmatch 'a pin dropped' -or $text -notmatch 'measuring, points: 3')) { 'Holding or measuring did not work.'; $failed = $true }
	if ($case.searches -and $text -notmatch 'search: [1-9]\d* found') { 'The search found nothing.'; $failed = $true }
	$bad = if ($case.crashes) { $alive -or $text -notmatch 'CRASH: exception 0xC0000005, writing' -or $text -notmatch 'in \S+ Cartograph.exe\+' }
		elseif ($case.reports) { -not $alive -or $text -match 'making the map' }
		else { -not $alive -or $text -match 'STOPPED|CRASH|0x8000000C' -or ($text -split 'for its description').Count -ne 2 -or $text -notmatch 'stats: .*[1-9]\d* tiles' }
	if ($bad) { "FAILED: $($case.name)"; $failed = $true }
	$screen = [Windows.Forms.Screen]::PrimaryScreen.Bounds
	$shot = [Drawing.Bitmap]::new($screen.Width, $screen.Height)
	[Drawing.Graphics]::FromImage($shot).CopyFromScreen(0, 0, 0, 0, $shot.Size)
	$stream = [IO.MemoryStream]::new()
	$codec = [Drawing.Imaging.ImageCodecInfo]::GetImageEncoders() | Where-Object MimeType -eq 'image/jpeg'
	$quality = [Drawing.Imaging.EncoderParameters]::new(1)
	$quality.Param[0] = [Drawing.Imaging.EncoderParameter]::new([Drawing.Imaging.Encoder]::Quality, 70L)
	$shot.Save($stream, $codec, $quality)
	"PICTURE $($case.name) $([Convert]::ToBase64String($stream.ToArray()))"
	if ($alive) { Stop-Process -Id $id -Force }
	if (-not $case.crashes) { Remove-Item $logs\* -ErrorAction SilentlyContinue }
	Start-Sleep 2
}
if (-not $app) { $failed = $true }
Get-WinEvent -FilterHashtable @{ LogName = 'Application'; Id = 1000 } -MaxEvents 3 -ErrorAction SilentlyContinue | ForEach-Object Message
if ($failed) { throw 'The map did not run as it should.' }
