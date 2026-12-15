# Black hole wallpaper

![Preview of the black hole wallpaper](assets/preview.jpg)

An animated black hole that loops, for use as a desktop wallpaper or a web page background.
It is a single HTML file with no dependencies and it makes no network requests.

There are two versions:

- `black_hole_bg.html`: the standard one. One WebGL2 shader that bends each ray through the
  hole's gravity field every frame, capped at 30 fps, rendered at 75% of the window size. It keeps
  no extra textures, so it uses the least memory.
- `black_hole_bg_hd.html`: the optional high resolution one. The camera is fixed, so the ray
  tracing is done once and stored in textures. Each frame after that only paints the moving disk
  and the stars, so it can run at native resolution (up to 2560 wide) at 15 fps. It has finer
  streaks in the disk, brighter beaming on one side, a thin photon ring and nicer stars.
  It stores the traced result and the finished starry sky in packed textures, 12 bytes a pixel, and needs only WebGL2.

Both stop drawing when hidden. The lensing is a simple approximation, not a full simulation.

![Preview of the HD version](assets/preview_hd.jpg)

## Use it with Lively Wallpaper (Windows)

The quickest way: download `black_hole_wallpaper.zip` (or `black_hole_wallpaper_hd.zip` for the HD version) from the [latest release](https://github.com/NikBloom/black-hole-wallpaper/releases/latest) and drag it into the Lively window. Or do it by hand:

1. Install [Lively Wallpaper](https://www.rocksdanister.com/lively/). It is free and open source.
2. Download `black_hole_bg.html` (or `black_hole_bg_hd.html`).
3. In Lively, click **+**, choose **Choose a file**, pick the HTML file and confirm.
4. Open the **...** menu on the new tile and choose **Set as Wallpaper**.

It should also work in Wallpaper Engine as a web wallpaper. Or open it in a browser and press F11.

## Settings

Open the file in a text editor. The `CONFIG` block at the top has the camera angle, distance and
tilt, the loop length, the orbit speed, the frame rate and the render scale.

Lively keeps its own copy of the file. After editing, copy your version over that copy and set
the wallpaper again.

## Requirements

A browser engine with WebGL2. Lively uses WebView2, which has it.

## Credits

Inspired by [kavan010/black_hole](https://github.com/kavan010/black_hole). This is a separate,
much simpler version and does not use any of its code.

## License

MIT. See `LICENSE`.
