# PowerShell 7 / Windows. All private signing material stays outside the checkout.
param(
    [switch]$InitializeKey,
    [string]$Sdk=(Join-Path $env:LOCALAPPDATA 'Android\Sdk'),
    [string]$Version='0.1.4',
    [ValidateRange(1,2100000000)][int]$Code=104
)
$ErrorActionPreference='Stop'
if($Version -notmatch '^\d+\.\d+\.\d+$'){throw 'Use a numeric release version'}
$root=Split-Path $PSScriptRoot
$storage=Join-Path $env:LOCALAPPDATA 'PaneDroid-Signing'
$key=Join-Path $storage 'PaneDroid-Android.p12'
$secret=Join-Path $storage 'android-password.dpapi'
$alias='panedroid-release'
$dir=Join-Path $root 'build\android-release'
$dist=Join-Path $root "dist\$Version"
$tools=Join-Path $Sdk 'build-tools\36.0.0'
$applicationId='io.github.hcn435.panedroid'
New-Item -ItemType Directory -Force $dir,$dist | Out-Null
function Invoke-AndroidTool([string]$File,[string[]]$Parameters) {
    & $File @Parameters
    if($LASTEXITCODE -ne 0){throw "$File failed ($LASTEXITCODE)"}
}
$pin="$PSScriptRoot\release-cert.sha256"
if($InitializeKey -and (Test-Path $pin)){throw 'A release certificate is pinned. Restore that key, or use a separate identity and app ID for a fork.'}
if(!$InitializeKey -and !(Test-Path $pin)){throw 'Missing release certificate pin'}
if(!(Test-Path $storage) -and $InitializeKey){
    $null=New-Item -ItemType Directory $storage
    $acl=Get-Acl $storage
    $acl.SetAccessRuleProtection($true,$false)
    foreach($sid in @([System.Security.Principal.WindowsIdentity]::GetCurrent().User,[System.Security.Principal.SecurityIdentifier]::new('S-1-5-18'))){
        $acl.AddAccessRule([System.Security.AccessControl.FileSystemAccessRule]::new($sid,'FullControl','ContainerInherit,ObjectInherit','None','Allow'))
    }
    Set-Acl -LiteralPath $storage -AclObject $acl
}
if(!(Test-Path $storage) -or !(Get-Acl $storage).AreAccessRulesProtected){throw 'Create a private signing directory first'}
if($InitializeKey -and ((Test-Path $key) -or (Test-Path $secret))){throw 'Signing identity exists. Rebuild without -InitializeKey.'}
if(!$InitializeKey -and (!(Test-Path $key) -or !(Test-Path $secret))){throw 'No local release key. Restore the existing identity, do not silently replace it.'}

& "$PSScriptRoot\build-app.ps1" -Sdk $Sdk -Variant release -Version $Version -Code $Code
Copy-Item "$PSScriptRoot\app\build\outputs\apk\release\app-release-unsigned.apk" "$dir\aligned.apk" -Force
$envName='PANEDROID_TEMP_SIGN_PASS'
try {
    if($InitializeKey){
        $pass=[Convert]::ToBase64String([Security.Cryptography.RandomNumberGenerator]::GetBytes(36))
        $sealed=[Security.Cryptography.ProtectedData]::Protect([Text.Encoding]::UTF8.GetBytes($pass),$null,[Security.Cryptography.DataProtectionScope]::CurrentUser)
        $stream=[IO.File]::Open($secret,[IO.FileMode]::CreateNew)
        try{$stream.Write($sealed,0,$sealed.Length)}finally{$stream.Dispose()}
    }else{
        $pass=[Text.Encoding]::UTF8.GetString([Security.Cryptography.ProtectedData]::Unprotect([IO.File]::ReadAllBytes($secret),$null,[Security.Cryptography.DataProtectionScope]::CurrentUser))
    }
    [Environment]::SetEnvironmentVariable($envName,$pass,'Process')
    if($InitializeKey){
        Invoke-AndroidTool keytool @('-genkeypair','-alias',$alias,'-keystore',$key,'-storetype','PKCS12','-storepass:env',$envName,'-keyalg','RSA','-keysize','4096','-sigalg','SHA256withRSA','-validity','14610','-dname','CN=PaneDroid Android Release, OU=hcn435')
    }
    Invoke-AndroidTool keytool @('-exportcert','-keystore',$key,'-alias',$alias,'-storepass:env',$envName,'-file',"$dir\android-release.cer")
    $certHash=(Get-FileHash "$dir\android-release.cer").Hash

    if((Test-Path $pin) -and (Get-Content $pin -Raw).Trim() -ne $certHash){throw 'Wrong Android release certificate'}
    Invoke-AndroidTool java @('-jar',"$tools\lib\apksigner.jar",'sign','--ks',$key,'--ks-key-alias',$alias,'--ks-pass',"env:$envName",'--v2-signing-enabled','true','--v3-signing-enabled','true','--v4-signing-enabled','false','--out',"$dir\signed.apk","$dir\aligned.apk")
}finally{
    [Environment]::SetEnvironmentVariable($envName,$null,'Process')
    $pass=$null
}
$info=Invoke-AndroidTool java @('-jar',"$tools\lib\apksigner.jar",'verify','--min-sdk-version','24','--verbose','--print-certs',"$dir\signed.apk")
if(!($info -match "certificate SHA-256 digest: $certHash")){throw 'Release signer did not match'}
foreach($scheme in 'v2','v3'){
    if(!($info -match "^Verified using $scheme .+: true$")){throw "Missing $scheme signature"}
}
if(!($info -match '^Number of signers: 1$')){throw 'Multiple APK signers'}
$info | Select-String 'Verified using v[23] |Signer #1 certificate (DN|SHA-256)|key size' | ForEach-Object Line
Invoke-AndroidTool "$tools\zipalign.exe" @('-c','4',"$dir\signed.apk")
$badging=Invoke-AndroidTool "$tools\aapt2.exe" @('dump','badging',"$dir\signed.apk")
if(!($badging -match "package: name='$applicationId' versionCode='$Code' versionName='$Version'") -or !($badging -match "launchable-activity: name='local.extdisplay.app.SetupActivity'")){throw 'Release identity or activity mismatch'}
if(!(Test-Path $pin)){$certHash | Set-Content $pin -Encoding ascii}
Copy-Item "$dir\signed.apk" "$dist\PaneDroid-$Version-Android.apk" -Force
@("Package $applicationId $Version ($Code)","APK SHA256 $((Get-FileHash "$dir\signed.apk").Hash)",
    'Android 10+ (API 29). Signature verification also covers API 24 to check v2 and v3.',
    'zipalign -c 4 PASS')+$info | Set-Content "$dist\Android-verification.txt" -Encoding utf8
Write-Output "Verified $applicationId $Version ($Code)"


