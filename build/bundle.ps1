# Builds the app for the given processors and puts all of it into one signed file in dist.
# Microsoft's C++ libraries go inside, so that nothing else has to be installed first.
param([string] $Version, [string[]] $Platforms = ('ARM', 'ARM64', 'Win32', 'x64'), [string] $Name = 'Cartograph')
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
$vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -property installationPath
$kit = "${env:ProgramFiles(x86)}\Windows Kits\10\bin\10.0.19041.0\x64"
$dumpbin = (Get-ChildItem "$vs\VC\Tools\MSVC\*\bin\Hostx64\x64\dumpbin.exe")[-1].FullName
$work = "$root\out"; $trees = "$root\trees"; $dist = "$root\dist"
Remove-Item $work, $dist -Recurse -Force -ErrorAction SilentlyContinue
New-Item $work, $dist, "$work\parts" -ItemType Directory | Out-Null
function Run($exe) { & $exe @args | Out-File "$work\last.txt"; if ($LASTEXITCODE) { Get-Content "$work\last.txt" -Tail 30; throw "$exe failed" } }

$manifest = "$root\src\Cartograph.App\Package.appxmanifest"
(Get-Content $manifest -Raw) -replace '(<Identity [^>]*Version=)"[^"]*"', "`$1`"$Version`"" | Set-Content $manifest
Run nuget restore "$root\src\packages.config" -PackagesDirectory "$root\src\packages"

# Each processor in a copy of its own: the generated headers of two builds would meet in one folder. The copies may come from an
# earlier build, with all that it compiled. Only files with another content are replaced, so only what needs them is compiled.
foreach ($p in $platforms) {
	$to = New-Item "$trees\$p" -ItemType Directory -Force
	$files = @(Get-ChildItem "$root\src" -Recurse -File | ForEach-Object { $_.FullName.Substring("$root\src\".Length) })
	if (Test-Path "$to\sources.txt") { Get-Content "$to\sources.txt" | Where-Object { $_ -notin $files } | ForEach-Object { Remove-Item "$to\$_" -ErrorAction SilentlyContinue } }
	$new = @($files | Where-Object { -not (Test-Path "$to\$_") -or (Get-FileHash "$to\$_").Hash -ne (Get-FileHash "$root\src\$_").Hash })
	foreach ($f in $new) {
		New-Item (Split-Path "$to\$f") -ItemType Directory -Force | Out-Null
		Copy-Item "$root\src\$f" "$to\$f" -Force
		(Get-Item "$to\$f").LastWriteTime = Get-Date
	}
	Set-Content "$to\sources.txt" $files
	Get-ChildItem $to -Recurse -Directory -Filter AppPackages | Remove-Item -Recurse
	"$p`: $($new.Count) of $($files.Count) files are new"
}
$results = $platforms | ForEach-Object -Parallel {
	$log = & "$using:vs\MSBuild\Current\Bin\MSBuild.exe" "$using:trees\$_\Cartograph.App\Cartograph.App.vcxproj" /p:Configuration=Release /p:Platform=$_ "/p:SolutionDir=$using:trees\$_\" /v:m /nologo /clp:PerformanceSummary
	[pscustomobject]@{ Platform = $_; Code = $LASTEXITCODE; Log = $log }
}
foreach ($r in $results) { "== $($r.Platform), the slowest steps"; $r.Log | Where-Object { $_ -match '^\s*(\d+) ms\s+\S+\s+\d+ calls' -and [int]$Matches[1] -gt 2000 } }
foreach ($r in $results) { if ($r.Code) { "== $($r.Platform)"; $r.Log | Select-String 'error|warning C' | Select-Object -Unique -First 30 } }
if ($results | Where-Object Code) { throw 'The build failed.' }

