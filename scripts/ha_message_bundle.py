"""Generate native HA configuration. No credentials, plugins or external resources."""
import argparse
import json
import re
import zipfile
from pathlib import Path

MODES = {'Ask Jamiryo': 'ask', 'Read aloud at home': 'say', 'Send photo': 'photo'}


def stop_if(template, explanation):
    return {'if': [{'condition': 'template', 'value_template': template}],
            'then': [{'stop': explanation, 'error': True}]}


SCRIPT = {
    'alias': 'Send to Jamiryo', 'description': 'Send a question, spoken message or single-photo request from a phone.',
    'icon': 'mdi:robot-happy-outline', 'mode': 'single', 'max_exceeded': 'silent',
    'fields': {
        'mode': {'name': 'Action', 'selector': {'select': {'options': ['ask', 'say', 'photo']}}},
        'message': {'name': 'Message', 'selector': {'text': {}}},
    },
    'sequence': [
        {'variables': {
            'send_mode': "{{ mode | default({'Ask Jamiryo':'ask','Read aloud at home':'say','Send photo':'photo'}.get(states('input_select.jamiryo_mode'),'ask')) }}",
            'send_text': "T:{{ message | default(states('input_text.jamiryo_message')) | string | trim }}",
            'request_id': "m{{ utcnow().strftime('%Y%m%d%H%M%S%f') }}",
            'previous': "{{ states('input_text.jamiryo_inbox')[3:] | from_json({}) }}",
        }},
        stop_if("{{ as_timestamp(now()) - (state_attr('sensor.jamiryo_messenger','last_seen') | float(0)) > 45 }}",
                'Jamiryo is offline. Check its power and home Wi-Fi connection.'),
        stop_if("{{ is_state('sensor.jamiryo_messenger','processing') }}", 'Wait for the current request to finish.'),
        stop_if("{{ previous.get('id','') and previous.get('id') != state_attr('sensor.jamiryo_messenger','request_id') and as_timestamp(now()) - (previous.get('at',0) | float(0)) < 120 }}",
                'The previous request has not been received yet; wait briefly.'),
        stop_if("{{ send_mode not in ['ask','say','photo'] or (send_mode != 'photo' and not (send_text[2:] | trim)) }}",
                'Enter a message or select Send photo.'),
        {'variables': {
            'envelope': "J1:{{ {'v':1,'id':request_id | string,'mode':send_mode | string,'text':('' if send_mode == 'photo' else send_text[2:]),'at':as_timestamp(now()) | int} | to_json(ensure_ascii=False) }}",
        }},
        stop_if("{{ envelope | length > 255 }}", 'The message is too long; shorten it and try again.'),
        {'action': 'input_text.set_value', 'target': {'entity_id': 'input_text.jamiryo_inbox'}, 'data': {'value': '{{ envelope }}'}},
    ],
}

STATUS = "{% set t = state_attr('sensor.jamiryo_messenger','last_seen') | float(0) %}\n{% set s = states('sensor.jamiryo_messenger') %}\n**Status:** {% if as_timestamp(now()) - t > 45 %}Offline or not ready yet.{% else %}{{ {'ready':'Connected and ready','processing':'Processing...','done':'Done','error':'Request failed'}.get(s,s) }}{% endif %}\n{% set error = state_attr('sensor.jamiryo_messenger','error') %}\n{% if error %}\n{{ {'queue_timeout':'The voice connection was not ready in time. Wait briefly, then send again.',\n'reply_timeout':'The voice reply did not finish. You can send again.',\n'playback_timeout':'Playback did not finish. You can send again.',\n'speech_interrupted':'Reading was interrupted. Send again if you want the complete message.',\n'connection_lost':'The voice connection was lost. Wait until ready, then send again.',\n'missing_audio':'No speech audio was produced. Send the message again.',\n'missing_reply_text':'No written reply was received. Try again when ready.',\n'previous_result_unconfirmed':'The robot restarted during the previous request. It will not replay it automatically.'}.get(error,'The request could not be completed. Try again when the robot is ready.') }}\n{% endif %}\n{% if state_attr('sensor.jamiryo_messenger','notification_error') %}Phone delivery could not be requested. The reply remains below.{% endif %}"

