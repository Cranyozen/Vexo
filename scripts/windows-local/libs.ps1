Set-Location "$PSScriptRoot/../.."
$tools='C:\Program Files\Microsoft Visual Studio\18\Community\VC\Tools\MSVC\14.52.37025\bin\Hostx64\x64'
New-Item -Force -ItemType Directory deps/lib,deps/inc|Out-Null
foreach($dll in Get-ChildItem dist/runtime/* -Include TK*.dll,assimp*.dll){
 $name=$dll.BaseName
 $lines=& "$tools/dumpbin.exe" /nologo /exports $dll.FullName
 $exports=foreach($line in $lines){if($line -match '^\s+\d+\s+[0-9A-F]+\s+[0-9A-F]+\s+(\S+)'){ $matches[1] }}
 @("LIBRARY $name.dll","EXPORTS")+$exports|Set-Content "deps/lib/$name.def" -Encoding ascii
 & "$tools/lib.exe" /nologo /machine:x64 "/def:deps/lib/$name.def" "/out:deps/lib/$name.lib"|Out-Null
 if($LASTEXITCODE){throw $name}
}
