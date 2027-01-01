# Installs the x86 package on this computer, opens the map a few times, and prints its diagnostics and a small picture.
param([string] $Package, [string] $Folder)
$ErrorActionPreference = 'Stop'
Import-Certificate -FilePath "$Folder\Cartograph.cer" -CertStoreLocation Cert:\LocalMachine\TrustedPeople | Out-Null
$dependencies = Get-ChildItem "$Folder\Dependencies\x86" -Filter *.appx | ForEach-Object FullName
Add-AppxPackage -Path $Package -DependencyPath $dependencies
$app = Get-AppxPackage Cartograph.App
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
foreach ($case in @(
	@{ name = 'flat'; args = 'log view=51.0504,13.7373,14.3,0,0' },
	@{ name = 'basic'; args = 'log basic view=51.0504,13.7373,15.6,35,50' },
	@{ name = 'far'; args = 'log basic view=51.0504,13.7373,7.5,0,0' })) {
	$id = [Launcher]::Start("$($app.PackageFamilyName)!App", $case.args)
	Start-Sleep 14
	$alive = Get-Process -Id $id -ErrorAction SilentlyContinue
	$log = "$env:LOCALAPPDATA\Packages\$($app.PackageFamilyName)\LocalState\diagnostics.txt"
	"== $($case.name), running: $([bool]$alive)"
	$text = if (Test-Path $log) { Get-Content $log -Raw } else { '' }
	$text
	if (-not $alive -or $text -match 'Stopped' -or $text -notmatch '[1-9]\d* tiles') { $failed = $true }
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
	Remove-Item $log -ErrorAction SilentlyContinue
	Start-Sleep 2
}
if (-not $app) { $failed = $true }
Get-WinEvent -FilterHashtable @{ LogName = 'Application'; Id = 1000 } -MaxEvents 3 -ErrorAction SilentlyContinue | ForEach-Object Message
if ($failed) { throw 'The map did not run as it should.' }
