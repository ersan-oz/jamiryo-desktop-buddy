"""Exercise the management service without real profiles or a running HA."""
import asyncio
import sys
import types
import importlib.util
from pathlib import Path
from unittest.mock import AsyncMock, MagicMock
from aiohttp import web

module = Path(__file__).resolve().parents[1]/"home-assistant/custom_components/jamiryo_voice/people.py"
sys.modules["homeassistant.components.http"]=types.SimpleNamespace(KEY_HASS_USER="user")
sys.modules["homeassistant.core"]=types.SimpleNamespace(Context=lambda **kw:kw)
sys.modules["homeassistant.helpers.http"]=types.SimpleNamespace(HomeAssistantView=object)
spec=importlib.util.spec_from_file_location("people",module)
m=importlib.util.module_from_spec(spec)
spec.loader.exec_module(m)

async def main():
    a=dict(home=1,name="A",vector=[1,2])
    b=dict(home=1,name="B",vector=[2,1])
    p=types.SimpleNamespace(rows={"101":a,"102":b}, pending=None, last="ready",expire=lambda:None)
    store=AsyncMock()
    ctx=dict(profiles=p,store=store)
    assert "vector" not in str(m.snapshot(p))
    assert await m.change(ctx,dict(action="start",home=2,name="Z"))=="consent"
    args=dict(action="rename",home=1,id="101",previous="A",name="b")
    assert await m.change(ctx,args)=="duplicate_name"
    assert await m.change(ctx,dict(args,name="Y",home=2))=="stale"
    assert await m.change(ctx,dict(args,name="Y")) is None
    assert p.rows["101"]==dict(a,name="Y") and p.rows["102"]==b
    store.async_save.side_effect=RuntimeError
    try:
        await m.change(ctx,dict(args,name="C",previous="Y"))
    except RuntimeError:
        pass
    else:
        raise AssertionError("save failure ignored")
    assert p.rows["101"]["name"]=="Y"
    store.async_save.side_effect=None
    remove=dict(args,action="forget",previous="Y")
    assert await m.change(ctx,remove)=="invalid"
    assert await m.change(ctx,dict(remove,confirm=True)) is None
    assert p.rows=={"102":b}
    h=MagicMock()
    user=types.SimpleNamespace(id="U",is_admin=False)
    try:
        m.PeopleView(h).context({"user":user})
    except web.HTTPForbidden:
        pass
    else:
        raise AssertionError("admin check")
    entity="todo.jamiryo_hafiza_1_ses_102"
    rows=[dict(description="Jamiryo/1-auto",status="needs_action"),
          dict(description="Jamiryo/1/a",status="needs_action",summary="example"),
          dict(description="Jamiryo/1/b",status="completed",summary="archived"),
          dict(description=None,status="needs_action")]
    h.services.async_call=AsyncMock(return_value={entity:{"items":rows}})
    profile=m.snapshot(p)["profiles"][0]
    assert await m.notes(h,user,profile,False)==dict(count=1,paused=False,status="ok")
    assert len((await m.notes(h,user,profile,True))["items"])==2
    h.states.get.return_value=None
    assert (await m.notes(h,user,profile,False))["status"]=="waiting"
    print("PASS: authorization, consent, rename, home isolation, duplicates, storage failure, deletion, active and archived counts")
asyncio.run(main())
