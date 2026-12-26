#pragma once
#include <cstdint>
#include <cstring>
#include "notes.h"

namespace buddy_memory {
constexpr bool verified_speaker(bool profiled, bool mic, unsigned source, unsigned current) {
    return profiled && mic && source!=0 && source==current;
}
constexpr bool save_enabled(bool explicit_request, bool automatic) {
    return explicit_request || automatic;
}
// Only deletion needs a second, separate verified microphone turn.
struct Approval {
    enum class Stage { None, Asking, Listening, Reply };
    Stage stage=Stage::None;
    int64_t until=0;
    Note note{};
    unsigned speaker=0;
    constexpr void clear() { *this={}; }
    constexpr void expire(int64_t now) { if(now>=until) clear(); }
    constexpr void start(int64_t now,unsigned owner) { speaker=owner;stage=Stage::Asking;until=now+20000; }
    constexpr void played(int64_t now) {
        expire(now);
        if(stage==Stage::Asking) {stage=Stage::Listening;until=now+20000;}
        else if(stage==Stage::Reply) clear();
    }
    constexpr void next_clip(int64_t now) {
        expire(now);
        if (stage==Stage::Listening) {stage=Stage::Reply;until=now+9000;}
        else clear();
    }
    constexpr bool accept(int decision,unsigned owner,int64_t now) const {
        return decision==2 && owner && owner==speaker && stage==Stage::Reply && now<until;
    }
};
constexpr bool approval_test() {
    Approval a{};
    a.start(100,7);
    if (a.accept(2,7,101)) return false;
    a.next_clip(102);
    if (a.accept(2,7,103)) return false;
    a.start(200,7);a.played(400);
    if (a.accept(2,7,401)) return false;
    a.next_clip(420);
    if (!a.accept(2,7,421) || a.accept(1,7,421) || a.accept(2,8,421) || a.accept(2,7,9420)) return false;
    a.next_clip(850);
    if (a.accept(2,7,851)) return false;
    a.start(900,7);a.played(1200);a.next_clip(21200);
    return !a.accept(2,7,21201);
}
static_assert(approval_test());
constexpr int spoken_decision(const char *quote) {
    if(!quote || std::strlen(quote)>48) return 0;
    char plain[50]{}; unsigned n=0;
    for (;*quote;quote++) {
        char c=*quote;
        if (c==' ' || c==',' || c=='.' || c=='!') continue;
        if (c>='A' && c<='Z') c+=32;
        if (c<'a' || c>'z') return 0;
        plain[n++]=c;
    }
    if (!std::strcmp(plain,"evetsil") || !std::strcmp(plain,"evetjamiryosil")) return 2;
    return 0;
}
}
