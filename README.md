# Omachat

Omachat is a small Omarchy-native chat window for the coding agent already connected through Omarchy. The first MVP detects the selected Omarchy agent and sends read-only requests to Codex through the existing `codex` dispatcher, so credentials are never copied or configured a second time.

## Current MVP

- Uses the selected agent from `omarchy-default-agent`.
- Uses the active Codex account selected by Omarchy.
- Adds a compact Omarchy application-development context to each request.
- Runs `codex exec --json` in the selected project directory.
- Keeps the conversation visible and streams Codex events into the chat.
- Starts in Codex read-only mode while the permission model is being designed.

## Build and test

```bash
bin/build
bin/test
```

The app follows the current Omarchy theme and language. `Ctrl+Return` sends a message, `Ctrl+L` focuses the project folder, `Ctrl+N` clears the conversation, `F1` opens shortcuts, and `Ctrl+Q` quits.

The package will eventually live in `omacom/omarchy-pkgs`; this repository intentionally has no `PKGBUILD`.
