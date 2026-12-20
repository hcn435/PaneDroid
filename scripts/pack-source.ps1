# Requires PowerShell 7. Build from the reviewed allowlist; never enumerate a developer's whole checkout.
param([string]$Project=(Split-Path $PSScriptRoot),[string]$Output='')
$ErrorActionPreference='Stop'
$Project=(Resolve-Path -LiteralPath $Project).Path
if(!$Output){$Output=Join-Path (Split-Path $Project) 'PaneDroid-0.1.4-source.zip'}
$Output=$ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Output)
if([IO.Path]::GetExtension($Output) -ne '.zip' -or (Test-Path -LiteralPath $Output)){throw 'Choose a new .zip path; existing archives are never overwritten.'}
$names=@(Get-Content -LiteralPath "$Project\scripts\source-files.txt" | Where-Object {$_ -and !$_.StartsWith('#')})
if($names.Count -ne @($names | Sort-Object -Unique).Count){throw 'Duplicate path in source-files.txt'}
$verified=@{}
$wrapper='android/gradle/wrapper/gradle-wrapper.jar'
foreach($required in @('README.md','LICENSE','scripts/source-files.txt','android/gradlew',$wrapper,'android/app/src/main/assets/licenses/Apache-2.0.txt')){
    if($names -cnotcontains $required){throw "Missing required file: $required"}
}
foreach($name in $names){
    if($name -match '(^|/)(\.{1,2}|\.git|\.gradle|\.kotlin|build|dist|toolchain|state|out|bin|obj|node_modules|__pycache__|\.env)(/|$)|[:\\]|(^/)|(\s$)|//|local\.properties$|\.(p12|pfx|key|pem|cert|cer|crt|dpapi|jks|keystore|pwd|apk|msi|exe|dll|log|zip|mp4|bin|dat)$' -or
        ($name -match '\.jar$' -and $name -cne $wrapper)){throw "Disallowed source file: $name"}
    $path=$Project
    foreach($component in $name.Split('/')){
        $path=Join-Path $path $component
        if((Get-Item -LiteralPath $path -Force).Attributes -band [IO.FileAttributes]::ReparsePoint){throw "Link not allowed: $name"}
    }
    $verified[$name]=(Get-FileHash -LiteralPath $path).Hash
    if($name -ceq $wrapper -and $verified[$name] -ne '55243ef57851f12b070ad14f7f5bb8302daceeebc5bce5ece5fa6edb23e1145c'){throw 'Wrapper verification failed'}
    if($name -notmatch '\.(jar|png|ico)$'){
        $body=[IO.File]::ReadAllText($path)
        if($body -match '-----BEGIN (?:RSA |EC |OPENSSH |ENCRYPTED )?PRIVATE KEY-----|gh[pousr]_[a-z0-9]{32,}|github_pat_[a-z0-9_]{24,}|[A-Z]:[\\/]Users[\\/][^%$\\/ ]+|DESKTOP-[a-z0-9]{6,}|192\.168\.\d{1,3}\.\d{1,3}|adb -s [a-f0-9]{6,}\b'){throw "Please redact local information: $name"}
    }
}
$tmp=$Output+'.'+[guid]::NewGuid().ToString('N')+'.part'
try{
    $zip=[IO.Compression.ZipFile]::Open($tmp,'Create')
    try{
        foreach($name in $names){
            $entry=[IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip,(Join-Path $Project $name),$name)
            if($name -ceq 'android/gradlew'){$entry.ExternalAttributes=0x81ED0000}
        }
    }finally{$zip.Dispose()}
    $zip=[IO.Compression.ZipFile]::OpenRead($tmp)
    try{
        if(Compare-Object $names $zip.Entries.FullName -CaseSensitive){throw 'ZIP file list mismatch'}
        foreach($entry in $zip.Entries){
            $stream=$entry.Open()
            try{$hash=(Get-FileHash -InputStream $stream).Hash}finally{$stream.Dispose()}
            if($hash -ne $verified[$entry.FullName]){throw "Content changed: $($entry.FullName)"}
        }
    }finally{$zip.Dispose()}
    [IO.File]::Move($tmp,$Output)
}finally{if(Test-Path -LiteralPath $tmp){Remove-Item -LiteralPath $tmp -Force}}
"Verified $($names.Count) files in $Output"
(Get-FileHash -LiteralPath $Output).Hash
