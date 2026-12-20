# Assemble only known artifacts. No directory-wide copy of build outputs or signing state.
param([switch]$LocalSign)
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot
$version='0.1.4'
$suffix=if($LocalSign){'-local-test'}else{''}
$dir="$root\dist\$version$suffix"
$kind=if($LocalSign){'local-test'}else{'preview'}
$archive="$root\PaneDroid-$version-$kind.zip"
$msi="PaneDroid-Setup-$version-x64$suffix.msi"
$hash=(Get-FileHash "$dir\$msi").Hash
$report=Get-Content "$dir\ICE-report.txt"
$checks=@($report | Where-Object {$_ -match '^ICE\d+ rc=0$'} | Sort-Object -Unique)
if($report -notcontains "SHA256 $hash" -or $checks.Count -ne 104 -or !($report -match '^ICE complete=104/104 errors=0 warnings=\d+$')){throw 'Missing or stale ICE report'}
$files=@($msi,'ICE-report.txt','LICENSE','THIRD_PARTY_NOTICES.md','VDD-LICENSE.txt','使用说明.txt')
Copy-Item "$root\LICENSE","$root\THIRD_PARTY_NOTICES.md","$root\installer\VDD-LICENSE.txt" -Destination $dir -Force
if($LocalSign){
    $files+=@('Windows-verification.txt','local-test-public.pem')
    $audit=Get-Content "$dir\Windows-verification.txt"
    if($audit -notcontains "PASS SHA256 $hash $msi" -or @($audit -match '^PASS SHA256 ').Count -ne 6){throw 'Missing local signature audit'}
    $text=Get-Content "$dir\local-test-public.pem" -Raw
    if($text -notmatch '\A-----BEGIN CERTIFICATE-----[\r\nA-Za-z0-9+/=]+-----END CERTIFICATE-----\s*\z'){throw 'Not a public test certificate'}
    $pub=[Security.Cryptography.X509Certificates.X509Certificate2]::CreateFromPem($text)
    if($pub.Thumbprint -ne (Get-AuthenticodeSignature "$dir\$msi").SignerCertificate.Thumbprint){throw 'Unexpected test certificate'}
    @'
PaneDroid 0.1.4 仅供本地验签测试。请勿公开发布或导入证书。

MSI 和 5 个自有 EXE 使用本地测试证书签名，Windows 默认不信任该证书。local-test-public.pem 仅含公钥证书。
Windows-verification.txt 记录使用此证书验证的结果。ICE-report.txt 为最终 MSI 校验报告。
该安装包会升级已有的 PaneDroid 预览版。若要保留本机 0.1.2，请勿运行安装包。
局域网画面明文传输且无配对。请只在可信隔离网络上使用。
'@ | Set-Content "$dir\使用说明.txt" -Encoding utf8
}else{
    if((Get-AuthenticodeSignature "$dir\$msi").Status -ne 'NotSigned'){throw 'Unexpected Windows signature. Review release policy before distribution.'}
    $apk="PaneDroid-$version-Android.apk"
    $android=Get-Content "$dir\Android-verification.txt"
    $pin=(Get-Content "$root\android\release-cert.sha256" -Raw).Trim()
    if($android -notcontains "APK SHA256 $((Get-FileHash "$dir\$apk").Hash)" -or $android -notcontains "Signer #1 certificate SHA-256 digest: $pin" -or @($android -match '^Verified using v[23] .+: true$').Count -ne 2){throw 'Missing or stale Android audit'}
    Copy-Item "$root\android\app\src\main\assets\licenses\Apache-2.0.txt" "$dir\Apache-2.0.txt" -Force
    Copy-Item "$root\android\app\src\main\assets\licenses\NOTICE.txt" "$dir\Android-NOTICE.txt" -Force
    $files+=@('Apache-2.0.txt','Android-NOTICE.txt',$apk,'Android-verification.txt','clean-test.ps1','preview-0.1.4.md','code-signing.md','release-cert.sha256','usage.md')
    Copy-Item "$root\docs\usage.md","$root\installer\clean-test.ps1","$root\android\release-cert.sha256" -Destination $dir -Force
    Copy-Item "$root\docs\usage.md" "$dir\使用说明.txt" -Force
    (Get-Content "$root\docs\code-signing.md" -Raw).Replace('../android/release-cert.sha256','release-cert.sha256').Replace('../THIRD_PARTY_NOTICES.md','THIRD_PARTY_NOTICES.md') | Set-Content "$dir\code-signing.md" -Encoding utf8
    (Get-Content "$root\docs\preview-$version.md" -Raw).Replace('[0.1.2 测试](preview-0.1.2.md)','仓库中的 0.1.2 测试记录') | Set-Content "$dir\preview-$version.md" -Encoding utf8
}
$hashes=foreach($name in ($files | Sort-Object)){
    "$((Get-FileHash -LiteralPath "$dir\$name").Hash)  $name"
}
$hashes | Set-Content "$dir\SHA256SUMS.txt" -Encoding utf8
$files+='SHA256SUMS.txt'
$paths=@($files | ForEach-Object {Join-Path $dir $_})
Compress-Archive -LiteralPath $paths -DestinationPath $archive -Force
$zip=[IO.Compression.ZipFile]::OpenRead($archive)
try{
    if(Compare-Object ($files | Sort-Object) ($zip.Entries.FullName | Sort-Object)){throw 'Unexpected ZIP contents'}
    foreach($entry in $zip.Entries){
        $stream=$entry.Open()
        try{$actual=(Get-FileHash -InputStream $stream).Hash}finally{$stream.Dispose()}
        if($actual -ne (Get-FileHash -LiteralPath "$dir\$($entry.Name)").Hash){throw "ZIP verification failed: $($entry.Name)"}
    }
    "Verified $($zip.Entries.Count) entries in $archive"
}finally{$zip.Dispose()}
Get-FileHash $archive | ForEach-Object Hash
