param([string]$Runtime = "$PSScriptRoot/../../dist/runtime")
$files = Get-ChildItem -LiteralPath $Runtime -File -Filter *.dll
if (!$files) { throw "Missing runtime DLLs" }
@(
    '<assembly xmlns="urn:schemas-microsoft-com:asm.v1" manifestVersion="1.0">'
    '  <assemblyIdentity type="win32" name="runtime" version="1.0.0.0" processorArchitecture="amd64"/>'
    foreach ($file in $files) { '  <file name="' + [Security.SecurityElement]::Escape($file.Name) + '"/>' }
    '</assembly>'
) | Set-Content "$Runtime/runtime.manifest" -Encoding utf8
