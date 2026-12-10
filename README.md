# Omachat

Omachat is a small Omarchy-native chat window for the coding agent already connected through Omarchy. The first MVP detects the selected Omarchy agent and sends read-only requests to Codex through the existing `codex` dispatcher, so credentials are never copied or configured a second time.

## Current MVP

- Uses the selected agent from `omarchy-default-agent`.
- Uses the active Codex account selected by Omarchy.
- Briefs the agent up front (`src/knowledge/omarchy.md`, compiled into the binary) on how Omarchy apps, web apps and games are built, so it starts work instead of searching for documentation. Claude gets it as a system prompt, Codex as the start of the prompt.
- Shows what the agent is doing: each step (reading, editing, running a command) as a quiet line in the chat, the current one next to a spinner and a timer, and a desktop notification when a long answer is ready while the window is in the background.
- With "Can edit files" on, Claude may also run a short allowlist of commands (scaffold, cmake, `bin/build`, `bin/test`, `omarchy agent look`, git).
- Runs `codex exec --json` in the selected project directory.
- Keeps the conversation visible and streams Codex events into the chat.
- Works with Codex and Claude Code. It starts read-only; "Can edit files" lets the agent change the workspace.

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
| `Ctrl+L` | Focus the project folder |
| `Ctrl+E` | Allow or block file edits |
| `Ctrl+N` | Clear the conversation |
| `F1` or `Ctrl+?` | Show shortcuts |
| `Ctrl+Q` / `Ctrl+W` | Quit |

The package will eventually live in `omacom/omarchy-pkgs`; this repository intentionally has no `PKGBUILD`.
