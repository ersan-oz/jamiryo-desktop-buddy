"""Synthetic home-scoped face links. Does not use a camera or real profiles."""
import asyncio, importlib, sys, types, time
from pathlib import Path
from unittest.mock import AsyncMock
pkg=types.ModuleType("jamiryo_voice")
pkg.__path__=[str(Path(__file__).resolve().parents[1]/"home-assistant/custom_components/jamiryo_voice")]
sys.modules["jamiryo_voice"]=pkg
sys.modules["homeassistant.components.http"]=types.SimpleNamespace(KEY_HASS_USER="user")
sys.modules["homeassistant.core"]=types.SimpleNamespace(Context=lambda **kw:kw)
sys.modules["homeassistant.helpers.http"]=types.SimpleNamespace(HomeAssistantView=object)
from jamiryo_voice.profiles import Profiles
from jamiryo_voice.people import change, snapshot

async def test():
    rows={str(i):dict(home=1 if i<3 else 2,name=str(i),vector=[i]) for i in range(1,4)}
    p=Profiles(rows)
    store=AsyncMock()
    ctx=dict(profiles=p,store=store)
    def request(i=1, **kw):
        return dict(dict(id=str(i),home=1,previous=str(i),action="link",consent=True),**kw)
    async def talk(i=1, tag="a"*32, home=1):
        return await p.fuse(home,dict(speaker=i,state="matched" if i else "unknown"),tag,store)
    assert await change(ctx,request(consent=False))=="consent"
    assert await change(ctx,request(home=2))=="stale"
    assert await change(ctx,request()) is None
    assert snapshot(p)["pending"]["kind"]=="face"
    assert (await talk(2))["fusion"]=="different_voice"
    assert (await talk(0))["fusion"]=="voice_retry"
    assert (await talk(tag="multiple"))["fusion"]=="multiple"
    assert (await talk(tag="unseen"))["fusion"]=="face_retry"
    assert not p.linked(1)
    assert (await talk())==dict(state="pairing",speaker=0,fusion="linked")
    assert p.linked(1) and not p.linked(2)
    assert "a"*32 not in str(snapshot(p))
    assert (await talk())["fusion"]=="both"
    assert (await talk(2))["speaker"]==0
    assert (await talk(0))["speaker"]==0
    assert (await talk(tag="b"*32))["speaker"]==0
    assert (await talk(tag="multiple"))["speaker"]==0
    assert (await talk(tag="unseen"))["fusion"]=="voice_only"
    assert (await talk(i=3,home=2))["fusion"]=="voice_only"
    assert await change(ctx,request(2)) is None
    assert (await talk(2))["fusion"]=="already_linked"
    assert await change(ctx,request(2)) is None
    p.pair["end"]=time.monotonic()-1
    assert not p.pairing(1)
    assert await change(ctx,request(2)) is None
    store.async_save.side_effect=OSError()
    assert (await talk(2,"b"*32))["fusion"]=="storage_error"
    assert not p.rows["2"].get("face")
    store.async_save.side_effect=None
    assert await change(ctx,request(action="rename",name="Test")) is None
    assert (await talk())["fusion"]=="both"
    assert await change(ctx,request(action="unlink",previous="Test",confirm=True)) is None
    assert not p.linked(1) and p.rows["1"]["vector"]==[1]
    print("PASS: consent, pairing, duplicate, mismatch, multiple, unknown, timeouts, error, isolation, rename, unlink")
asyncio.run(test())
