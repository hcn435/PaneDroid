$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Security

$root = Split-Path -Parent $PSScriptRoot
$catalogPath = Join-Path $root 'build\phase0-driver\package\extdisplayphase0.cat'
$pfxPath = Join-Path $root 'build\phase0-driver\test-signing\phase0.pfx'
$password = Read-Host 'Local test certificate PFX password' -AsSecureString
$certificate = [System.Security.Cryptography.X509Certificates.X509Certificate2]::new(
    $pfxPath, $password, [System.Security.Cryptography.X509Certificates.X509KeyStorageFlags]::EphemeralKeySet)
try {
    $catalog = [System.Security.Cryptography.Pkcs.SignedCms]::new()
    $catalog.Decode([System.IO.File]::ReadAllBytes($catalogPath))
    if ($catalog.SignerInfos.Count -ne 0 -or $catalog.ContentInfo.ContentType.Value -ne '1.3.6.1.4.1.311.10.1') {
        throw 'Expected an unsigned Windows driver catalog. Rebuild the driver package before signing.'
    }
    $signer = [System.Security.Cryptography.Pkcs.CmsSigner]::new($certificate)
    $signer.DigestAlgorithm = [System.Security.Cryptography.Oid]::new('2.16.840.1.101.3.4.2.1')
    $signer.IncludeOption = [System.Security.Cryptography.X509Certificates.X509IncludeOption]::EndCertOnly
    $catalog.ComputeSignature($signer, $true)
    $catalog.CheckSignature($true)
    [System.IO.File]::WriteAllBytes($catalogPath, $catalog.Encode())
    $observedSigner = (Get-AuthenticodeSignature -LiteralPath $catalogPath).SignerCertificate
    if (-not $observedSigner -or $observedSigner.Thumbprint -ne $certificate.Thumbprint) {
        throw 'Windows did not identify the expected catalog signer.'
    }
    Write-Output "Catalog signature integrity verified. Thumbprint: $($observedSigner.Thumbprint)"
} finally {
    $certificate.Dispose()
    $password.Dispose()
}
