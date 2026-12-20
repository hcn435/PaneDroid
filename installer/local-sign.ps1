# Only for development. Never change Root or TrustedPublisher for this test.
$ErrorActionPreference='Stop'
$subject='CN=PaneDroid Local Test (hcn435)'
$certs=@(Get-ChildItem Cert:\CurrentUser\My -CodeSigningCert | Where-Object { $_.Subject -eq $subject -and $_.HasPrivateKey -and $_.NotAfter -gt (Get-Date) })
if(!$certs.Count){
    $certs=@(New-SelfSignedCertificate -Type CodeSigningCert -Subject $subject -CertStoreLocation Cert:\CurrentUser\My -KeyAlgorithm RSA -KeyLength 3072 -HashAlgorithm SHA256 -KeyExportPolicy NonExportable -NotAfter (Get-Date).AddYears(2))
}
if($certs.Count -ne 1){throw 'Ambiguous local signing identity'}
$cert=$certs[0]
$signtool=(Get-ChildItem 'C:\Program Files (x86)\Windows Kits\10\bin\*\x64\signtool.exe' | Sort-Object FullName -Descending | Select-Object -First 1).FullName
if(!$signtool){throw 'Install the Windows SDK x64 signing tools'}
$verifyZip='build\osslsigncode.zip'
if(!(Test-Path $verifyZip)){
    Invoke-WebRequest 'https://github.com/mtrojnar/osslsigncode/releases/download/2.16/osslsigncode-2.16-windows-amd64.zip' -OutFile $verifyZip
}
if((Get-FileHash $verifyZip).Hash -ne '125903750deb7b633c57a81fe3c6ae945a271c30e382b9413a2af4e4d6248ee3'){throw 'Unexpected verifier archive'}
Expand-Archive $verifyZip build\osslsigncode -Force
$verifier=(Resolve-Path 'build\osslsigncode\osslsigncode-2.16-windows-amd64\osslsigncode.exe').Path
$publicCert='build\local-test-public.pem'
$cert.ExportCertificatePem() | Set-Content $publicCert -Encoding ascii
function Set-LocalTestSignature([string]$File) {
    & $signtool sign /s My /sha1 $cert.Thumbprint /fd SHA256 /d 'PaneDroid LOCAL TEST ONLY' $File
    if($LASTEXITCODE){throw "Signing failed for $File"}
}
function Test-LocalTestSignature([string]$File) {
    $auth=Get-AuthenticodeSignature -LiteralPath $File
    if($auth.SignerCertificate.Thumbprint -ne $cert.Thumbprint){throw "Incorrect signer for $File"}
    $result=& $verifier verify -CAfile $publicCert -in $File 2>&1
    if($LASTEXITCODE){throw "Verification failed for $File. $($result -join ' ')"}
    "PASS SHA256 $((Get-FileHash -LiteralPath $File).Hash) $([IO.Path]::GetFileName($File))"
}
