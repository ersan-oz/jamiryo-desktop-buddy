#pragma once
#include <cstdint>

namespace live_health {
// Volatile factual hint for a single follow-up after a connection change.
// No recordings, transcripts, tool names, arguments or user identifiers as inputs.
struct TopicNote {
    static constexpr int64_t ttl = 600000;
    char text[144]{};
    int64_t expires = 0;
    constexpr bool valid(int64_t now) const {
        return text[0] && now >= expires-ttl && now < expires;
    }
    constexpr bool assign(const char *phrase, int64_t now) {
        *this = {};
        if (!phrase) return false;
        unsigned length=0, digits=0;
        bool word=false;
        for (; phrase[length]; ++length) {
            const unsigned char c=phrase[length];
            // A bounded noun phrase, safe as a JSON string without escaping.
            // Reject quotes, control sequences, URLs, long numbers and markup.
            if (length>=sizeof(text)-1) return false;
            const bool number=c>='0' && c<='9';
            digits = number ? digits+1 : 0;
            const bool letter=(c>='A' && c<='Z') || (c>='a' && c<='z') || c>=128;
            if (digits>3 || (!letter && !number && c!=' ' && c!=',' && c!='.'
                && c!='-' && c!='\'' && c!='+' && c!='=')) return false;
            word |= letter;
        }
        if (!word) return false;
        for (unsigned i=0;i<length;i++) text[i]=phrase[i];
        expires=now+ttl;
        return true;
    }
};

struct ConversationTopic {
    static constexpr unsigned slots=8;
    static constexpr unsigned capacity=slots*(sizeof(TopicNote::text)+3)+1;
    TopicNote history[slots]{}, pending{};
    unsigned next=0;
    bool accepting=false, reconnect=false;
    constexpr void cancel() { accepting=false; pending={}; }
    constexpr void connected(bool isolated) { cancel(); reconnect=!isolated; }
    constexpr void expire(int64_t now) {
        for (auto &entry:history)
            if (entry.text[0] && !entry.valid(now)) entry={};
    }
    constexpr unsigned count(int64_t now) const {
        unsigned n=0;
        for (auto &entry:history) n+=entry.valid(now);
        return n;
    }
    // Newest first. Only a real audio turn on a new connection may use hints.
    constexpr bool begin(int64_t now, char *out) {
        cancel(); accepting=true;
        expire(now);
        unsigned n=0;
        if (reconnect) for (unsigned i=1;i<=slots;i++) {
            const auto &entry=history[(next+slots-i)%slots];
            if (!entry.valid(now)) continue;
            if (n) { out[n++]=' '; out[n++]='|'; out[n++]=' '; }
            for (const char *p=entry.text; *p; ++p) out[n++]=*p;
        }
        out[n]=0;
        return n!=0;
    }
    constexpr void stage(const char *phrase,int64_t now) {
        if (accepting) pending.assign(phrase,now);
    }
    constexpr bool answered(int64_t now) {
        if (!accepting) return false;
        const bool updated=pending.valid(now);
        // An answer with no fact, or a brief aside, must not erase prior facts.
        if (updated) {
            history[next]=pending;
            next=(next+1)%slots;
        }
        reconnect=false;
        cancel();
        return updated;
    }
};
constexpr bool topic_test() {
    TopicNote note{};
    if (note.assign(nullptr,1) || note.assign("",1) || note.assign("code 1234",1)
        || note.assign("a\"b",1) || note.assign("a\\b",1) || note.assign("a\nb",1)
        || note.assign("{}",1) || note.assign("777",1) || note.assign("a|b",1)) return false;
    char long_note[sizeof(note.text)+1]{};
    for (unsigned i=0;i<sizeof(note.text);i++) long_note[i]='a';
    if (note.assign(long_note,1)) return false;
    ConversationTopic c{};
    char data[ConversationTopic::capacity]{};
    c.connected(false);
    if (c.begin(1,data)) return false;
    c.stage("kartlar",10);
    if (!c.answered(11) || c.begin(20,data)) return false;
    c.stage("interrupted",21);
    c.cancel(); c.connected(true);
    if (c.begin(22,data)) return false;
    c.connected(false);
    if (!c.begin(23,data) || data[0]!='k') return false;
    c.cancel();
    if (!c.begin(24,data)) return false;
    c.stage("ay",25);
    if (!c.answered(26) || c.begin(27,data) || c.answered(28)) return false;
    c.connected(false);
    if (!c.begin(30,data) || data[0]!='a' || data[3]!='|' || data[5]!='k') return false;
    if (c.count(32)!=2 || c.count(TopicNote::ttl+10)!=1 || !c.begin(TopicNote::ttl+24,data)
        || data[2] || c.begin(TopicNote::ttl+25,data) || c.count(TopicNote::ttl+25)) return false;
    long_note[sizeof(note.text)-1]=0;
    for (unsigned i=0;i<c.slots+3;i++) {
        c.begin(i+1,data); c.stage(long_note,i+1);
        if (!c.answered(i+1)) return false;
    }
    c.connected(false);
    if (!c.begin(40,data) || c.count(40)!=c.slots || data[0]!='a') return false;
    c={}; c.connected(false);
    return !c.begin(41,data);
}
static_assert(topic_test());
}
