# Vexo CI

| Workflow | Targets | Tests | Download |
| --- | --- | --- | --- |
| [Linux and macOS](https://github.com/Cranyozen/Vexo/actions/workflows/ci_desktop.yml) | Ubuntu 26.04 x64 and ARM64, macOS ARM64, Qt 6 Release | CTest on each runner | Ubuntu DEB or macOS ZIP |
| [Windows](https://github.com/Cranyozen/Vexo/actions/workflows/ci_windows.yml) | Windows x64, Qt 6.8.3 Release | test-vexo.exe | Windows ZIP |
| [SonarCloud](https://github.com/Cranyozen/Vexo/actions/workflows/sonar.yml) | Configured main branch scans and manual runs | Static analysis | None |

Linux and macOS builds run on pushes except changes confined to Markdown and
`doc/`. You can also start them manually. A new run cancels an older run on
the same ref. Each job uploads its own package after unit tests and version
checks for both executables pass.

Download the artifact for your architecture from the workflow run and extract
the outer GitHub archive.

- On Windows, extract the entire artifact and launch `vexo.exe` or `vexo-conv.exe`.
- On Ubuntu 26.04, run `sudo apt install ./Vexo-ubuntu-26.04-x64-Release.deb`
  or use the ARM64 package. Launch `vexo` or run `vexo-conv` from the terminal.
- On macOS, extract the inner ZIP to get `vexo.app`. The converter is at
  `vexo.app/Contents/MacOS/vexo-conv`. The app uses an ad hoc signature and
  has no Apple notarization.
