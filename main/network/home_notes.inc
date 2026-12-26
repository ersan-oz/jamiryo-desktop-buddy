// Uses the home selected at boot only. Never use the previous database of
// device-wide personal notes as a fallback when Home Assistant is offline.
namespace home_notes {
constexpr unsigned max_rows=256, page=8;
constexpr size_t wire_max=128*1024;
constexpr char marker[]="Jamiryo/1/";
constexpr char control[]="Jamiryo/1-auto";
constexpr char flow_url[]="/api/config/config_entries/flow";
bool bound=false;
Profile *home=nullptr;
unsigned slot=0, book_owner=0;
std::atomic<unsigned> speaker{0}, matches{0}, misses{0}, samples{0}, duration{0};
std::atomic<bool> joint{false};
std::atomic<unsigned> joint_matches{0}, face_conflicts{0}, link_success{0};
std::atomic<const char*> fusion{"none"};
std::atomic<const char*> voice_state{"waiting"};
std::atomic<int64_t> quiet_until{0};
char entity[60]{}, title[52]{};
std::atomic<const char*> phase{"off"};
std::atomic<unsigned> total{0}, reads_ok{0}, writes_ok{0}, faults{0};
std::atomic<bool> suggestions{false};
bool verified=false;
int64_t retry_at=0;
struct Entry { buddy_memory::Note note; char uid[66]{}; bool archived=false; };
struct Book {
    unsigned count=0;
    bool has_control=false, automatic=false;
    Entry rows[max_rows]{};
};
void bind_boot_profile()
{
    bound=!storage_ready || (database && database->count);
    if (!bound) return;
    phase.store("profile_unavailable");
    if (!storage_ready || !database || !database->count || database->active>=database->count) return;
    auto *p=heap_caps_calloc(1,sizeof(Profile),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if (!p) return;
    home=new(p) Profile(database->profiles[database->active]);
    slot=database->active+1;
    phase.store("awaiting_speaker");
}
// Called only by the memory worker. Selecting a new voice invalidates
// all cached list validation, including a previous user's pause flag.
void select_speaker(unsigned id)
{
    if (book_owner==id) return;
    book_owner=id; verified=false;retry_at=0;total.store(0);suggestions.store(false);
    std::snprintf(title,sizeof(title),"Jamiryo Hafiza %u Ses %u",slot,id);
    std::snprintf(entity,sizeof(entity),"todo.jamiryo_hafiza_%u_ses_%u",slot,id);
}
void report(cJSON *out)
{
    cJSON_AddStringToObject(out,"state",phase.load());
    cJSON_AddStringToObject(out,"voice",voice_state.load());
    cJSON_AddNumberToObject(out,"face_profiles",buddy_faces_registered());
    cJSON_AddStringToObject(out,"fusion",fusion.load());
    cJSON_AddNumberToObject(out,"joint_matches",joint_matches.load());
    cJSON_AddNumberToObject(out,"face_conflicts",face_conflicts.load());
    cJSON_AddNumberToObject(out,"face_links",link_success.load());
    cJSON_AddNumberToObject(out,"matched_clips",matches.load());
    cJSON_AddNumberToObject(out,"unknown_clips",misses.load());
    cJSON_AddNumberToObject(out,"sample_count",samples.load());
    cJSON_AddNumberToObject(out,"voice_ms",duration.load());
    cJSON_AddNumberToObject(out,"notes",total.load());
    cJSON_AddNumberToObject(out,"reads",reads_ok.load());
    cJSON_AddNumberToObject(out,"changes",writes_ok.load());
    cJSON_AddNumberToObject(out,"errors",faults.load());
    cJSON_AddBoolToObject(out,"suggestions",suggestions.load());
}
bool safe_id(const char *s)
{
    if (!s || !*s || std::strlen(s)>64) return false;
    for (;*s;s++) if (!std::isalnum(static_cast<unsigned char>(*s)) && *s!='-' && *s!='_') return false;
    return true;
}
bool allowed() { return home && !restart_at.load() && !buddy_ota_busy(); }
unsigned identify(const unsigned char *pcm,size_t bytes,bool &sample)
{
    static int64_t backoff=0;
    static int64_t enrolling_until=0;
    const auto start=now_ms();
    sample=start<enrolling_until;
    speaker.store(0); joint.store(false); fusion.store("none");
    if (!allowed() || !pcm || !bytes || start<backoff) return 0;
    const char *err=nullptr;
    char path[64];
    std::snprintf(path,sizeof(path),"/api/jamiryo_voice/v1/%u",slot);
    auto *mode=http(*home,path,nullptr,err,"application/json",0,nullptr,512);
    const bool enrolling=same(text(mode,"state"),"enrolling");
    const bool enabled=same(text(mode,"state"),"active");
    const bool pairing=cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(mode,"pairing"));
    const bool use_face=pairing || cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(mode,"face_check"));
    const bool empty=same(text(mode,"state"),"empty");
    cJSON_Delete(mode);
    if (!enrolling && !enabled) {
        if (empty) {sample=false; enrolling_until=0; samples.store(0);quiet_until.store(0);}
        else backoff=start+10000;
        voice_state.store(empty?"no_profiles":(err?err:"unavailable"));
        return 0;
    }
    sample=enrolling || pairing; enrolling_until=enrolling?start+150000:pairing?start+90000:0;
    quiet_until.store(enrolling_until);
    const size_t n=std::min<size_t>(bytes,192000);
    char token[33]{}; bool multiple=false;
    const bool known=use_face && buddy_faces_voice_observation(slot,home->url,token,multiple);
    const char *signal=!use_face?nullptr:multiple?"multiple":known?token:
                       !buddy_faces_registered()?"empty":"unseen";
    auto *r=http(*home,path,reinterpret_cast<const char*>(pcm+bytes-n),err,
                 "application/octet-stream",n,nullptr,512,signal);
    const char *state=text(r,"state");
    const auto *id=cJSON_GetObjectItemCaseSensitive(r,"speaker");
    const auto *count=cJSON_GetObjectItemCaseSensitive(r,"samples");
    const auto *check=text(r,"fusion");
    if (pairing || same(state,"pairing")) {
        sample=true;
        const char *result="pair_waiting";
        for (const char *s:{"linked","voice_retry","face_retry","different_voice","already_linked",
                            "no_profiles","multiple","expired","storage_error"})
            if (same(check,s)) result=s;
        fusion.store(result);voice_state.store("pairing");
        if (same(result,"linked")) { ++link_success; quiet_until.store(0); enrolling_until=0; }
    } else if (same(check,"conflict") || same(check,"multiple") || multiple) {
        ++face_conflicts; ++misses; voice_state.store("unknown"); fusion.store("conflict");
    } else if (cJSON_IsNumber(count)) {
        sample=true;
        samples.store(std::min(3,std::max(0,count->valueint)));
        for (const char *s:{"sample","enrolled","repeat","duplicate","inconsistent","too_short"})
            if (same(state,s)) voice_state.store(s);
        if (same(state,"enrolled")) {enrolling_until=0;quiet_until.store(0);}
    } else if (enabled && same(state,"matched") && cJSON_IsNumber(id)
               && id->valuedouble==id->valueint && id->valueint>0) {
        speaker.store(unsigned(id->valueint)); ++matches; voice_state.store("matched");
        if (known && same(check,"both")) { joint.store(true); ++joint_matches; fusion.store("both"); }
        else fusion.store("voice_only");
    } else {
        ++misses; voice_state.store(err?err:"unknown");
    }
    duration.store(unsigned(now_ms()-start));
    cJSON_Delete(r);
    return speaker.load();
}
bool create(const char *&err)
{
    auto *r=http(*home,flow_url,"{\"handler\":\"local_todo\"}",err);
    const auto *id=text(r,"flow_id");
    const bool form=same(text(r,"type"),"form") && same(text(r,"step_id"),"user") && safe_id(id);
    char path[128]{}, post[128]{};
    if (form) std::snprintf(path,sizeof(path),"%s/%s",flow_url,id);
    cJSON_Delete(r);
    if (!form || !allowed()) { if (!err) err="setup_form"; return false; }
    std::snprintf(post,sizeof(post),"{\"todo_list_name\":\"%s\"}",title);
    r=http(*home,path,post,err);
    const bool ok=same(text(r,"type"),"create_entry") ||
        (same(text(r,"type"),"abort") && same(text(r,"reason"),"already_configured"));
    cJSON_Delete(r);
    if (!ok && !err) err="setup_refused";
    return ok;
}
// Do not accept a shopping list or cloud to-do provider with the same ID.
bool ensure(const char *&err)
{
    char query[480]{};
    std::snprintf(query,sizeof(query),
        "{\"template\":\"{%% set e='%s' %%}{{ {'local': e in integration_entities('local_todo'),"
        "'exists': states[e] is defined and states[e] is not none,"
        "'ready': has_value(e), 'name': state_attr(e, 'friendly_name')} | to_json }}\"}",entity);
    for (int attempt=0;attempt<4 && allowed();attempt++) {
        auto *r=http(*home,"/api/template",query,err);
        if (!r) return false;
        const bool local=cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(r,"local"));
        const bool exists=cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(r,"exists"));
        const bool named=same(text(r,"name"),title);
        const bool loaded=cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(r,"ready"));
        cJSON_Delete(r);
        if (local && named && loaded) return true;
        if (exists && (!named || !local)) { err="list_conflict"; return false; }
        if (!attempt && !exists && !local && !create(err)) return false;
        vTaskDelay(pdMS_TO_TICKS(450));
    }
    err="list_not_ready"; return false;
}
bool take(Book &book,cJSON *item)
{
    const char *desc=text(item,"description");
    if (!desc) return true;
    const bool open=same(text(item,"status"),"needs_action");
    if (same(desc,control)) {
        if (book.has_control) return false;
        book.has_control=true; book.automatic=open; return true;
    }
    if (std::strncmp(desc,marker,sizeof(marker)-1)) return true;
    const char *key=desc+sizeof(marker)-1,*uid=text(item,"uid"),*value=text(item,"summary");
    if (!buddy_memory::valid_key(key) || same(key,"all") || !safe_id(uid)
        || !buddy_memory::valid_value(value) || book.count>=max_rows) return false;
    for (unsigned i=0;i<book.count;i++) if (same(book.rows[i].note.key,key)) return false;
    auto &row=book.rows[book.count++];
    std::strcpy(row.note.key,key); std::strcpy(row.note.value,value);
    std::strcpy(row.uid,uid); row.archived=!open; return true;
}
// Parse only one item at a time. The whole HA JSON tree can exhaust internal
// RAM while the camera, audio, and Wi-Fi tasks are running together.
bool unpack(char *data,Book &book)
{
    if (!data || std::strstr(data,"\\u0000")) return false;
    auto *response=std::strstr(data,"\"service_response\"");
    auto *list=response ? std::strstr(response,entity) : nullptr;
    auto *items=list ? std::strstr(list,"\"items\"") : nullptr;
    const char *p=items ? std::strchr(items,'[') : nullptr;
    if (!p) return false;
    ++p;
    auto skip=[&]() { while (*p && std::isspace(static_cast<unsigned char>(*p))) ++p; };
    skip();
    if (*p==']') return true;
    while (*p=='{') {
        const char *end=nullptr;
        auto *item=cJSON_ParseWithOpts(p,&end,false);
        const bool ok=item && end && end>p && take(book,item);
        cJSON_Delete(item); if (!ok) return false;
        p=end; skip();
        if (*p==']') return true;
        if (*p!=',') return false;
        ++p; skip();
    }
    return false;
}
bool load(Book &book,const char *&err)
{
    if (!allowed()) {err="profile_changed";return false;}
    char payload[112]{};
    std::snprintf(payload,sizeof(payload),"{\"entity_id\":\"%s\"}",entity);
    char *data=nullptr;
    http(*home,"/api/services/todo/get_items?return_response",payload,err,"application/json",0,&data,wire_max);
    if (!data) return false;
    new(&book) Book{};
    const bool ok=unpack(data,book);
    std::memset(data,0,std::strlen(data)); heap_caps_free(data);
    if (!ok) {err="invalid_list";return false;}
    total.store(book.count); suggestions.store(book.automatic); return true;
}
bool issue(const char *service,cJSON *payload,const char *&err)
{
    auto *wire=payload && cJSON_AddStringToObject(payload,"entity_id",entity)
        ? cJSON_PrintUnformatted(payload) : nullptr;
    cJSON_Delete(payload);
    auto *result=wire && allowed() ? http(*home,service,wire,err) : nullptr;
    if (wire) {std::memset(wire,0,std::strlen(wire));cJSON_free(wire);}
    const bool ok=result && cJSON_IsArray(result);
    cJSON_Delete(result); if (!ok && !err) err="change_failed"; return ok;
}
bool save(const char *uid,const char *note,const char *description,const char *&err)
{
    auto *data=cJSON_CreateObject();
    if (!data || !cJSON_AddStringToObject(data,"item",uid?uid:note)
        || !cJSON_AddStringToObject(data,"description",description)
        || (uid && !cJSON_AddStringToObject(data,"rename",note))) {
        cJSON_Delete(data); err="out_of_memory";return false;
    }
    return issue(uid?"/api/services/todo/update_item":"/api/services/todo/add_item",data,err);
}
Entry *find(Book &book,const char *key)
{
    for (unsigned i=0;i<book.count;i++) if (same(book.rows[i].note.key,key)) return &book.rows[i];
    return nullptr;
}
bool access(Book &book,const char *action,const char *key,const char *value,bool direct,unsigned offset,
            cJSON *result,const char *&err)
{
    if (!verified && !ensure(err)) return false;
    if (!load(book,err)) return false;
    if (!verified && !book.has_control && !book.count) {
        if (!save(nullptr,"Öğrenme önerilerini duraklat",control,err) || !load(book,err)) return false;
        if (!book.has_control) {err="verify_control";return false;}
    }
    verified=true;
    if (same(action,"init")) return true;
    if (same(action,"preview_delete")) {
        auto *row=find(book,key);
        if (!row || row->archived) {
            cJSON_AddStringToObject(result,"reason","no_active_note");
            return true;
        }
        cJSON_AddStringToObject(result,"pending_note",row->note.value);
        return true;
    }
    if (same(action,"read")) {
        auto *memory=cJSON_AddObjectToObject(result,"memory");
        auto *items=cJSON_AddArrayToObject(memory,"notes");
        unsigned matches=0;
        for (unsigned i=book.count;i>0;i--) {
            auto &row=book.rows[i-1];
            if (row.archived || (*value && !strcasestr(row.note.key,value) && !strcasestr(row.note.value,value))) continue;
            if (matches++<offset || matches>offset+page) continue;
            auto *item=cJSON_CreateObject();cJSON_AddItemToArray(items,item);
            cJSON_AddStringToObject(item,"key",row.note.key);cJSON_AddStringToObject(item,"value",row.note.value);
        }
        cJSON_AddNumberToObject(memory,"matches",matches);
        if (matches>offset+page) cJSON_AddNumberToObject(memory,"next_offset",offset+page);
        ++reads_ok; return true;
    }
    if (!book_owner || speaker.load()!=book_owner) { err="speaker_changed";return false; }
    if (same(action,"save") && !buddy_memory::save_enabled(direct,book.automatic)) {
        err="suggestions_paused";return false;
    }
    auto *old=find(book,key);
    bool changed=false;
    if (same(action,"save") && buddy_memory::valid_key(key) && !same(key,"all")
        && buddy_memory::valid_value(value)) {
        if (old && old->archived) {err="archived_topic";return false;}
        if (!old && book.count>=max_rows) {err="list_full";return false;}
        if (!old || !same(old->note.value,value)) {
            char description[48];std::snprintf(description,sizeof(description),"%s%s",marker,key);
            if (!save(old?old->uid:nullptr,value,description,err) || !load(book,err)) return false;
            const auto *check=find(book,key);
            if (!check || !same(check->note.value,value)) {err="verify_save";return false;}
            changed=true;
        }
    } else if (same(action,"forget") && buddy_memory::valid_key(key) && !same(key,"all")) {
        if (!old || old->archived || !same(old->note.value,value)) {
            err="note_changed_or_missing";return false;
        }
        {
            auto *data=cJSON_CreateObject();
            if (!data || !cJSON_AddStringToObject(data,"item",old->uid)) {
                cJSON_Delete(data);err="out_of_memory";return false;
            }
            if (!issue("/api/services/todo/remove_item",data,err) || !load(book,err)) return false;
            if (find(book,key)) {err="verify_delete";return false;}
            changed=true;
        }
        cJSON_AddBoolToObject(result,"deleted",changed);
    } else {err="invalid_operation";return false;}
    if (changed) ++writes_ok;
    cJSON_AddBoolToObject(result,"changed",changed);
    return true;
}
bool run(const char *action,const char *key,const char *value,bool direct,unsigned offset,cJSON *result)
{
    // Serialized by the existing memory task. No profile credentials or note text in status.
    if (!allowed()) return false;
    if (same(action,"init") && (verified || now_ms()<retry_at)) return verified;
    auto *book=static_cast<Book*>(heap_caps_calloc(1,sizeof(Book),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
    const char *err=nullptr;
    if (book) new(book) Book{};
    phase.store("syncing");
    bool ok=book && access(*book,action,key,value,direct,offset,result,err);
    if (book) {std::memset(book,0,sizeof(Book));heap_caps_free(book);}
    if (ok) phase.store("ready");
    else if (same(err,"suggestions_paused") || same(err,"archived_topic") || same(err,"speaker_changed")) {
        phase.store("ready");
        if (result) cJSON_AddStringToObject(result,"error",err);
    }
    else {
        ++faults; if (!err) err="out_of_memory";
        phase.store(err); verified=false; retry_at=now_ms()+120000;
        if (result) cJSON_AddStringToObject(result,"error",err);
    }
    return ok;
}
} // namespace home_notes
