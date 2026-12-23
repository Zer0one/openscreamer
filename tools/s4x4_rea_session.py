#!/usr/bin/env python3
"""Retain a local REA MCP session and save each response for a 4x4 investigation."""
import argparse
import json
import os
from pathlib import Path
import selectors
import subprocess
import sys
import time

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--runtime', type=Path, required=True)
parser.add_argument('--node', type=Path, required=True)
parser.add_argument('--ghidra', type=Path, required=True)
parser.add_argument('--java', type=Path, required=True)
parser.add_argument('--output', type=Path, required=True)
args = parser.parse_args()
args.output.mkdir(parents=True, exist_ok=True)
environment = dict(os.environ, GHIDRA_INSTALL_DIR=str(args.ghidra.resolve()),
                   JAVA_HOME=str(args.java.resolve()))
environment['PATH'] = str(args.node.resolve().parent) + os.pathsep + environment.get('PATH', '')
stderr = (args.output / 'server.log').open('w')
process = subprocess.Popen([str(args.node.resolve()), str(args.runtime.resolve()), '--mcp'],
                           stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                           stderr=stderr, env=environment, bufsize=0)
selector = selectors.DefaultSelector()
selector.register(process.stdout, selectors.EVENT_READ)
buffer = bytearray()
sequence = 0

def send(message):
    process.stdin.write((json.dumps(message) + '\n').encode())
    process.stdin.flush()

def request(method, params, label, timeout=900):
    global sequence
    sequence += 1
    started = time.monotonic()
    send(dict(jsonrpc='2.0', id=sequence, method=method, params=params))
    deadline = started + timeout
    while time.monotonic() < deadline:
        while b'\n' in buffer:
            line, _, remainder = buffer.partition(b'\n')
            buffer[:] = remainder
            if not line.strip():
                continue
            reply = json.loads(line)
            if reply.get('id') != sequence:
                continue
            record = dict(method=method, params=params, elapsed_seconds=time.monotonic()-started,
                          response=reply)
            path = args.output / (label + '.json')
            path.write_text(json.dumps(record, indent=2) + '\n')
            print(json.dumps(dict(path=str(path), seconds=record['elapsed_seconds'],
                                  error=reply.get('error'),
                                  tool_error=reply.get('result', {}).get('isError', False))), flush=True)
            return reply
        ready = selector.select(timeout=min(5, max(0, deadline-time.monotonic())))
        if ready:
            chunk = os.read(process.stdout.fileno(), 65536)
            if not chunk:
                raise RuntimeError(f'REA exited with {process.poll()}, see server.log')
            buffer.extend(chunk)
    raise TimeoutError(f'{method} exceeded {timeout} seconds, provider ownership remains with this session')

try:
    request('initialize', dict(protocolVersion='2025-03-26', capabilities={},
            clientInfo=dict(name='openscreamer-4x4-evaluation', version='1')), 'initialize')
    send(dict(jsonrpc='2.0', method='notifications/initialized'))
    request('tools/list', {}, 'tools')
    print('Ready for JSON requests on stdin', flush=True)
    for line in sys.stdin:
        command = json.loads(line)
        if command.get('exit'):
            break
        label = command['label']
        if Path(label).name != label:
            raise ValueError('label must be a file basename')
        request(command['method'], command.get('params', {}), label,
                command.get('timeout', 900))
finally:
    if process.poll() is None:
        process.terminate()
        try:
            process.wait(timeout=20)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait(timeout=10)
    selector.close()
    stderr.close()
