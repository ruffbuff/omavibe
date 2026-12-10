#!/bin/bash
# Runs the same task through plain `claude` and through Omavibe, one after the other,
# and prints time, turns, cost and tokens for each (see docs/benchmark.md).
#
#   bin/test                          # builds build/omavibe_tests
#   bench/run.sh web 3 /tmp/bench     # a calculator web app, 3 rounds
#   BENCH_ALLOW_HOME=1 bench/run.sh native 3 /tmp/bench   # a native calculator app
#
# Both sides get the same prompt, model (BENCH_MODEL, default sonnet), effort
# (BENCH_EFFORT, default medium), and the same list of commands they may run.
# `claude` is called headless, so a command outside the list is refused; that
# is the same for both and is counted as a permission denial.
#
# The native task writes ~/Work/calc and the plain `claude` run may install it
# into ~/.local, because the Omarchy skill tells it to: BENCH_ALLOW_HOME=1 says
# that is fine, and the script removes what it installed afterwards.
set -u
task=${1:?usage: bench/run.sh <web|native> <runs> <outdir>}
runs=${2:-3}
out=$(realpath -m "${3:-bench-out}")
repo=$(cd "$(dirname "$0")/.." && pwd)
tests=$repo/build/omavibe_tests
[ -x "$tests" ] || { echo "build the tests first: bin/test" >&2; exit 1; }
model=${BENCH_MODEL:-sonnet}
effort=${BENCH_EFFORT:-medium}

case $task in
  web)    prompt="Make a simple calculator web app"; prefix=""; kind=webapp ;;
  native) prompt="Make a simple calculator app. Name it calc."; prefix="/omarchy-make-app "; kind=app
          [ "${BENCH_ALLOW_HOME:-}" = 1 ] || { echo "the native task writes into ~/Work and ~/.local: set BENCH_ALLOW_HOME=1" >&2; exit 1; } ;;
  *) echo "task is web or native" >&2; exit 1 ;;
esac

mkdir -p "$out/bin"
# Takes the real claude's output into $BENCH_STREAM. Its own folder leaves PATH
# first, or Omarchy's account wrapper finds this script again and loops.
cat > "$out/bin/claude" <<WRAP
#!/bin/sh
PATH=\$(printf %s "\$PATH" | sed "s#$out/bin:##")
real=\$(command -v claude)
"\$real" "\$@" | tee -a "\$BENCH_STREAM"
WRAP
chmod +x "$out/bin/claude"

dirs=()
for d in "$HOME/.claude/skills" "$HOME/.agents/skills" /usr/share/omarchy/default/agents/skills; do
  [ -d "$d" ] && dirs+=("$d")
done
[ "$task" = native ] && dirs+=("$HOME/Work")
skills=$HOME/.agents/skills
[ -d "$skills/omarchy-make-app" ] || skills=$HOME/.claude/skills
allowed=("Bash(cd:*)" "Bash(mkdir:*)" "Bash(cp:*)" "Bash(ls:*)" "Bash(ss:*)" "Bash(git:*)" "Bash(node --check:*)"
         "Bash(bin/build:*)" "Bash(bin/test:*)" "Bash(omarchy agent look:*)" "Bash(/usr/lib/qt6/bin/qmllint:*)"
         "Bash($skills/omarchy-make-app/scaffold:*)" "Bash(tail:*)" "Bash(head:*)" "Bash(grep:*)" "Bash(wc:*)"
         "Read(//tmp/look-*.png)" "Skill")
if [ "$task" = native ]; then
  allowed+=("Bash(cmake:*)")           # the skill installs the app with cmake --install
else
  allowed+=("Bash(cmake -S:*)" "Bash(cmake --build:*)")
fi

for i in $(seq 1 "$runs"); do
  echo "== round $i: plain claude"
  mkdir -p "$out/cli$i-ws"
  start=$(date +%s.%N)
  ( cd "$out/cli$i-ws" && echo "$prefix$prompt" | timeout 1500 claude -p --model "$model" --effort "$effort" \
      --output-format stream-json --verbose --include-partial-messages --no-session-persistence \
      --permission-mode acceptEdits --add-dir "${dirs[@]}" --allowedTools "${allowed[@]}" \
      > "$out/cli$i-stream.jsonl" 2> "$out/cli$i-err.txt" )
  echo "$start $(date +%s.%N)" > "$out/cli$i-wall.txt"
  if [ "$task" = native ] && [ -f "$HOME/Work/calc/build/install_manifest.txt" ]; then
    xargs rm < "$HOME/Work/calc/build/install_manifest.txt"
    rmdir "$HOME/.local/share/licenses/calc" 2>/dev/null
  fi
  [ "$task" = native ] && [ -d "$HOME/Work/calc" ] && mv "$HOME/Work/calc" "$out/cli$i-calc"

  echo "== round $i: Omavibe"
  start=$(date +%s.%N)
  ( cd "$repo" && BENCH_STREAM="$out/vibe$i-stream.jsonl" OMAVIBE_LIVE_AGENT=claude OMAVIBE_LIVE_PROMPT="$prompt" \
      OMAVIBE_LIVE_KIND=$kind OMAVIBE_LIVE_MODEL="$model" OMAVIBE_LIVE_EFFORT="$effort" PATH="$out/bin:$PATH" \
      QT_QPA_PLATFORM=offscreen timeout 1500 "$tests" realAgentBuildsSomething -v2 > "$out/vibe$i-out.txt" 2>&1 )
  echo "$start $(date +%s.%N)" > "$out/vibe$i-wall.txt"
done
"$repo/bench/summarize.py" "$out"
