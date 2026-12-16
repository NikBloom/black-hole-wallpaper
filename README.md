# Black hole wallpaper

An animated black hole that loops, for use as a desktop wallpaper or a web page background.
It is a single HTML file with no dependencies and it makes no network requests.

There are four versions, from lightest to most detailed:

| File | What it is |
|---|---|
| `black_hole_bg_ascii.html` | The black hole drawn in text characters. Only one ray per character cell, so it is the lightest to compute. 12 fps. |
| `black_hole_bg.html` | Standard. The ray tracing and the starry sky are done once at 60% of the window size and stretched smoothly, then each frame only paints the moving disk and stars. 20 fps. |
| `black_hole_bg_hd.html` | HD. Same idea at native resolution (up to 2560 wide), 15 fps, with finer streaks, brighter beaming on one side and nicer stars. |
| `black_hole_bg_nasa.html` | Styled after the NASA Goddard visualization by Jeremy Schnittman: sheared bright and dark lanes, a layered photon ring, strong Doppler brightening, a broad ring of the disk's underside, and a richer coloured star field. |

The three graphics versions store the traced result and the finished sky in packed textures
(12 bytes a pixel) and need only WebGL2. All of them stop drawing when hidden. The lensing is a
simple ray-marched approximation, not a full simulation.

| ASCII | Standard |
|---|---|
| ![ASCII version](assets/preview_ascii.jpg) | ![Standard version](assets/preview.jpg) |
| **HD** | **NASA style** |
| ![HD version](assets/preview_hd.jpg) | ![NASA style version](assets/preview_nasa.jpg) |

## Use it with Lively Wallpaper (Windows)

The quickest way: download `black_hole_wallpaper.zip` (or `_ascii.zip`, `_hd.zip`, `_nasa.zip` for the other versions) from the [latest release](https://github.com/NikBloom/black-hole-wallpaper/releases/latest) and drag it into the Lively window. Or do it by hand:

1. Install [Lively Wallpaper](https://www.rocksdanister.com/lively/). It is free and open source.
2. Download the HTML file of the version you want.
3. In Lively, click **+**, choose **Choose a file**, pick the HTML file and confirm.
4. Open the **...** menu on the new tile and choose **Set as Wallpaper**.

It should also work in Wallpaper Engine as a web wallpaper. Or open it in a browser and press F11.

## Native host (no Lively, no browser)

`native/` has a tiny Windows program, `bhwall.exe` (about 280 KB), that runs the same shaders without Lively or WebView2.
It draws into a window behind the desktop icons, and it only draws while the desktop has the focus.

Measured on the author's PC (Windows 11, Intel UHD 630, 1080p, desktop focused), against Lively playing the same version:

| | Lively | native host |
|---|---|---|
| RAM (ASCII / Standard / NASA) | 651 / 652 / 709 MB | 76 / 92 / 122 MB |
| CPU, share of one core | 5.0 / 2.6 / 3.4% | 0.8 / 1.1 / 0.7% |
| GPU | 4.2 / 4.0 / 6.6% | 4.7 / 7.1 / 8.8% |

So the native host saves a lot of memory and some CPU, but it did **not** lower GPU use in this test; it was a little higher.
The GPU counter on Intel graphics is relative and coarse, and the host's GPU path has not been tuned.

Build it with the Visual Studio 2022 Build Tools:

```
cd native
python gen_data.py     (extracts the shaders and settings from the HTML files into native\data)
build.bat
bhwall.exe nasa        (or ascii, standard, hd)
bhwall.exe --stop
```

It was tested on Windows 11 (build 26300) with an Intel GPU, single monitor. It has no tray icon and no autostart; start
it from a shortcut or Task Scheduler if you want it at logon.

## Settings

Open the file in a text editor. The `CONFIG` block at the top has the camera angle, distance and
tilt, the loop length, the orbit speed, the frame rate and the render scale.

Lively keeps its own copy of the file. After editing, copy your version over that copy and set
the wallpaper again.

## Requirements

A browser engine with WebGL2. Lively uses WebView2, which has it.

## Credits

The NASA style version follows the look of the [NASA Goddard visualization](https://phys.org/news/2019-09-nasa-visualization-black-hole-warped.html) (Jeremy Schnittman); no NASA image or code is used.

Inspired by [kavan010/black_hole](https://github.com/kavan010/black_hole). This is a separate,
much simpler version and does not use any of its code.

## License

MIT. See `LICENSE`.