DASHBOARD = {'title': 'Jamiryo',
 'views': [{'title': 'Chat',
            'path': 'sohbet',
            'icon': 'mdi:robot-happy-outline',
            'cards': [{'type': 'vertical-stack',
                       'cards': [{'type': 'markdown',
                                  'content': '# Jamiryo\n'
                                             'Write a message, choose what to do, then press **Send message**.\n'
                                             '\n'
                                             '**Ask Jamiryo:** get an answer.\n'
                                             '\n'
                                             '**Read aloud at home:** play your text through the robot speaker.'},
                                 {'type': 'entities',
                                  'title': 'Your message',
                                  'show_header_toggle': False,
                                  'entities': [{'entity': 'input_text.jamiryo_message',
                                                'name': 'Your message',
                                                'icon': 'mdi:message-text-outline'},
                                               {'entity': 'input_select.jamiryo_mode',
                                                'name': 'What should it do?',
                                                'icon': 'mdi:format-list-bulleted'}]},
                                 {'type': 'button',
                                  'name': 'Send message',
                                  'show_icon': False,
                                  'show_state': False,
                                  'tap_action': {'action': 'perform-action',
                                                 'perform_action': 'script.jamiryo_send'}}]},
                      {'type': 'vertical-stack',
                       'cards': [{'type': 'markdown',
                                  'title': 'Status',
                                  'content': "{% set t = state_attr('sensor.jamiryo_messenger','last_seen') | "
                                             'float(0) %}\n'
                                             "{% set s = states('sensor.jamiryo_messenger') %}\n"
                                             '**Status:** {% if as_timestamp(now()) - t > 45 %}Offline or not '
                                             "ready yet.{% else %}{{ {'ready':'Connected and "
                                             "ready','processing':'Processing...','done':'Done','error':'Request "
                                             "failed'}.get(s,s) }}{% endif %}\n"
                                             "{% set error = state_attr('sensor.jamiryo_messenger','error') %}\n"
                                             '{% if error %}\n'
                                             "{{ {'queue_timeout':'The voice connection was not ready in time. "
                                             "Wait briefly, then send again.',\n"
                                             "'reply_timeout':'The voice reply did not finish. You can send "
                                             "again.',\n"
                                             "'playback_timeout':'Playback did not finish. You can send again.',\n"
                                             "'speech_interrupted':'Reading was interrupted. Send again if you "
                                             "want the complete message.',\n"
                                             "'connection_lost':'The voice connection was lost. Wait until ready, "
                                             "then send again.',\n"
                                             "'missing_audio':'No speech audio was produced. Send the message "
                                             "again.',\n"
                                             "'missing_reply_text':'No written reply was received. Try again when "
                                             "ready.',\n"
                                             "'previous_result_unconfirmed':'The robot restarted during the "
                                             'previous request. It will not replay it '
                                             "automatically.'}.get(error,'The request could not be completed. Try "
                                             "again when the robot is ready.') }}\n"
                                             '{% endif %}\n'
                                             "{% if state_attr('sensor.jamiryo_messenger','notification_error') "
                                             '%}Phone delivery could not be requested. The reply remains below.{% '
                                             'endif %}'},
                                 {'type': 'markdown',
                                  'title': 'Last reply / read-aloud text',
                                  'content': "<p>{{ (state_attr('sensor.jamiryo_messenger','reply') or 'No reply "
                                             "yet.') | e | replace('\\n','<br>') }}</p>\n"
                                             "{% if state_attr('sensor.jamiryo_messenger','reply_source') == "
                                             "'requested_text' %}Audio was played. No speech transcript was "
                                             'returned, so your requested text is shown.{% endif %}'},
                                 {'type': 'button',
                                  'name': 'Request photo',
                                  'show_icon': False,
                                  'show_state': False,
                                  'tap_action': {'action': 'perform-action',
                                                 'perform_action': 'script.jamiryo_send',
                                                 'data': {'mode': 'photo', 'message': ''}}},
                                 {'type': 'markdown',
                                  'content': "{% set image = state_attr('sensor.jamiryo_messenger','image') %}{% "
                                             'if image %}[Open the latest photo]({{ image }}){% endif %}'}]},
                      {'type': 'markdown',
                       'content': 'Up to 140 characters; JSON escaping can reduce the usable length. Wait for the '
                                  'current request to finish. A person at home can explicitly say **Telefonuma '
                                  'mesaj gönder: ...** to send a phone reply. Ordinary room speech is not '
                                  'forwarded.\n'
                                  '\n'
                                  'Photos go to the phone selected in robot setup. Away from home, connect to '
                                  'Home Assistant through your existing private access such as Tailscale.'}]}]}

TR_SCRIPT = {'alias': 'Jamiryo gönder',
 'description': 'Telefondan soru, sesli mesaj veya tek fotoğraf isteği gönderir.',
 'icon': 'mdi:robot-happy-outline',
 'mode': 'single',
 'max_exceeded': 'silent',
 'fields': {'mode': {'name': 'İşlem', 'selector': {'select': {'options': ['ask', 'say', 'photo']}}},
            'message': {'name': 'Mesaj', 'selector': {'text': {}}}},
 'sequence': [{'variables': {'send_mode': "{{ mode | default({'Jamiryo’ya sor':'ask','Evde sesli "
                                          "okut':'say','Fotoğraf "
                                          "gönder':'photo'}.get(states('input_select.jamiryo_mode'),'ask')) }}",
                             'send_text': "T:{{ message | default(states('input_text.jamiryo_message')) | string "
                                          '| trim }}',
                             'request_id': "m{{ utcnow().strftime('%Y%m%d%H%M%S%f') }}",
                             'previous': "{{ states('input_text.jamiryo_inbox')[3:] | from_json({}) }}"}},
              {'if': [{'condition': 'template',
                       'value_template': '{{ as_timestamp(now()) - '
                                         "(state_attr('sensor.jamiryo_messenger','last_seen') | float(0)) > 45 "
                                         '}}'}],
               'then': [{'stop': 'Jamiryo çevrimdışı. Robotun ev Wi-Fi’sine bağlı olduğunu kontrol et.',
                         'error': True}]},
              {'if': [{'condition': 'template',
                       'value_template': "{{ is_state('sensor.jamiryo_messenger','processing') }}"}],
               'then': [{'stop': 'Önce devam eden isteğin bitmesini bekle.', 'error': True}]},
              {'if': [{'condition': 'template',
                       'value_template': "{{ previous.get('id','') and previous.get('id') != "
                                         "state_attr('sensor.jamiryo_messenger','request_id') and "
                                         "as_timestamp(now()) - (previous.get('at',0) | float(0)) < 120 }}"}],
               'then': [{'stop': 'Önceki mesaj henüz alınmadı; kısa süre bekle.', 'error': True}]},
              {'if': [{'condition': 'template',
                       'value_template': "{{ send_mode not in ['ask','say','photo'] or (send_mode != 'photo' and "
                                         'not (send_text[2:] | trim)) }}'}],
               'then': [{'stop': 'Bir mesaj yaz veya Fotoğraf gönder işlemini seç.', 'error': True}]},
              {'variables': {'envelope': "J1:{{ {'v':1,'id':request_id | string,'mode':send_mode | "
                                         "string,'text':('' if send_mode == 'photo' else "
                                         "send_text[2:]),'at':as_timestamp(now()) | int} | "
                                         'to_json(ensure_ascii=False) }}'}},
              {'if': [{'condition': 'template', 'value_template': '{{ envelope | length > 255 }}'}],
               'then': [{'stop': 'Mesaj çok uzun; biraz kısaltıp yeniden gönder.', 'error': True}]},
              {'action': 'input_text.set_value',
               'target': {'entity_id': 'input_text.jamiryo_inbox'},
               'data': {'value': '{{ envelope }}'}}]}

