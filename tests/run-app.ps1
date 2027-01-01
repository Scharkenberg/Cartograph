# Installs the bundle on this computer, opens the map a few times, and prints its log and a small picture. The last run
# crashes on purpose, and the one after it must show the log of that.
param([string] $Folder, [switch] $NoMouse)
$ErrorActionPreference = 'Stop'
Import-Certificate -FilePath "$Folder\Cartograph.cer" -CertStoreLocation Cert:\LocalMachine\TrustedPeople | Out-Null
Add-AppxPackage -Path (Resolve-Path "$Folder\Cartograph.appxbundle")
$app = Get-AppxPackage Cartograph.App
"installed $($app.PackageFullName)"
$log = "$env:LOCALAPPDATA\Packages\$($app.PackageFamilyName)\LocalState\log.txt"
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
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
$failed = $false
if ($NoMouse) { 'The mouse is not tested here.' }
foreach ($case in @(
	@{ name = 'flat'; args = 'map log view=51.0504,13.7373,14.3,0,0' },
	@{ name = 'basic'; args = 'map log basic view=51.0504,13.7373,15.6,35,50' },
	@{ name = 'light'; args = 'map log light basic view=51.0504,13.7373,13.2,0,0'; moves = $true },
	@{ name = 'crash'; args = 'map crash'; crashes = $true },
	@{ name = 'report'; args = ''; reports = $true })) {
	$id = 0
	# An app that ends during its launch gives an error here.
	try { $id = [Launcher]::Start("$($app.PackageFamilyName)!App", $case.args) } catch { if (-not $case.crashes) { throw } }
	Start-Sleep $(if ($case.crashes -or $case.reports) { 5 } else { 8 })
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
	$text = if (Test-Path $log) { Get-Content $log -Raw -Encoding UTF8 } else { '' }
	$text
	if ($case.moves -and -not $NoMouse -and $text -notmatch 'zoom 15\.20') { 'The wheel did not zoom the map.'; $failed = $true }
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
	if (-not $case.crashes) { Remove-Item $log -ErrorAction SilentlyContinue }
	Start-Sleep 2
}
if (-not $app) { $failed = $true }
Get-WinEvent -FilterHashtable @{ LogName = 'Application'; Id = 1000 } -MaxEvents 3 -ErrorAction SilentlyContinue | ForEach-Object Message
if ($failed) { throw 'The map did not run as it should.' }
