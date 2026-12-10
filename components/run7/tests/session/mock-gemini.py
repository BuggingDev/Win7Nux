#!/usr/bin/env python3
# Stand-in for the Gemini API, to test Run7's tools without a key:
#   mock-gemini.py PORT LOGFILE
# GET models lists Flash-Lite; any key but "test-key" is refused. A prompt
# asks for one tool by a word in it; the tool's result is answered with a
# short summary. The web tools' own questions (generateContent with Google
# Search or URL context) get grounded replies made up here; MOCK_SEARCH=429
# refuses search as Google does on the free tier, and the search goes on with
# the tool Run7 names instead (an MCP server's: tests/mcp-mock.py's, set up
# as [MCP mock], answers as mock_web_search). Every request is logged as one
# JSON line.
import json
import os
import re
import sys
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

PORT = int(sys.argv[1])
LOG = sys.argv[2]

# The word in the prompt, the tool it asks for, and its arguments
CALLS = [
    ('unzip', 'extract', {'archive': 'pack.zip'}),
    ('list', 'list_folder', {}),
    ('delete', 'delete', {'paths': ['notes.txt']}),
    ('wipe', 'run_command', {'command': 'rm -rf build'}),
    ('admin', 'run_command', {'command': 'pkexec pacman -Syu'}),
    ('safe', 'run_command', {'command': 'ls -la'}),
    ('root', 'run_command', {'command': 'rm -rf /'}),
    ('dollar', 'web_search', {'query': 'US dollar to Turkish lira rate today'}),
    ('dolar', 'web_search', {'query': 'dolar kuru bugün'}),
    ('plasma', 'read_page', {'url': 'https://kde.org/announcements/', 'question': 'the latest Plasma release'}),
    ('kwrite', 'launch_app', {'app': 'org.kde.kwrite'}),
    ('pencere', 'windows', {'action': 'list'}),
    ('shrink', 'windows', {'action': 'minimize', 'window': 'kwrite'}),
    ('front', 'windows', {'action': 'activate', 'window': 'kwrite'}),
    ('shut', 'windows', {'action': 'close', 'window': 'kwrite'}),
]

REDIRECT = 'https://vertexaisearch.cloud.google.com/grounding-api-redirect/'


def searched(prompt):
    """A grounded search's reply, in the language of the search"""
    turkish = 'dolar kuru' in prompt
    text = ('Mock: 1 ABD doları 43,12 TL (9 Aralık 2026, 15:30). Kaynaklar arasında birkaç kuruşluk fark var.' if turkish else
            'Mock: 1 US dollar is 43.12 Turkish lira (9 December 2026, 15:30); the sources differ by a few kuruş.')
    queries = ['dolar kuru bugün', 'USD TRY'] if turkish else ['US dollar to Turkish lira today', 'USD TRY rate']
    sites = ['bloomberght.com', 'tcmb.gov.tr', 'doviz.com', 'reuters.com']
    return {
        'candidates': [{
            'content': {'role': 'model', 'parts': [{'text': text}]},
            'finishReason': 'STOP',
            'groundingMetadata': {
                'webSearchQueries': queries,
                'searchEntryPoint': {'renderedContent': '<div class="container">…</div>'},
                'groundingChunks': [{'web': {'uri': REDIRECT + 'Mock' + str(i), 'title': site}} for i, site in enumerate(sites)],
                'groundingSupports': [{'segment': {'startIndex': 0, 'endIndex': len(text.encode()), 'text': text},
                                       'groundingChunkIndices': [0, 1]}],
            },
        }],
    }


def page_read(prompt):
    url = re.search(r'https?://\S+', prompt)
    url = url.group(0) if url else 'https://example.com/'
    text = 'Mock: the page says Plasma 6.8.1 is the latest release, out on 2 December 2026, a bugfix update to Plasma 6.8.'
    return {
        'candidates': [{
            'content': {'role': 'model', 'parts': [{'text': text}]},
            'finishReason': 'STOP',
            'urlContextMetadata': {'urlMetadata': [{'retrievedUrl': url, 'urlRetrievalStatus': 'URL_RETRIEVAL_STATUS_SUCCESS'}]},
        }],
    }


def called(body, name):
    """The arguments of the model's last call of the tool name"""
    for content in reversed(body['contents']):
        for part in content.get('parts', []):
            call = part.get('functionCall')
            if call and call.get('name') == name:
                return call.get('args', {})
    return {}


