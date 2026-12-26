# Vexo CI

| Workflow | Targets | Tests | Download |
| --- | --- | --- | --- |
| [Linux and macOS](https://github.com/Cranyozen/Vexo/actions/workflows/ci_desktop.yml) | Ubuntu 26.04 x64 and ARM64, macOS ARM64, Qt 6 Release | CTest on each runner | Ubuntu DEB and AppImage, macOS ZIP |
| [Windows](https://github.com/Cranyozen/Vexo/actions/workflows/ci_windows.yml) | Windows x64, Qt 6.8.3 Release | test-vexo.exe | Windows package, downloaded as ZIP |
| [Publish Vexo](https://github.com/Cranyozen/Vexo/actions/workflows/release.yml) | Tagged releases; reuses the Windows and Linux/macOS workflows | Same tests as the called workflows | GitHub Release assets |
| [SonarCloud](https://github.com/Cranyozen/Vexo/actions/workflows/sonar.yml) | Configured main branch scans and manual runs | Static analysis | None |

Windows builds run on branch pushes. Linux and macOS builds run on branch
pushes except changes confined to Markdown and `doc/`; that workflow can also
be started manually. A new Linux/macOS run cancels an older run on the same
ref. Tag pushes matching `v*` are handled by the release workflow instead of
the branch workflows.

Each build job uploads its package only after its tests and executable checks
pass. The release workflow waits for both build workflows, then attaches the
Windows ZIP, Ubuntu DEB/AppImage packages and macOS ZIP to a GitHub Release.

Download the artifact for your architecture from the workflow run and extract
the outer GitHub archive. For a tagged release, use the assets attached to the
GitHub Release directly.

- On Windows, extract the entire artifact and launch `vexo.exe` or `vexo-conv.exe`.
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
