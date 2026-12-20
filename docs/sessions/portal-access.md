# Follow-up Session: Remote Squad Portal

Status: live owner-private Android Site and local outbound provider implemented (2026-12-20). Backlog: [../core/backlog.md](../core/backlog.md).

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

## Local Spike (2026-12-20)

`web/remote-portal/server.mjs` is a dependency-free Node HTTP sidecar. The process is bound to `127.0.0.1`, and its operator-controlled source registry maps project labels and stable source IDs to native portal ports on loopback. It calls only `squad.runStatus` on each configured portal. The browser can read the fixed assets and `/api/summary`, which exposes the primitive-only `squad-remote-summary-1` projection. Every browser shares a source sampler (five seconds for running work, fifteen for idle/unavailable); a failed poll retains the last successful projection and marks it offline. Repeated timestamps and recorded samples are stale. The sidecar serves no command or proxy routes.

Start locally using a registry file kept outside git, for example `out/remote-portal/sources.json`:

```json
{"sources":[{"id":"lylat-run-2","project":"Lylat Wars 3D","port":8784}]}
```

```sh
node web/remote-portal/server.mjs out/remote-portal/sources.json 8794
node --test validation/remote-portal.test.mjs
SUB0SQUAD_CHROME=/usr/bin/google-chrome node validation/remote-portal-browser.mjs
```

Verified with two synthetic sources both containing `w-000001`, including failed build and exhausted engine, retained offline data, stale timestamps, allowed fields, rejected routes and shared polling. Browser proof at 390 × 844 and 1440 × 900 verified run selection, attention filtering and no viewport overflow. No dependency, cloud service or model call was needed.

The Android preview now exposes an Activity panel with sampled token totals, active task identity, elapsed time, attempt and reported phase/progress. The live projection leaves missing token measurements unknown and freezes retained samples on an unavailable source. A separate browser-local synthetic demo advances counters, rotates queued work into active slots and accepts completed work; it is explicitly labelled and replayable. Browser verification exercised advancing counters and progress at 390 × 844. The demo's published copy contains no host connection or live workflow data.

**Live-source recovery:** a dedicated `portalStatus` daemon request supplies the workflow and non-terminal job projections from the current stores and cached ledger without synchronising the orchestration store on each poll. Ledger reads use only their dedicated writer segment. The portal retains a last successful sample on IPC failure and `squad.runStatus` includes measured token totals and accepted gap counts. The local gateway recovered the large run's actual 168 accepted and 16 failed nodes and token totals.

**Owner-private receiving path:** on 2026-12-20 the owner approved outbound project/run IDs, node IDs and states, active task progress, engine health, token counts and timestamps to the existing private Android Site. `public-summary.mjs` enforces that primitive field projection both in the sender and writer; raw logs, prompts, files, paths, credentials, command controls and unapproved request/cost details are excluded. `publisher.mjs` sends snapshots using the Site-specific service access credential. The Worker stores only the latest snapshot under a fixed private storage key and serves it through the existing UI, with timestamp-based stale/offline handling. Browser mutations are rejected; the native portal stays behind its local/LAN boundary. `/demo` retains the synthetic receiving fixture. No incoming host tunnel is needed.

The loopback gateway and outbound publisher run as separate transient user services (`sub0squad-remote-gateway` and `sub0squad-remote-publisher`), independent of chat windows. The local credential is owner-readable only and kept outside the repository; do not place it on a filesystem that cannot enforce permissions. The publisher refreshes at ten seconds for running work (including retained stale running work) and thirty seconds when idle, with a bounded request timeout. Hosted readback returned the real run, live timestamp, four active jobs and advancing measured token totals. During the resumed large run the native sample sometimes lagged over 50 seconds while journal events continued. The remote freshness marker correctly identified the delay. The scheduler now uses the resident daemon frontier and caches each external segment frontier, eliminating repeated orchestration replay. The cross-writer subscription and run-store fixtures cover the acknowledgement and replay equivalence. After deployment on the same active run (Sub0Canvas `485aedf`), three valid compact native RPCs returned 54–55 kB in 0.45–0.82 ms. The gateway reported a live sample aged eight seconds and the private Site readback was live at twelve seconds, compared with a stale 152-second gateway sample before restart. The workflow resumed with its existing journal and continued accepting nodes. Remaining: receiving verification from the owner's Android device, service recovery after host reboot and optional installability.

## Done Means

Read-only summary viewer passes local synthetic tests; owner-approved remote access verified on a second device with measured low polling overhead.
