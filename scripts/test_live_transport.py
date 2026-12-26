"""Compile transport/servo regressions and verify the actual C++ idle packet."""
import argparse
import base64
import json
import ast
import re
from pathlib import Path
import shutil
import subprocess

from elftools.elf.elffile import ELFFile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--compiler', default=shutil.which('xtensa-esp32s3-elf-g++'))
    parser.add_argument('--output', required=True, type=Path)
    args = parser.parse_args()
    if not args.compiler:
        parser.error('Export ESP-IDF first or specify --compiler')
    project = Path(__file__).resolve().parent.parent
    args.output.parent.mkdir(parents=True, exist_ok=True)
    source = '''
#include "main/network/live_keepalive.h"
#include "main/network/session_health.h"
#include "main/network/topic_note.h"
#include "main/memory/approval.h"
#include "main/network/voice_clip.h"
#include "main/audio/speech_gate.h"
#include "main/network/live_tx.h"
#include "main/network/message_order.h"
#include "main/servo/head_output_tests.h"
#include "main/servo/motion_follow.h"
#include "main/servo/person_seek.h"
static_assert(live_health::input_keepalive_self_test());
static_assert(live_health::topic_test());
static_assert(buddy_memory::approval_test());
static_assert(buddy_memory::verified_speaker(true,true,42,42));
static_assert(!buddy_memory::verified_speaker(true,true,0,0));
static_assert(!buddy_memory::verified_speaker(true,true,42,43));
static_assert(!buddy_memory::verified_speaker(true,false,42,42));
static_assert(!buddy_memory::verified_speaker(false,true,42,42));
static_assert(buddy_memory::save_enabled(false,true));
static_assert(!buddy_memory::save_enabled(false,false));
static_assert(buddy_memory::save_enabled(true,false));
static_assert(!buddy_memory::spoken_decision("Evet, kaydet."));
static_assert(buddy_memory::spoken_decision("EVET Jamiryo sil!") == 2);
static_assert(!buddy_memory::spoken_decision(nullptr));
static_assert(!buddy_memory::spoken_decision(""));
static_assert(!buddy_memory::spoken_decision("evet"));
static_assert(!buddy_memory::spoken_decision("evet kaydetme"));
static_assert(!buddy_memory::spoken_decision("evet, kaydet?"));
static_assert(!buddy_memory::spoken_decision("reklam evet kaydet"));
static_assert(!buddy_memory::spoken_decision("evet sil evet kaydet"));
static_assert(voice_clip_self_test());
static_assert(notice_test());
constexpr bool speech_test() {
    int16_t silence[256]{}, click[256]{}, periodic[256]{}, noise[256]{};
    click[42]=24000;
    unsigned state=127;
    for (int i=0;i<256;++i) {
        state=state*1664525u+1013904223u;
        noise[i]=int(state>>20)-2048;
        periodic[i]=(i%100<50 ? 1100 : -1100);
    }
    if (speech_gate::periodic(silence) || speech_gate::periodic(click)
        || speech_gate::periodic(noise) || !speech_gate::periodic(periodic)) return false;
    speech_gate::Evidence e{};
    for (int i=0;i<40;++i) e.add(true,true);
    if (e.enough()) return false;
    for (int i=0;i<15;++i) e.add(false,i<4);
    if (e.enough()) return false;
    e.add(false,true);
    if (!e.enough()) return false;
    e={};
    for (int i=0;i<14;++i) e.add(false,true);
    return !e.enough();
}
static_assert(speech_test());
static_assert(message_order_self_test());
constexpr bool tx_test(bool cold) {
    const size_t limit=cold ? live_tx::cold_bytes : live_tx::frame_bytes;
    const size_t pcm_bytes=limit/4*3;
    // Exercise the actual framing loops at a boundary, across a wrap and
    // on a short write. Only the final fragment can commit the command.
    char scratch[live_tx::frame_bytes+1]{}, text[8193]{};
    // Compile-time storage only, never allocated on the device stack.
    unsigned char pcm[VoiceClip::capacity_bytes]{};
    for (size_t length : {1,1359,1360,1361,2047,2048,2049,4095,4096,4097,8192,8193}) {
        size_t total=0, starts=0, ends=0;
        if (!live_tx::text(text,length,[&](const char *p,size_t n,bool start,bool end) {
            if (p!=text+total || !n || n>limit || end!=(total+n==length)) return false;
            total+=n; starts+=start; ends+=end; return true;
        },cold) || total!=length || starts!=1 || ends!=1) return false;
    }
    for (size_t length : {2,1018,1020,1022,1534,1536,1538,3070,3072,3074,6144,6146,80000,92992,122880,640000}) {
        const int count = (length+pcm_bytes-1)/pcm_bytes;
        for (int fail_at : {0,1,2,1+count/2,count+1,count+2}) {
            int writes=0, ends=0;
            live_tx::Delivery delivery{};
            size_t total=0, encoded=0;
            const bool ok=live_tx::audio("A",1,pcm,length,"Z",1,scratch,
                [&](const char *p,size_t n,bool first,bool last) {
                    if (first!=(writes==0) || !n || n>limit || (last && *p!='Z')) return false;
                    delivery.sending(last);
                    if (++writes==fail_at) return false;
                    ends+=last;
                    if (!first && !last) encoded+=n;
                    return true;
                },[&](char *,size_t cap,size_t *written,const unsigned char *p,size_t n) {
                    if (p!=pcm+total || (total+n<length && n%3)) return false;
                    total+=n; *written=(n+2)/3*4; return *written<cap;
                },cold);
            if (fail_at ? (ok || writes!=fail_at || ends) :
                (!ok || total!=length || encoded!=(length+2)/3*4 || ends!=1 || writes!=count+2)) return false;
            const unsigned sent=writes>1 ? 1 : 0;
            if (delivery.recoverable(false,false,sent,300) != (fail_at>1 && fail_at<count+2)
                || delivery.recoverable(true,false,sent,300) || delivery.recoverable(false,true,sent,300)
                || delivery.recoverable(false,false,sent,7500)) return false;
        }
    }
    return true;
}
static_assert(tx_test(true));
static_assert(tx_test(false));
static_assert(live_health::retry_delay_ms(1) == 1000);
static_assert(live_health::retry_delay_ms(UINT32_MAX) == 30000);
static_assert(!live_health::renew_when_idle(240999,1000,true));
static_assert(live_health::renew_when_idle(241000,1000,true));
static_assert(!live_health::renew_when_idle(241000,1000,false));
extern "C" const auto buddy_keepalive_packet = live_health::silent_input_packet;
'''
    subprocess.run([args.compiler, '-std=c++17', '-c', '-x', 'c++', '-I',
                    str(project), '-o', str(args.output), '-'], input=source,
                   text=True, check=True)
    with args.output.open('rb') as stream:
        elf = ELFFile(stream)
        symbols = elf.get_section_by_name('.symtab')
        symbol = next(s for s in symbols.iter_symbols() if s.name == 'buddy_keepalive_packet')
        section = elf.get_section(symbol['st_shndx'])
        start, size = symbol['st_value'], symbol['st_size']
        packet = section.data()[start:start + size]
    assert packet.endswith(b'\0') and b'\0' not in packet[:-1]
    wire = json.loads(packet[:-1])
    assert list(wire) == ['realtimeInput']
    assert list(wire['realtimeInput']) == ['audio']
    audio = wire['realtimeInput']['audio']
    assert audio['mimeType'] == 'audio/pcm;rate=16000'
    pcm = base64.b64decode(audio['data'], validate=True)
    assert pcm == b'\0' * 1024
    implementation = (project / 'main/network/gemini_live.cpp').read_text(encoding='utf-8')
    # The local PCM read and discard paths must not masquerade as LAN traffic.
    capture = implementation.split('input_clip.append(',1)[1].split('live_health::input_keepalive_due(',1)[0]
    updates = [line.strip() for line in capture.splitlines() if 'last_sent_audio_at =' in line]
    assert updates == ['if (send_completed_audio(input_clip)) last_sent_audio_at = now_ms();']
    function = implementation.split('bool send_completed_audio(',1)[1].split('bool push_output(',1)[0]
    def literal(name):
        value = re.search(r'constexpr char '+name+r'\[\] = ("(?:\\.|[^"\\])*");',function)
        assert value, name
        return ast.literal_eval(value.group(1))
    sample = bytes(range(32))
    voice = json.loads(literal('prefix') + base64.b64encode(sample).decode() + literal('suffix'))
    assert list(voice) == ['clientContent'] and voice['clientContent']['turnComplete'] is True
    turns = voice['clientContent']['turns']
    assert len(turns) == 1 and turns[0]['role'] == 'user'
    parts = turns[0]['parts']
    assert len(parts) == 1 and list(parts[0]) == ['inlineData']
    prompt = (project / 'prompts/gemini_buddy.txt').read_text(encoding='utf-8')
    assert 'ignore_audio_input' in prompt and 'same conversation' in prompt
    blob = parts[0]['inlineData']
    assert blob['mimeType'] == 'audio/pcm;rate=16000'
    assert base64.b64decode(blob['data'],validate=True) == sample
    contextual = json.loads(literal('with_hint') % 'oyun, üç taş' +
                            base64.b64encode(sample).decode() + literal('suffix'))
    assert list(contextual) == ['clientContent']
    assert contextual['clientContent']['turnComplete'] is True
    assert contextual['clientContent']['turns'] == [dict(role='user',parts=[
        {'text':'[onceki_konu_verisi] oyun, üç taş'}, {'inlineData':blob}])]
    assert 'topic.' not in implementation.split('bool request_reply(',1)[-1].split('bool ignore_completed_audio(',1)[0]
    print('LIVE_TRANSPORT_TEST: PASS (fragment lengths through 20s and failed writes; idle packet; audio-only USER turn; motor/noise gates; split notices; overflow/erase; retry and servo regressions)')


if __name__ == '__main__':
    main()
