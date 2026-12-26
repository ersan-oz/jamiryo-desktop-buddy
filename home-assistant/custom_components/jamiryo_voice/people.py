"""Admin-only profile management. Never return stored embeddings or audio."""
import asyncio
import math
import time
from aiohttp import web
from homeassistant.components.http import KEY_HASS_USER
from homeassistant.core import Context
from homeassistant.helpers.http import HomeAssistantView


def snapshot(p):
    p.expire()
    pending = p.pending
    pair = getattr(p, "pair", None)
    recent = getattr(p, "recent", {})
    def latest(key):
        method, at = recent.get(key, (None, 0))
        return method if time.monotonic()-at < 90 else None
    return {
        "profiles": [dict(id=k, home=r["home"], name=r["name"], linked=bool(r.get("face")), recent=latest(k)) for k, r in p.rows.items()],
        "state": p.last,
         "pending": dict(kind="face", home=pair["home"], name=pair["name"],
            seconds=max(0, math.ceil(pair["end"]-time.monotonic()))) if pair else None if not pending else dict(
            home=pending["home"], name=pending["name"], count=len(pending["vectors"]),
            seconds=max(0, math.ceil(pending["end"] - time.monotonic()))),
    }


async def change(ctx, data):
    """Caller holds the same lock as the microphone worker."""
    p = ctx["profiles"]
    p.expire()
    action = data.get("action")
    home, key = data.get("home"), data.get("id")
    name = data.get("name", "")
    if type(home) is not int or home not in range(1, 5):
        return "invalid"
    if getattr(p, "pair", None):
        if action == "cancel" and (p.pair["home"], p.pair["name"]) == (home, name):
            p.pair = None
            p.last = "ready"
            return None
        return "busy"
    if action == "cancel":
        if not p.pending or (p.pending["home"], p.pending["name"]) != (home, name):
            return "stale"
        p.pending = None
        p.last = "ready"
        return None
    if p.pending:
        return "busy"
    if action in ("start", "rename"):
        if not isinstance(name, str):
            return "invalid"
        name = name.strip()
        if not 1 <= len(name) <= 32 or not all(c.isalnum() or c in "- " for c in name):
            return "invalid"
        if any(r["home"] == home and r["name"].casefold() == name.casefold()
               and (action == "start" or k != key) for k, r in p.rows.items()):
            return "duplicate_name"
        if action == "start":
            if data.get("consent") is not True:
                return "consent"
            return None if p.start(home, name) else "full"
    row = p.rows.get(key) if isinstance(key, str) else None
    if not row or row["home"] != home or row["name"] != data.get("previous"):
        return "stale"
    rows = dict(p.rows)
    if action == "link":
        if data.get("consent") is not True:
            return "consent"
        if row.get("face"):
            return "stale"
        p.pair = dict(home=home, name=row["name"], id=key, end=time.monotonic()+90)
        p.last = "looking"
        return None
    if action == "unlink" and data.get("confirm") is True and row.get("face"):
        rows[key] = {field:value for field,value in row.items() if field!="face"}
    elif action == "rename":
        rows[key] = dict(row, name=name)
    elif action == "forget" and data.get("confirm") is True:
        del rows[key]
    else:
        return "invalid"
    await ctx["store"].async_save(rows)
    p.rows = rows
    if action in ("unlink", "forget"):
        getattr(p, "recent", {}).pop(key, None)
    p.last = "ready"
    return None


async def notes(hass, user, profile, detail):
    entity = f"todo.jamiryo_hafiza_{profile['home']}_ses_{profile['id']}"
    if not hass.states.get(entity):
        return {"status": "waiting"}
    try:
        async with asyncio.timeout(6):
            result = await hass.services.async_call(
                "todo", "get_items", {"entity_id": entity}, blocking=True,
                context=Context(user_id=user.id), return_response=True)
        rows = result[entity]["items"]
        values = []
        paused = None
        for row in rows:
            tag = row.get("description") or ""
            active = row.get("status") == "needs_action"
            if tag == "Jamiryo/1-auto":
                paused = not active
            elif tag.startswith("Jamiryo/1/"):
                values.append({"active": active, "text": str(row["summary"])})
        info = {"status": "ok", "count": sum(v["active"] for v in values), "paused": paused}
        if detail:
            info["items"] = values
        return info
    except Exception:
        return {"status": "unavailable"}


class PeopleView(HomeAssistantView):
    url = "/api/jamiryo_voice/people"
    name = "api:jamiryo_voice:people"
    requires_auth = True

    def __init__(self, hass):
        self.hass = hass

    def context(self, request):
        if not request[KEY_HASS_USER].is_admin:
            raise web.HTTPForbidden()
        ctx = self.hass.data.get("jamiryo_voice")
        if not ctx:
            raise web.HTTPServiceUnavailable()
        return ctx

    def reply(self, data):
        response = self.json(data)
        response.headers["Cache-Control"] = "no-store"
        return response

    async def get(self, request):
        ctx = self.context(request)
        data = snapshot(ctx["profiles"])
        user = request[KEY_HASS_USER]
        key = request.query.get("notes")
        if key is not None:
            row = next((r for r in data["profiles"] if r["id"] == key), None)
            if not row:
                raise web.HTTPNotFound()
            result = await notes(self.hass, user, row, True)
            if key not in ctx["profiles"].rows:
                raise web.HTTPNotFound()
            return self.reply(result)
        if request.query.get("counts") == "1":
            for row in data["profiles"]:
                row["memory"] = await notes(self.hass, user, row, False)
        return self.reply(data)

    async def post(self, request):
        ctx = self.context(request)
        if request.content_type != "application/json" or not request.content_length or request.content_length > 2048:
            raise web.HTTPBadRequest()
        try:
            data = await request.json()
        except (ValueError, UnicodeError) as ex:
            raise web.HTTPBadRequest() from ex
        if not isinstance(data, dict):
            raise web.HTTPBadRequest()
        async with ctx["lock"]:
            if ctx is not self.hass.data.get("jamiryo_voice"):
                raise web.HTTPServiceUnavailable()
            error = await change(ctx, data)
            return self.reply({"error": error} if error else snapshot(ctx["profiles"]))
