# Requires PowerShell 7 on Windows and JDK 21. The private key never enters the project.
param(
    [ValidateSet('Backup','Restore')][string]$Mode='Backup',
    [string]$Path
)
$ErrorActionPreference='Stop'
$store=Join-Path $env:LOCALAPPDATA 'PaneDroid-Signing'
$key=Join-Path $store 'PaneDroid-Android.p12'
$secret=Join-Path $store 'android-password.dpapi'
$pin=(Get-Content "$PSScriptRoot\release-cert.sha256" -Raw).Trim()
if(!$Path){$Path=(Read-Host '输入离线备份文件的完整路径，例如 E:\PaneDroid-backup.p12').Trim('"')}
$Path=$ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Path)
if([IO.Path]::GetExtension($Path) -ine '.p12'){throw '请使用 .p12 文件名。'}
foreach($dir in @((Split-Path $PSScriptRoot),$store)){
    if($Path.StartsWith($dir+'\',[StringComparison]::OrdinalIgnoreCase)){throw '请选择仓库及本机签名目录以外的位置。'}
}
if($Mode -eq 'Backup'){
    if((Test-Path -LiteralPath $Path) -or !(Test-Path -LiteralPath (Split-Path $Path))){throw '需要已存在的目录和全新的文件名。'}
    if(!(Test-Path $key) -or !(Test-Path $secret)){throw '未找到本机密钥和受保护密码。'}
}else{
    if(!(Test-Path -LiteralPath $Path -PathType Leaf)){throw '找不到备份文件。'}
    if((Test-Path $key) -or (Test-Path $secret)){throw '本机已有密钥材料，不覆盖。'}
}
function Read-PrivatePassword([string]$Prompt){
    $value=Read-Host $Prompt -AsSecureString
    try{[Net.NetworkCredential]::new('user',$value).Password}finally{$value.Dispose()}
}
function Test-ReleaseIdentity([string]$File,[string]$Password){
    $flags=[Security.Cryptography.X509Certificates.X509KeyStorageFlags]::EphemeralKeySet
    $identity=[Security.Cryptography.X509Certificates.X509Certificate2]::new($File,$Password,$flags)
    try{
        if(!$identity.HasPrivateKey -or $identity.GetCertHashString('SHA256') -ne $pin){throw '签名身份不匹配。'}
    }finally{$identity.Dispose()}
}
try{
    $password=Read-PrivatePassword '请输入离线备份密码（不显示）'
    if($Mode -eq 'Backup'){
        if($password -cnotmatch '^[\x20-\x7e]{16,}$'){throw '请使用至少 16 位可打印英文字符、数字或符号作为密码。'}
        if($password -cne (Read-PrivatePassword '再次输入备份密码')){throw '两次输入不一致。'}
        $live=[Text.Encoding]::UTF8.GetString([Security.Cryptography.ProtectedData]::Unprotect([IO.File]::ReadAllBytes($secret),$null,[Security.Cryptography.DataProtectionScope]::CurrentUser))
        $src=$key; $dest=$Path; $srcPass=$live; $destPass=$password
    }else{
        $live=[Convert]::ToBase64String([Security.Cryptography.RandomNumberGenerator]::GetBytes(36))
        $src=$Path; $dest=$key; $srcPass=$password; $destPass=$live
        if(!(Test-Path $store)){
            $null=New-Item -ItemType Directory $store
            $acl=Get-Acl $store
            $acl.SetAccessRuleProtection($true,$false)
            foreach($sid in @([Security.Principal.WindowsIdentity]::GetCurrent().User,[Security.Principal.SecurityIdentifier]::new('S-1-5-18'))){
                $acl.AddAccessRule([Security.AccessControl.FileSystemAccessRule]::new($sid,'FullControl','ContainerInherit,ObjectInherit','None','Allow'))
            }
            Set-Acl -LiteralPath $store -AclObject $acl
        }
        if(!(Get-Acl $store).AreAccessRulesProtected){throw '请检查本机密钥目录的访问权限。'}
    }
    Test-ReleaseIdentity $src $srcPass
    $temp=Join-Path (Split-Path $dest) ([guid]::NewGuid().ToString('N')+'.p12')
    $env:PANE_SRC_PASS=$srcPass
    $env:PANE_DST_PASS=$destPass
    & keytool -importkeystore -srckeystore $src -srcstoretype PKCS12 -srcstorepass:env PANE_SRC_PASS -srcalias panedroid-release -destkeystore $temp -deststoretype PKCS12 -deststorepass:env PANE_DST_PASS -destkeypass:env PANE_DST_PASS -destalias panedroid-release -noprompt
    if($LASTEXITCODE){throw '密钥转换失败。'}
    Test-ReleaseIdentity $temp $destPass
    if($Mode -eq 'Restore'){
        $wrapped=[Security.Cryptography.ProtectedData]::Protect([Text.Encoding]::UTF8.GetBytes($live),$null,[Security.Cryptography.DataProtectionScope]::CurrentUser)
        $stream=[IO.File]::Open($secret,[IO.FileMode]::CreateNew)
        try{$stream.Write($wrapped,0,$wrapped.Length)}finally{$stream.Dispose()}
    }
    [IO.File]::Move($temp,$dest)
    Write-Output "$Mode 成功。已验证证书指纹及私钥。"
}finally{
    $env:PANE_SRC_PASS=$env:PANE_DST_PASS=$null
    $password=$srcPass=$destPass=$live=$null
    if($temp -and (Test-Path -LiteralPath $temp)){Remove-Item -LiteralPath $temp -Force}
}
