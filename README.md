# Omavibe

![Omavibe on an Omarchy desktop](docs/screenshot.png)

Describe an app, a web app or a game, and the coding agent you already chose in Omarchy builds it. Omavibe is a window for that agent (Claude Code or Codex): it starts the agent in your workspace, tells it how Omarchy apps are made so it begins work instead of searching for documentation, shows what it is doing as it goes, and gives you a button to run what it built.

It follows Omarchy as the apps of Omarchy do: its theme, language, window rounding and text size, live, and the look of omarchy.org (Geist, a monospace for headings, square corners, accent-filled buttons).

## What it does

- **Uses your agent.** The one from `omarchy-default-agent`, through the account Omarchy selected, so credentials are never copied or set twice. It starts read-only; "Can edit files" lets it change the workspace, and Claude may then run a short allowlist of commands (scaffold, cmake, `bin/build`, `bin/test`, `omarchy agent look`, git).
- **Briefs it up front.** `src/knowledge/omarchy.md`, compiled into the binary, teaches the agent how a native app, a web app, a game, a theme and a shell plugin are built for Omarchy. Claude gets it as a system prompt, Codex as the start of the prompt. Pick what to build (the chips under the composer) and the agent gets only that part: a shorter briefing, and it starts without asking which kind.
- **Checks what it built.** When the agent has edited files and made an app, a web app or a game, Omavibe itself runs what Omarchy asks of an app: `qmllint`, `bin/test`, and the window drawn in the default look, a light theme, Danish and Arabic (`omarchy agent look`); a web app or game gets a file check. The results are a card in the chat; failures go back to the agent to fix, twice at most.
- **Shows the work.** Claude's answer appears as it is written. Each step (reading, editing, running a command) is a quiet line in the chat, the current one next to a spinner and a timer, and a desktop notification says when a long answer is ready. Screenshots the agent takes of what it built (`omarchy agent look`) appear in the chat, and open full size on a click. Answers are Markdown, with fenced code in its own block with a Copy button.
- **Runs the result.** When the agent builds something, a button starts it: a native app is launched, a web app is installed and opened (its `install.sh`), a game is played in Game Vibes.
- **Keeps your conversations.** The sidebar lists them (`~/.local/share/omavibe/history`): click to carry on, hover to rename (also F2 or a double click) or delete. Settings is in the sidebar too. Drag the sidebar's edge to resize it (double click resets), Ctrl+B hides or shows it; both are remembered.
- **Starts simply.** Until you send something there is a line of text and the composer, with the kinds of thing to build under it; once you send, the composer slides to the bottom.
- **Picks the model.** Which model and how hard it thinks, remembered per agent, with the model's real name and the agent's mark in pixels (Claude reports which model it ran, so "Sonnet 5.5" is what it says, not a guess): Claude's `fable`, `opus`, `sonnet`, `haiku`; for Codex whatever its own model list offers.
- **An ASCII background**, drawn in code in the theme's colors at the window's size: a moon over a meadow, a vortex, code rain or waves, chosen in Settings. It moves only while the window is in front, and can be set to move only while the agent works.

## Shortcuts

| Key | Does |
| --- | --- |
| Enter / Shift+Enter | Send / new line |
| Esc | Stop the answer, or leave the settings |
| Ctrl+N | New conversation |
| F2 | Rename the conversation |
| Ctrl+, | Settings |
| Ctrl+B | Show or hide the sidebar |
| Ctrl+T | Theme and background menu |
| Ctrl+wheel, Ctrl+plus/minus, Super+plus/minus | Zoom (Ctrl+0 resets) |
| F11 | Full screen |
| Ctrl+L | Change the workspace |
| Ctrl+E | Allow or block file edits |
| Ctrl+M | Choose the model |
| Ctrl+Enter | Run what was built |
| F1 or Ctrl+? | Show the shortcuts |
| Ctrl+Q / Ctrl+W | Quit |

## Benchmark

How much time, money and tokens a task takes through plain `claude` and through Omavibe, and what comes back: [docs/benchmark.md](docs/benchmark.md). It is a handful of runs, with the script to repeat it (`bench/run.sh`).

[![A calculator web app from plain claude and from Omavibe](docs/benchmark/web-calculator.png)](docs/benchmark.md)

## Build and test

Qt 6 (base, declarative, quick controls, D-Bus), CMake and a C++17 compiler; Omarchy has them.

```bash
bin/build
bin/test
cmake --install build --prefix ~/.local   # puts it in the launcher (Super + Space)
```

## Credits

The ASCII look is inspired by [living-ascii](https://github.com/yusen-dev/living-ascii) by yusen-dev (MIT); the pictures here are drawn by `src/asciifield.cpp`. The interface font is [Geist](https://github.com/vercel/geist-font) (SIL Open Font License, `src/fonts/OFL-Geist.txt`).

## License

MIT, see `LICENSE`.
