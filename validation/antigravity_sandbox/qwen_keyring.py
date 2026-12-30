"""Store a dedicated Singapore QwenCloud key using the local GNOME session."""
import argparse
import subprocess

import gi
gi.require_version("Secret", "1")
from gi.repository import Secret
from qwen_profiles import PAYG, PROFILES

SCHEMA = Secret.Schema.new("org.sub0squad.QwenCloud", Secret.SchemaFlags.NONE,
                           {"profile": Secret.SchemaAttributeType.STRING})


def lookup(profile=PAYG):
    """Read only the dedicated entry. Never put the key in argv or the environment."""
    return Secret.password_lookup_sync(SCHEMA, {"profile": profile.keyring_id}, None)


def store(profile=PAYG):
    """Prompt locally with masked input and no terminal or log fallback."""
    existing = lookup(profile)
    if existing:
        if not profile.valid_key(existing):
            print("Existing entry has the wrong key format. No change.")
            return 1
        print("Dedicated entry already present. No change.")
        return 0
    result = subprocess.run(["/usr/bin/zenity", "--password", "--title=" + profile.label + " – enter dedicated API key"],
                            stdin=subprocess.DEVNULL, capture_output=True, timeout=600)
    if result.returncode:
        return 1
    key = result.stdout.decode().strip()
    if not profile.valid_key(key):
        print(f"Invalid {profile.name} key format. No entry saved.")
        return 1
    if Secret.password_store_sync(SCHEMA, {"profile": profile.keyring_id}, Secret.COLLECTION_DEFAULT,
                                  profile.label, key, None) and lookup(profile) == key:
        print("Dedicated key saved and read back.")
        return 0
    return 1


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    parser.add_argument("--profile", choices=PROFILES, default=PAYG.name)
    args = parser.parse_args()
    try:
        raise SystemExit(store(PROFILES[args.profile]))
    except (Exception, KeyboardInterrupt):
        raise SystemExit("Local keyring unavailable or prompt cancelled.")
