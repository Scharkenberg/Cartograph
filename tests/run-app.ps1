# A short check on the build machine: installs the bundle, opens the map twice, and prints the log and a picture of each.
param([string] $Folder)
$ErrorActionPreference = 'Stop'
Import-Certificate -FilePath "$Folder\Cartograph.cer" -CertStoreLocation Cert:\LocalMachine\TrustedPeople | Out-Null
Add-AppxPackage -Path (Resolve-Path "$Folder\Cartograph.appxbundle")
$app = Get-AppxPackage Cartograph.App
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
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
$failed = $false
foreach ($arguments in 'map log dark size=640,500 view=51.0270,13.6700,12,0,0', 'map log dark size=640,500 view=51.0270,13.6700,13,0,0', 'map log light size=640,500 view=51.0270,13.6700,12.5,0,0', 'map log dark size=640,500 view=51.0650,13.6750,13,0,0',
	'map log light region=dresden size=360,640 view=51.0504,13.7373,16,0,0',
	'map log light size=360,640 view=51.0504,13.7373,16,0,0 find=pulverturm pick',
	'map log dark size=360,640 view=51.0504,13.7373,16,0,0 find=pulverturm pick tohere',
	'map log dark size=360,640 view=51.0504,13.7373,16,0,0 find=kirche',
	'map log light size=360,640 view=51.0504,13.7373,16,0,0 find=pulverturm pick measure',
	'map log dark size=360,640 view=51.0504,13.7373,16,0,0 layers',
	'map log light size=360,640 view=51.0504,13.7373,16,0,0 area',
	'map log light size=360,640 view=51.0504,13.7373,16,0,0 settings opened',
	'map log dark size=1000,600 view=51.0504,13.7373,16,0,0 settings opened',
	'map log light size=360,640 view=51.0504,13.7373,16,0,0 find=pulverturm pick from=51.0640,13.7460 along',
	'map log dark size=1000,600 view=51.0504,13.7373,16,0,0 find=pulverturm pick from=51.0640,13.7460',
	'map log light size=360,640 view=51.0504,13.7373,16,0,0 find=pirna pick from=51.0640,13.7460 drive=8700',
	'map log dark size=640,360 view=51.0504,13.7373,16,0,0 find=pirna pick from=51.0640,13.7460 drive=26600',
	'map log light size=360,640 view=51.0504,13.7373,16,0,0 find=pulverturm pick from=51.0640,13.7460 bike drive=900',
	'map log light size=360,640 view=51.0504,13.7373,16,0,0 find=pulverturm pick from=51.0640,13.7460 foot drive=99999') {
	$id = [Launcher]::Start("$($app.PackageFamilyName)!App", $arguments)
	Start-Sleep $(if ($arguments -match 'region=|drive=') { 20 } else { 10 })
	$alive = Get-Process -Id $id -ErrorAction SilentlyContinue
	$text = Get-ChildItem $logs | Sort-Object Name | Select-Object -Last 1 | Get-Content -Raw -Encoding UTF8
	"== $arguments"
	$text
	if ($arguments -match 'region=' -and $text -notmatch 'region 1: here, (\d+) of \1 tiles') { 'FAILED: the region is not complete'; $failed = $true }
	if (-not $alive -or $text -match 'STOPPED|CRASH' -or $text -notmatch 'stats: .*[1-9]\d* tiles') { 'FAILED'; $failed = $true }
	$screen = [Windows.Forms.Screen]::PrimaryScreen.Bounds
	$shot = [Drawing.Bitmap]::new($screen.Width, $screen.Height)
	[Drawing.Graphics]::FromImage($shot).CopyFromScreen(0, 0, 0, 0, $shot.Size)
	$stream = [IO.MemoryStream]::new()
	$shot.Save($stream, [Drawing.Imaging.ImageFormat]::Jpeg)
	"PICTURE $([Convert]::ToBase64String($stream.ToArray()))"
	if ($alive) { Stop-Process -Id $id -Force }
	Start-Sleep 1
}
if ($failed) { throw 'The map did not run as it should.' }
