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
5. Encode them for the app from the generator's lossless PNG frames, in 4:4:4 so
   the 5×7 glyphs keep their colour and edges (4:2:0 and a higher CRF smear them):
   `ffmpeg -framerate 24 -i out/NAME-640x360-ascii/f_%04d.png -an -c:v libx264 -preset slow
   -crf 16 -tune animation -pix_fmt yuv444p -x264-params deblock=-2,-2 -movflags +faststart
   share/backgrounds/NAME.mp4`

A new file in `share/backgrounds/` shows up in the settings by its file name.
