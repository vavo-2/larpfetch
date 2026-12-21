# larpfetch

simple C++17 system fetch with a spinning 3D voxel logo. no bloated graphics libraries everything is rendered straight in the terminal using half-blocks and truecolor

logos are pulled directly from the fastfetch repo on github and cached locally so repeated runs start instantly

## builds

- **larpfetch** — main release build. auto-detects windows or your linux distro fetches the matching logo and spins it
- **larpfetch-dev** — dev gallery build with the full database (~450+ systems). lets you cycle through logos with arrow keys and save any logo as your global default

## windows install

just download `larpfetch.exe` from releases and run it. it copies itself to `C:\Tools\larpfetch` and adds it to your `PATH` automatically then restart your terminal and type `larpfetch`

manual build with msvc:
```powershell
cl /std:c++17 /O2 /utf-8 /EHsc /DUNICODE /D_UNICODE FileName.cpp /Fe:"larpfetch.exe"
.\larpfetch.exe --install
```

## linux install

grab the prebuilt binary from releases or compile from source (requires `g++` and `curl`/`wget`):
```bash
git clone https://github.com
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
- `←` / `→` — switch logos (`larpfetch-dev` only)
- `R` — random logo (`larpfetch-dev` only)
- `S` — save current logo as default for main `larpfetch` (`larpfetch-dev`)
- `D` — reset default back to OS auto-detect (`larpfetch-dev`)