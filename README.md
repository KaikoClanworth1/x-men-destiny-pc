<h1 align="center">X-Men: Destiny — PC Port</h1>

<p align="center">
  The 2011 Xbox 360 game, running natively on Windows. Not an emulator.<br>
  <b>By KaikoClanworth</b>
</p>

<p align="center">
  <img src="docs/images/main-menu.jpg" alt="The main menu of the PC port" width="100%">
</p>

> [!IMPORTANT]
> **There is no game in this repository.** You need your **own copy** of *X-Men: Destiny* for Xbox 360. The setup builds the PC version from it, on your PC.

> [!WARNING]
> **Work in progress.** The game is playable, but the port isn't finished. This is an early release: expect faults, and please report them.

---

## Pictures

<table>
  <tr>
    <td width="50%"><img src="docs/images/gameplay.jpg" alt="Exploring a level"><br><sub><b>In a level</b></sub></td>
    <td width="50%"><img src="docs/images/fight.jpg" alt="A fight"><br><sub><b>A fight</b></sub></td>
  </tr>
  <tr>
    <td><img src="docs/images/cutscene.jpg" alt="A cut-scene"><br><sub><b>A cut-scene</b></sub></td>
    <td><img src="docs/images/graphics-options.jpg" alt="The Graphics page in Options"><br><sub><b>Options → Graphics</b>, new in the game's own menu</sub></td>
  </tr>
  <tr>
    <td><img src="docs/images/mod-menu.jpg" alt="The mod menu"><br><sub><b>Mod menu</b> (F1): cheats, warps, cut-scenes</sub></td>
    <td></td>
  </tr>
</table>

All pictures are of this port running.

---

## What works today

- ✅ **The game starts and plays**: movies, menus, cut-scenes and missions. Not every mission has been played through yet.
- ✅ **Sharper picture**: higher resolutions than the console's 720p, anti-aliasing and better texture filtering.
- ✅ **Controllers**: Xbox, PlayStation, Switch Pro and others, with button prompts that match yours.
- ✅ **Keyboard and mouse**, with remapping through a settings file. Tested with scripted input only so far.
- ✅ **PC options in the game's own menu**: *Options → Graphics*, and *Exit* on the main menu.
- ✅ **Mod menu**: cheats, warps to the game's checkpoints, cut-scenes, game speed.

**Not there yet:** a remap page in the menu, and a steady frame rate above the console's 30 fps. Some picture faults remain (shadows, flicker on a few effects). The full list is in [docs/STATUS.md](docs/STATUS.md).

---

## How to install

**You need**

- Your own *X-Men: Destiny* **Xbox 360** game, as a disc image (`.iso`) or as a folder of its files. The setup checks it and tells you if it's a version it doesn't know.
- Windows 10 or 11 (64-bit), a graphics card with Direct3D 12, and about **9 GB** of free space.
- A controller, or keyboard and mouse.

**Steps**

1. **Download** the latest `XMenDestiny-…-Windows-x64.zip` from [Releases](../../releases/latest) and unzip it anywhere.
2. **Open `XMDSetup.exe`** and pick your copy of the game and where to install it.
3. Press **Build the game**. The setup reads your game files, translates the game to PC code, compiles it, puts the game together and prepares the shaders. This takes about 20 to 40 minutes, once.
   Near the end the setup starts the game once by itself, silent and out of sight, for under a minute. That's normal.
4. Press **Play**.

<table>
  <tr>
    <td width="50%"><img src="docs/images/setup-files.jpg" alt="The setup's first page"><br><sub><b>1.</b> Pick your game</sub></td>
    <td width="50%"><img src="docs/images/setup-build.jpg" alt="The setup building the game"><br><sub><b>2.</b> The setup builds it</sub></td>
  </tr>
  <tr>
    <td><img src="docs/images/setup-done.jpg" alt="The setup when it is done"><br><sub><b>3.</b> Ready to play</sub></td>
    <td><img src="docs/images/setup-installed.jpg" alt="The launcher after installing"><br><sub><b>Afterwards</b>: play, update or repair, uninstall</sub></td>
  </tr>
</table>

**Build tools.** The game is built on your PC, so the setup needs Microsoft's free *Build Tools for Visual Studio 2026*, with **Desktop development with C++** and **C++ Clang Compiler for Windows**. If they're missing, the setup offers to install them for you.

