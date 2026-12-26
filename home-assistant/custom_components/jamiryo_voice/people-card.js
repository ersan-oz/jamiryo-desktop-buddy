// Jamiryo Voice • local, authenticated Home Assistant card.
const esc = x => String(x ?? "").replace(/[&<>"']/g, c =>
  ({"&":"&amp;","<":"&lt;",">":"&gt;",'"':"&quot;","'":"&#39;"})[c]);
const api = "jamiryo_voice/people";
const messages = {
  looking:"Kamera ve ses bekleniyor.", linked:"Yüz ve ses aynı profile bağlandı.",
  voice_retry:"Ses eşleşmedi. Normal sesinle 4–5 saniye tekrar konuş.",
  different_voice:"Ses başka bir profile ait. Yalnızca seçilen kişi konuşsun.",
  multiple:"Tek bir kişi kameraya baksın. Tekrar dene.",
  face_retry:"Kayıtlı yüz net tanınmadı. Kameraya bakarak biraz daha uzun konuş.",
  already_linked:"Bu yüz zaten bir profile bağlı. Bağlantı değiştirilmedi.",
  no_profiles:"Jamiryo’da yüz kaydı yok. Önce adını söyleyerek Jamiryo’dan yüzünü kaydetmesini iste.",
  stale:"Profil değişti. Listeyi yenileyip tekrar dene.", busy:"Başka bir kayıt sürüyor.",
  full:"Profil sınırına ulaşıldı.", duplicate_name:"Bu evde aynı takma ad kullanılıyor.",
  invalid:"1–32 karakter kullan. Harf, sayı, boşluk ve kısa çizgi girebilirsin.",
  consent:"Kayıt için kişinin izni gerekiyor.", expired:"Kayıt süresi doldu.",
  enrolled:"Ses profili kaydedildi.", storage_error:"Profil kaydedilemedi.",
  sample:"Örnek alındı.", enrolling:"İlk cümleyi bekliyorum.",
  duplicate:"Bu ses kayıtlı bir profile çok benziyor.", repeat:"Farklı bir cümle söyle.",
  inconsistent:"Sesler uyuşmadı. Yalnızca kayıt olacak kişi konuşsun.",
  too_short:"Daha uzun ve net bir cümle söyle."
};
const css = `
:host{display:block;color:var(--primary-text-color);font:inherit}
*{box-sizing:border-box}
ha-card{display:block;padding:18px;line-height:1.45}
header,.row,nav{display:flex;align-items:center;gap:10px}
header{justify-content:space-between;margin-bottom:16px}
.row>div{min-width:0}h2,h3,p{margin:0;overflow-wrap:anywhere}
h2{font-size:21px;font-weight:550}h3{font-size:17px;font-weight:580}
small,.hint{font-size:13px;color:var(--secondary-text-color)}
section{border:1px solid var(--divider-color,#8885);border-radius:16px;padding:16px;margin:12px 0}
.avatar{background:#fc872224;color:var(--primary-text-color);border-radius:50%;display:grid;place-items:center;flex:0 0 44px;height:44px;font-size:19px;font-weight:600}
.dot{display:inline-block;width:8px;height:8px;border-radius:50%;background:#39b586;margin-right:5px}
button,input,select{font:inherit;color:inherit;min-height:44px;border:1px solid var(--divider-color,#8886);border-radius:12px;padding:9px 12px;background:transparent}
input:not([type=checkbox]),select{width:100%;margin-top:6px;font-size:16px;background:var(--card-background-color)}
button{cursor:pointer;font-weight:520;font-size:14px;line-height:1.3}button:disabled{opacity:.5;cursor:wait}
button:hover{background:#8882}button.main{background:#ff983f;color:#241309;border-color:transparent;font-weight:650}
.wide{width:100%}.soft{background:#ff983f1c}nav{flex-wrap:wrap;margin-top:14px}nav button:first-child{flex:1}
label{display:block;margin:14px 0}input[type=checkbox]{width:20px;min-height:20px;flex:none;accent-color:#f68a25}
.error,.danger{color:var(--error-color,#ce4343)}.error{margin:8px 0}
progress{width:100%;margin:14px 0;accent-color:#f68a25}
li{margin-bottom:8px;overflow-wrap:anywhere}ul{padding-left:20px}
a{color:var(--primary-text-color);text-underline-offset:3px}
summary{cursor:pointer;padding:12px 0}
@media(max-width:355px){ha-card{padding:12px}section{padding:12px}nav button{flex:auto}button{padding:9px}}
`;
class JamiryoPeople extends HTMLElement {
  constructor() {
    super();
    this.root=this.attachShadow({mode:"open"});
    this.root.addEventListener("click",e=>{
      const b=e.target.closest("button[data-op]");
      if(b && !this.busy) this.run(b.dataset.op,b.dataset.id);
    });
    this.root.addEventListener("submit",e=>{
      e.preventDefault();
      if(!this.busy) this.run("submit",null,new FormData(e.target));
    });
    this.generation=0;
  }
  setConfig() {}
  getCardSize(){return 5;}
  set hass(h) {
    const changed=this.h?.user?.id!==h.user?.id || this.h?.user?.is_admin!==h.user?.is_admin;
    this.h=h;
    if(changed || !this.started) this.start();
  }
  connectedCallback(){this.start();}
  disconnectedCallback(){
    clearTimeout(this.timer); this.generation++; this.started=false;
    this.info=this.notes=this.person=null; this.root.replaceChildren();
  }
  start(){
    if(!this.h || !this.isConnected) return;
    this.started=true; this.busy=false; this.generation++; clearTimeout(this.timer);
    this.info=this.notes=this.person=null; this.page="list"; this.message="";
    if(!this.h.user?.is_admin){this.paint("Bu bölüm için Home Assistant yönetici hesabı gerekiyor.");return;}
    this.paint("Kişiler yükleniyor…"); this.load();
  }
  async load(poll=false){
    clearTimeout(this.timer);
    const id=++this.generation;
    try{
      let data=await this.h.callApi("GET",api+(poll?"":"?counts=1"));
      if(id!==this.generation) return;
      if(poll && !data.pending){
        this.message=messages[data.state]||(this.info?.pending?.kind==="face" && data.profiles.some(p=>p.linked && p.name===this.info.pending.name && p.home===this.info.pending.home)?messages.linked:"Kayıt sona erdi.");
        return this.load();
      }
      this.info=data; this.paint();
    }catch{
      if(id!==this.generation) return;
      this.paint("Jamiryo Voice’a ulaşılamadı. Bağlantıyı kontrol edip yenile.");
    }
    if(this.info?.pending && id===this.generation) this.timer=setTimeout(()=>this.load(true),2000);
  }
  async run(op,key,form){
    const gen=++this.generation;
    clearTimeout(this.timer);
    this.message="";
    this.busy=true;
    this.root.querySelectorAll("button").forEach(b=>b.disabled=true);
    try{
      if(op==="list"){
        this.page="list";this.notes=this.person=null;this.busy=false;
        return this.load();
      }
      if(op==="new") this.page="new";
      if(["edit","view","link","detach"].includes(op)){
        this.person=this.info.profiles.find(p=>p.id===key);
        if(op==="view"){
          const notes=await this.h.callApi("GET",api+"?notes="+encodeURIComponent(key));
          if(gen!==this.generation)return;
          this.notes=notes;
        }
        this.page=op;
      }
      if(op==="remove")this.page="remove";
      if(["submit","forget","cancel","unlink"].includes(op)){
        const p=this.person;
        const data=op==="cancel"?{action:"cancel",home:this.info.pending.home,name:this.info.pending.name}:
          op==="forget"||op==="unlink"?{action:op,id:p.id,previous:p.name,home:p.home,confirm:true}:
          this.page==="link"?{action:"link",id:p.id,home:p.home,previous:p.name,consent:form.has("consent")}:
          this.page==="new"?{action:"start",home:Number(form.get("home")),name:form.get("name"),consent:form.has("consent")}:
          {action:"rename",id:p.id,home:p.home,previous:p.name,name:form.get("name")};
        const res=await this.h.callApi("POST",api,data);
        if(gen!==this.generation)return;
        if(res.error){
          this.root.querySelector(".error").textContent=messages[res.error]||"İşlem tamamlanamadı.";
          return;
        }
        this.page="list";this.notes=this.person=null;this.busy=false;
        this.message=({unlink:"Yüz bağlantısı kaldırıldı. Kayıtlar korundu.",cancel:"İşlem durduruldu.",forget:"Ses profili kaldırıldı. Notlar korundu.",rename:"Takma ad güncellendi."})[op]||"";
        this.info=res;
        if(res.pending)this.paint();
        return this.load(Boolean(res.pending));
      }
      this.paint();
    }catch{
      if(gen===this.generation)this.root.querySelector(".error").textContent="İşlem doğrulanamadı. Listeyi yenileyerek kontrol et.";
    }finally{
      if(gen===this.generation){
        this.busy=false;
        this.root.querySelectorAll("button").forEach(b=>b.disabled=false);
      }
    }
  }
  paint(status=""){
    const btn=(op,text,style="",id="")=>`<button type="button" class="${style}" data-op="${op}" data-id="${esc(id)}">${text}</button>`;
    const p=this.person, pending=this.info?.pending;
    const who=r=>`<div class="row"><span class="avatar">${esc(Array.from(r.name)[0].toLocaleUpperCase("tr"))}</span><div><h3>${esc(r.name)}</h3><small><i class="dot"></i>${r.linked?"Ses ve yüz bağlı":"Ses profili kayıtlı"} · Ev ${esc(r.home)}</small></div></div>`;
    let title="Kişiler",body="";
    if(status)body=`<p>${esc(status)}</p>`;
    else if(pending?.kind==="face"){
      title="Yüz ve ses eşleştirme";
      body=`<section><h3>${esc(pending.name)} · Ev ${pending.home}</h3>
        <p>${pending.seconds} saniye kaldı</p><progress value="${pending.seconds}" max="90"></progress>
        <p role="status">${esc(messages[this.info.state]||"Eşleşme bekleniyor.")}</p></section>
        <p>Kameraya tek başına, 30–50 cm uzaklıktan bak. Normal sesinle 4–5 saniyelik bir cümle söyle ve sonucu burada bekle. Jamiryo bu denemede sesli cevap vermez.</p>
        <nav>${btn("cancel","Eşleştirmeyi durdur")}</nav>`;
    }else if(this.page==="link"){
      title="Yüzü bağla";
      body=`${who(p)}<form><section>Yüzün Jamiryo’da kayıtlı olmalı. Henüz kayıtlı değilse önce “Jamiryo, benim adım …, yüzümü kaydet” de ve kaydın bitmesini bekle.</section>
        <p>Eşleştirmede robot yüzünü, Home Assistant sesini tanır. Fotoğraf ve yüz şablonu gönderilmez. Bu evdeki profiline özel bir tanımlayıcı saklanır.</p>
        <label class="row"><input type="checkbox" required name="consent">Kayıtlı yüzümün bu ses profiline bağlanmasına izin veriyorum.</label>
        <nav><button class="main" type="submit">Eşleştirmeyi başlat</button>${btn("list","Vazgeç")}</nav></form>`;
    }else if(this.page==="detach"){
      title="Yüz bağlantısını kaldır";
      body=`${who(p)}<section>Bu işlem yalnızca bağlantıyı kaldırır. Jamiryo’daki yüz kaydın, ses profilin ve kişisel notların korunur.</section>
        <nav>${btn("list","Vazgeç")}${btn("unlink","Bağlantıyı kaldır","danger")}</nav>`;
    }else if(pending){
      title="Ses kaydı";
      body=`<section><h3>${esc(pending.name)} · Ev ${pending.home}</h3>
      <p>${pending.count}/3 örnek · ${pending.seconds} saniye kaldı</p>
      <progress value="${pending.count}" max="3"></progress><p role="status">${esc(messages[this.info.state]||"Cümle bekleniyor.")}</p></section>
      <p>Jamiryo’ya 4–5 saniyelik üç farklı cümle söyle. Aralarında en az 2 saniye bekle. Yalnızca kayıt olacak kişi konuşsun.</p>
      <nav>${btn("cancel","Kaydı durdur")}</nav>`;
    }else if(this.page==="new"||this.page==="edit"){
      const add=this.page==="new";
      title=add?"Yeni kişi":"Profili düzenle";
      body=`<form>${add?`<label>Jamiryo ev profili<select name="home">${[1,2,3,4].map(i=>`<option value="${i}">Ev ${i}</option>`).join("")}</select></label>`:who(p)}
        <label>Takma ad<input name="name" required maxlength="32" autocomplete="off" value="${esc(add?"":p.name)}"></label>
        ${add?`<p>150 saniye içinde Jamiryo’ya üç farklı cümle söyle. Her biri 4–5 saniye sürsün. Aralarda iki saniye bekle.</p>
        <label class="row"><input type="checkbox" required name="consent">Sesimin tanınmasına ve sayısal ses profilimin bu evde saklanmasına izin veriyorum.</label>
        <p class="hint">Ses dosyası saklanmaz. Jamiryo sesini tanıdığında kalıcı tercihlerini kişisel notlarına otomatik ekleyebilir.</p>`:
        `<p class="hint">Takma adı değiştirmek ses profilini ve notları korur.</p>`}
        <nav><button class="main" type="submit">${add?"Kaydı başlat":"Kaydet"}</button>${btn("list","Vazgeç")}</nav></form>
        ${add?"":`<nav>${btn("remove","Ses profilini kaldır","danger")}</nav>`}`;
    }else if(this.page==="remove"){
      title="Profili kaldır";
      body=`${who(p)}<section>Bu ses profili silinecek. Notları Home Assistant’ta kalacak. Yeni kayıt bu notları devralamaz.</section>
        <nav>${btn("list","Vazgeç")}${btn("forget","Profili sil","danger")}</nav>`;
    }else if(this.page==="view"){
      title="Kişisel hafıza";
      const n=this.notes, items=n.items||[];
      const list=rows=>`<ul>${rows.map(v=>`<li>${esc(v.text)}</li>`).join("")}</ul>`;
      const archive=items.filter(v=>!v.active);
      body=who(p)+(n.status==="ok"?`<section><h3>${n.count} aktif anı</h3>
       ${n.count?list(items.filter(v=>v.active)):"Henüz aktif bir anı yok."}
       ${archive.length?`<details><summary>Arşiv (${archive.length})</summary>${list(archive)}</details>`:""}
       <small>Otomatik öğrenme ${n.paused===false?"açık":n.paused?"duraklatıldı":"ayarı bulunamadı"}</small></section>
       <p class="hint">Notları düzenlemek için <a href="/todo">Yapılacaklar</a> içinde Jamiryo Hafiza ${p.home} Ses ${esc(p.id)} listesini aç.</p>`:
       `<section>${n.status==="waiting"?"İlk ses eşleşmesinde kişisel liste oluşturulur.":"Notlar şu anda okunamıyor."}</section>`);
    }else{
      const rows=this.info.profiles;
      body=`<p class="hint">${rows.length?rows.length+" kayıtlı ses profili":"İlk ses profilini ekleyerek başla."}</p>`+
      rows.map(r=>{const m=r.memory||{};
        return `<section>${who(r)}
        <p style="margin-top:12px">${m.status==="ok"?m.count+" aktif anı":m.status==="waiting"?"İlk ses eşleşmesi bekleniyor":"Hafıza bilgisi alınamadı"}</p>
        ${r.linked && r.recent?`<p class="hint">Son 90 saniyedeki son eşleşme · ${r.recent==="both"?"Ses ve yüz birlikte":"Yalnız ses"}</p>`:""}
        <nav>${btn("view","Hafızayı görüntüle","soft",r.id)}${btn("edit","Düzenle","",r.id)}</nav>
        <nav>${r.linked?btn("detach","Yüz bağlantısını kaldır","",r.id):btn("link","Yüzü bağla","",r.id)}</nav></section>`;
      }).join("")+`<nav>${btn("new","＋ Yeni kişi ekle","main wide")}</nav>`;
    }
    this.root.innerHTML=`<style>${css}</style><ha-card>
     <header><h2>${title}</h2>${this.h.user?.is_admin?btn("list",this.page==="list"?"Yenile":"‹ Kişiler"):""}</header>
     <p class="error" role="alert"></p>${this.message?`<p role="status">${esc(this.message)}</p>`:""}${body}
     </ha-card>`;
  }
}
if(!customElements.get("jamiryo-people"))customElements.define("jamiryo-people",JamiryoPeople);
