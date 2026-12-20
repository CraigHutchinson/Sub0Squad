# Follow-up Session: Remote Squad Portal

Status: open for external/internet access beyond the LAN (Tailscale Serve / ngrok OAuth), deferred until [canvas-front-door.md](canvas-front-door.md) F1–F2's command-free HTTP provider projection is reviewed. Backlog: [../core/backlog.md](../core/backlog.md).

**LAN access (owner-approved, 2026-12-18):** direct LAN binding of the native Sub0Canvas portal is implemented behind a firewalled LAN using `sub0squad portal --lan` (or `--host <addr>` / `--bind <addr>`) and `sub0squad up --portal-lan` (or `--portal-host <addr>` / `SUB0SQUAD_PORTAL_HOST`). Loopback (`127.0.0.1`) remains the default. When bound to a non-loopback address, `POST /rpc` enforces matching `Host` and `http://<Host>` `Origin` headers (rejecting cross-origin requests and the isolated `/site/` port with `403`), and generated `/site/` pages use `default-src 'self'`.

## Goal

Provide one stable entry point to the owner's Squad projects from a phone or desktop outside the LAN. Reuse the front door's command-free HTTP provider and [cross-project work registry](../architecture/portal-work-overview.md), with an optional Node.js 24 LTS read-only summary viewer for the field-allowlisted projection. Prefer private authenticated access via Tailscale Serve, subject to owner approval. A browser bookmark or installable web app can provide the single entry without requiring a separate native client; consider an owner-only ChatGPT app using the same read-only projection as a later alternative.

## Single Remote View (owner request, 2026-12-20; provisional)

- Default to all registered projects and runs, sorted by active work and attention required. Project selection uses compound identity so runs on different homes do not collide. Show the selected run's stage, progress, active and queued jobs, failed/blocked work, accepted gaps, engine health, and last successful update.
- Support phone-first cards and desktop tables using the same workspace conventions as the local portal. Drill from summary counts into filtered work and sanitised gate outcome summaries, with clear links back to the project overview. Distinguish live, stale and offline state. Keep host paths, provider credentials, prompts, source, raw transcripts and private evidence out of the remote projection.
- Poll a small incremental status projection independently of browser history, with backoff when idle or offline. Retain the last successful summary on disconnection with its timestamp. A stalled daemon or unavailable engine must be visible without replaying an entire Canvas store.
- Evaluate private network access for the responsive portal first, then a bookmark/installable web app as the persistent entry point. Evaluate a ChatGPT app only if its remote connector can be scoped to the same approved read-only summary, with the owner's authenticated identity and no generic host execution surface. Reuse the existing provider and registry for both clients.

## Security & Owner Gates (Stop and Ask Before Steps 2–3)

- Owner must approve which real run fields may leave the host, audience allowlists, and any provider installs (`tailscale` / `ngrok`).
- Strictly read-only: no mutation routes, no inbox-answer controls, no raw logs or private checker artefacts.

## Receiving Steps

1. **Local synthetic test:** serve the summary viewer against a synthetic allowlisted projection from the command-free provider; verify field filtering and zero mutation endpoints. Exercise two homes with overlapping run IDs, phone and desktop layouts, stale/offline transitions and a failed stage with an engine outage.
2. **Private remote (Tailscale Serve):** verify authenticated access from a second device over private tailnet.
3. **Guest access (ngrok OAuth, optional):** verify OAuth-gated read-only access if requested by owner.
4. **Polling cost:** measure refresh cost against the native provider during an active workflow and verify the stable entry and recovery after host or network reconnection.

## Done Means

Read-only summary viewer passes local synthetic tests; owner-approved remote access verified on a second device with measured low polling overhead.