Your saves and settings are kept in the `UserData` folder inside the game folder. Updating, repairing and uninstalling leave them alone.

---

## Keys

The game plays with a controller, laid out as on the Xbox 360, or with keyboard and mouse: WASD to move, mouse for the camera, left / right mouse button for light / heavy attack, Space to jump, Shift to dodge, Q to block, R for X-Mode, E for PowerShift, Escape to pause. To change keys or buttons, edit `controls.toml` in the game folder.

The port also adds these keys:

| Key | What it does |
|---|---|
| **F1**, or both sticks pressed in | Mod menu |
| **F2** | Frame rate display |
| **F4** | Capture, for a problem report |
| **F5** | Freeze the world |
| **F6** | Settings window |
| **F11** | Fullscreen on / off |

Picture settings are in the game: **Options → Graphics**.

---

## Something wrong?

### Report a problem

Open the port's launcher and press **Report a problem**. Pick what is wrong, write what happened, add pictures if you like, and press **Send**. You can send a suggestion the same way. The answers show under **Your reports**.

If you installed through RecompLauncher, use its **Report a problem** button: it opens a folder with a program of the same name in it.

**Nothing is sent until you press Send.** The report goes to the server of this port's maker.

| | |
|---|---|
| **Sent** | What you write, your pictures, and the versions of the port and of Windows. |
| **Sent with a problem, unless you untick the logs** | The port's newest logs and crash reports (text), its settings files, and facts about your PC: processor, memory, graphics card and driver, free space. **Show me the files** opens exactly these before you send. |
| **Taken out of the logs** | Your Windows user name, the PC's name, e-mail addresses and IPv4 network addresses. Pictures are saved again, without the hidden details a photo can hold. |
| **Never sent** | Saves, game files, memory dumps and F4 captures. |

Folder names outside your Windows user folder and the name of your sound device stay in the logs. Look through the files first if one of those could name you. Opening **Your reports** asks the server for the answers to what you sent from this PC, and sends nothing else.

### On GitHub

You can also open an [issue](../../issues/new/choose). Issues are public.

1. Press **F4** while the problem is on screen.
2. Attach the files the form asks for, from the new folder in `UserData\captures`.

Please don't attach the `state` folder from a capture: it holds the game's own data.

---

## Blender add-on

A separate download for people who want to look at the game's models: an importer for [Blender](https://www.blender.org/) that reads the archives of **your own copy** of the game. It contains no game data.

It imports:

- **Models**: characters and props with mesh, skeleton, skin weights and materials. Textures are found in the game folder by themselves.
- **Animations**, as actions on an imported skeleton.
- **Maps**: a level's static models, placed as in the game.

**Install**

1. Download [`io_xmd-0.1.0.zip`](../../releases/download/v0.1.1/io_xmd-0.1.0.zip). Don't unzip it.
2. In Blender: *Edit → Preferences → Get Extensions*, the arrow at the top right, *Install from Disk…*, and pick the zip.
3. Use *File → Import → X-Men: Destiny model / animations / map* and point it at the folder with the game's `*.zzz.gz` files. After installing the port that is the `Game Files` folder.

Written for and tested with **Blender 5.2**. It allows 4.2 and later, but older versions weren't tried. Import only. Materials are an approximation of the game's shaders, and there are no lights. The full guide and the list of gaps are in [blender_plugin/README.md](blender_plugin/README.md); its source and notes on the game's file formats are in the same folder.

---

## More

- [State of the port](docs/STATUS.md): what works, what doesn't, what's next.
- [Building from source](docs/BUILDING.md): for developers.

## Credits

- **KaikoClanworth**: project lead, direction and testing.
- **[Claude Code](https://claude.com/claude-code)** (Anthropic's AI coding assistant) wrote most of the port's code, tools and docs.
- **[ReXGlue](https://github.com/rexglue/rexglue-sdk)**: the recompiler and runtime the port is built on, derived from **[Xenia](https://github.com/xenia-project/xenia)**.
- **[plume](https://github.com/renderbag/plume)** and **[XenosRecomp](https://github.com/hedge-dev/XenosRecomp)**: the graphics layer and the shader converter.

## Legal

This is an unofficial fan project, not affiliated with or endorsed by Marvel, Activision, Silicon Knights or Microsoft. *X-Men: Destiny* and all related names and characters belong to their owners. No game material is included; the pictures above show the port running and what they show belongs to the game's owners. The port's own code is under the [MIT licence](LICENSE).
