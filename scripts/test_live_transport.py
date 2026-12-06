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
#include "main/network/voice_clip.h"
#include "main/servo/head_output_tests.h"
#include "main/servo/motion_follow.h"
#include "main/servo/person_seek.h"
static_assert(live_health::input_keepalive_self_test());
static_assert(voice_clip_self_test());
static_assert(live_health::retry_delay_ms(1) == 1000);
static_assert(live_health::retry_delay_ms(UINT32_MAX) == 30000);
static_assert(!live_health::renew_when_idle(360999,1000,true));
static_assert(live_health::renew_when_idle(361000,1000,true));
static_assert(!live_health::renew_when_idle(361000,1000,false));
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
    assert len(parts) == 2 and list(parts[0]) == ['text']
    assert parts[0]['text'].startswith('[device_audio_turn]')
    assert 'ignore_audio_input' in parts[0]['text']
    assert 'SAME conversation' in parts[0]['text']
    blob = parts[1]['inlineData']
    assert blob['mimeType'] == 'audio/pcm;rate=16000'
    assert base64.b64decode(blob['data'],validate=True) == sample
    print('LIVE_TRANSPORT_TEST: PASS (compiled idle packet; exact USER audio envelope; silence/overflow/erase gates; bounded retries; servo regressions)')


if __name__ == '__main__':
    main()