TR_DASHBOARD = {'title': 'Jamiryo',
 'views': [{'title': 'Sohbet',
            'path': 'sohbet',
            'icon': 'mdi:robot-happy-outline',
            'cards': [{'type': 'vertical-stack',
                       'cards': [{'type': 'markdown',
                                  'content': '# Jamiryo\n'
                                             'Metnini yaz, ne yapacağını seç ve **Mesajı gönder** düğmesine bas.\n'
                                             '\n'
                                             '**Jamiryo’ya sor:** Cevap verir.\n'
                                             '\n'
                                             '**Evde sesli okut:** Yazdığın metni evde hoparlörden okur.'},
                                 {'type': 'entities',
                                  'title': 'Mesajın',
                                  'show_header_toggle': False,
                                  'entities': [{'entity': 'input_text.jamiryo_message',
                                                'name': 'Mesajın',
                                                'icon': 'mdi:message-text-outline'},
                                               {'entity': 'input_select.jamiryo_mode',
                                                'name': 'Ne yapsın?',
                                                'icon': 'mdi:format-list-bulleted'}]},
                                 {'type': 'button',
                                  'name': 'Mesajı gönder',
                                  'icon': 'mdi:send',
                                  'show_icon': False,
                                  'show_state': False,
                                  'tap_action': {'action': 'perform-action',
                                                 'perform_action': 'script.jamiryo_gonder'}}]},
                      {'type': 'vertical-stack',
                       'cards': [{'type': 'markdown',
                                  'title': 'Durum',
                                  'content': "{% set t = state_attr('sensor.jamiryo_messenger','last_seen') | "
                                             'float(0) %}\n'
                                             "{% set s = states('sensor.jamiryo_messenger') %}\n"
                                             '{% if as_timestamp(now()) - t > 45 %}\n'
                                             '**Durum:** Çevrimdışı veya henüz hazır değil.\n'
                                             '{% else %}\n'
                                             "**Durum:** {{ {'ready':'Bağlı ve "
                                             "hazır','processing':'İşleniyor…','done':'Tamamlandı','error':'İşlem "
                                             "tamamlanamadı'}.get(s,s) }}\n"
                                             '{% endif %}\n'
                                             "{% if state_attr('sensor.jamiryo_messenger','error') %}\n"
                                             "{% set error = state_attr('sensor.jamiryo_messenger','error') %}\n"
                                             "{{ {'queue_timeout':'Ses bağlantısı zamanında hazır olmadı. Biraz "
                                             "bekleyip mesajı yeniden gönder.',\n"
                                             "    'reply_timeout':'Sesli yanıt tamamlanamadı. Mesajı yeniden "
                                             "gönderebilirsin.',\n"
                                             "    'playback_timeout':'Hoparlörde oynatma tamamlanamadı. Mesajı "
                                             "yeniden gönderebilirsin.',\n"
                                             "    'speech_interrupted':'Sesli okuma yarıda kesildi. Tamamını "
                                             "okutmak için yeniden gönder.',\n"
                                             "    'connection_lost':'Ses bağlantısı koptu. Bağlantı hazır olunca "
                                             "yeniden gönder.',\n"
                                             "    'missing_audio':'Konuşma sesi üretilemedi. Mesajı yeniden "
                                             "gönder.',\n"
                                             "    'missing_reply_text':'Yanıt alınamadı. Mesajı yeniden "
                                             "gönder.',\n"
                                             "    'previous_result_unconfirmed':'Önceki işlem sırasında robot "
                                             'yeniden başladı. Mesaj kendiliğinden tekrarlanmaz; gerekiyorsa '
                                             "yeniden gönder.'}.get(error,'İşlem tamamlanamadı. Robot hazır "
                                             "olduğunda yeniden dene.') }}\n"
                                             '{% endif %}\n'
                                             "{% if state_attr('sensor.jamiryo_messenger','notification_error') "
                                             '%}\n'
                                             'Telefon bildirimi gönderilemedi: `{{ '
                                             "state_attr('sensor.jamiryo_messenger','notification_error') }}`. "
                                             'Yanıt aşağıdadır.\n'
                                             '{% endif %}'},
                                 {'type': 'markdown',
                                  'title': 'Son cevap / okunan metin',
                                  'content': "<p>{{ (state_attr('sensor.jamiryo_messenger','reply') or 'Henüz bir "
                                             "cevap yok.') | e | replace('\\n','<br>') }}</p>\n"
                                             "{% if state_attr('sensor.jamiryo_messenger','reply_source') == "
                                             "'requested_text' %}Ses oynatıldı. Konuşma dökümü alınamadığı için "
                                             'gönderdiğin metin gösteriliyor.{% endif %}'},
                                 {'type': 'button',
                                  'name': 'Fotoğraf iste',
                                  'icon': 'mdi:camera',
                                  'show_icon': False,
                                  'show_state': False,
                                  'tap_action': {'action': 'perform-action',
                                                 'perform_action': 'script.jamiryo_gonder',
                                                 'data': {'mode': 'photo', 'message': ''}}},
                                 {'type': 'markdown',
                                  'content': "{% set image = state_attr('sensor.jamiryo_messenger','image') %}{% "
                                             'if image %}[Son fotoğrafı aç]({{ image }}){% endif %}'}]},
                      {'type': 'markdown',
                       'content': 'Kısa mesajlar için: en fazla 140 karakter. Robot cevap verirken bekle. Evdeki '
                                  'kişi yanıt göndermek için **“Telefonuma mesaj gönder: …”** diyebilir. Normal '
                                  'oda konuşmaları telefona otomatik aktarılmaz.\n'
                                  '\n'
                                  'Fotoğraf, seçili telefonuna Home Assistant bildirimiyle gönderilir. Tailscale '
                                  'açıkken bu paneli ev dışında da kullanabilirsin.'}]}]}

