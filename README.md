# Omavibe

Omavibe is a small Omarchy-native chat window for the coding agent already connected through Omarchy. The first MVP detects the selected Omarchy agent and sends read-only requests to Codex through the existing `codex` dispatcher, so credentials are never copied or configured a second time.

## Current MVP

- Uses the selected agent from `omarchy-default-agent`.
- Uses the active Codex account selected by Omarchy.
- Briefs the agent up front (`src/knowledge/omarchy.md`, compiled into the binary) on how Omarchy apps, web apps and games are built, so it starts work instead of searching for documentation. Claude gets it as a system prompt, Codex as the start of the prompt.
- Answers are shown as Markdown with spaced paragraphs and lists, and fenced code in its own block with a Copy button.
- When the agent builds something, a button starts it: it runs a native app, installs and opens a web app (running its `install.sh`), or plays a game in Game Vibes.
- The workspace is chosen in Settings, through the desktop's folder chooser, and remembered.
- An animated ASCII background behind the chat (a moon over a meadow, a vortex, code rain, waves), chosen in Settings. It is drawn in code in the theme's own colors, at the window's size, so the glyphs are always crisp, and it is veiled with the theme's background so text reads on dark and light themes. It moves all the time (turn off "Keep moving" in Settings to have it move only while the agent works) and holds still when the window is not in front.
- Claude's answer appears as it is written. Screenshots the agent takes of what it built (`omarchy agent look`) are shown in the chat, and click to open full size.
- Conversations are kept in `~/.local/share/omavibe/history` and the latest are listed on the start screen: click to carry on, hover for the cross that deletes one.
- Shows what the agent is doing: each step (reading, editing, running a command) as a quiet line in the chat, the current one next to a spinner and a timer, and a desktop notification when a long answer is ready while the window is in the background.
- With "Can edit files" on, Claude may also run a short allowlist of commands (scaffold, cmake, `bin/build`, `bin/test`, `omarchy agent look`, git).
- Runs `codex exec --json` in the selected project directory.
- Keeps the conversation visible and streams Codex events into the chat.
- Works with Codex and Claude Code. It starts read-only; "Can edit files" lets the agent change the workspace.
- The composer's bar holds the choices that matter while writing: whether the agent may edit files, which model it uses and how hard it thinks (Claude's `fable`, `opus`, `sonnet`, `haiku`; for Codex what its own model list offers), remembered per agent. The only thing in the corner of the window is the settings gear.

## Build and test

```bash
bin/build
bin/test
```

The app follows the current Omarchy theme, language, window rounding and text size, live.

| Key | Action |
| --- | --- |
| `Enter` | Send the message |
| `Shift+Enter` | New line |
| `Esc` | Stop the answer |
| `Ctrl+Enter` | Run, open or install what the agent just built |
| `Ctrl+,` | Settings (workspace, permissions, agent) |
| `Ctrl+L` | Change the workspace |
| `Ctrl+E` | Allow or block file edits |
| `Ctrl+M` | Choose the model and its effort |
| `Ctrl+N` | Clear the conversation |
| `F1` or `Ctrl+?` | Show shortcuts |
| `Ctrl+Q` / `Ctrl+W` | Quit |

The package will eventually live in `omacom/omarchy-pkgs`; this repository intentionally has no `PKGBUILD`.

## Credits

The ASCII look is inspired by [living-ascii](https://github.com/yusen-dev/living-ascii) by yusen-dev (MIT); the pictures here are drawn by `src/asciifield.cpp`.

The look follows omarchy.org: [Geist](https://github.com/vercel/geist-font) for text (bundled, SIL Open Font License, see `src/fonts/OFL-Geist.txt`), Omarchy's monospace for headings and code, square corners unless Hyprland rounds them, and buttons that fill with the accent or on hover and shrink slightly when pressed.
