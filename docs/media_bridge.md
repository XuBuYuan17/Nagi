# Nagi media bridge v1

GSMTC supplies the active media session, metadata and playback commands. It does not expose synchronized lyrics or the playback queue. A compatible player may publish its own current lyric line and actual upcoming tracks.

Write a UTF-8 JSON file to `%LOCALAPPDATA%\Nagi\media_snapshot.json` using atomic replacement (temporary file in same directory, then replace). Keep it fresh while active, at least every 10 seconds and immediately on track, lyric, queue, seek or playback changes. Remove it on exit. Do not publish fabricated upcoming tracks.

Example schema (illustrative only):

```json
{"version":1,"app":"exact GSMTC SourceAppUserModelId","title":"Current title","artist":"Current artist","lyric":"Current synchronized line","next":["Next track","Following track"]}
```

- Match the current GSMTC app ID, title and artist exactly. Stale (>15 seconds), oversized (>64 KiB) or invalid snapshots are ignored.
- Nagi displays up to three upcoming tracks, read-only. It sends transport commands via GSMTC.
- While a media session is active, the worker checks the local snapshot approximately every 750 ms; GSMTC metadata updates are event-driven. No network or persistent history.
- When no matching snapshot exists, Nagi shows title/artist and an unavailable queue message.
- ZTMusic already implements Windows SMTC; its lyric/queue publisher is a separate integration task, not included in this change.
- Manual verification: play/pause, next/previous, switch sessions, publish valid/mismatched/stale snapshots, change volume and verify restoration, test top taskbar and mixed DPI.
