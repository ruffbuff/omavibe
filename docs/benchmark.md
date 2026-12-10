# Benchmark: plain `claude` against Omavibe

What it costs, in time and tokens, to ask an agent for something for Omarchy, and what comes
back. The same prompt goes to plain Claude Code and to Omavibe, with the same model and effort.
Everything below can be rerun with `bench/run.sh`; the raw numbers are in
[`benchmark-results.json`](benchmark-results.json).

**Read this first.** These are a handful of runs on one machine. The spread between runs of the
*same* setup (154 s to 296 s for one task) is larger than most differences between setups, so
treat the numbers as a rough picture, not a measurement to two digits.

## Setup

- Model Sonnet 5.5 (`--model sonnet`), effort `medium`, Claude Code 2.1.341, 10 December 2026.
- **Plain `claude`**: `claude -p` with the prompt. For the native app the prompt starts with the
  `/omarchy-make-app` skill, as a user would type it. For the web app there is no skill call: a
  user asking for "a web app" does not know which skill to name.
- **Omavibe**: the same prompt through Omavibe's own backend (the code the window uses), with
  the "New app" or "Web app" chip chosen. It adds the briefing for that kind and, afterwards,
  its own checks (below). The agent is the same `claude`.
- Both are headless and may run the same list of commands (`bench/run.sh` has it). A command
  outside the list is refused, which both sides count as a *permission denial*.
- Time is wall clock for the whole thing, so for Omavibe it includes its checks (4 to 7 s).
  Cost is what Claude Code reports (`total_cost_usd`), a list-price estimate, not a bill.
- Runs alternate (plain, Omavibe, plain, …) so a slow hour hits both.

## Task 1: a calculator web app

Prompt: `Make a simple calculator web app`

| | plain `claude` (3 runs) | Omavibe (4 runs) |
|---|---|---|
| Wall time | 14 s each | 57, 40, 37, 43 s (mean 44 s) |
| Cost | $0.09 each | $0.23, $0.17, $0.16, $0.17 (mean $0.18) |
| Agent turns | 2 each | 13, 9, 7, 9 |
| Output tokens | 2.1–2.3 thousand | 6.4–9.4 thousand |
| What came back | one `index.html` (about 4 KB) | `index.html`, `style.css`, `app.js`, `icon.svg`, `install.sh` |
| Light and dark theme | no | yes |
| Installable as an Omarchy web app | no (no icon, no install script) | yes (`install.sh`, the window's "Install and open" button) |
| Checked | not at all | files present, `app.js` parses, page opened in headless Chrome with every button pressed, no console errors, light and dark screenshots |

Plain `claude` was 3 to 4 times faster and half the price, and it did the least a calculator
page can be: it did not know the page was meant to be an Omarchy web app, and nothing in its
prompt said so. This is the cost of Omavibe's briefing and checks, and what they buy. It is not
a speed comparison between equals.

The page check was added after the first three Omavibe runs; those passed the files check only.

![The calculator web app from plain claude and from Omavibe, in a dark and a light desktop](benchmark/web-calculator.png)

Both are good-looking calculators. What differs is that the Omavibe one follows the desktop's
light or dark setting and the plain one stays dark, and that only the Omavibe one can be
installed as an Omarchy web app. (Shown: the first plain run and the second Omavibe run, taken
by position, not for how they look.)

## Task 2: a native calculator app

Prompt: `/omarchy-make-app Make a simple calculator app. Name it calc.` (plain), and the same
text without the slash command with the "New app" chip (Omavibe).

| | plain `claude` (2 finished runs) | Omavibe (6 runs, two sets of 3) |
|---|---|---|
| Wall time | 277 s, 267 s (mean 272 s) | 187, 225, 154, 296, 207, 240 s (mean 218 s) |
| Cost | $0.61, $0.62 | $0.42, $0.52, $0.37, $0.88, $0.43, $0.72 (mean $0.56) |
| Agent turns | 54, 56 | 31, 41, 27, 63, 39, 38 (mean 40) |
| Output tokens | 21.6 and 22.6 thousand | 14.1–26.2 thousand (mean 18.6) |
| Result | builds, tests pass (reported by the agent; I reran one) | builds, own tests pass, Omavibe's checks pass (qmllint, `bin/test`, four looks) |

Omavibe came out about 20% faster, 10% cheaper and 27% fewer turns than the two finished plain
runs. With this spread that is "somewhat better", not more. The result is about the same: both
are a working keypad that follows the theme, with tests.

Two of four plain `claude` runs got nowhere: headless Claude Code refused the skill's
`scaffold` command (the skill folder is a symlink, and the compound commands need approval
nobody can give). In an interactive session a person would approve them. They are not in the
table, and they are the reason it has only two plain runs.

![The native calculator from plain claude and from Omavibe, in a dark and a light theme](benchmark/native-calculator.png)

Shown: the finished plain run and the first Omavibe run of the first set, taken by position,
not for how they look. In this Omavibe run the keypad sits small in the middle of the window
while the plain one fills it; the checks do not measure that, and a person would ask for it to be
fixed. Both follow the Omarchy theme, light and dark. Screenshots are `omarchy agent look` of
the built app.

The two sets of Omavibe runs differ by one change (the agent may read its own output through
`tail` and `grep`, and read the skills); the second set was *slower*, which is noise.

## What this does not show

- Few runs, one machine, one model, one kind of task. Calculators are small.
- No judge of quality beyond "builds, tests pass, looks right in a screenshot". Nobody compared
  the two calculators feature by feature.
- Omavibe's own checks only pass or fail what they check. For the web app that is that the page
  loads and survives being clicked, not that `2 + 2` shows `4`.
- Plain `claude` in an interactive session, with a person answering questions and approving
  commands, would behave differently.
- Cost is a list-price estimate and does not include the person's time.

## Run it yourself

```bash
bin/test                                          # builds build/omavibe_tests
bench/run.sh web 3 /tmp/bench                     # 3 rounds of the web task
BENCH_ALLOW_HOME=1 bench/run.sh native 3 /tmp/bench   # the native task
BENCH_MODEL=opus BENCH_EFFORT=high bench/run.sh web 1 /tmp/bench
```

It needs `claude` signed in and costs real money (about $0.30 a round for the web task, about
$1.10 for the native one). The native task writes `~/Work/calc` and the plain run installs the
app into `~/.local` as the skill tells it to, so it asks for `BENCH_ALLOW_HOME=1` and removes
what it installed afterwards. `bench/summarize.py <dir>` prints the table again for any folder
of runs.
