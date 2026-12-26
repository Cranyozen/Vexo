# Register only for the current user. Never change UserChoice or extension defaults.
[CmdletBinding()]
param(
    [string]$Exe = "$PSScriptRoot\..\..\build\Release\vexo.exe",
    [switch]$Unregister
)
$ErrorActionPreference = 'Stop'
if (!$IsWindows -and $PSVersionTable.PSEdition -eq 'Core') { throw 'Windows only' }
$extensions = '.step','.stp','.iges','.igs','.brep','.dxf','.stl','.obj','.ply','.off',
              '.amf','.3mf','.zpac','.gltf','.glb','.wrl','.vrml','.fbx','.3ds','.dae','.blend','.x3d','.x'
$hkcu = [Microsoft.Win32.Registry]::CurrentUser
$classes = 'Software\Classes'
$cap = 'Software\Vexo\Capabilities'
$id = 'Vexo.Model'
$program = "$classes\$id"
$registered = 'Software\RegisteredApplications'
function Set-VexoValue($path, $name, $value) {
    $key = $hkcu.CreateSubKey($path)
    try { $key.SetValue($name, $value, [Microsoft.Win32.RegistryValueKind]::String) }
    finally { $key.Dispose() }
}
function Remove-VexoValue($path, $name) {
    $key = $hkcu.OpenSubKey($path, $true)
    if ($key) {
        try { $key.DeleteValue($name, $false) }
        finally { $key.Dispose() }
    }
}
if ($Unregister) {
    foreach ($ext in $extensions) { Remove-VexoValue "$classes\$ext\OpenWithProgids" $id }
    Remove-VexoValue $registered 'Vexo'
    $hkcu.DeleteSubKeyTree($program, $false)
    $hkcu.DeleteSubKeyTree($cap, $false)
} else {
    $path = (Resolve-Path -LiteralPath $Exe).Path
    if ([IO.Path]::GetFileName($path) -ne 'vexo.exe') { throw 'Expected vexo.exe' }
    $previous = $hkcu.OpenSubKey($program)
    if ($previous) { $previous.Dispose() }
    try {
        Set-VexoValue "$program\shell\open\command" '' ('"{0}" "%1"' -f $path)
    } catch {
        if (!$previous) { $hkcu.DeleteSubKeyTree($program, $false) }
        throw "Windows blocked the Vexo open command. Registration stopped. $($_.Exception.Message)"
    }
    Set-VexoValue $program '' 'Vexo 3D Model'
    Set-VexoValue "$program\DefaultIcon" '' ('"{0}",0' -f $path)
    Set-VexoValue $cap ApplicationName 'Vexo'
    Set-VexoValue $cap ApplicationDescription 'Vexo 3D model viewer'
    Set-VexoValue $cap ApplicationIcon ('"{0}",0' -f $path)
    foreach ($ext in $extensions) {
        Set-VexoValue "$classes\$ext\OpenWithProgids" $id ''
        Set-VexoValue "$cap\FileAssociations" $ext $id
    }
    Set-VexoValue $registered Vexo $cap
}
if (!('Vexo.ShellNotify' -as [type])) {
    Add-Type -Namespace Vexo -Name ShellNotify -MemberDefinition @'
[System.Runtime.InteropServices.DllImport("shell32.dll")]
public static extern void SHChangeNotify(int eventId, uint flags, System.IntPtr item1, System.IntPtr item2);
'@
}
[Vexo.ShellNotify]::SHChangeNotify(0x08000000, 0, [IntPtr]::Zero, [IntPtr]::Zero)
if (!$Unregister) {
    foreach ($ext in $extensions) {
        $key = $hkcu.OpenSubKey("$classes\$ext\OpenWithProgids")
        try {
            if (!$key -or $id -notin $key.GetValueNames()) { throw "Missing registration: $ext" }
        } finally { if ($key) { $key.Dispose() } }
    }
    Write-Output "Vexo registered for $($extensions.Count) extensions."
}
