[CmdletBinding()]
param(
    [string]$Installer = '',
    [string]$Version = '',
    [switch]$KeepArtifacts,
    [switch]$SkipDesktopShortcut,
    [switch]$SkipViewerCheck,
    [switch]$SkipAssociations
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'common.ps1')

$root = Get-ProjectRoot
if (!$Version) { $Version = Get-VexoVersion -Root $root }
if (!$Installer) { $Installer = Join-Path $root "out/installer/Vexo-$Version-Windows-x64-Release-Installer.exe" }
if (!(Test-Path -LiteralPath $Installer -PathType Leaf)) { throw "Installer not found: $Installer" }
$installerPath = (Resolve-Path -LiteralPath $Installer).Path

$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$artifacts = Join-Path $root "out/installer-test-$stamp"
New-Item -ItemType Directory -Force -Path $artifacts | Out-Null

$targetRoot = Join-Path ([IO.Path]::GetTempPath()) ('VexoInstallerTest-' + [guid]::NewGuid().ToString('N'))
$installDir = Join-Path $targetRoot ('Vexo ' + [char]0x5B89 + [char]0x88C5 + ' Test')
$nonEmptyDir = Join-Path $targetRoot 'NotAnInstall'
$uninstallKey = 'Software\Microsoft\Windows\CurrentVersion\Uninstall\Vexo'
$desktop = [Environment]::GetFolderPath('Desktop')
$programs = [Environment]::GetFolderPath('Programs')
$desktopLink = Join-Path $desktop 'Vexo.lnk'
$startMenuFolder = Join-Path $programs 'Vexo'
$startMenuLink = Join-Path $startMenuFolder 'Vexo.lnk'
$hkcu = [Microsoft.Win32.Registry]::CurrentUser
$extensions = @('.step', '.stp', '.iges', '.igs', '.brep', '.dxf', '.stl', '.obj', '.ply', '.off',
               '.amf', '.3mf', '.zpac', '.gltf', '.glb', '.wrl', '.vrml', '.fbx', '.3ds', '.dae',
               '.blend', '.x3d', '.x')
$cubeStep = Join-Path $root 'tests/inputs/cube.step'
$convertedStl = Join-Path $artifacts 'converted.stl'
$installLog = Join-Path $artifacts 'install.log'
$upgradeLog = Join-Path $artifacts 'upgrade.log'
$uninstallLog = Join-Path $artifacts 'uninstall.log'
$negativeLog = Join-Path $artifacts 'negative.log'
$localData = Join-Path $env:LOCALAPPDATA 'Vexo\Vexo'
$roamingData = Join-Path $env:APPDATA 'Vexo\Vexo'
$settingsKey = 'Software\Vexo\Vexo'
$purgeData = $false
$oldQtBoxes = $env:QT_COMMAND_LINE_PARSER_NO_GUI_MESSAGE_BOXES
$uninstallStarted = $false
$testPassed = $false

function Quote-Arg([string]$Value) {
    return '"' + $Value + '"'
}

function Assert-True([bool]$Condition, [string]$Message) {
    if (!$Condition) { throw "Assertion failed: $Message" }
}

function Get-RegValue([string]$SubKey, [string]$Name) {
    $key = $hkcu.OpenSubKey($SubKey, $false)
    if (!$key) { return $null }
    try { return $key.GetValue($Name, $null, [Microsoft.Win32.RegistryValueOptions]::DoNotExpandEnvironmentNames) }
    finally { $key.Dispose() }
}

function Test-RegValue([string]$SubKey, [string]$Name) {
    $key = $hkcu.OpenSubKey($SubKey, $false)
    if (!$key) { return $false }
    try { return @($key.GetValueNames()) -contains $Name }
    finally { $key.Dispose() }
}

function Test-RegKey([string]$SubKey) {
    $key = $hkcu.OpenSubKey($SubKey, $false)
    if (!$key) { return $false }
    $key.Dispose()
    return $true
}