def add_head_controls(script, dashboard, script_id, labels):
    """Upgrade both languages without changing the three draft dropdown modes."""
    script['fields']['mode']['selector']['select']['options'].append('head')
    steps = script['sequence']
    steps[3]['if'][0]['value_template'] = steps[3]['if'][0]['value_template'].replace(
        '< 120', "< (15 if previous.get('mode') == 'head' else 120)")
    steps[4]['if'][0]['value_template'] = (
        "{{ send_mode not in ['ask','say','photo','head'] or "
        "(send_mode not in ['photo','head'] and not (send_text[2:] | trim)) or "
        "(send_mode == 'head' and send_text[2:] not in ['left','center','right']) }}")
    steps.insert(5, stop_if(
        "{{ send_mode == 'head' and (state_attr('sensor.jamiryo_messenger','head_controls') != true or "
        "state_attr('sensor.jamiryo_messenger','head_available') != true) }}", labels[3]))
    row = {'type':'horizontal-stack','cards':[
        {'type':'button','name':name,'icon':icon,'show_state':False,
         'tap_action':{'action':'perform-action','perform_action':'script.'+script_id,
                       'data':{'mode':'head','message':direction}}}
        for name, icon, direction in zip(labels[:3],
            ['mdi:arrow-left-bold','mdi:crosshairs','mdi:arrow-right-bold'], ['left','center','right'])]}
    for card in dashboard['views'][0]['cards']:
        children = card.get('cards', [])
        for i, child in enumerate(children):
            if child.get('tap_action',{}).get('data',{}).get('mode') == 'photo':
                children.insert(i+1,row)
                return row
    raise ValueError('Photo shortcut not found; do not insert controls in an unknown layout.')


HEAD_BUTTONS = add_head_controls(SCRIPT,DASHBOARD,'jamiryo_send',
    ['Left','Center','Right','Head controls need firmware 1.2.17 or newer and an available servo.'])
TR_HEAD_BUTTONS = add_head_controls(TR_SCRIPT,TR_DASHBOARD,'jamiryo_gonder',
    ['Sol','Ortala','Sağ','Yön tuşları için 1.2.17 veya yeni yazılım ve kullanılabilir servo gerekir.'])


DASHBOARD["views"].extend([{'title': 'Memory',
  'path': 'hafiza',
  'icon': 'mdi:brain',
  'cards': [{'type': 'vertical-stack',
             'cards': [{'type': 'markdown',
                        'content': '## Personal memory\n'
                                   '[People](/jamiryo-mesaj/kisiler) · [Personal note '
                                   'lists](/todo)\n'
                                   'Recognized speakers can save durable preferences '
                                   'automatically. Deletion requires verbal confirmation. Mark the '
                                   'pause-learning row to disable automatic saving.'},
                       {'type': 'conditional',
                        'conditions': [{'condition': 'state',
                                        'entity': 'todo.jamiryo_hafiza_1',
                                        'state_not': 'unknown'}],
                        'card': {'type': 'todo-list',
                                 'entity': 'todo.jamiryo_hafiza_1',
                                 'hide_create': True,
                                 'title': 'Legacy shared list · Home 1'}},
                       {'type': 'conditional',
                        'conditions': [{'condition': 'state',
                                        'entity': 'todo.jamiryo_hafiza_2',
                                        'state_not': 'unknown'}],
                        'card': {'type': 'todo-list',
                                 'entity': 'todo.jamiryo_hafiza_2',
                                 'hide_create': True,
                                 'title': 'Legacy shared list · Home 2'}},
                       {'type': 'conditional',
                        'conditions': [{'condition': 'state',
                                        'entity': 'todo.jamiryo_hafiza_3',
                                        'state_not': 'unknown'}],
                        'card': {'type': 'todo-list',
                                 'entity': 'todo.jamiryo_hafiza_3',
                                 'hide_create': True,
                                 'title': 'Legacy shared list · Home 3'}},
                       {'type': 'conditional',
                        'conditions': [{'condition': 'state',
                                        'entity': 'todo.jamiryo_hafiza_4',
                                        'state_not': 'unknown'}],
                        'card': {'type': 'todo-list',
                                 'entity': 'todo.jamiryo_hafiza_4',
                                 'hide_create': True,
                                 'title': 'Legacy shared list · Home 4'}}]}]},
 {'title': 'People',
  'path': 'kisiler',
  'type': 'masonry',
  'cards': [{'type': 'custom:jamiryo-people'}]}])
TR_DASHBOARD["views"].extend([{'title': 'Hafıza',
  'path': 'hafiza',
  'icon': 'mdi:brain',
  'cards': [{'type': 'vertical-stack',
             'cards': [{'type': 'markdown',
                        'content': '## Jamiryo’nun hafızası\n'
                                   '[Ses '
                                   'profilleri](/config/integrations/integration/jamiryo_voice) · '
                                   '[Kişisel not listeleri](/todo)\n'
                                   '\n'
                                   'Sesin eşleştiğinde Jamiryo paylaştığın kalıcı tercihleri '
                                   'ayrıca sormadan kişisel listene kaydedebilir. Silme sorusuna '
                                   '**Evet Jamiryo sil** de.\n'
                                   '\n'
                                   'Kişisel listendeki bir notu işaretlemek onu arşivler. Otomatik '
                                   'kaydı durdurmak için **Öğrenme önerilerini duraklat** satırını '
                                   'işaretle.'},
                       {'type': 'conditional',
                        'conditions': [{'condition': 'state',
                                        'entity': 'todo.jamiryo_hafiza_1',
                                        'state_not': 'unknown'}],
                        'card': {'type': 'todo-list',
                                 'entity': 'todo.jamiryo_hafiza_1',
                                 'hide_create': True,
                                 'title': 'Eski ortak liste · Ev 1'}},
                       {'type': 'conditional',
                        'conditions': [{'condition': 'state',
                                        'entity': 'todo.jamiryo_hafiza_2',
                                        'state_not': 'unknown'}],
                        'card': {'type': 'todo-list',
                                 'entity': 'todo.jamiryo_hafiza_2',
                                 'hide_create': True,
                                 'title': 'Eski ortak liste · Ev 2'}},
                       {'type': 'conditional',
                        'conditions': [{'condition': 'state',
                                        'entity': 'todo.jamiryo_hafiza_3',
                                        'state_not': 'unknown'}],
                        'card': {'type': 'todo-list',
                                 'entity': 'todo.jamiryo_hafiza_3',
                                 'hide_create': True,
                                 'title': 'Eski ortak liste · Ev 3'}},
                       {'type': 'conditional',
                        'conditions': [{'condition': 'state',
                                        'entity': 'todo.jamiryo_hafiza_4',
                                        'state_not': 'unknown'}],
                        'card': {'type': 'todo-list',
                                 'entity': 'todo.jamiryo_hafiza_4',
                                 'hide_create': True,
                                 'title': 'Eski ortak liste · Ev 4'}}]}]},
 {'title': 'Kişiler',
  'path': 'kisiler',
  'type': 'masonry',
  'cards': [{'type': 'custom:jamiryo-people'}]}])

