# Default to the isolated developer APK. The release variant is unsigned until the maintainer signs it.
param(
    [string]$Project = $PSScriptRoot,
    [string]$Sdk = $(if($env:ANDROID_HOME){$env:ANDROID_HOME}else{Join-Path $env:LOCALAPPDATA 'Android\Sdk'}),
    [ValidateSet('debug','release')][string]$Variant = 'debug',
    [ValidatePattern('^\d+\.\d+\.\d+$')][string]$Version = '0.1.4',
    [ValidateRange(1,2100000000)][int]$Code = 104,
    [switch]$Offline
)
$ErrorActionPreference='Stop'
$Project=(Resolve-Path -LiteralPath $Project).Path
foreach($path in 'platforms\android-35\android.jar','build-tools\36.0.0\aapt2.exe'){
    if(!(Test-Path -LiteralPath (Join-Path $Sdk $path))){throw "Install missing Android SDK component: $path"}
}
$wrapper=Join-Path $Project 'gradle\wrapper\gradle-wrapper.jar'
if((Get-FileHash -LiteralPath $wrapper).Hash -ne '55243ef57851f12b070ad14f7f5bb8302daceeebc5bce5ece5fa6edb23e1145c'){throw 'Unexpected Gradle wrapper'}
$options=@('-p',$Project,'--no-daemon','--console=plain',"-PpaneVersion=$Version","-PpaneCode=$Code")
if($Offline){$options+='--offline'}
if($Variant -eq 'debug'){
    $options+=':app:assembleDebug'
    $apk="$Project\app\build\outputs\apk\debug\app-debug.apk"
    $id='io.github.hcn435.panedroid.dev'
}else{
    $options+=':app:assembleRelease'
    $apk="$Project\app\build\outputs\apk\release\app-release-unsigned.apk"
    $id='io.github.hcn435.panedroid'
}
$oldSdk=$env:ANDROID_HOME
try{
    $env:ANDROID_HOME=$Sdk
    & "$Project\gradlew.bat" @options
    if($LASTEXITCODE -ne 0 -or !(Test-Path -LiteralPath $apk)){throw "Gradle build failed ($LASTEXITCODE)"}
}finally{$env:ANDROID_HOME=$oldSdk}
$tools=Join-Path $Sdk 'build-tools\36.0.0'
$info=& "$tools\aapt2.exe" dump badging $apk
if($LASTEXITCODE -or !$info){throw 'Invalid APK'}
if(!(($info -join ' ').Contains("package: name='$id' versionCode='$Code'")) -or !($info -match "launchable-activity: name='local.extdisplay.app.SetupActivity'")){throw 'App ID, version or entry point mismatch'}
$zip=[IO.Compression.ZipFile]::OpenRead($apk)
try{
    foreach($name in 'Apache-2.0.txt','PaneDroid-MIT.txt','NOTICE.txt'){
        $item=$zip.GetEntry("assets/licenses/$name")
        if(!$item){throw "Missing $name in APK"}
        $stream=$item.Open()
        try{$actual=(Get-FileHash -InputStream $stream).Hash}finally{$stream.Dispose()}
        if($actual -ne (Get-FileHash "$Project\app\src\main\assets\licenses\$name").Hash){throw "Incorrect $name"}
    }
}finally{$zip.Dispose()}
& "$tools\zipalign.exe" -c 4 $apk
if($LASTEXITCODE){throw 'Unaligned APK'}
if($Variant -eq 'debug'){
    & java -jar "$tools\lib\apksigner.jar" verify $apk
    if($LASTEXITCODE){throw 'Debug signature check failed'}
}
"Verified $id ($Code): $apk"