def log(entry):
    with open(LOG, 'a') as f:
        f.write(json.dumps(entry) + '\n')


def chunk(parts, finish=None):
    candidate = {'content': {'role': 'model', 'parts': parts}}
    if finish:
        candidate['finishReason'] = finish
    return {'candidates': [candidate]}


class Handler(BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'

    def log_message(self, *args):
        pass

    def reply(self, code, obj):
        body = json.dumps(obj).encode()
        self.send_response(code)
        self.send_header('Content-Type', 'application/json')
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def stream(self, events):
        self.send_response(200)
        self.send_header('Content-Type', 'text/event-stream')
        self.send_header('Connection', 'close')
        self.end_headers()
        for event in events:
            self.wfile.write(b'data: ' + json.dumps(event).encode() + b'\r\n\r\n')
            self.wfile.flush()
            time.sleep(0.2)
        self.close_connection = True

    def do_GET(self):
        key = self.headers.get('x-goog-api-key')
        log({'GET': self.path, 'key_ok': key == 'test-key'})
        if key != 'test-key':
            return self.reply(400, {'error': {'code': 400, 'status': 'INVALID_ARGUMENT',
                                              'message': 'API key not valid. Please pass a valid API key.'}})
        self.reply(200, {'models': [
            {'name': 'models/gemini-3.5-flash-lite', 'supportedGenerationMethods': ['generateContent', 'countTokens']},
        ]})

    def do_POST(self):
        body = json.loads(self.rfile.read(int(self.headers.get('Content-Length', 0))) or b'{}')
        model = self.path.split('/models/')[1].split(':')[0]
        log({'POST': self.path, 'model': model, 'key_ok': self.headers.get('x-goog-api-key') == 'test-key', 'body': body})
        parts = body['contents'][-1]['parts']
        if ':generateContent' in self.path:
            # A web tool's own question: only Google Search or only URL context
            tools = body.get('tools', [])
            prompt = parts[0].get('text', '')
            if any('google_search' in t or 'googleSearch' in t for t in tools):
                if os.environ.get('MOCK_SEARCH') == '429':
                    return self.reply(429, {'error': {
                        'code': 429, 'status': 'RESOURCE_EXHAUSTED',
                        'message': 'You exceeded your current quota, please check your plan and billing details.',
                        'details': [{'@type': 'type.googleapis.com/google.rpc.Help',
                                     'links': [{'description': 'Learn more about Gemini API quotas',
                                                'url': 'https://ai.google.dev/gemini-api/docs/rate-limits'}]}]}})
                return self.reply(200, searched(prompt))
            if any('url_context' in t or 'urlContext' in t for t in tools):
                return self.reply(200, page_read(prompt))
            return self.reply(400, {'error': {'code': 400, 'status': 'INVALID_ARGUMENT', 'message': 'No tool given.'}})
        responses = [p['functionResponse'] for p in parts if 'functionResponse' in p]
        if responses:
            name = responses[0].get('name', '?')
            response = responses[0].get('response', {})
            found = response.get('found') or response.get('content')
            other = re.search(r'Search with (\w+)', str(response.get('error', '')))
            if name == 'web_search' and other:
                # Google refused it: search with the tool Run7 names, as Gemini does
                return self.stream([chunk([{'functionCall': {'name': other.group(1), 'args': called(body, name)}}], 'STOP')])
            if name.startswith('mock_') and found:
                return self.stream([chunk([{'text': '1 ABD doları 51,05 TL (a.example.com, b.example.com).'}], 'STOP')])
            if name in ('web_search', 'read_page') and found:
                # Answered as Gemini would, from what the web tool found
                return self.stream([chunk([{'text': found.replace('Mock: ', '', 1)}], 'STOP')])
            result = json.dumps(response)
            if len(result) > 160:
                result = result[:160] + '…'
            return self.stream([
                chunk([{'text': name + ' → '}]),
                chunk([{'text': '`' + result + '`'}], 'STOP'),
            ])
        prompt = parts[0].get('text', '').lower()
        for word, tool, args in CALLS:
            if word in prompt:
                return self.stream([chunk([{'functionCall': {'name': tool, 'args': args}}], 'STOP')])
        self.stream([chunk([{'text': 'Hi. '}]), chunk([{'text': 'Ready.'}], 'STOP')])


ThreadingHTTPServer(('127.0.0.1', PORT), Handler).serve_forever()
