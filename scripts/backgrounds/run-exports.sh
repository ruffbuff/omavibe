#!/bin/bash
# Renders each image with the generator in a headless Chrome, one after another,
# and waits for the page title to say "done" (the generator's own signal).
cd "$(dirname "$0")"
for name in moon vortex; do
  rm -rf chrome-profile-$name
  google-chrome-stable --headless=new --user-data-dir="$PWD/chrome-profile-$name" --no-first-run \
    --enable-gpu --ignore-gpu-blocklist --use-angle=gl --enable-unsafe-swiftshader \
    --window-size=1280,720 --remote-debugging-port=9333 \
    "http://localhost:5177/?img=input/$name.png&width=1280&height=720&loop=8&fps=24&export=ascii" >/dev/null 2>&1 &
  pid=$!
  while true; do
    title=$(curl -s http://127.0.0.1:9333/json | python3 -c "import sys,json; print(next(t['title'] for t in json.load(sys.stdin) if t['type']=='page' and 'localhost:5177' in t['url']))" 2>/dev/null)
    echo "$(date +%T) $name $title" >> progress.log
    [[ $title == done || $title == failed ]] && break
    sleep 5
  done
  kill $pid 2>/dev/null; wait $pid 2>/dev/null
done
echo finished >> progress.log
