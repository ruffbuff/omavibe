# Making the ASCII backgrounds

`share/backgrounds/*.mp4` are 8 second seamless loops, 640×360 so that each 5×7 ASCII cell is shown as a crisp block (the app draws them at a whole-number zoom, without smoothing), made with
[living-ascii](https://github.com/yusen-dev/living-ascii) (MIT, yusen-dev), from
two original pictures drawn by `draw.py` (plain Python, no dependencies):
`moon` (a moon over a meadow) and `vortex`.

To make them again:

1. `python3 draw.py` writes `moon.ppm` and `vortex.ppm`; convert both to PNG
   (`magick moon.ppm moon.png`) and put them in living-ascii's `input/`.
2. In a clone of living-ascii: `npm install --ignore-scripts` (it only needs
   `three`), and in `server.mjs` use the system `ffmpeg` instead of the
   `ffmpeg-static` import, with `-crf 20`.
3. `node server.mjs`, then `WIDTH=640 HEIGHT=360 ./run-exports.sh` (it drives a headless Chrome through
   both exports and waits for the page title to say `done`). About a minute each.
4. `node scripts/check-loop.mjs out/NAME-1280x720-ascii.mp4` must say `seamless`.
5. Shrink them for the app: `ffmpeg -i IN.mp4 -an -c:v libx264 -preset slow -crf 22
   -pix_fmt yuv420p -movflags +faststart share/backgrounds/NAME.mp4`.

A new file in `share/backgrounds/` shows up in the settings by its file name.
