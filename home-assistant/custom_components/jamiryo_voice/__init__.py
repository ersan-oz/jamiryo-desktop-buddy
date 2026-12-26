"""Authenticated, bounded speaker recognition API for Jamiryo."""
import asyncio
from aiohttp import web
from homeassistant.components.http import KEY_HASS_USER
from homeassistant.helpers.http import HomeAssistantView
from homeassistant.helpers.storage import Store

DOMAIN = "jamiryo_voice"


class SpeakerView(HomeAssistantView):
    url = "/api/jamiryo_voice/v1/{slot}"
    name = "api:jamiryo_voice:identify"
    requires_auth = True

    def __init__(self, hass):
        self.hass = hass

    def context(self, request, slot):
        if not request[KEY_HASS_USER].is_admin:
            raise web.HTTPForbidden()
        if slot not in ("1","2","3","4"):
            raise web.HTTPNotFound()
        ctx = self.hass.data.get(DOMAIN)
        if not ctx or ctx["lock"].locked():
            raise web.HTTPServiceUnavailable()
        return ctx

    async def get(self, request, slot):
        ctx = self.context(request, slot)
        p = ctx["profiles"]
        home = int(slot)
        response = self.json({"state": p.mode(home), "pairing": p.pairing(home), "face_check": p.linked(home)})
        response.headers["Cache-Control"] = "no-store"
        return response

    async def post(self, request, slot):
        ctx = self.context(request, slot)
        size = request.content_length
        if (request.content_type != "application/octet-stream" or not size or
                size > 192000 or size % 2 or request.headers.get("Content-Encoding")):
            raise web.HTTPBadRequest()
        async with ctx["lock"]:
            home = int(slot)
            profiles = ctx["profiles"]
            mode = profiles.mode(home)
            pending, link = profiles.pending, profiles.pair
            if mode == "empty":
                return self.json({"state":"empty"})
            async with asyncio.timeout(4):
                raw = await request.content.readexactly(size)
            vec = await self.hass.async_add_executor_job(ctx["encoder"].extract, raw, mode=="enrolling")
            del raw
            if profiles.mode(home) != mode or profiles.pending is not pending or profiles.pair is not link:
                return self.json({"state":"expired"})
            before = dict(profiles.rows)
            result = profiles.process(home, vec)
            if mode == "active":
                result = await profiles.fuse(home, result, request.headers.get("X-Jamiryo-Face",""), ctx["store"])
            if result["state"] == "enrolled":
                try:
                    await ctx["store"].async_save(profiles.rows)
                except Exception:
                    profiles.rows = before
                    profiles.last = "storage_error"
                    raise
            return self.json(result)


async def async_setup(hass, config):
    from pathlib import Path
    from homeassistant.components import frontend
    from homeassistant.components.http import StaticPathConfig
    from .people import PeopleView
    hass.http.register_view(SpeakerView(hass))
    hass.http.register_view(PeopleView(hass))
    url = "/jamiryo_voice/people-card.js"
    await hass.http.async_register_static_paths([
        StaticPathConfig(url, str(Path(__file__).with_name("people-card.js")), False)
    ])
    frontend.add_extra_js_url(hass, url + "?v=1.2.0")
    return True


async def async_setup_entry(hass, entry):
    from .encoder import Encoder
    from .profiles import Profiles
    store = Store(hass, 1, DOMAIN + ".profiles", private=True)
    rows = await store.async_load() or {}
    encoder = await hass.async_add_executor_job(Encoder)
    hass.data[DOMAIN] = dict(profiles=Profiles(rows), encoder=encoder, store=store, lock=asyncio.Lock())
    return True


async def async_unload_entry(hass, entry):
    ctx = hass.data[DOMAIN]
    async with ctx["lock"]:
        hass.data.pop(DOMAIN, None)
    return True


async def async_remove_entry(hass, entry):
    await Store(hass, 1, DOMAIN + ".profiles", private=True).async_remove()
