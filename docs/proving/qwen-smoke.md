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
and 16 completion tokens. Success requires a completed answer of 120.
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
