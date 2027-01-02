# A short check on the build machine: installs the bundle, opens the map twice, and prints the log and a picture of each.
# The workflow "Pictures" gives other cases; there "cut=5" takes the network from the app after five seconds, and "cut=0" before it starts;
# "keys={TAB}^f" types on the keyboard, as SendKeys writes it.
param([string] $Folder, [int] $Seconds = 8, [string[]] $Cases = (
	'map log dark offline=51.03,13.70,51.07,13.78 size=360,640 layers view=51.0504,13.7373,17,0,0',
	'map log light basic size=1000,600 view=51.0504,13.7373,17.5,0,0 find=frauenkirche pick'))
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
  // Windows' processor times count whole clock ticks and miss work that is shorter, such as a map that draws 45 frames a second.
  [DllImport("kernel32.dll", SetLastError = true)] static extern bool QueryProcessCycleTime(IntPtr process, out ulong cycles);
  public static double Cycles(IntPtr process) { ulong n; if (!QueryProcessCycleTime(process, out n)) throw new System.ComponentModel.Win32Exception(); return n; }
}
'@
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
function Cut-Network {
	$sid = Get-ChildItem 'HKCU:\Software\Classes\Local Settings\Software\Microsoft\Windows\CurrentVersion\AppContainer\Mappings' | Where-Object { $_.GetValue('Moniker') -eq $app.PackageFamilyName } | Select-Object -First 1 -ExpandProperty PSChildName
	Set-NetFirewallProfile -All -Enabled True
	New-NetFirewallRule -DisplayName CartographCut -Direction Outbound -Action Block -Package $sid | Out-Null
	"cut: $sid"
}
$perMs = (Get-CimInstance Win32_Processor | Select-Object -First 1).MaxClockSpeed * 1000
$failed = $false
foreach ($arguments in $Cases) {
	$wait = if ($arguments -match 'cut=(\d+)') { [int]$Matches[1] } else { -1 }
	if ($wait -eq 0) { Cut-Network }
	$id = [Launcher]::Start("$($app.PackageFamilyName)!App", $arguments)
	if ($wait -gt 0) { Start-Sleep $wait; Cut-Network; Start-Sleep ($Seconds - 3 - $wait) } else { Start-Sleep ($Seconds - 3) }
	if ($arguments -match 'keys=(\S+)') { [Windows.Forms.SendKeys]::SendWait($Matches[1]) }
	$alive = Get-Process -Id $id -ErrorAction SilentlyContinue
	$before = if ($alive) { [Launcher]::Cycles($alive.Handle) / $perMs }
	Start-Sleep 3
	$alive = Get-Process -Id $id -ErrorAction SilentlyContinue
	$after = if ($alive) { [Launcher]::Cycles($alive.Handle) / $perMs }
	$text = Get-ChildItem $logs | Sort-Object Name | Select-Object -Last 1 | Get-Content -Raw -Encoding UTF8
	"== $arguments"
	$text
	if ($alive) { 'processor: {0:n1} ms in the last 3 s, {1:n0} ms before; {2:n0} MB' -f ($after - $before), $before, ($alive.PrivateMemorySize64 / 1MB) }
	if ($arguments -match ' light basic ' -and $text -notmatch 'region 1: here, (\d+) of \1 tiles') { 'FAILED: the region is not complete'; $failed = $true }
	if (-not $alive -or $text -match 'STOPPED|CRASH' -or $text -notmatch 'stats: .*[1-9]\d* tiles') { 'FAILED'; $failed = $true }
	$screen = [Windows.Forms.Screen]::PrimaryScreen.Bounds
	$shot = [Drawing.Bitmap]::new($screen.Width, $screen.Height)
	[Drawing.Graphics]::FromImage($shot).CopyFromScreen(0, 0, 0, 0, $shot.Size)
	$stream = [IO.MemoryStream]::new()
	$shot.Save($stream, [Drawing.Imaging.ImageFormat]::Jpeg)
	"PICTURE $([Convert]::ToBase64String($stream.ToArray()))"
	if ($alive) { Stop-Process -Id $id -Force }
	if ($wait -ge 0) { Remove-NetFirewallRule -DisplayName CartographCut }
	Start-Sleep 1
}
if ($failed) { throw 'The map did not run as it should.' }