foreach ($p in $platforms) {
	$appx = @(Get-ChildItem "$trees\$p" -Recurse -Include *.appx, *.msix | Where-Object { $_.FullName -match 'AppPackages' -and $_.FullName -notmatch 'Dependencies' })
	if ($appx.Count -ne 1) { throw "$p packages: $($appx.Count)" }
	$processor = @{ Win32 = 'x86' }[$p] ?? $p
	$to = "$work\unpacked-$p"
	Run "$kit\makeappx.exe" unpack /o /p $appx[0].FullName /d $to
	# The same C++ library for all, see Cartograph.Compile.props. For ARM32 there is only this edition of it.
	$from = "$vs\VC\Redist\MSVC\14.29.30133\$(if ($p -eq 'ARM') { 'onecore\' })$processor\Microsoft.VC142.CRT"
	# The libraries that the app needs, and those that these need.
	$look = [Collections.Generic.Queue[string]]::new([string[]](Get-ChildItem $to -Include *.exe, *.dll -Recurse).FullName)
	while ($look.Count) {
		& $dumpbin /dependents $look.Dequeue() | Select-String '^\s+(\S+\.dll)\s*$' | ForEach-Object { $_.Matches[0].Groups[1].Value } | ForEach-Object {
			if ($_ -match '_app\.dll$') { throw "$p needs $_, which is of another C++ library." }
			if ((Test-Path "$from\$_") -and -not (Test-Path "$to\$_")) { Copy-Item "$from\$_" $to; $look.Enqueue("$to\$_") }
		}
	}
	if ($p -eq 'ARM64') {
		foreach ($f in Get-ChildItem $to -File -Include *.exe, *.dll -Recurse) {
			$signed = (& $dumpbin /disasm $f.FullName | Select-String '\bpacibsp\b').Count
			"ARM64 $($f.Name): $signed functions with signed return addresses"
			if ($signed -gt 1) { throw "$($f.Name) would end the app on build 15254." }
		}
	}
	$m = "$to\AppxManifest.xml"
	(Get-Content $m -Raw) -replace '\s*<PackageDependency [^>]*VCLibs[^>]*/>', '' | Set-Content $m
	Remove-Item "$to\AppxBlockMap.xml", "$to\AppxSignature.p7x", "$to\AppxMetadata" -Recurse -ErrorAction SilentlyContinue
	Run "$kit\makeappx.exe" pack /o /d $to /p "$work\parts\Cartograph-$processor.appx"
	"$processor`: $((Get-ChildItem $to -File).Name -join ', ')"
	# To find a place in the code from a crash log: the map's own functions, by their distance from the start of the file.
	$maps = Get-ChildItem "$trees\$p" -Recurse -Filter *.map
	New-Item "$work\symbols\$processor" -ItemType Directory -Force | Out-Null
	$maps | Copy-Item -Destination "$work\symbols\$processor"
	$maps.Directory | Select-Object -Unique | Get-ChildItem -Filter *.pdb | Copy-Item -Destination "$work\symbols\$processor"
	foreach ($d in "$to\Cartograph.Maps.dll", "$to\Cartograph.exe") {
		"IMPORTS $processor $(Split-Path $d -Leaf): " + ((& $dumpbin /imports $d | Select-String '^\s+(\S+\.dll)\s*$|^\s+[0-9A-F]+ (\S+)\s*$' | ForEach-Object { $_.Matches[0].Value.Trim() -replace '^[0-9A-F]+ ', '' }) -join ' ')
	}
}
Run "$kit\makeappx.exe" bundle /o /bv $Version /d "$work\parts" /p "$dist\$Name.appxbundle"
# The same certificate for every build, when GitHub holds one (build\make-certificate.ps1); else one just for this build.
if ($env:SIGNING_CERTIFICATE)
{
	$password, $data = $env:SIGNING_CERTIFICATE.Trim() -split ':', 2
	$pfx = Join-Path ([IO.Path]::GetTempPath()) 'signing.pfx'
	[IO.File]::WriteAllBytes($pfx, [Convert]::FromBase64String($data))
	try { $cert = Import-PfxCertificate -FilePath $pfx -CertStoreLocation Cert:\CurrentUser\My -Password (ConvertTo-SecureString $password -AsPlainText -Force) }
	finally { Remove-Item $pfx }
}
else { $cert = New-SelfSignedCertificate -Type Custom -Subject 'CN=Cartograph' -KeyUsage DigitalSignature -CertStoreLocation Cert:\CurrentUser\My -NotAfter (Get-Date).AddYears(10) -TextExtension '2.5.29.37={text}1.3.6.1.5.5.7.3.3', '2.5.29.19={text}' }
Export-Certificate -Cert $cert -FilePath "$dist\Cartograph.cer" | Out-Null
Run "$kit\signtool.exe" sign /fd SHA256 /sha1 $cert.Thumbprint "$dist\$Name.appxbundle"
Get-ChildItem $dist | ForEach-Object { "$($_.Name) $($_.Length) bytes" }