SCRIPT = {'alias': 'Send to Jamiryo',
 'description': 'Send a question, read-aloud message, photo or head command.',
 'icon': 'mdi:robot-happy-outline',
 'mode': 'single',
 'max_exceeded': 'silent',
 'fields': {'mode': {'name': 'Action',
                     'required': True,
                     'default': 'ask',
                     'selector': {'select': {'options': [{'label': 'Ask Jamiryo', 'value': 'ask'},
                                                         {'label': 'Read aloud at home',
                                                          'value': 'say'}]}}},
            'message': {'name': 'Message',
                        'description': 'Enter a new message, up to 140 characters.',
                        'required': True,
                        'selector': {'text': {'multiline': True}}}},
 'sequence': [{'variables': {'send_mode': "{{ mode | default('ask') }}",
                             'send_text': "T:{{ message | default('') | string | trim }}",
                             'request_id': "m{{ utcnow().strftime('%Y%m%d%H%M%S%f') }}",
                             'previous': "{{ states('input_text.jamiryo_inbox')[3:] | "
                                         'from_json({}) }}'}},
              {'if': [{'condition': 'template',
                       'value_template': '{{ as_timestamp(now()) - '
                                         "(state_attr('sensor.jamiryo_messenger','last_seen') | "
                                         'float(0)) > 45 }}'}],
               'then': [{'stop': 'Request cannot be sent. Check connection, pending requests, '
                                 'selected action and message length.',
                         'error': True}]},
              {'if': [{'condition': 'template',
                       'value_template': "{{ is_state('sensor.jamiryo_messenger','processing') "
                                         '}}'}],
               'then': [{'stop': 'Request cannot be sent. Check connection, pending requests, '
                                 'selected action and message length.',
                         'error': True}]},
              {'if': [{'condition': 'template',
                       'value_template': "{{ previous.get('id','') and previous.get('id') != "
                                         "state_attr('sensor.jamiryo_messenger','request_id') and "
                                         "as_timestamp(now()) - (previous.get('at',0) | float(0)) "
                                         "< (15 if previous.get('mode') == 'head' else 120) }}"}],
               'then': [{'stop': 'Request cannot be sent. Check connection, pending requests, '
                                 'selected action and message length.',
                         'error': True}]},
              {'if': [{'condition': 'template',
                       'value_template': "{{ send_mode not in ['ask','say','photo','head'] or "
                                         "(send_mode != 'photo' and not (send_text[2:] | trim)) or "
                                         "(send_mode == 'head' and send_text[2:] not in "
                                         "['left','center','right']) }}"}],
               'then': [{'stop': 'Request cannot be sent. Check connection, pending requests, '
                                 'selected action and message length.',
                         'error': True}]},
              {'if': [{'condition': 'template',
                       'value_template': "{{ send_mode == 'head' and not "
                                         "state_attr('sensor.jamiryo_messenger','head_controls') "
                                         '}}'}],
               'then': [{'stop': 'Request cannot be sent. Check connection, pending requests, '
                                 'selected action and message length.',
                         'error': True}]},
              {'variables': {'envelope': "J1:{{ {'v':1,'id':request_id | string,'mode':send_mode | "
                                         "string,'text':('' if send_mode == 'photo' else "
                                         "send_text[2:]),'at':as_timestamp(now()) | int} | "
                                         'to_json(ensure_ascii=False) }}'}},
              {'if': [{'condition': 'template', 'value_template': '{{ envelope | length > 255 }}'}],
               'then': [{'stop': 'Request cannot be sent. Check connection, pending requests, '
                                 'selected action and message length.',
                         'error': True}]},
              {'action': 'input_text.set_value',
               'target': {'entity_id': 'input_text.jamiryo_inbox'},
               'data': {'value': '{{ envelope }}'}}]}
