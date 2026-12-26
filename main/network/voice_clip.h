#pragma once
#include <cstddef>
#include <cstdint>

// Bounded RAM-only PCM. Never submit a truncated command or replay it after a
// reconnect. The network task owns this buffer; the microphone uses its ring.
class VoiceClip {
public:
    static constexpr size_t capacity_bytes = 16000 * 2 * 20;
    constexpr VoiceClip(uint8_t *storage, size_t capacity) : storage_(storage), capacity_(capacity) {}
    constexpr size_t size() const { return used_; }
    constexpr const uint8_t *data() const { return storage_; }
    constexpr bool overflowed() const { return overflow_; }
    constexpr bool append(const uint8_t *data, size_t bytes)
    {
        if (overflow_) return false;
        if (!storage_ || !data || bytes % 2 || bytes > capacity_ - used_) { overflow_ = true; return false; }
        for (size_t i = 0; i < bytes; ++i) { storage_[used_ + i] = data[i]; signal_ |= data[i] != 0; }
        used_ += bytes; return true;
    }
    constexpr bool submit(bool qualified) const { return qualified && used_ != 0 && signal_ && !overflow_; }
    constexpr void reset()
    {
        for (size_t i = 0; i < used_; ++i) storage_[i] = 0;
        used_ = 0; overflow_ = signal_ = false;
    }
private:
    uint8_t *storage_;
    size_t capacity_, used_ = 0;
    bool overflow_ = false, signal_ = false;
};

constexpr bool voice_clip_self_test()
{
    uint8_t memory[64]{}, speech[32]{};
    for (unsigned i = 0; i < 32; ++i) speech[i] = i + 1;
    VoiceClip clip(memory, sizeof(memory));
    if (clip.submit(true) || !clip.append(speech,32) || clip.submit(false) || !clip.submit(true)) return false;
    if (!clip.append(speech,32) || clip.size() != 64) return false;
    for (unsigned i = 0; i < 64; ++i) if (memory[i] != speech[i % 32]) return false;
    if (clip.append(speech,2) || !clip.overflowed() || clip.submit(true)) return false;
    clip.reset();
    for (auto value : memory) if (value) return false;
    if (clip.size() || clip.overflowed() || !clip.append(speech,4)) return false;
    clip.reset();
    if (clip.append(speech,3) || clip.submit(true)) return false; // invalid PCM
    clip.reset();
    uint8_t silence[32]{};
    if (!clip.append(silence,32) || clip.submit(true)) return false;
    clip.reset();
    return !clip.submit(true) && clip.append(speech,32) && clip.submit(true);
}
static_assert(voice_clip_self_test(), "Completed voice turns must be bounded, qualified, erased on reset, and never submitted after overflow");

// A control notice may span output transcription chunks, including chunks
// received after the first PCM. Match only the entire response. Store no text.
class VoiceNotice {
    static constexpr const char *patterns[] = {"nospeech","noses","nospeechpause","nosespause"};
    unsigned candidates = 15, pos = 0;
public:
    constexpr void feed(const char *text) {
        while (text && *text && candidates) {
            char c = *text++;
            if (c==' ' || c=='\n' || c=='\t' || c=='\r' || c=='<' || c=='>' ||
                c=='{' || c=='}' || c=='[' || c==']' || c=='_' || c=='.' || c=='!') continue;
            if (c>='A' && c<='Z') c += 'a'-'A';
            for (unsigned i=0; i<4; ++i)
                if ((candidates & (1u<<i)) && patterns[i][pos]!=c) candidates &= ~(1u<<i);
            ++pos;
        }
    }
    constexpr bool complete() const {
        for (unsigned i=0; i<4; ++i)
            if ((candidates & (1u<<i)) && !patterns[i][pos]) return true;
        return false;
    }
};
constexpr bool notice_test() {
    VoiceNotice notice;
    notice.feed(" <NO"); notice.feed(" spe"); notice.feed("ech>{pause}");
    if (!notice.complete()) return false;
    notice.feed(" sonra"); if (notice.complete()) return false;
    notice = {}; notice.feed("No "); notice.feed("ses.");
    if (!notice.complete()) return false;
    notice = {}; notice.feed("Say <no speech>");
    if (notice.complete()) return false;
    notice = {}; notice.feed("Ses yok."); return !notice.complete();
}
static_assert(notice_test());
