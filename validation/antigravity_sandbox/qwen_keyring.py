"""Store a dedicated Singapore workspace key using the local GNOME session."""
import re
import subprocess

import gi
gi.require_version("Secret", "1")
from gi.repository import Secret

SCHEMA = Secret.Schema.new("org.sub0squad.QwenCloud", Secret.SchemaFlags.NONE,
                           {"profile": Secret.SchemaAttributeType.STRING})
ATTRIBUTES = {"profile": "ap-southeast-1-shootout"}
LABEL = "Sub0Squad QwenCloud Singapore shootout"


def lookup():
    """Read only the dedicated entry. Never put the key in argv or the environment."""
    return Secret.password_lookup_sync(SCHEMA, ATTRIBUTES, None)


def store():
    """Prompt locally with masked input and no terminal or log fallback."""
    if lookup():
        print("Dedicated entry already present. No change.")
        return 0
    result = subprocess.run(["/usr/bin/zenity", "--password", "--title=" + LABEL + " – enter dedicated API key"],
                            stdin=subprocess.DEVNULL, capture_output=True, timeout=600)
    if result.returncode:
        return 1
    key = result.stdout.decode().strip()
    if not re.fullmatch(r"sk-[!-~]{10,1024}", key) or key.startswith("sk-sp-"):
        print("Invalid workspace key format. No entry saved.")
        return 1
    if Secret.password_store_sync(SCHEMA, ATTRIBUTES, Secret.COLLECTION_DEFAULT, LABEL, key, None) and lookup() == key:
        print("Dedicated key saved and read back.")
        return 0
    return 1


if __name__ == "__main__":
    try:
        raise SystemExit(store())
    except Exception:
        raise SystemExit("Local keyring unavailable or prompt cancelled.")
