# Vexo CI

| Workflow | Targets | Tests | Download |
| --- | --- | --- | --- |
| [Linux and macOS](https://github.com/Cranyozen/Vexo/actions/workflows/ci_desktop.yml) | Ubuntu 26.04 x64 and ARM64, macOS ARM64, Qt 6 Release | CTest on each runner | Ubuntu DEB and AppImage, macOS ZIP |
| [Windows](https://github.com/Cranyozen/Vexo/actions/workflows/ci_windows.yml) | Windows x64, Qt 6.8.3 Release | test-vexo.exe and silent installer/uninstaller tests | Windows ZIP and 7z SFX installer |
| [Publish Vexo](https://github.com/Cranyozen/Vexo/actions/workflows/release.yml) | Tagged releases; reuses the Windows and Linux/macOS workflows | Same tests as the called workflows | GitHub Release assets |
| [SonarCloud](https://github.com/Cranyozen/Vexo/actions/workflows/sonar.yml) | Configured main branch scans and manual runs | Static analysis | None |

Windows builds run on branch pushes. Linux and macOS builds run on branch
pushes except changes confined to Markdown and `doc/`; that workflow can also
be started manually. A new Linux/macOS run cancels an older run on the same
ref. Tag pushes matching `v*` are handled by the release workflow instead of
the branch workflows.

Ubuntu builds the unmodified OCCT 7.9.3 release with EGL and caches the SDK per architecture. Both package formats include the OCCT runtime.
Ubuntu runs CTest under Xvfb and again under headless Weston with `DISPLAY`
unset. Package checks also render a STEP file without either display server.

Each build job uploads its package only after its tests and executable checks
pass. The release workflow waits for both build workflows, then attaches the
Windows ZIP and installer, Ubuntu DEB/AppImage packages and macOS ZIP to a GitHub Release.

Download the artifact for your architecture from the workflow run and extract
the outer GitHub archive. For a tagged release, use the assets attached to the
GitHub Release directly.

Artifact and uploaded file names follow
`Vexo-<version>-<hash>-<platform>(-Release)(-others)`: `<version>` comes from
`CMakeLists.txt`, `<hash>` is the 7-character commit hash, and `<platform>` is
`Windows-x64`, `ubuntu-26.04-x64`, `ubuntu-26.04-arm64`, or `macos-arm64`.
Release builds include `-Release`; extra packages append `-Installer` or
`-AppImage`. Published GitHub Release assets omit the hash and always include
`-Release`, for example `Vexo-0.0.1-Windows-x64-Release.zip`,
`Vexo-0.0.1-Windows-x64-Release-Installer.exe`,
`Vexo-0.0.1-ubuntu-26.04-x64-Release.deb`, and
`Vexo-0.0.1-ubuntu-26.04-x64-Release.AppImage`.

- On Windows, extract the `Vexo-<version>-<hash>-Windows-x64-Release` artifact
  and launch `vexo.exe` or `vexo-conv.exe`, or download the
  `Vexo-<version>-<hash>-Windows-x64-Release-Installer` artifact and run the
  enclosed `Vexo-<version>-<hash>-Windows-x64-Release-Installer.exe`. The
  installer is a 7-Zip self-extracting package that installs Vexo for the
  current user. Windows CI silently installs the packaged installer, checks
  shortcuts, file associations and the installed converter, upgrades in place,
  then silently uninstalls and verifies cleanup.
- On Ubuntu 26.04, install the `Vexo-<version>-<hash>-ubuntu-26.04-x64-Release.deb`
  from the matching artifact with `sudo apt install ./<file>.deb`, or use the
  ARM64 package. Launch `vexo` or run `vexo-conv` from the terminal.
- For the standalone Ubuntu 26.04 build, download the matching
  `Vexo-<version>-<hash>-ubuntu-26.04-<arch>-Release-AppImage` artifact. Run
  `chmod +x Vexo-*.AppImage` after extraction, then launch the file.
  Pass `--convert` to run the converter. Use `--appimage-extract-and-run` as
  the first option if FUSE is unavailable. The host provides glibc, EGL and
  OpenGL drivers. The native Wayland viewport runs without XWayland.
  The xcb platform remains available on X11.
- On macOS, download the `Vexo-<version>-<hash>-macos-arm64-Release` artifact,
  extract the inner `Vexo-<version>-<hash>-macos-arm64-Release.zip` to get
  `vexo.app`. The converter is at `vexo.app/Contents/MacOS/vexo-conv`. The app
  uses an ad hoc signature and has no Apple notarization.

Each Ubuntu build verifies both formats in separate fresh Ubuntu 26.04
containers before upload. Each check starts both executables with `--version`
under Xvfb and converts a STEP sample to a nonempty BREP file. Only the DEB
container installs application dependencies through APT.
