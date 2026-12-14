# Runner: local models (planned)

Not run yet. A local OpenAI-compatible runtime (port 8092) serving 27B and 9B models would add the **model tier** axis without cost or data egress.

Fields a row needs beyond the common ones: engine build, quantisation, context limit, sampler settings, and offload. No `cost_usd`. The model class is `local`. A context limit below the Control's
working set makes the Control fail for a reason that is not about tools, so the limit is part of the cell.

Stop and ask before installing or downloading a model or runtime.
