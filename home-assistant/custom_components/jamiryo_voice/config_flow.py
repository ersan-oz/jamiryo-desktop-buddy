"""Only an HA administrator may open the short enrollment window."""
from homeassistant import config_entries
from homeassistant.core import callback
import voluptuous as vol
from . import DOMAIN


class VoiceSetup(config_entries.ConfigFlow, domain=DOMAIN):
    VERSION = 1

    async def async_step_user(self, user_input=None):
        await self.async_set_unique_id(DOMAIN)
        self._abort_if_unique_id_configured()
        if user_input is not None:
            return self.async_create_entry(title="Jamiryo Voice", data={})
        return self.async_show_form(step_id="user",data_schema=vol.Schema({}))

    @staticmethod
    @callback
    def async_get_options_flow(config_entry):
        return VoiceOptions()


class VoiceOptions(config_entries.OptionsFlow):
    async def async_step_init(self, user_input=None):
        ctx = self.hass.data.get(DOMAIN)
        if not ctx:
            return self.async_abort(reason="offline")
        p = ctx["profiles"]
        p.expire()
        error = {}
        if user_input:
            action = user_input["action"]
            if action == "refresh":
                pass
            elif action == "forget":
                return await self.async_step_forget()
            else:
                async with ctx["lock"]:
                    if action == "cancel":
                        p.pending = None
                        p.pair = None
                        p.last = "ready"
                        return self.async_create_entry(title="", data={})
                    name = user_input.get("alias","").strip()
                    if (not 1 <= len(name) <= 32 or not all(c.isalnum() or c in '- ' for c in name)
                            or not user_input.get("consent")):
                        error["base"]="consent"
                    elif not p.start(int(user_input["home"]),name):
                        error["base"]="duplicate"
                    else:
                        return self.async_create_entry(title="", data={})
        info = " · ".join(f'Ev {r["home"]} / {r["name"]} → Jamiryo Hafiza {r["home"]} Ses {key}'
                          for key,r in p.rows.items()) or "—"
        count = str(len(p.pending["vectors"])) + "/3" if p.pending else "—"
        state = {"ready":"Hazır", "expired":"Süre doldu", "enrolling":"Örnek bekliyor",
                 "matched":"Eşleşme var", "unknown":"Tanımlanamadı", "sample":"Örnek alındı",
                 "enrolled":"Kayıt tamam", "duplicate":"Mevcut bir profile çok benziyor",
                 "too_short":"Daha uzun ve net konuş", "repeat":"Farklı bir cümle söyle",
                 "inconsistent":"Sesler uyuşmadı", "storage_error":"Kayıt hatası"}.get(p.last,p.last)
        return self.async_show_form(step_id="init", errors=error,
            description_placeholders={"profiles":info,"count":count,"state":state},
            data_schema=vol.Schema({
                vol.Required("action",default="refresh"):vol.In({"refresh":"Durumu yenile","start":"Kayıt başlat","cancel":"Kaydı durdur","forget":"Profil kaldır"}),
                vol.Required("home",default="1"):vol.In(["1","2","3","4"]),
                vol.Optional("alias"):str,
                vol.Optional("consent",default=False):bool}))

    async def async_step_forget(self,user_input=None):
        ctx=self.hass.data[DOMAIN]
        p=ctx["profiles"]
        if not p.rows:
            return self.async_abort(reason="empty")
        if user_input:
            async with ctx["lock"]:
                rows=dict(p.rows)
                rows.pop(user_input["key"],None)
                await ctx["store"].async_save(rows)
                p.rows=rows
                p.pending=None
                p.pair=None
                p.last="ready"
            return self.async_create_entry(title="",data={})
        return self.async_show_form(step_id="forget",data_schema=vol.Schema({
            vol.Required("key"):vol.In({k:f'Ev {r["home"]} / {r["name"]}' for k,r in p.rows.items()})}))
