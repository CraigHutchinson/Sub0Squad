# Follow-up Session: Remote Portal Access (Node.js Summary Viewer)

Status: open (deferred until [canvas-front-door.md](canvas-front-door.md) F1–F2 establishes the command-free HTTP provider seam). Backlog: [../core/BACKLOG.md](../core/BACKLOG.md).

## Goal

Verify an optional Node.js 24 LTS read-only summary viewer over a field-allowlisted projection of the front door's command-free HTTP provider, accessible privately from a second device via Tailscale Serve (or ngrok OAuth for guests).

## Security & Owner Gates (Stop and Ask Before Steps 2–3)

- Owner must approve which real run fields may leave the host, audience allowlists, and any provider installs (`tailscale` / `ngrok`).
- Strictly read-only: no mutation routes, no inbox-answer controls, no raw logs or private checker artifacts.

## Receiving Steps

1. **Local synthetic test:** serve the Node.js summary viewer against a synthetic allowlisted projection from the command-free provider; verify field filtering and zero mutation endpoints.
2. **Private remote (Tailscale Serve):** verify authenticated access from a second device over private tailnet.
3. **Guest access (ngrok OAuth, optional):** verify OAuth-gated read-only access if requested by owner.
4. **Polling cost:** measure refresh cost against the native provider during an active workflow.

## Done Means

Read-only summary viewer passes local synthetic tests; owner-approved remote access verified on a second device with measured low polling overhead.
