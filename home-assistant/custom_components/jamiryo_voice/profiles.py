"""Voice profiles are local to this HA instance and a numbered home."""
import secrets
import re
import time
import numpy as np
from .encoder import identify, unit


class Profiles:
    def __init__(self, rows):
        self.rows = rows
        self.pending = None
        self.pair = None
        self.recent = {}
        self.last = "ready"

    def expire(self):
        if self.pair and time.monotonic() >= self.pair["end"]:
            self.pair = None
            self.last = "expired"
        if self.pending and time.monotonic() >= self.pending["end"]:
            self.pending = None
            self.last = "expired"

    def start(self, home, name):
        self.expire()
        if self.pending or self.pair or len(self.rows) >= 40 or any(
            p["home"] == home and p["name"].casefold() == name.casefold()
            for p in self.rows.values()
        ):
            return False
        self.pending = dict(home=home, name=name, end=time.monotonic()+150, vectors=[])
        self.last = "enrolling"
        return True

    def mode(self, home):
        self.expire()
        if self.pending and self.pending["home"] == home:
            return "enrolling"
        return "active" if any(p["home"] == home for p in self.rows.values()) else "empty"

    def pairing(self, home):
        self.expire()
        return bool(self.pair and self.pair["home"] == home)

    def linked(self, home):
        return any(row.get("face") and row["home"] == home for row in self.rows.values())

    async def fuse(self, home, result, tag, store):
        """A face can corroborate a speaker, never generate a speaker ID."""
        key = str(result.get("speaker", 0))
        row = self.rows.get(key)
        valid = bool(re.fullmatch("[0-9a-f]{32}", tag or ""))
        owners = [k for k, r in self.rows.items()
                  if valid and r["home"] == home and r.get("face") == tag]
        if self.pairing(home):
            state = "voice_retry"
            if not row or row["home"] != home:
                pass
            elif key != self.pair["id"]:
                state = "different_voice"
            elif tag == "multiple":
                state = "multiple"
            elif tag == "empty":
                state = "no_profiles"
            elif not valid:
                state = "face_retry"
            elif owners or row.get("face"):
                state = "already_linked"
            else:
                updated = dict(self.rows)
                updated[key] = dict(row, face=tag)
                try:
                    await store.async_save(updated)
                except Exception:
                    state = "storage_error"
                else:
                    self.rows = updated
                    state = "linked"
            self.last = state
            if state in ("linked", "no_profiles", "already_linked", "storage_error"):
                self.pair = None
            return {"state": "pairing", "fusion": state, "speaker": 0}

        if not row or row["home"] != home or result.get("state") != "matched":
            return {"state": "unknown", "speaker": 0}
        if self.linked(home) and (tag == "multiple" or
                (valid and ((owners and owners != [key]) or (row.get("face") and owners != [key])))):
            self.last = "conflict"
            return {"state": "unknown", "speaker": 0, "fusion": "conflict"}
        both = owners == [key]
        self.recent[key] = ("both" if both else "voice_only", time.monotonic())
        return dict(result, fusion="both" if both else "voice_only")

    def process(self, home, vec):
        if self.mode(home) != "enrolling":
            key = identify(vec, self.rows, home)
            self.last = "matched" if key else "unknown"
            return {"state": self.last, "speaker": int(key) if key else 0}
        p = self.pending
        samples = p["vectors"]
        if vec is None:
            self.last = "too_short"
        elif any(float(vec @ s) < .71 for s in samples):
            self.last = "inconsistent"
        elif any(float(vec @ np.asarray(r["vector"], 'f')) > .79
                 for r in self.rows.values() if r["home"] == home):
            self.last = "duplicate"
        elif any(float(vec @ s) > .99999 for s in samples):
            self.last = "repeat"
        else:
            samples.append(vec)
            self.last = "sample"
        if len(samples) == 3:
            key = str(secrets.randbelow(2147483646)+1)
            while key in self.rows:
                key = str(secrets.randbelow(2147483646)+1)
            self.rows[key] = dict(home=home, name=p["name"], vector=unit(np.mean(samples,axis=0)).tolist())
            self.pending = None
            self.last = "enrolled"
        return {"state": self.last, "samples": len(samples)}
