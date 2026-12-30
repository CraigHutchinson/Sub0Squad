"""QwenCloud billing profiles, including their matching local credentials and endpoints."""
from dataclasses import dataclass
from pathlib import Path
import re

PROFILE_HEADER = "X-Sub0Squad-Qwen-Profile"


@dataclass(frozen=True)
class Profile:
    name: str
    keyring_id: str
    label: str
    host: str
    port: int
    slots: int
    ledger_name: str

    @property
    def ledger(self):
        return Path.home() / ".local/state/sub0squad" / self.ledger_name

    @property
    def loopback_url(self):
        return f"http://127.0.0.1:{self.port}/v1"

    def valid_key(self, key):
        """Refuse a key of the other billing type before making a provider request."""
        if not key or not re.fullmatch(r"sk-[!-~]{10,1024}", key):
            return False
        if self.name == "token-plan":
            return bool(re.fullmatch(r"sk-sp-[!-~]{10,1024}", key))
        return not key.startswith("sk-sp-")


PAYG = Profile("payg", "ap-southeast-1-shootout", "Sub0Squad QwenCloud Singapore shootout",
               "ap-southeast-1.maas.qwencloudapi.com", 8095, 4, "qwen-smoke.sqlite3")
TOKEN_PLAN = Profile("token-plan", "singapore-token-plan", "Sub0Squad QwenCloud Singapore Token Plan",
                     "token-plan.maas.qwencloudapi.com", 8096, 2, "qwen-token-plan.sqlite3")
PROFILES = {profile.name: profile for profile in (PAYG, TOKEN_PLAN)}
