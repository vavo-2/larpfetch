# larpfetch

| Windows | Red Hat | Void Linux |
| :---: | :---: | :---: |
| ![winlarp](winlarp.gif) | ![redlarp](redlarp.gif) | ![voidlarp](voidlarp.gif) |

simple C++17 system fetch with a spinning 3D voxel logo. no bloated graphics libraries everything is rendered straight in the terminal using half-blocks and truecolor

logos are pulled directly from the fastfetch repo on github and cached locally so repeated runs start instantly

## windows install

download `larpfetch.exe` from releases and run it. it copies itself to `C:\Tools\larpfetch` and adds it to your `PATH` automatically then restart your terminal and type `larpfetch`

manual build with msvc:
```powershell
cl /std:c++17 /O2 /utf-8 /EHsc /DUNICODE /D_UNICODE FileName.cpp /Fe:"larpfetch.exe"
.\larpfetch.exe --install
```

## linux install

grab `larpfetch-linux-x64` from releases or compile from source (requires `g++` and `curl`/`wget`):
```bash
git clone https://github.com/vavo-2/larpfetch.git
cd larpfetch
make install
```
this drops the binary into `~/.local/bin/larpfetch` and adds it to `.bashrc`

## flags & controls

```bash
larpfetch               # default run for your OS
larpfetch arch          # run with a specific logo (arch, void, netbsd, macos etc)
larpfetch --once        # render 1 static frame and exit (good for shell startup)
larpfetch --install     # install binary and configure PATH
```

controls:
- `Space` — pause/resume
- `Q` / `Esc` — quit
