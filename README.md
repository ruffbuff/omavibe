# Omachat

Omachat is a small Omarchy-native chat window for the coding agent already connected through Omarchy. The first MVP detects the selected Omarchy agent and sends read-only requests to Codex through the existing `codex` dispatcher, so credentials are never copied or configured a second time.

## Current MVP

- Uses the selected agent from `omarchy-default-agent`.
- Uses the active Codex account selected by Omarchy.
- Adds a compact Omarchy application-development context to each request.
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
