"""Probe a stdio MCP server: initialize, then list its tool names and server info."""
import json, subprocess, sys

cmd = sys.argv[1:]
p = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
env_note = sys.argv[0]


def send(obj):
    p.stdin.write((json.dumps(obj) + "\n").encode())
    p.stdin.flush()


def recv():
    line = p.stdout.readline()
    if not line:
        err = p.stderr.read(2000).decode(errors="replace")
        raise SystemExit(f"server closed; stderr: {err}")
    return json.loads(line)


try:
    send({"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {
        "protocolVersion": "2024-11-05", "capabilities": {},
        "clientInfo": {"name": "rea-handshake-probe", "version": "1"}}})
    init = recv()
    print("server:", json.dumps(init.get("result", {}).get("serverInfo")), "error:", init.get("error"))
    send({"jsonrpc": "2.0", "method": "notifications/initialized"})
    send({"jsonrpc": "2.0", "id": 2, "method": "tools/list", "params": {}})
    tools = recv()
    names = sorted(t["name"] for t in tools.get("result", {}).get("tools", []))
    print("tools:", len(names), "error:", tools.get("error"))
    keys = ("firmware", "ghidra", "decompil", "disassembl", "binary", "entropy")
    print("relevant:", [n for n in names if any(k in n for k in keys)])
finally:
    p.kill()
