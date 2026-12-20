param([Parameter(Mandatory)][string]$Directory)
$ErrorActionPreference='Stop'
$dir=(Resolve-Path -LiteralPath $Directory).Path
$manifest=Join-Path $dir 'SHA256SUMS.txt'
$names=@()
foreach($line in Get-Content -LiteralPath $manifest){
    if($line -cnotmatch '^([a-fA-F0-9]{64})  ([A-Za-z0-9][A-Za-z0-9_.-]*)$'){throw 'Invalid checksum line'}
    $name=$Matches[2]; $expected=$Matches[1]
    if($name -in $names -or $name -eq 'SHA256SUMS.txt'){throw 'Duplicate or recursive checksum'}
    $file=Get-Item -LiteralPath (Join-Path $dir $name) -Force
    if($file.PSIsContainer -or ($file.Attributes -band [IO.FileAttributes]::ReparsePoint)){throw 'Only regular files are allowed'}
    if((Get-FileHash -LiteralPath $file.FullName).Hash -ne $expected){throw "Checksum mismatch for $name"}
    $names+=$name
}
$actual=@(Get-ChildItem -LiteralPath $dir -Force | Where-Object Name -ne 'SHA256SUMS.txt' | ForEach-Object Name)
if(!$names.Count -or (Compare-Object $actual $names -CaseSensitive)){throw 'Empty or incomplete file list'}
"Verified $($names.Count) checksums"
