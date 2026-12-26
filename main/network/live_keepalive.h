#pragma once
#include <array>
#include <cstdint>

namespace live_health {
constexpr int64_t input_keepalive_ms = 45000;
// 512 silent 16-bit samples at 16kHz (32ms). This is generated silence, never
// microphone audio. Keep it in flash, without an idle allocation or stack buffer.
constexpr auto make_silent_input_packet()
{
    constexpr char prefix[] = "{\"realtimeInput\":{\"audio\":{\"mimeType\":\"audio/pcm;rate=16000\",\"data\":\"";
    constexpr char suffix[] = "\"}}}";
    constexpr unsigned encoded = 1368; // base64 of 1024 zero bytes, ending AA==
    std::array<char, sizeof(prefix) - 1 + encoded + sizeof(suffix)> packet{};
    unsigned at = 0;
    for (unsigned i = 0; i < sizeof(prefix) - 1; ++i) packet[at++] = prefix[i];
    for (unsigned i = 0; i < encoded; ++i) packet[at++] = i < encoded - 2 ? 'A' : '=';
    for (unsigned i = 0; i < sizeof(suffix); ++i) packet[at++] = suffix[i];
    return packet;
}
inline constexpr auto silent_input_packet = make_silent_input_packet();

constexpr bool input_keepalive_due(int64_t now, int64_t last_input,
    bool allowed, bool streaming, bool local_speech, bool queued_audio)
{
    return allowed && !streaming && !local_speech && !queued_audio
        && last_input > 0 && now >= last_input && now - last_input >= input_keepalive_ms;
}
constexpr bool input_keepalive_self_test()
{
    if (input_keepalive_due(45999,1000,true,false,false,false)
        || !input_keepalive_due(46000,1000,true,false,false,false)
        || input_keepalive_due(900000,1000,false,false,false,false)
        || input_keepalive_due(900000,1000,true,true,false,false)
        || input_keepalive_due(900000,1000,true,false,true,false)
        || input_keepalive_due(900000,1000,true,false,false,true)
        || input_keepalive_due(900000,0,true,false,false,false)
        || input_keepalive_due(500,1000,true,false,false,false)) return false;
    // Servo clips are discarded locally every 9s for two minutes. They may
    // briefly delay, but must never indefinitely postpone the next packet.
    int64_t sent_at = 1000;
    unsigned packets = 0;
    for (int64_t t=2000;t<=121000;t+=1000) {
        const bool recording = (t % 9000) == 0;
        if (input_keepalive_due(t,sent_at,true,recording,recording,false)) {
            if (recording || t-sent_at<45000 || t-sent_at>46000) return false;
            ++packets; sent_at=t;
        }
    }
    if (packets!=2) return false;
    // A real upload restarts the timer; repeated polling cannot send a burst.
    if (input_keepalive_due(66000,21001,true,false,false,false)
        || !input_keepalive_due(66001,21001,true,false,false,false)) return false;
    constexpr auto packet = make_silent_input_packet();
    return packet.back() == '\0' && packet.size() > 1368;
}
static_assert(input_keepalive_self_test(), "Idle keepalive must never flush live speech, queued audio, a reply, tool result or an unavailable connection");
} // namespace live_health