TR_SCRIPT = {'alias': 'Jamiryo gönder',
 'description': 'Telefondan mesaj, fotoğraf veya yerel kafa yönü komutu gönderir.',
 'icon': 'mdi:robot-happy-outline',
 'mode': 'single',
 'max_exceeded': 'silent',
 'fields': {'mode': {'name': 'İşlem',
                     'required': True,
                     'default': 'ask',
                     'selector': {'select': {'options': [{'label': 'Jamiryo’ya sor',
                                                          'value': 'ask'},
                                                         {'label': 'Evde sesli okut',
                                                          'value': 'say'}]}}},
            'message': {'name': 'Mesaj',
                        'description': 'Yeni mesajını buraya yaz; en fazla 140 karakter.',
                        'required': True,
                        'selector': {'text': {'multiline': True}}}},
 'sequence': [{'variables': {'send_mode': "{{ mode | default('ask') }}",
                             'send_text': "T:{{ message | default('') | string | trim }}",
                             'request_id': "m{{ utcnow().strftime('%Y%m%d%H%M%S%f') }}",
                             'previous': "{{ states('input_text.jamiryo_inbox')[3:] | "
                                         'from_json({}) }}'}},
              {'if': [{'condition': 'template',
                       'value_template': '{{ as_timestamp(now()) - '
                                         "(state_attr('sensor.jamiryo_messenger','last_seen') | "
                                         'float(0)) > 45 }}'}],
               'then': [{'stop': 'Jamiryo çevrimdışı. Robotun ev Wi-Fi’sine bağlı olduğunu kontrol '
                                 'et.',
                         'error': True}]},
              {'if': [{'condition': 'template',
                       'value_template': "{{ is_state('sensor.jamiryo_messenger','processing') "
                                         '}}'}],
               'then': [{'stop': 'Önce devam eden isteğin bitmesini bekle.', 'error': True}]},
              {'if': [{'condition': 'template',
                       'value_template': "{{ previous.get('id','') and previous.get('id') != "
                                         "state_attr('sensor.jamiryo_messenger','request_id') and "
                                         "as_timestamp(now()) - (previous.get('at',0) | float(0)) "
                                         "< (15 if previous.get('mode') == 'head' else 120) }}"}],
               'then': [{'stop': 'Önceki mesaj henüz alınmadı; kısa süre bekle.', 'error': True}]},
              {'if': [{'condition': 'template',
                       'value_template': "{{ send_mode not in ['ask','say','photo','head'] or "
                                         "(send_mode != 'photo' and not (send_text[2:] | trim)) or "
                                         "(send_mode == 'head' and send_text[2:] not in "
                                         "['left','center','right']) }}"}],
               'then': [{'stop': 'Bir mesaj yaz veya Fotoğraf gönder işlemini seç.',
                         'error': True}]},
              {'if': [{'condition': 'template',
                       'value_template': "{{ send_mode == 'head' and not "
                                         "state_attr('sensor.jamiryo_messenger','head_controls') "
                                         '}}'}],
               'then': [{'stop': 'Robotun kafa tuşları için yazılım güncellemesi gerekiyor.',
                         'error': True}]},
              {'variables': {'envelope': "J1:{{ {'v':1,'id':request_id | string,'mode':send_mode | "
                                         "string,'text':('' if send_mode == 'photo' else "
                                         "send_text[2:]),'at':as_timestamp(now()) | int} | "
                                         'to_json(ensure_ascii=False) }}'}},
              {'if': [{'condition': 'template', 'value_template': '{{ envelope | length > 255 }}'}],
               'then': [{'stop': 'Mesaj çok uzun; biraz kısaltıp yeniden gönder.', 'error': True}]},
              {'action': 'input_text.set_value',
               'target': {'entity_id': 'input_text.jamiryo_inbox'},
               'data': {'value': '{{ envelope }}'}}]}
DASHBOARD["views"][0]["cards"] = [{'type': 'vertical-stack',
  'cards': [{'type': 'markdown',
             'content': '# Jamiryo\n'
                        'Open the message form, select an action and enter a new message. Run the '
                        'script to send it.'},
            {'type': 'button',
             'name': 'Write and send message',
             'icon': 'mdi:message-text-outline',
             'show_state': False,
             'tap_action': {'action': 'more-info', 'entity': 'script.jamiryo_send'},
             'hold_action': {'action': 'none'},
             'double_tap_action': {'action': 'none'}}]},
 {'type': 'vertical-stack',
  'cards': [{'type': 'markdown',
             'title': 'Status',
             'content': "{% set t = state_attr('sensor.jamiryo_messenger','last_seen') | float(0) "
                        '%}\n'
                        "{% set s = states('sensor.jamiryo_messenger') %}\n"
                        '{% if as_timestamp(now()) - t > 45 %}\n'
                        '**Durum:** Çevrimdışı veya henüz hazır değil.\n'
                        '{% else %}\n'
                        "**Durum:** {{ {'ready':'Bağlı ve "
                        "hazır','processing':'İşleniyor…','done':'Tamamlandı','error':'İşlem "
                        "tamamlanamadı'}.get(s,s) }}\n"
                        '{% endif %}\n'
                        "{% if state_attr('sensor.jamiryo_messenger','error') %}\n"
                        "{% set error = state_attr('sensor.jamiryo_messenger','error') %}\n"
                        "{{ {'queue_timeout':'Ses bağlantısı zamanında hazır olmadı. Biraz "
                        "bekleyip mesajı yeniden gönder.',\n"
                        "    'reply_timeout':'Sesli yanıt tamamlanamadı. Mesajı yeniden "
                        "gönderebilirsin.',\n"
                        "    'playback_timeout':'Hoparlörde oynatma tamamlanamadı. Mesajı yeniden "
                        "gönderebilirsin.',\n"
                        "    'speech_interrupted':'Sesli okuma yarıda kesildi. Tamamını okutmak "
                        "için yeniden gönder.',\n"
                        "    'connection_lost':'Ses bağlantısı koptu. Bağlantı hazır olunca "
                        "yeniden gönder.',\n"
                        "    'missing_audio':'Konuşma sesi üretilemedi. Mesajı yeniden gönder.',\n"
                        "    'missing_reply_text':'Yanıt alınamadı. Mesajı yeniden gönder.',\n"
                        "    'head_busy':'Kafa şu anda meşgul; biraz sonra yeniden dene.',\n"
                        "    'head_unavailable':'Kafa motoru hazır değil. Robotun bağlantısını "
                        "kontrol et.',\n"
                        "    'previous_result_unconfirmed':'Önceki işlem sırasında robot yeniden "
                        'başladı. Mesaj kendiliğinden tekrarlanmaz; gerekiyorsa yeniden '
                        "gönder.'}.get(error,'İşlem tamamlanamadı. Robot hazır olduğunda yeniden "
                        "dene.') }}\n"
                        '{% endif %}\n'
                        "{% if state_attr('sensor.jamiryo_messenger','notification_error') %}\n"
                        'Telefon bildirimi gönderilemedi: `{{ '
                        "state_attr('sensor.jamiryo_messenger','notification_error') }}`. Yanıt "
                        'aşağıdadır.\n'
                        '{% endif %}'},
            {'type': 'markdown',
             'title': 'Latest reply / spoken text',
             'content': "<p>{{ (state_attr('sensor.jamiryo_messenger','reply') or 'Henüz bir cevap "
                        "yok.') | e | replace('\\n','<br>') }}</p>\n"
                        "{% if state_attr('sensor.jamiryo_messenger','reply_source') == "
                        "'requested_text' %}Ses oynatıldı. Konuşma dökümü alınamadığı için "
                        'gönderdiğin metin gösteriliyor.{% endif %}'},
            {'type': 'button',
             'name': 'Request photo',
             'icon': 'mdi:camera',
             'show_icon': False,
             'show_state': False,
             'tap_action': {'action': 'perform-action',
                            'perform_action': 'script.jamiryo_send',
                            'data': {'mode': 'photo', 'message': ''}}},
            {'type': 'horizontal-stack',
             'cards': [{'type': 'button',
                        'name': 'Left',
                        'icon': 'mdi:arrow-left',
                        'show_state': False,
                        'tap_action': {'action': 'perform-action',
                                       'perform_action': 'script.jamiryo_send',
                                       'data': {'mode': 'head', 'message': 'left'}},
                        'hold_action': {'action': 'none'},
                        'double_tap_action': {'action': 'none'}},
                       {'type': 'button',
                        'name': 'Center',
                        'icon': 'mdi:crosshairs-gps',
                        'show_state': False,
                        'tap_action': {'action': 'perform-action',
                                       'perform_action': 'script.jamiryo_send',
                                       'data': {'mode': 'head', 'message': 'center'}},
                        'hold_action': {'action': 'none'},
                        'double_tap_action': {'action': 'none'}},
                       {'type': 'button',
                        'name': 'Right',
                        'icon': 'mdi:arrow-right',
                        'show_state': False,
                        'tap_action': {'action': 'perform-action',
                                       'perform_action': 'script.jamiryo_send',
                                       'data': {'mode': 'head', 'message': 'right'}},
                        'hold_action': {'action': 'none'},
                        'double_tap_action': {'action': 'none'}}]},
            {'type': 'markdown',
             'content': "{% set image = state_attr('sensor.jamiryo_messenger','image') %}{% if "
                        'image %}[Son fotoğrafı aç]({{ image }}){% endif %}'}]},
 {'type': 'markdown',
  'content': 'Send short messages up to 140 characters. The robot can send replies and photos via '
             'the configured Home Assistant phone notification.'}]
