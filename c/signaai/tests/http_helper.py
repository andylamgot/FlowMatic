#!/usr/bin/env python3
import sys
import urllib.error
import urllib.request

method = sys.argv[1]
url = sys.argv[2]
data = None
headers = {}
if method == "POST":
    data = sys.stdin.buffer.read()
    headers["Content-Type"] = "application/x-www-form-urlencoded"
req = urllib.request.Request(url, data=data, headers=headers, method=method)
try:
    with urllib.request.urlopen(req, timeout=20) as resp:
        sys.stdout.buffer.write(resp.read())
except urllib.error.HTTPError as exc:
    sys.stdout.buffer.write(exc.read())
    sys.exit(1)
