# Guy Savage PC

The Guy Savage minigame from Metal Gear Solid 3, decompiled from the PS2
release and ported to Windows (x64, DX11). Runs standalone or as an MGS3
child process. No game data is included; you need your own US PS2 copy.

## Build

Visual Studio 2022 Build Tools (Desktop development with C++), a Windows SDK,
CMake 3.24+ and Python 3.10+.

```powershell
.\build.ps1                 # -> build/x64/Release/guy-savage.exe
```

## Run

Put `ABC.DAT`, `MODULE.IPK`, `STAGE.DAT` and `VOX.DAT` in `game-data`, then:

```powershell
python tools/prepare_assets.py --data-root game-data --output build/assets
.\run.ps1
```

Controller if connected, otherwise: WASD move, J slash, Space jump,
K/L circle/triangle, Q/E shoulders, Enter pause, Alt+Enter fullscreen,
M nightmare toggle, F12 screenshot.
