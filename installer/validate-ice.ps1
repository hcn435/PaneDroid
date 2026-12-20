# Run against a locally built package only. ICEs execute in a Windows Installer session.
param([Parameter(Mandatory)][string]$Msi, [string]$Report)
$ErrorActionPreference='Stop'
if(![Environment]::Is64BitProcess){throw 'Use 64-bit PowerShell 7.'}
$base=Split-Path $PSScriptRoot
$Msi=(Resolve-Path -LiteralPath $Msi).Path
$cubePath=(Resolve-Path "$base\build\wix\tools\bin\darice.cub").Path
if((Get-FileHash $cubePath).Hash -ne "4B2448832DDDCD59FA3881524E0052E2502B47A03684361E889143CF95B91A18"){throw "Unexpected WiX ICE cube"}
$work=Join-Path "$base\build" ("validation-"+[guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory $work | Out-Null
if(!$Report){$Report=Join-Path $work 'report.txt'}
$temp=Join-Path $work 'validate.msi'
$hash=(Get-FileHash -LiteralPath $Msi).Hash
Copy-Item -LiteralPath $Msi -Destination $temp
function Merge-ValidationCube {
    $wi=New-Object -ComObject WindowsInstaller.Installer
    $src=$wi.OpenDatabase($cubePath,0)
    $view=$src.OpenView('SELECT * FROM _ICESequence ORDER BY Sequence')
    $null=$view.Execute()
    $actions=while($row=$view.Fetch()){
        $name=$row.StringData(1)
        if($name -notmatch '^ICE[0-9]+$' -or $row.StringData(2)){throw "Unexpected rule: $name"}
        $name
    }
    $null=$view.Close()
    if($actions.Count -ne 104){throw "Expected 104 actions in this WiX darice.cub, found $($actions.Count)"}
    $db=$wi.OpenDatabase($temp,1)
    $null=$db.Merge($src,'_ValidationConflicts')
    $v=$db.OpenView('SELECT * FROM _ValidationConflicts')
    $null=$v.Execute()
    while($r=$v.Fetch()){
        if($r.StringData(1) -notin '_Validation','Property'){throw "Unexpected merge conflict in $($r.StringData(1))"}
    }
    $null=$v.Close()
    # Exclude only the transient merge bookkeeping table, which is not part of the input MSI.
    $drop=$db.OpenView('DROP TABLE _ValidationConflicts')
    $null=$drop.Execute()
    $null=$drop.Close()
    $null=$db.Commit()
    $actions
}
$actions=@(Merge-ValidationCube)
if($actions.Count -ne 104 -or @($actions | Where-Object {$_ -isnot [string] -or $_ -cnotmatch '^ICE[0-9]{2,3}$'}).Count){ throw "Invalid checklist" }
[GC]::Collect()
[GC]::WaitForPendingFinalizers()
if(!('IceRunner' -as [type])){Add-Type -Path "$PSScriptRoot\IceRunner.cs"}
$lines=[IceRunner]::Run($temp,$actions,"$work\msi.log")
$lines | Set-Content "$work\messages.log" -Encoding utf8
$ran=@($lines | Where-Object {$_ -match '^ICE\d+ rc=0$'})
$issues=@($lines | Where-Object {$_ -match '^3 ICE\d+\s+[012]\s|^[012] '})
$warnings=@($issues | Where-Object {$_ -match '^3 ICE\d+\s+2\s'})
$errors=$issues.Count-$warnings.Count
$summary="ICE complete=$($ran.Count)/$($actions.Count) errors=$errors warnings=$($warnings.Count)"
@("Package $([IO.Path]::GetFileName($Msi))","SHA256 $hash","WiX 3.14.1 darice.cub SHA256 $((Get-FileHash $cubePath).Hash)",$summary)+$issues+$ran | Set-Content -LiteralPath $Report -Encoding utf8
$summary
$issues | Where-Object {$_ -notmatch '^3 ICE91\s+2\s'} | ForEach-Object { Write-Output $_ }
if((Get-FileHash -LiteralPath $Msi).Hash -ne $hash){throw 'Input package changed'}
if($ran.Count -ne $actions.Count -or $errors -gt 0 -or $lines -notcontains 'Open=0'){throw "Validation failed: $Report"}


