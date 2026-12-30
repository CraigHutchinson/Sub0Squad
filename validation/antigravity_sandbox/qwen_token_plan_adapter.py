#!/usr/bin/env -S python3 -E -s -B
"""Squad's shared hosted worker adapter, routed to the owner's Qwen Token Plan bridge."""
from functools import partial
import sys

import squad_adapter
from qwen_profiles import TOKEN_PLAN


if __name__ == "__main__":
    squad_adapter.PROVIDERS.clear()
    squad_adapter.PROVIDERS["qwen"] = partial(squad_adapter.ask_qwen, profile=TOKEN_PLAN)
    sys.exit(squad_adapter.main(sys.argv[1:]))
