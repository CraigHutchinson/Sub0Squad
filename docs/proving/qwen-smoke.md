# QwenCloud synthetic smoke check

The validation harness targets [Qwen4-35B-A3B](https://docs.qwencloud.com/models/qwen4-35b-a3b)
in Singapore. It is independent of the daemon and cannot enable a hosted ladder rung.
Preview locally without a key or network access.

```sh
python3 validation/antigravity_sandbox/qwen_smoke.py
```

The runner allows 12 attempts per UTC calendar day across invocations sharing
`~/.local/state/sub0squad/qwen-smoke.sqlite3`. SQLite commits each reservation
before dispatch, including retries. Timeouts and failures consume slots.
Each run allows one attempt plus two transient retries after 2 and 4 seconds.
The request uses one fixed calculator prompt, no tools, thinking disabled
and 16 completion tokens. A reply from the model passes; an answer other than 120 is shown.
This limits attempts through this script only. Other hosts, home directories,
deleted state and direct API calls can bypass it. It provides no currency ceiling.

1. In [API Keys](https://docs.qwencloud.com/developer-guides/administration/api-keys),
   select Singapore and pay-as-you-go. Choose a workspace with access to the model.
   Prefer a dedicated workspace restricted to this model.
2. Create a dedicated key named `sub0squad-smoke`. Store it in a password manager.
   Keep it out of chat, shell history, repository files and worker environments.
3. Stop until the owner approves the specific paid run including retries.
   Only then append `--send` to the preview command in a trusted terminal.
   Enter the key at the hidden prompt. Check provider usage afterwards.
   Disable or delete the key when finished.

## Spend cap

The same ledger file holds a dollar bucket, $5 by default, charged at the model
card's prices from each reply's usage; no call is sent once it is spent. The
attempt limits stay as a guard against a runaway loop. When the owner adds money:

```sh
/usr/bin/python3 -E -s -B validation/antigravity_sandbox/qwen_smoke.py --new-bucket 5
```

This also clears the day's attempts. `--spend` shows the amount used. The figure
is the harness's estimate, not the provider's bill.

## Account check

When a run is refused, send the one calculator request with the stored key:

```sh
/usr/bin/python3 -E -s -B validation/antigravity_sandbox/qwen_smoke.py --send --keyring
```

It prints `pass` when the model answers, adding the answer when it is not 120,
or the HTTP status with the provider's error code. The
provider's message is never printed. On a day whose matrix run has already used
more than 12 attempts, add `--matrix-day <today's UTC date>`, with the owner's
approval, to count against that day's 600 ceiling. The
[model card](https://www.qwencloud.com/models/qwen4-35b-a3b?region=ap-southeast-1)
gives the price and free quota; usage is on the signed-in account page.
`HTTP 403 insufficient_quota` means the account has no quota left for the model.

## Dedicated local key and ledger pilot

On this Linux host, run the following from the repository root to store
the dedicated workspace key in GNOME Keyring. Enter it only in the masked
desktop dialog. Existing entries are preserved. GNOME's Passwords and Keys
application can remove the entry labelled `Sub0Squad QwenCloud Singapore shootout`.
An unlocked desktop session is a trust boundary. Never expose its session bus
to workers running generated code.

```sh
/usr/bin/python3 -E -s -B validation/antigravity_sandbox/qwen_keyring.py
```

After owner approval for a live calculator check, use the same interpreter
with `validation/antigravity_sandbox/qwen_smoke.py --send --keyring`.
The launcher reads just this entry and sends only a fixed prompt to Singapore.

For the ledger rehearsal, set `SUB0CANVAS_EXE` and `SUB0CANVAS_MCP` as in
the [first-pass guide](shootout/runners/codex-cli.md). Use a fresh directory.
The local reference run requires Bubblewrap and the system Python.

```sh
/usr/bin/python3 -E -s -B validation/antigravity_sandbox/qwen_ledger.py --out out/runs/qwen-reference
```

Only a separately approved `--send` run reads the key and calls QwenCloud.
The pair shares the calculator's 12-attempt daily ledger. Each of six workers
gets a fixed synthetic task, a maximum 24,000-byte request body and 1,536
completion tokens. Two transient retries per worker remain subject to the
shared limit. Generated code runs in a read-only test workspace with isolated
network and no desktop session. The pilot is separate from autonomous tools.

### 2026-12-14 results on 0.6.4

Three calculator attempts did not establish a clean pass. The original strict
parser rejected two responses. One contained 120 with additional formatting.
The third returned **108** instead of 120. The checker now accepts Markdown
bold around the exact answer. No further calculator requests were made.

The owner temporarily authorized a 48-attempt ceiling for this check.
Six additional calls completed the [multi-file pair](shootout/history/order-ledger.md).
Both arms passed all seven tests and produced identical sample manifests.
Whole-file Control used 11,316 input and 951 output tokens in 4.528 seconds.
Canvas used 2,729 input and 969 output tokens in 3.568 seconds.
The coordinator selected context and applied edits. A single observation
does not measure autonomous tool choice or establish repeatable speedups.
The release checkout was clean. The Squad harness had local changes for both
this pilot and the Luna readiness check. The default limit is back to 12.

## Squad on the hosted model

`validation/antigravity_sandbox/qwen_bridge.py` serves this model to Sub0Squad on `127.0.0.1`, charging the same bucket
with its own `--cap` and `--max-calls`. Prompts and code leave the machine, so use it for an owner-requested run only:
declare the engine `offmachine=1` and arm the daemon for that one workflow
([cli-reference.md](../tooling/cli-reference.md)).

### Bridge budget administration

The budget window and cumulative usage are saved in the local SQLite ledger by port. Restarting the bridge preserves both; a new budget window is an explicit owner action. The HTTP API is read-only for budget administration. Run these local commands without stopping the bridge:

```sh
/usr/bin/python3 -E -s -B validation/antigravity_sandbox/qwen_bridge.py --port 8095 --budget-status
/usr/bin/python3 -E -s -B validation/antigravity_sandbox/qwen_bridge.py --port 8095 --adjust-budget --cap 1.50 --max-calls 2000
/usr/bin/python3 -E -s -B validation/antigravity_sandbox/qwen_bridge.py --port 8095 --reset-budget --cap 1.50 --max-calls 2000
```

Adjust changes the ceilings of the current window; reset starts a new window from the cumulative usage and requires idle slots. Both preserve lifetime totals and the shared account bucket. A zero ceiling stops admission. `GET /usage` retains the cumulative counters and adds a `budget` object with epoch, caps, used and remaining amounts and active calls. The bridge reserves calls and charges measured usage in the same local ledger transaction used by the shared bucket. It does not extend the daemon's independently approved workflow call limit.

An older bridge's read-only `/usage` snapshot may be carried into a new persistent budget with `--send --carry-usage FILE`, once, during an idle restart. Do not reuse this migration argument when restarting an already initialised budget. Start subsequently using `--send` and the desired port, slots and context; omitted caps retain the persisted limits.

The shared account ceiling can be reconciled with an owner-supplied month-to-date billing snapshot without resetting any prior spend or daily attempts:

```sh
/usr/bin/python3 -E -s -B validation/antigravity_sandbox/qwen_smoke.py --reconcile-billing-month YYYY-MM --billed-usd BILLED_USD --bucket-cap USD
```

The exact decimal billed amount, previous local estimate, reconciled spend and ceiling are recorded locally with the timestamp. The billed amount is a conservative floor: a later reconciliation cannot erase usage charged after a bill snapshot. Omit the bucket cap to retain its current value.

`curl --max-time 5 http://127.0.0.1:8095/ready` is a no-model-call readiness check. It returns success when the local bridge, shared bucket, budget window and a slot are available, 402 when a cap is exhausted, or 429 if all slots are busy. Remote credentials and provider access are proven by the authorised half-open work call. The bridge performs one upstream request per reserved call, and supplies a valid upstream Retry-After hint to the adapter so the scheduler can back off without sending repeated requests itself.
