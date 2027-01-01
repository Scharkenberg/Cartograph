# Run once, on your own PC: makes the one certificate that signs every build from then on, and copies it for GitHub.
# Paste it there as a new secret with the name SIGNING_CERTIFICATE. The certificate also stays in your own store, as a backup.
$ErrorActionPreference = 'Stop'
$cert = New-SelfSignedCertificate -Type Custom -Subject 'CN=Cartograph' -KeyUsage DigitalSignature -KeyExportPolicy Exportable -CertStoreLocation Cert:\CurrentUser\My -NotAfter (Get-Date).AddYears(10) -TextExtension '2.5.29.37={text}1.3.6.1.5.5.7.3.3', '2.5.29.19={text}'
$password = [guid]::NewGuid().ToString('N')
$file = Join-Path $env:TEMP "$password.pfx"
try
{
	Export-PfxCertificate -Cert $cert -FilePath $file -Password (ConvertTo-SecureString $password -AsPlainText -Force) | Out-Null
	Set-Clipboard ($password + ':' + [Convert]::ToBase64String([IO.File]::ReadAllBytes($file)))
}
finally { Remove-Item $file -ErrorAction SilentlyContinue }
Start-Process 'https://github.com/Scharkenberg/Cartograph/settings/secrets/actions/new'
'Copied. Name: SIGNING_CERTIFICATE. Secret: paste. Then press "Add secret" and do not paste it anywhere else.'
