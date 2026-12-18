# Follow-up Session: Remote Portal Access (Node.js Summary Viewer)

Status: open for external/internet access beyond the LAN (Tailscale Serve / ngrok OAuth), deferred until [canvas-front-door.md](canvas-front-door.md) F1–F2's command-free HTTP provider projection is reviewed. Backlog: [../core/backlog.md](../core/backlog.md).

**LAN access (owner-approved, 2026-12-18):** direct LAN binding of the native Sub0Canvas portal is implemented behind a firewalled LAN using `sub0squad portal --lan` (or `--host <addr>` / `--bind <addr>`) and `sub0squad up --portal-lan` (or `--portal-host <addr>` / `SUB0SQUAD_PORTAL_HOST`). Loopback (`127.0.0.1`) remains the default. When bound to a non-loopback address, `POST /rpc` enforces matching `Host` and `http://<Host>` `Origin` headers (rejecting cross-origin requests and the isolated `/site/` port with `403`), and generated `/site/` pages use `default-src 'self'`.

## Goal

Verify an optional Node.js 24 LTS read-only summary viewer over a field-allowlisted projection of the front door's command-free HTTP provider, accessible privately from a second device via Tailscale Serve (or ngrok OAuth for guests).

## Security & Owner Gates (Stop and Ask Before Steps 2–3)

- Owner must approve which real run fields may leave the host, audience allowlists, and any provider installs (`tailscale` / `ngrok`).
- Strictly read-only: no mutation routes, no inbox-answer controls, no raw logs or private checker artefacts.

## Receiving Steps

1. **Local synthetic test:** serve the Node.js summary viewer against a synthetic allowlisted projection from the command-free provider; verify field filtering and zero mutation endpoints.
2. **Private remote (Tailscale Serve):** verify authenticated access from a second device over private tailnet.
3. **Guest access (ngrok OAuth, optional):** verify OAuth-gated read-only access if requested by owner.
4. **Polling cost:** measure refresh cost against the native provider during an active workflow.

## Done Means

Read-only summary viewer passes local synthetic tests; owner-approved remote access verified on a second device with measured low polling overhead.
