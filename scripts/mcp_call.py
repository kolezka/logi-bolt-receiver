"""Drive a stdio MCP server for one process: initialize, optionally print tool schemas, then call tools.

Usage: mcp_call.py [--schema name,name] [--limit N] <calls.json> -- <server command>
calls.json is a list of {"name": tool, "arguments": {...}} run in order, so state such as an open
binary survives between calls.
"""
import json, subprocess, sys

args = sys.argv[1:]
schema_names, limit = [], 2500
while args and args[0] in ("--schema", "--limit"):
    if args[0] == "--schema":
        schema_names = args[1].split(",")
    else:
        limit = int(args[1])
    args = args[2:]
calls = json.load(open(args[0]))
server = args[args.index("--") + 1:]

p = subprocess.Popen(server, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE)


def send(obj):
    p.stdin.write((json.dumps(obj) + "\n").encode())
    p.stdin.flush()


def recv(want_id):
    while True:
        line = p.stdout.readline()
        if not line:
            raise SystemExit(f"server closed; stderr: {p.stderr.read(2000).decode(errors='replace')}")
        msg = json.loads(line)
        if msg.get("id") == want_id:
            return msg


def text(msg):
    if "error" in msg:
        return "ERROR " + json.dumps(msg["error"])
    content = msg["result"].get("content", [])
    out = "\n".join(c.get("text", "") for c in content if c.get("type") == "text")
    if "structuredContent" in msg["result"]:
        out += "\n" + json.dumps(msg["result"]["structuredContent"])
    return out if len(out) <= limit else out[:limit] + f"... [{len(out)} chars]"


try:
    send({"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {
        "protocolVersion": "2024-11-05", "capabilities": {},
        "clientInfo": {"name": "rea-call-probe", "version": "1"}}})
    print("server:", json.dumps(recv(1)["result"].get("serverInfo")))
    send({"jsonrpc": "2.0", "method": "notifications/initialized"})
    if schema_names:
        send({"jsonrpc": "2.0", "id": 2, "method": "tools/list", "params": {}})
        tools = {t["name"]: t for t in recv(2)["result"]["tools"]}
        for n in schema_names:
            print(f"schema {n}:", json.dumps(tools.get(n, {}).get("inputSchema", "missing")))
    for i, call in enumerate(calls, start=10):
        send({"jsonrpc": "2.0", "id": i, "method": "tools/call", "params": call})
        print(f"--- {call['name']}: {text(recv(i))}")
finally:
    p.kill()
