#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# A mock MCP server (Streamable HTTP) for tests/mcp-test.c's round trip:
#   tests/mcp-mock.py PORT
# /mcp answers initialize (with a session), tools/list in two pages and
# tools/call: web_search as JSON (a rate limit for "limit", an error result
# for "error please"), fetch as server-sent events that stay open, paged
# with a JSON-RPC error. /broken answers HTTP 500.
import json
import sys
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

SESSION = "mock-session-1"

PAGE1 = [
    {"name": "web_search", "description": "Searches the mock web.",
     "inputSchema": {"type": "object", "$schema": "http://json-schema.org/draft-07/schema#",
                     "properties": {"query": {"type": "string", "minLength": 1}}, "required": ["query"],
                     "additionalProperties": False}},
    {"name": "fetch", "description": "Reads a page.",
     "inputSchema": {"type": "object", "properties": {"url": {"anyOf": [{"type": "string"}, {"type": "null"}]}}}},
    {"name": "hidden", "description": "Not in Tools=.", "inputSchema": {"type": "object", "properties": {}}},
]
PAGE2 = [{"name": "paged", "description": "On the second page.", "inputSchema": {"type": "object"}}]


class Handler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *args):
        pass

    def send(self, status, body=b"", content_type="application/json", headers=None):
        self.send_response(status)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(body)))
        for k, v in (headers or {}).items():
            self.send_header(k, v)
        self.end_headers()
        self.wfile.write(body)

    def result(self, mid, result, headers=None):
        self.send(200, json.dumps({"jsonrpc": "2.0", "id": mid, "result": result}).encode(), headers=headers)

    def do_POST(self):
        length = int(self.headers.get("Content-Length", "0"))
        message = json.loads(self.rfile.read(length) or b"{}")
        if self.path != "/mcp":
            self.send(500, b"broken", "text/plain")
            return
        accept = self.headers.get("Accept", "")
        if "application/json" not in accept or "text/event-stream" not in accept:
            self.send(406, b"bad accept", "text/plain")
            return
        method, mid = message.get("method"), message.get("id")
        if method == "initialize":
            self.result(mid, {"protocolVersion": "2025-06-18", "capabilities": {"tools": {}},
                              "serverInfo": {"name": "mock", "version": "1"}}, {"Mcp-Session-Id": SESSION})
            return
        if self.headers.get("Mcp-Session-Id") != SESSION or self.headers.get("MCP-Protocol-Version") != "2025-06-18":
            self.send(400, b"no session", "text/plain")
            return
        if method == "notifications/initialized":
            self.send(202)
            return
        if method == "tools/list":
            cursor = (message.get("params") or {}).get("cursor")
            if cursor == "p2":
                self.result(mid, {"tools": PAGE2})
            else:
                self.result(mid, {"tools": PAGE1, "nextCursor": "p2"})
            return
        if method == "tools/call":
            params = message.get("params") or {}
            name, args = params.get("name"), params.get("arguments") or {}
            if name == "web_search":
                q = args.get("query", "")
                if q == "limit":
                    self.send(429, b"slow down", "text/plain", {"Retry-After": "30"})
                elif q == "error please":
                    self.result(mid, {"isError": True, "content": [{"type": "text", "text": "bad query"}]})
                else:
                    text = "Title: A\nURL: https://a.example.com/\n\nTitle: B\nURL: https://b.example.com/\n\nquery: %s, session ok" % q
                    self.result(mid, {"content": [{"type": "text", "text": text}]})
                return
            if name == "fetch":
                # Events, a notification first; the stream stays open a while after the response
                self.send_response(200)
                self.send_header("Content-Type", "text/event-stream")
                self.end_headers()
                note = {"jsonrpc": "2.0", "method": "notifications/progress", "params": {"progress": 1}}
                response = {"jsonrpc": "2.0", "id": mid,
                            "result": {"content": [{"type": "text", "text": json.dumps(
                                {"url": "https://kde.org/announcements/", "title": "KDE", "content": "Plasma 6.8.4"})}]}}
                self.wfile.write(("event: message\ndata: %s\n\n" % json.dumps(note)).encode())
                self.wfile.flush()
                self.wfile.write(("event: message\ndata: %s\n\n" % json.dumps(response)).encode())
                self.wfile.flush()
                time.sleep(3)
                self.close_connection = True
                return
            self.send(200, json.dumps({"jsonrpc": "2.0", "id": mid,
                                       "error": {"code": -32602, "message": "Unknown tool: %s" % name}}).encode())
            return
        self.send(200, json.dumps({"jsonrpc": "2.0", "id": mid, "error": {"code": -32601, "message": "no method"}}).encode())


ThreadingHTTPServer(("127.0.0.1", int(sys.argv[1])), Handler).serve_forever()
