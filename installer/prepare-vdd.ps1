$ErrorActionPreference='Stop'
$dir=Join-Path (Split-Path $PSScriptRoot) 'build/vdd'
New-Item -Type Directory -Force $dir | Out-Null
$zip=Join-Path $dir 'VirtualDisplayDriver-x64.Driver.Only.zip'
if(!(Test-Path $zip)){
 Invoke-WebRequest 'https://github.com/VirtualDrivers/Virtual-Display-Driver/releases/download/26.12.3/VirtualDisplayDriver-x64.Driver.Only.zip' -OutFile $zip
}
if((Get-FileHash $zip).Hash -ne '9238068c6288e05445381e7bfb111d71e1a554d44f5f9293d5156d181c83c066'){throw 'Unexpected VDD archive'}
Expand-Archive $zip "$dir/pkg" -Force
$cat=Get-AuthenticodeSignature "$dir/pkg/MttVDD.cat"
if($cat.Status -ne 'Valid' -or $cat.SignerCertificate.Subject -notlike 'CN=SignPath Foundation,*'){throw 'VDD catalog signature verification failed'}
