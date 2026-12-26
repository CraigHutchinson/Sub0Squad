"""List prices of hosted models (prices.json) and the cost of one call's usage. Standard library only.

A call's usage is given in four parts, the same for every provider: `input` (prompt tokens read afresh), `cacheWrite` (prompt tokens written to a
provider's prompt cache), `cacheRead` (prompt tokens read from it) and `output` (reply tokens, thinking included).
"""
import json
from pathlib import Path

TABLE = Path(__file__).with_name("prices.json")
PARTS = ("input", "cacheWrite", "cacheRead", "output")


def table():
    return json.loads(TABLE.read_text(encoding="utf-8"))["models"]


EFFORT_SUFFIXES = ("-low", "-medium", "-high", "-xhigh", "-max")


def price_of(model, prompt_tokens=0):
    """The per-million prices for `model` at a call of `prompt_tokens`, or None for a model the table does not have.
    Effort-suffixed slugs (e.g. `gemini-4-hydrogen-low`) fall back to the base model entry."""
    models = table()
    entry = models.get(model)
    if entry is None:
        for suffix in EFFORT_SUFFIXES:
            if model.endswith(suffix):
                entry = models.get(model[:-len(suffix)])
                if entry is not None:
                    break
    if entry is None:
        return None
    over = entry.get("over")
    if over and prompt_tokens > over["promptTokens"]:
        return {part: over[part] for part in PARTS}
    return {part: entry[part] for part in PARTS}


def cost(model, usage, calls=1):
    """USD for the `usage` of `calls` calls (a dict of PARTS, missing ones 0), or None when the model has no price. A long-prompt price is for
    one call's prompt, so the sum of several is priced at their mean prompt."""
    parts = {part: usage.get(part) or 0 for part in PARTS}
    price = price_of(model, (parts["input"] + parts["cacheWrite"] + parts["cacheRead"]) / max(1, calls))
    if price is None:
        return None
    return sum(parts[part] * price[part] for part in PARTS) / 1e6
