#!/usr/bin/env python3
"""Plays YouTube's sign-in for account-test.c: answers follow the numbers in FOLDER/plan (one line: what to do).

usage: account-server.py FOLDER PORT CERT KEY      Every request is written to FOLDER/requests."""
import http.server, json, os, re, ssl, sys, urllib.parse
D, port = sys.argv[1], int(sys.argv[2])
polls = {'n': 0}; tickets = {'n': 0}; valid = {'ticket': ''}
KEY, SECRET = '1//key-SECRETKEY_x', 'SECRETCLIENT'


def lockup(i, seconds='12:34', tap='watchEndpoint'):
    return {'lockupViewModel': {'contentImage': {'thumbnailViewModel': {'overlays': [{'thumbnailBottomOverlayViewModel': {'badges': [
        {'thumbnailBadgeViewModel': {'text': seconds}}]}}]}}, 'metadata': {'lockupMetadataViewModel': {'title': {'content': f'Відео "{i}"'},
        'metadata': {'contentMetadataViewModel': {'metadataRows': [{'metadataParts': [{'text': {'content': 'Канал'}}]},
        {'metadataParts': [{'text': {'content': '5 тис. переглядів'}}, {'text': {'content': 'вчора'}}]}]}}}},
        'contentId': f'{i:011d}', 'rendererContext': {'commandContext': {'onTap': {'innertubeCommand': {tap: {'videoId': f'{i:011d}'}}},
        'onLongPress': {'menu': [{'browseEndpoint': {'browseId': 'FEhistory'}}, {'browseEndpoint': {'browseId': f'UC{i:022d}'}}]}}}}}


def tile(i, seconds='1:02:03', tap='watchEndpoint'):
    text = lambda t: {'lineItemRenderer': {'text': {'simpleText': t}}}
    return {'tileRenderer': {'header': {'tileHeaderRenderer': {'thumbnailOverlays': [{'thumbnailOverlayTimeStatusRenderer': {'text': {'simpleText': seconds}}}]}},
        'metadata': {'tileMetadataRenderer': {'title': {'simpleText': f'Плитка {i}'}, 'lines': [{'lineRenderer': {'items': [text('Канал')]}},
        {'lineRenderer': {'items': [text('7 переглядів'), text(' • '), text('2 дні тому')]}}]}}, 'onSelectCommand': {tap: {'videoId': f'{i:011d}'}}}}


class H(http.server.BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'
    def log_message(self, *a): pass
    def say(self, code, body, **headers):
        body = body if isinstance(body, bytes) else (body if isinstance(body, str) else json.dumps(body, ensure_ascii=False, separators=(',', ':'))).encode()
        self.send_response(code)
        for k, v in headers.items(): self.send_header(k, v)
        self.send_header('Content-Length', str(len(body))); self.end_headers(); self.wfile.write(body)
    def do_GET(self): self.answer('')
    def do_POST(self): self.answer(self.rfile.read(int(self.headers['Content-Length'])).decode())
    def answer(self, body):
        plan = open(D + '/plan').read().split(); path = urllib.parse.urlsplit(self.path).path; auth = self.headers.get('Authorization', '')
        with open(D + '/requests', 'a') as f: f.write(f'{path} {auth} {body}\n')
        if path == '/tv':
            if 'page' in plan: return self.say(200, '<html>nothing here')
            src = '//elsewhere.example/x.js' if 'elsewhere' in plan else '/s/base.js'
            return self.say(200, f'<script id="base-js" src="{src}"></script>"INNERTUBE_CLIENT_VERSION":"7.20260101.00.00"')
        if path == '/s/base.js': return self.say(200, 'x={clientId:"no",y:"z"};a={clientId:"12-ab.apps.googleusercontent.com",\n$c:"' + SECRET + '"};')
        if path == '/o/oauth2/device/code':
            polls['n'] = 0; q = json.loads(body); assert q['client_id'].startswith('12-ab') and re.fullmatch('[0-9a-f]{32}', q['device_id'])
            return self.say(200, {'device_code': 'DEVICE-SECRETCODE', 'user_code': 'ABC-DEF-GHJK', 'expires_in': 4 if 'short' in plan else 1800, 'interval': 3,
                                  'verification_url': 'https://www.google.com/device'})
        if path == '/o/oauth2/token':
            q = json.loads(body); assert q['client_secret'] == SECRET
            if q['grant_type'] == 'refresh_token':
                if 'revoked' in plan: return self.say(400, {'error': 'invalid_grant'})
                assert q['refresh_token'] == KEY
            else:
                assert q['code'] == 'DEVICE-SECRETCODE'; polls['n'] += 1
                if 'deny' in plan: return self.say(400, {'error': 'access_denied'})
                if polls['n'] < 2 or 'wait' in plan: return self.say(428, {'error': 'authorization_pending'})
            tickets['n'] += 1; valid['ticket'] = 'ya29.SECRETTICKET%d' % tickets['n']
            a = {'access_token': valid['ticket'], 'expires_in': 3600, 'token_type': 'Bearer'}
            if q['grant_type'] != 'refresh_token': a['refresh_token'] = KEY
            return self.say(200, a)
        if path == '/revoke': return self.say(200 if urllib.parse.parse_qs(body).get('token') == [KEY] else 400, '{}')
        if path.startswith('/youtubei/v1/'):
            if 'redirect' in plan: return self.say(302, '', Location='https://localhost:%d/stolen' % port)
            if auth != 'Bearer ' + valid['ticket'] or 'over' in plan and not os.path.exists(D + '/was-over'):
                open(D + '/was-over', 'w').close(); valid['ticket'] = ''; return self.say(401, {'error': {'code': 401}})
            if path.endswith('accounts_list'): return self.say(200, {'x': [{'accountItem': {'accountName': {'simpleText': 'Тест "Ім\'я"'}}}]})
            q = json.loads(body); assert q['context']['client']['clientName'] == 'TVHTML5'
            if q.get('continuation') == 'NEXT%3D': return self.say(200, {'continuationContents': {'gridContinuation': {'items': [tile(i) for i in range(60, 65)]}}})
            if q['browseId'] == 'FEwhat_to_watch': return self.say(200, {'contents': []})
            if q['browseId'] == 'FEhistory': return self.say(200, {'a': [tile(9), lockup(8)]})
            if q['browseId'] == 'default': return self.say(200, {'a': [lockup(1), lockup(2, 'НАЖИВО'), lockup(3, '0:30', 'reelWatchEndpoint'), lockup(1), tile(4), tile(5, '0:20', 'reelWatchEndpoint')]})
            return self.say(200, {'a': [tile(i) for i in range(60)], 'continuations': [{'nextContinuationData': {'continuation': 'NEXT%3D'}}]})
        self.say(404, '{}')


s = http.server.ThreadingHTTPServer(('localhost', port), H)
c = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER); c.load_cert_chain(sys.argv[3], sys.argv[4]); s.socket = c.wrap_socket(s.socket, server_side=True)
s.serve_forever()