TR_DASHBOARD["views"][0]["cards"] = [{'type': 'vertical-stack',
  'cards': [{'type': 'markdown',
             'content': '# Jamiryo\n'
                        '**Mesaj yaz ve gönder** düğmesine bas. Açılan formda işlemi seç, yeni '
                        'mesajını yaz ve **Çalıştır** düğmesine bas.\n'
                        '\n'
                        '**Jamiryo’ya sor:** Cevap verir.\n'
                        '\n'
                        '**Evde sesli okut:** Yalnız yazdığın yeni metni evde hoparlörden okur.'},
            {'type': 'button',
             'name': 'Mesaj yaz ve gönder',
             'icon': 'mdi:message-text-outline',
             'show_state': False,
             'tap_action': {'action': 'more-info', 'entity': 'script.jamiryo_gonder'},
             'hold_action': {'action': 'none'},
             'double_tap_action': {'action': 'none'}}]},
 {'type': 'vertical-stack',
  'cards': [{'type': 'markdown',
             'title': 'Durum',
             'content': "{% set t = state_attr('sensor.jamiryo_messenger','last_seen') | float(0) "
                        '%}\n'
                        "{% set s = states('sensor.jamiryo_messenger') %}\n"
                        '{% if as_timestamp(now()) - t > 45 %}\n'
                        '**Durum:** Çevrimdışı veya henüz hazır değil.\n'
                        '{% else %}\n'
                        "**Durum:** {{ {'ready':'Bağlı ve "
                        "hazır','processing':'İşleniyor…','done':'Tamamlandı','error':'İşlem "
                        "tamamlanamadı'}.get(s,s) }}\n"
                        '{% endif %}\n'
                        "{% if state_attr('sensor.jamiryo_messenger','error') %}\n"
                        "{% set error = state_attr('sensor.jamiryo_messenger','error') %}\n"
                        "{{ {'queue_timeout':'Ses bağlantısı zamanında hazır olmadı. Biraz "
                        "bekleyip mesajı yeniden gönder.',\n"
                        "    'reply_timeout':'Sesli yanıt tamamlanamadı. Mesajı yeniden "
                        "gönderebilirsin.',\n"
                        "    'playback_timeout':'Hoparlörde oynatma tamamlanamadı. Mesajı yeniden "
                        "gönderebilirsin.',\n"
                        "    'speech_interrupted':'Sesli okuma yarıda kesildi. Tamamını okutmak "
                        "için yeniden gönder.',\n"
                        "    'connection_lost':'Ses bağlantısı koptu. Bağlantı hazır olunca "
                        "yeniden gönder.',\n"
                        "    'missing_audio':'Konuşma sesi üretilemedi. Mesajı yeniden gönder.',\n"
                        "    'missing_reply_text':'Yanıt alınamadı. Mesajı yeniden gönder.',\n"
                        "    'head_busy':'Kafa şu anda meşgul; biraz sonra yeniden dene.',\n"
                        "    'head_unavailable':'Kafa motoru hazır değil. Robotun bağlantısını "
                        "kontrol et.',\n"
                        "    'previous_result_unconfirmed':'Önceki işlem sırasında robot yeniden "
                        'başladı. Mesaj kendiliğinden tekrarlanmaz; gerekiyorsa yeniden '
                        "gönder.'}.get(error,'İşlem tamamlanamadı. Robot hazır olduğunda yeniden "
                        "dene.') }}\n"
                        '{% endif %}\n'
                        "{% if state_attr('sensor.jamiryo_messenger','notification_error') %}\n"
                        'Telefon bildirimi gönderilemedi: `{{ '
                        "state_attr('sensor.jamiryo_messenger','notification_error') }}`. Yanıt "
                        'aşağıdadır.\n'
                        '{% endif %}'},
            {'type': 'markdown',
             'title': 'Son cevap / okunan metin',
             'content': "<p>{{ (state_attr('sensor.jamiryo_messenger','reply') or 'Henüz bir cevap "
                        "yok.') | e | replace('\\n','<br>') }}</p>\n"
                        "{% if state_attr('sensor.jamiryo_messenger','reply_source') == "
                        "'requested_text' %}Ses oynatıldı. Konuşma dökümü alınamadığı için "
                        'gönderdiğin metin gösteriliyor.{% endif %}'},
            {'type': 'button',
             'name': 'Fotoğraf iste',
             'icon': 'mdi:camera',
             'show_icon': False,
             'show_state': False,
             'tap_action': {'action': 'perform-action',
                            'perform_action': 'script.jamiryo_gonder',
                            'data': {'mode': 'photo', 'message': ''}}},
            {'type': 'horizontal-stack',
             'cards': [{'type': 'button',
                        'name': 'Sol',
                        'icon': 'mdi:arrow-left',
                        'show_state': False,
                        'tap_action': {'action': 'perform-action',
                                       'perform_action': 'script.jamiryo_gonder',
                                       'data': {'mode': 'head', 'message': 'left'}},
                        'hold_action': {'action': 'none'},
                        'double_tap_action': {'action': 'none'}},
                       {'type': 'button',
                        'name': 'Ortala',
                        'icon': 'mdi:crosshairs-gps',
                        'show_state': False,
                        'tap_action': {'action': 'perform-action',
                                       'perform_action': 'script.jamiryo_gonder',
                                       'data': {'mode': 'head', 'message': 'center'}},
                        'hold_action': {'action': 'none'},
                        'double_tap_action': {'action': 'none'}},
                       {'type': 'button',
                        'name': 'Sağ',
                        'icon': 'mdi:arrow-right',
                        'show_state': False,
                        'tap_action': {'action': 'perform-action',
                                       'perform_action': 'script.jamiryo_gonder',
                                       'data': {'mode': 'head', 'message': 'right'}},
                        'hold_action': {'action': 'none'},
                        'double_tap_action': {'action': 'none'}}]},
            {'type': 'markdown',
             'content': "{% set image = state_attr('sensor.jamiryo_messenger','image') %}{% if "
                        'image %}[Son fotoğrafı aç]({{ image }}){% endif %}'}]},
 {'type': 'markdown',
  'content': 'Kısa mesajlar için: en fazla 140 karakter. Robot cevap verirken bekle. Evdeki kişi '
             'yanıt göndermek için **“Telefonuma mesaj gönder: …”** diyebilir. Normal oda '
             'konuşmaları telefona otomatik aktarılmaz.\n'
             '\n'
             'Fotoğraf, seçili telefonuna Home Assistant bildirimiyle gönderilir. Tailscale '
             'açıkken bu paneli ev dışında da kullanabilirsin.'}]

