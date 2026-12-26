# Vexo CI

| Workflow | Targets | Tests | Download |
| --- | --- | --- | --- |
| [Linux and macOS](https://github.com/Cranyozen/Vexo/actions/workflows/ci_desktop.yml) | Ubuntu 26.04 x64 and ARM64, macOS ARM64, Qt 6 Release | CTest on each runner | Ubuntu DEB and AppImage, macOS ZIP |
| [Windows](https://github.com/Cranyozen/Vexo/actions/workflows/ci_windows.yml) | Windows x64, Qt 6.8.3 Release | test-vexo.exe and silent installer/uninstaller tests | Windows ZIP and 7z SFX installer |
| [SonarCloud](https://github.com/Cranyozen/Vexo/actions/workflows/sonar.yml) | Configured main branch scans and manual runs | Static analysis | None |

Linux and macOS builds run on pushes except changes confined to Markdown and
`doc/`. You can also start them manually. A new run cancels an older run on
the same ref. Each job uploads its own package after unit tests and version
checks for both executables pass.

Download the artifact for your architecture from the workflow run and extract
the outer GitHub archive.

- On Windows, extract the entire artifact and launch `vexo.exe` or
  `vexo-conv.exe`, or download `Vexo-Windows-x64-Installer` and run
  `Vexo-Setup-<version>-x64.exe`. The installer is a 7-Zip self-extracting
  package that installs Vexo for the current user. Windows CI silently installs
  the packaged installer, checks shortcuts, file associations and the installed
  converter, upgrades in place, then silently uninstalls and verifies cleanup.
- On Ubuntu 26.04, run `sudo apt install ./Vexo-ubuntu-26.04-x64-Release.deb`
  or use the ARM64 package. Launch `vexo` or run `vexo-conv` from the terminal.
- For the standalone Ubuntu 26.04 build, download the matching AppImage artifact.
  Run `chmod +x Vexo-*.AppImage` after extraction, then launch the file.
  Pass `--convert` to run the converter. Use `--appimage-extract-and-run` as
  the first option if FUSE is unavailable. The host provides glibc, X11 or
  XWayland and OpenGL drivers.
- On macOS, extract the inner ZIP to get `vexo.app`. The converter is at
  `vexo.app/Contents/MacOS/vexo-conv`. The app uses an ad hoc signature and
  has no Apple notarization.

Each Ubuntu build verifies both formats in separate fresh Ubuntu 26.04
containers before upload. Each check starts both executables with `--version`
under Xvfb and converts a STEP sample to a nonempty BREP file. Only the DEB
container installs application dependencies through APT.
