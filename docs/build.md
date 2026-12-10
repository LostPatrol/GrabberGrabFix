<!-- Build inputs for the Windows Steam release. -->
# Build from source

Install PowerShell 7, x64 MSVC, and the Windows SDK. Place the [Enemy Wave Indicator checkout](https://github.com/LostPatrol/EnemyWaveIndicator/tree/518b10875f77d29ed198d85e5ba160fe70e3758b) next to this checkout. The build uses MinHook and the PE validation header from that revision.

```powershell
pwsh -File .\scripts\Build.ps1 -GameExe '<path to FSD-Win64-Shipping.exe>'
```

Use a locally installed Windows Steam executable from build `27284476` or `27111607`. The script inspects it offline and writes the installation ZIP to `dist/`. The repository and installation ZIP contain no game files.