def package(script, modes, script_id):
    # Native HA package, optional alternative to creating helpers in the UI.
    return {'input_text': {
        'jamiryo_message': {'name':'Jamiryo message','min':0,'max':140,'initial':'','mode':'text'},
        'jamiryo_inbox': {'name':'Jamiryo inbox','min':0,'max':255,'initial':'','mode':'text'}},
        'input_select': {'jamiryo_mode': {'name':'Jamiryo mode','options':list(modes)}},
        'script': {script_id: script}}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--bundle', type=Path, help='Optional portable setup ZIP output')
    args = parser.parse_args()
    root = Path(__file__).resolve().parent.parent / 'home-assistant'
    for folder, script, dashboard, modes, sid in [
        (root, SCRIPT, DASHBOARD, MODES, 'jamiryo_send'),
        (root/'tr', TR_SCRIPT, TR_DASHBOARD,
         {'Jamiryo’ya sor':'ask','Evde sesli okut':'say','Fotoğraf gönder':'photo'}, 'jamiryo_gonder')]:
        folder.mkdir(parents=True, exist_ok=True)
        for name, value in [('jamiryo_send.yaml',script),('jamiryo_dashboard.yaml',dashboard),
                            ('jamiryo_head_buttons.yaml', HEAD_BUTTONS if sid == 'jamiryo_send' else TR_HEAD_BUTTONS),
                            ('jamiryo_package.yaml',package(script,modes,sid))]:
            (folder/name).write_text(json.dumps(value,ensure_ascii=False,indent=2)+'\n',encoding='utf-8')
    if args.bundle:
        args.bundle.parent.mkdir(parents=True,exist_ok=True)
        with zipfile.ZipFile(args.bundle,'w',zipfile.ZIP_DEFLATED) as z:
            allowed = ['README.md','package-install.md','jamiryo_send.yaml','jamiryo_dashboard.yaml','jamiryo_head_buttons.yaml',
                       'jamiryo_package.yaml','tr/README.md','tr/jamiryo_send.yaml',
                       'tr/jamiryo_dashboard.yaml','tr/jamiryo_package.yaml','tr/jamiryo_head_buttons.yaml']
            allowed += ['tr/HAFIZA.md', 'jamiryo_people_view.yaml', 'jamiryo_memory_card.yaml', 'MEMORY.md']
            allowed += ['custom_components/jamiryo_voice/'+n for n in ['manifest.json', '__init__.py', 'config_flow.py', 'profiles.py', 'encoder.py', 'encoder.npz', 'people.py', 'people-card.js', 'strings.json', 'translations/tr.json', 'translations/en.json', 'LICENSE-Resemblyzer']]
            included = {'home-assistant/'+name for name in allowed}
            included.add('docs/assets/home-assistant-setup.svg')
            for name in allowed:
                p = root/name
                if p.suffix == '.npz':
                    z.write(p,'home-assistant/'+name)
                    continue
                wire = p.read_text(encoding='utf-8')
                if p.suffix == '.md':
                    def link(match):
                        target=match.group(1)
                        if target.startswith(('http:','https:','#','mailto:')): return match.group(0)
                        path, _, anchor=target.partition('#')
                        resolved=(p.parent/path).resolve().relative_to(root.parent.resolve()).as_posix()
                        if resolved in included: return match.group(0)
                        return ']('+'https://github.com/ersan-oz/jamiryo-desktop-buddy/blob/main/'+resolved+('#'+anchor if anchor else '')+')'
                    wire=re.sub(r'\]\(([^)]+)\)',link,wire)
                z.writestr('home-assistant/'+name,wire)
            z.write(root.parent/'docs/assets/home-assistant-setup.svg','docs/assets/home-assistant-setup.svg')
    print('English and Turkish HA templates generated; no credentials or network requests.')


if __name__ == '__main__':
    main()