function Invoke-Installer([string[]]$Arguments, [string]$Label, [int]$TimeoutSeconds = 240) {
    $process = Start-Process -FilePath $installerPath -ArgumentList $Arguments -WindowStyle Hidden -PassThru
    if (!$process.WaitForExit($TimeoutSeconds * 1000)) {
        try { $process.Kill($true) } catch {}
        throw "$Label timed out"
    }
    return $process.ExitCode
}

function Show-LogIfFailed([string]$Path, [int]$Code, [string]$Label) {
    if ($Code -eq 0) { return }
    Write-Host "--- $Label log ---"
    if (Test-Path -LiteralPath $Path) { Get-Content -LiteralPath $Path -Encoding UTF8 | ForEach-Object { Write-Host $_ } }
}

function Invoke-Hidden([string]$Exe, [string[]]$Arguments, [string]$WorkingDirectory, [int]$TimeoutSeconds = 60) {
    $process = Start-Process -FilePath $Exe -ArgumentList $Arguments -WorkingDirectory $WorkingDirectory `
        -WindowStyle Hidden -PassThru
    if (!$process.WaitForExit($TimeoutSeconds * 1000)) {
        try { $process.Kill($true) } catch {}
        throw "Process timed out: $Exe $($Arguments -join ' ')"
    }
    return $process.ExitCode
}

# Read the Unicode fields directly. The test path includes Chinese characters
# even on runners whose system code page cannot represent them.
if (!('VexoTests.Shortcut' -as [type])) {
    Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
using System.Runtime.InteropServices.ComTypes;
using System.Text;

namespace VexoTests {
    [ComImport, Guid("000214F9-0000-0000-C000-000000000046"),
     InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface IShellLinkW {
        void GetPath([Out, MarshalAs(UnmanagedType.LPWStr)] StringBuilder path,
                     int count, IntPtr findData, uint flags);
        void GetIDList(out IntPtr value);
        void SetIDList(IntPtr value);
        void GetDescription([Out, MarshalAs(UnmanagedType.LPWStr)] StringBuilder text, int count);
        void SetDescription([MarshalAs(UnmanagedType.LPWStr)] string text);
        void GetWorkingDirectory([Out, MarshalAs(UnmanagedType.LPWStr)] StringBuilder path, int count);
    }

    public static class Shortcut {
        public static string[] Read(string path) {
            var obj = Activator.CreateInstance(Type.GetTypeFromCLSID(
                new Guid("00021401-0000-0000-C000-000000000046")));
            try {
                ((IPersistFile)obj).Load(path, 0);
                var link = (IShellLinkW)obj;
                var target = new StringBuilder(32768);
                var directory = new StringBuilder(32768);
                link.GetPath(target, target.Capacity, IntPtr.Zero, 4); // SLGP_RAWPATH
                link.GetWorkingDirectory(directory, directory.Capacity);
                return new[] { target.ToString(), directory.ToString() };
            } finally {
                Marshal.FinalReleaseComObject(obj);
            }
        }
    }
}
'@
}

function Test-Shortcut([string]$Link, [string]$Target, [string]$WorkingDirectory) {
    if (!(Test-Path -LiteralPath $Link -PathType Leaf)) {
        Write-Warning "Shortcut missing at '$Link'"
        return $false
    }
    $actual = [VexoTests.Shortcut]::Read($Link)
    $expected = @($Target, $WorkingDirectory)
    $fields = @('target', 'working directory')
    for ($i = 0; $i -lt 2; $i++) {
        $path = [Environment]::ExpandEnvironmentVariables($actual[$i])
        if (![IO.Path]::IsPathFullyQualified($path) -or
            ![string]::Equals([IO.Path]::GetFullPath($path).TrimEnd('\'),
                              [IO.Path]::GetFullPath($expected[$i]).TrimEnd('\'),
                              [StringComparison]::OrdinalIgnoreCase)) {
            Write-Warning "Shortcut '$Link' $($fields[$i]) expected '$($expected[$i])', got '$($actual[$i])'"
            return $false
        }
    }
    return $true
}

function Get-TempUninstallers {
    return @(Get-ChildItem -LiteralPath ([IO.Path]::GetTempPath()) -Filter 'VexoUninstall-*.exe' -File -ErrorAction SilentlyContinue |
        ForEach-Object { $_.FullName })
}

function Wait-Until([scriptblock]$Condition, [double]$Seconds, [string]$What) {
    $deadline = (Get-Date).AddSeconds($Seconds)
    while ((Get-Date) -lt $deadline) {
        if (& $Condition) { return }
        Start-Sleep -Milliseconds 250
    }
    if (!(& $Condition)) { throw "Timed out waiting for $What" }
}

$testOwnsState = $false
function Remove-InstallerState {
    # Best-effort cleanup used when an assertion fails midway.
    if (!$uninstallStarted -and (Test-Path -LiteralPath (Join-Path $installDir 'uninstall.exe') -PathType Leaf)) {
        try {
            $args = @('/S')
            if ($purgeData) { $args += '/PURGEDATA' }
            Start-Process -FilePath (Join-Path $installDir 'uninstall.exe') -ArgumentList $args -WindowStyle Hidden | Out-Null
            $deadline = (Get-Date).AddSeconds(45)
            while ((Get-Date) -lt $deadline -and (Test-Path -LiteralPath (Join-Path $installDir 'uninstall.exe'))) {
                Start-Sleep -Milliseconds 250
            }
        } catch {}
    }
    Remove-Item -LiteralPath $targetRoot -Recurse -Force -ErrorAction SilentlyContinue
    try {
        $hkcu.DeleteSubKeyTree($uninstallKey, $false)
        if ($purgeData) { $hkcu.DeleteSubKeyTree($settingsKey, $false) }
        if (!$SkipAssociations) {
            $hkcu.DeleteSubKeyTree('Software\Vexo', $false)
            $hkcu.DeleteSubKeyTree('Software\Classes\Vexo.Model', $false)
            $key = $hkcu.OpenSubKey('Software\RegisteredApplications', $true)
            if ($key) { try { $key.DeleteValue('Vexo', $false) } finally { $key.Dispose() } }
            foreach ($ext in $extensions) {
                $openWith = $hkcu.OpenSubKey("Software\Classes\$ext\OpenWithProgids", $true)
                if ($openWith) {
                    try { $openWith.DeleteValue('Vexo.Model', $false) }
                    finally { $openWith.Dispose() }
                }
            }
        }
    } catch {}
    Remove-Item -LiteralPath $desktopLink -Force -ErrorAction SilentlyContinue
    Remove-Item -LiteralPath $startMenuFolder -Recurse -Force -ErrorAction SilentlyContinue
}

try {
    if ($oldQtBoxes -eq $null) {
        $env:QT_COMMAND_LINE_PARSER_NO_GUI_MESSAGE_BOXES = '1'
    } else {
        $env:QT_COMMAND_LINE_PARSER_NO_GUI_MESSAGE_BOXES = '1'
    }

    foreach ($sub in @($uninstallKey, 'Software\Vexo', 'Software\Classes\Vexo.Model')) {
        if (Test-RegKey $sub) { throw "Existing Vexo registration found at HKCU\\$sub; run installer tests in a clean environment" }
    }
    foreach ($path in @($desktopLink, $startMenuFolder)) {
        if (Test-Path -LiteralPath $path) { throw "Existing Vexo shortcut found at $path; run installer tests in a clean environment" }
    }

    if (!$SkipAssociations) {
        if (Test-RegValue 'Software\RegisteredApplications' 'Vexo') { throw 'Existing Vexo registration' }
        foreach ($ext in $extensions) {
            if (Test-RegValue "Software\Classes\$ext\OpenWithProgids" 'Vexo.Model') { throw "Existing Vexo association for $ext" }
        }
    }
    $testOwnsState = $true
    Write-Host "Testing $installerPath (version $Version)"
    Write-Host "Install target: $installDir"

    # 1. A silent run targeting a non-empty unknown folder must fail and keep its content.
    New-Item -ItemType Directory -Force -Path $nonEmptyDir | Out-Null
    Set-Content -LiteralPath (Join-Path $nonEmptyDir 'keep.txt') -Value 'keep' -Encoding ascii
    $code = Invoke-Installer -Label 'non-empty target' -Arguments @(
        '/S', ('/D=' + (Quote-Arg $nonEmptyDir)), '/NOLAUNCH', ('/LOG=' + (Quote-Arg $negativeLog)))
    Show-LogIfFailed $negativeLog $code 'non-empty target'
    Assert-True ($code -ne 0) 'installing into a non-empty unknown folder must fail'
    Assert-True (Test-Path -LiteralPath (Join-Path $nonEmptyDir 'keep.txt')) 'failed install must not modify the target folder'
    Assert-True (-not (Test-Path -LiteralPath (Join-Path $nonEmptyDir 'vexo.exe'))) 'failed install must not copy files'
    Assert-True (-not (Test-RegKey $uninstallKey)) 'failed install must not write the uninstall entry'
    Write-Host '  non-empty target rejected'

    # 2. Silent install with Unicode and spaces in the path.
    $installArgs = @('/S', ('/D=' + (Quote-Arg $installDir)), '/NOLAUNCH', ('/LOG=' + (Quote-Arg $installLog)))
    if ($SkipDesktopShortcut) { $installArgs += '/NODESKTOP' }
    if ($SkipAssociations) { $installArgs += '/NOASSOCIATIONS' }
    $code = Invoke-Installer -Label 'install' -Arguments $installArgs
    Show-LogIfFailed $installLog $code 'install'
    Assert-True ($code -eq 0) 'silent install must succeed'
    Assert-True (Test-Path -LiteralPath $installDir) 'install directory must exist'
    foreach ($name in @('vexo.exe', 'vexo-preview.dll', 'uninstall.exe', 'install-manifest.txt', 'LICENSE.txt', 'THIRD-PARTY-NOTICES.txt',
                        'licenses\7-Zip.txt')) {
        Assert-True (Test-Path -LiteralPath (Join-Path $installDir $name) -PathType Leaf) "installed file missing: $name"
    }
    Write-Host '  files installed'

    # 3. Uninstall registration.
    Assert-True ((Get-RegValue $uninstallKey 'DisplayName') -eq 'Vexo') 'DisplayName'
    Assert-True ((Get-RegValue $uninstallKey 'DisplayVersion') -eq $Version) 'DisplayVersion'
    Assert-True ([string]::Equals((Get-RegValue $uninstallKey 'InstallLocation'), $installDir, [StringComparison]::OrdinalIgnoreCase)) 'InstallLocation'
    Assert-True ((Get-RegValue $uninstallKey 'UninstallString') -eq ('"' + (Join-Path $installDir 'uninstall.exe') + '"')) 'UninstallString'
    Assert-True ((Get-RegValue $uninstallKey 'QuietUninstallString') -eq ('"' + (Join-Path $installDir 'uninstall.exe') + '" /S')) 'QuietUninstallString'
    Assert-True ((Get-RegValue $uninstallKey 'EstimatedSize') -gt 0) 'EstimatedSize'
    Assert-True ((Get-RegValue $uninstallKey 'NoModify') -eq 1 -and (Get-RegValue $uninstallKey 'NoRepair') -eq 1) 'NoModify/NoRepair'
    Write-Host '  uninstall registration written'

    # 4. File associations for all 23 documented extensions.
    if (!$SkipAssociations) {
        Assert-True ((Get-RegValue 'Software\RegisteredApplications' 'Vexo') -eq 'Software\Vexo\Capabilities') 'RegisteredApplications'
        Assert-True ((Get-RegValue 'Software\Vexo\Capabilities' 'ApplicationName') -eq 'Vexo') 'ApplicationName'
        Assert-True ((Get-RegValue 'Software\Vexo\Capabilities' 'ApplicationIcon') -like "*$installDir*") 'ApplicationIcon'
        $command = Get-RegValue 'Software\Classes\Vexo.Model\shell\open\command' ''
        Assert-True ($command -eq ('"' + (Join-Path $installDir 'vexo.exe') + '" "%1"')) 'ProgID open command'
        foreach ($ext in $extensions) {
            Assert-True (Test-RegValue "Software\Classes\$ext\OpenWithProgids" 'Vexo.Model') "OpenWithProgids missing for $ext"
            Assert-True ((Get-RegValue 'Software\Vexo\Capabilities\FileAssociations' $ext) -eq 'Vexo.Model') "Capabilities missing for $ext"
        }
        Write-Host '  file associations registered'
    } else {
        Assert-True (-not (Test-RegKey 'Software\Vexo\Capabilities')) 'skipped associations must not register capabilities'
        Assert-True (-not (Test-RegKey 'Software\Classes\Vexo.Model')) 'skipped associations must not register the ProgID'
        Write-Host '  file association checks skipped'
    }

    # 5. Shortcuts.
    if (!$SkipDesktopShortcut) {
        Assert-True (Test-Shortcut $desktopLink (Join-Path $installDir 'vexo.exe') $installDir) 'desktop shortcut'
    }
    Assert-True (Test-Shortcut $startMenuLink (Join-Path $installDir 'vexo.exe') $installDir) 'Start Menu shortcut'
    $uninstallLinks = @(Get-ChildItem -LiteralPath $startMenuFolder -Filter '*.lnk' -File |
        Where-Object Name -ne 'Vexo.lnk')
    Assert-True ($uninstallLinks.Count -eq 1) 'Start Menu uninstall shortcut count'
    Assert-True (Test-Shortcut $uninstallLinks[0].FullName (Join-Path $installDir 'uninstall.exe') $installDir) 'Start Menu uninstall shortcut'
    Write-Host '  shortcuts created'

    # 6. Installed executables work.
    $vexoExe = Join-Path $installDir 'vexo.exe'
    if (!$SkipViewerCheck) {
        Assert-True ((Invoke-Hidden $vexoExe @('--version') $installDir) -eq 0) 'installed vexo.exe --version'
        Write-Host '  installed viewer starts'
    }
    $convExe = Join-Path $installDir 'vexo-conv.exe'
    if (Test-Path -LiteralPath $convExe -PathType Leaf) {
        Assert-True ((Invoke-Hidden $convExe @('--version') $installDir) -eq 0) 'installed vexo-conv.exe --version'
        Assert-True ((Invoke-Hidden $convExe @('--no-progress', (Quote-Arg $cubeStep), '-e', (Quote-Arg $convertedStl)) $installDir 120) -eq 0) 'STEP conversion'
        Assert-True ((Test-Path -LiteralPath $convertedStl -PathType Leaf) -and ((Get-Item -LiteralPath $convertedStl).Length -gt 0)) 'converted STL output'
        Write-Host '  installed converter works'
    }

    # 7. Reinstall/upgrade in place using the registered install location.
    $stale = Join-Path $installDir 'stale-user-file.txt'
    Set-Content -LiteralPath $stale -Value 'old' -Encoding ascii
    $upgradeArgs = @('/S', '/NOLAUNCH', ('/LOG=' + (Quote-Arg $upgradeLog)))
    if ($SkipDesktopShortcut) { $upgradeArgs += '/NODESKTOP' }
    if ($SkipAssociations) { $upgradeArgs += '/NOASSOCIATIONS' }
    $code = Invoke-Installer -Label 'upgrade' -Arguments $upgradeArgs
    Show-LogIfFailed $upgradeLog $code 'upgrade'
    Assert-True ($code -eq 0) 'silent upgrade must succeed'
    Assert-True ((Get-Content -LiteralPath $stale -Raw).Trim() -eq 'old') 'upgrade preserves user files'
    Assert-True (-not (Select-String -LiteralPath (Join-Path $installDir 'install-manifest.txt') -SimpleMatch 'stale-user-file.txt')) 'user files stay unmanaged'
    Remove-Item -LiteralPath $stale
    Assert-True (Test-Path -LiteralPath $vexoExe -PathType Leaf) 'upgrade keeps vexo.exe'
    Assert-True ([string]::Equals((Get-RegValue $uninstallKey 'InstallLocation'), $installDir, [StringComparison]::OrdinalIgnoreCase)) 'upgrade keeps InstallLocation'
    if (!$SkipDesktopShortcut) {
        Assert-True (Test-Shortcut $desktopLink $vexoExe $installDir) 'upgrade keeps desktop shortcut'
    }
    Assert-True (Test-Shortcut $startMenuLink $vexoExe $installDir) 'upgrade keeps Start Menu shortcut'
    Write-Host '  upgrade in place works'

    # Model an older install while the current install owns the shared registry and links.
    $oldDir = Join-Path $targetRoot 'old'
    $oldManifest = Join-Path $oldDir 'install-manifest.txt'
    $oldUninstaller = Join-Path $oldDir 'uninstall.exe'
    $blocked = Join-Path $oldDir 'blocked.dll'
    $personal = Join-Path $oldDir 'personal.step'
    New-Item -ItemType Directory -Path $oldDir | Out-Null
    Copy-Item -LiteralPath (Join-Path $installDir 'uninstall.exe') -Destination $oldUninstaller
    Set-Content -LiteralPath (Join-Path $oldDir 'vexo.exe') -Value 'old'
    Set-Content -LiteralPath $personal -Value 'keep'
    function Invoke-OldUninstall {
        # Run a disposable copy synchronously to observe the worker's exit status.
        $worker = Join-Path $targetRoot ([guid]::NewGuid().ToString() + '.exe')
        Copy-Item -LiteralPath $oldUninstaller -Destination $worker
        Invoke-Hidden $worker @('/uninstall', '/fromtemp', '/S', ('/D=' + (Quote-Arg $oldDir))) $targetRoot
    }
    Assert-True ((Invoke-OldUninstall) -ne 0) 'missing manifest must stop uninstall'
    Assert-True (Test-Path -LiteralPath (Join-Path $oldDir 'vexo.exe')) 'missing manifest keeps application'
    Set-Content -LiteralPath $oldManifest -Encoding Unicode -Value @('vexo.exe', 'blocked.dll', 'uninstall.exe')
    New-Item -ItemType Directory -Path $blocked | Out-Null
    Assert-True ((Invoke-OldUninstall) -ne 0) 'unexpected directory must fail file deletion'
    Assert-True ((Test-Path $oldManifest) -and (Test-Path $oldUninstaller)) 'failed uninstall keeps retry files'
    Remove-Item -LiteralPath $blocked
    Assert-True ((Invoke-OldUninstall) -eq 0) 'retry succeeds'
    Assert-True ((Test-Path $personal) -and !(Test-Path $oldUninstaller)) 'retry removes only managed files'
    Assert-True ((Get-RegValue $uninstallKey 'InstallLocation') -eq $installDir) 'current registration survives'
    Assert-True (Test-Shortcut $startMenuLink $vexoExe $installDir) 'current Start Menu shortcut survives'
    Assert-True (Test-Shortcut $uninstallLinks[0].FullName (Join-Path $installDir 'uninstall.exe') $installDir) 'current uninstall link survives'
    if (!$SkipDesktopShortcut) {
        Assert-True (Test-Shortcut $desktopLink $vexoExe $installDir) 'current desktop shortcut survives'
    }
    Write-Host '  missing manifest, failed deletion, retry and ownership checks passed'

    # 8. Optional removal of settings and caches, only when no real user data exists.
    $purgeData = -not (Test-Path -LiteralPath $localData) -and -not (Test-Path -LiteralPath $roamingData) -and
                 -not (Test-RegKey $settingsKey) -and -not (Test-Path -LiteralPath (Join-Path $env:LOCALAPPDATA 'Vexo'))
    if ($purgeData) {
        New-Item -ItemType Directory -Force -Path $localData | Out-Null
        New-Item -ItemType Directory -Force -Path $roamingData | Out-Null
        Set-Content -LiteralPath (Join-Path $localData 'installer-test-sentinel.txt') -Value 'cache' -Encoding ascii
        Set-Content -LiteralPath (Join-Path $roamingData 'installer-test-sentinel.txt') -Value 'settings' -Encoding ascii
        $settings = $hkcu.CreateSubKey($settingsKey)
        try { $settings.SetValue('InstallerTest', '1', [Microsoft.Win32.RegistryValueKind]::String) }
        finally { $settings.Dispose() }
    }

    # 9. Silent uninstall (relaunches from %TEMP% so uninstall.exe is not locked).
    $beforeTemp = Get-TempUninstallers
    $uninstallArgs = @('/S', ('/LOG=' + (Quote-Arg $uninstallLog)))
    if ($purgeData) { $uninstallArgs += '/PURGEDATA' }
    $uninstallStarted = $true
    $process = Start-Process -FilePath (Join-Path $installDir 'uninstall.exe') -ArgumentList $uninstallArgs -WindowStyle Hidden -PassThru
    Assert-True ($process.WaitForExit(10000)) 'uninstaller launcher must exit'
    Assert-True ($process.ExitCode -eq 0) 'uninstaller launcher exit code'
    Wait-Until -Seconds 60 -What 'silent uninstall' -Condition {
        -not (Test-Path -LiteralPath $installDir) -and -not (Test-RegKey $uninstallKey) -and
        -not (Test-Path -LiteralPath $desktopLink) -and -not (Test-Path -LiteralPath $startMenuFolder)
    }
    Show-LogIfFailed $uninstallLog 0 'uninstall'
    Assert-True (-not (Test-Path -LiteralPath $installDir)) 'uninstall removes the installation directory'
    Assert-True (-not (Test-Path -LiteralPath $desktopLink)) 'uninstall removes the desktop shortcut'
    Assert-True (-not (Test-Path -LiteralPath $startMenuFolder)) 'uninstall removes the Start Menu folder'
    Assert-True (-not (Test-RegKey $uninstallKey)) 'uninstall removes the Uninstall registry key'
    if (!$SkipAssociations) {
        Assert-True (-not (Test-RegKey 'Software\Vexo\Capabilities')) 'uninstall removes Vexo capabilities'
        Assert-True (-not (Test-RegKey 'Software\Classes\Vexo.Model')) 'uninstall removes the ProgID'
        Assert-True (-not (Test-RegValue 'Software\RegisteredApplications' 'Vexo')) 'uninstall removes RegisteredApplications'
        foreach ($ext in $extensions) {
            Assert-True (-not (Test-RegValue "Software\Classes\$ext\OpenWithProgids" 'Vexo.Model')) "uninstall leaves OpenWithProgids for $ext"
        }
    }
    Write-Host '  uninstall cleaned files, shortcuts and registry entries'

    if ($purgeData) {
        Wait-Until -Seconds 10 -What 'application data purge' -Condition {
            -not (Test-Path -LiteralPath $localData) -and -not (Test-Path -LiteralPath $roamingData) -and
            -not (Test-RegKey $settingsKey)
        }
        Write-Host '  user settings and caches purged'
    } else {
        Write-Host '  user-data purge check skipped (existing Vexo user data found)'
    }

    Wait-Until -Seconds 15 -What 'temporary uninstaller cleanup' -Condition {
        $now = @(Get-TempUninstallers | Where-Object { $beforeTemp -notcontains $_ })
        return $now.Count -eq 0
    }
    Write-Host '  temporary uninstaller copy removed'

    Remove-Item -LiteralPath $targetRoot -Recurse -Force -ErrorAction SilentlyContinue
    $testPassed = $true
    Write-Host 'All installer checks passed.'
} catch {
    Write-Host "Installer tests failed. Logs were saved in $artifacts"
    throw
} finally {
    if ($testOwnsState) { Remove-InstallerState }
    if ($oldQtBoxes -eq $null) {
        Remove-Item Env:QT_COMMAND_LINE_PARSER_NO_GUI_MESSAGE_BOXES -ErrorAction SilentlyContinue
    } else {
        $env:QT_COMMAND_LINE_PARSER_NO_GUI_MESSAGE_BOXES = $oldQtBoxes
    }
    if ($testPassed -and !$KeepArtifacts) {
        Remove-Item -LiteralPath $artifacts -Recurse -Force -ErrorAction SilentlyContinue
    } else {
        Write-Host "Test logs kept in $artifacts"
    }
}
