"""P0 only: tests synthetic probe on a separate authorized bench board."""
import concurrent.futures
import json
import sys
import time
import urllib.request
import urllib.error

base = sys.argv[1].rstrip("/")
def req(path, data=None, headers=None, timeout=5):
    r = urllib.request.Request(base + path, data=data, headers={"Connection": "close", **(headers or {})})
    with urllib.request.urlopen(r, timeout=timeout) as response:
        return response.read()
def status():
    t = time.monotonic()
    s = json.loads(req("/probe/status"))
    assert s["synthetic"] is True, "Not the P0 bench probe"
    return s, time.monotonic() - t
def observe(job, cancel=False):
    values, times = [], []
    start_ticks = None
    canceled = False
    deadline = time.monotonic() + 210
    while time.monotonic() < deadline:
        s, elapsed = status()
        assert s["job"] == job
        if start_ticks is None:
            start_ticks = s["ticks"]
        if values:
            assert s["bytes_consumed"] >= values[-1]
        assert s["bytes_consumed"] <= s["total"]
        values.append(s["bytes_consumed"])
        times.append(elapsed)
        if cancel and s["active"] and s["bytes_consumed"] > 0 and not canceled:
            req("/probe/cancel", b"", {"X-Probe-Job": str(job)})
            canceled = True
        if not s["active"]:
            assert s["result"] == ("CANCELED" if cancel else "DONE"), s
            if not cancel:
                assert len(set(values)) >= 5 and s["bytes_consumed"] == s["total"]
                assert s["ticks"] > start_ticks, "HTTP tick did not advance"
            ordered = sorted(times)
            p95 = ordered[max(0, (95 * len(ordered) + 99) // 100 - 1)]
            print(json.dumps({"final": s, "samples": len(values), "distinct": len(set(values)),
                              "get_p95_s": p95, "get_max_s": max(times)}, indent=2))
            return
        time.sleep(0.5)
    raise TimeoutError("Probe did not complete")
s, _ = status()
assert not s["active"]
with concurrent.futures.ThreadPoolExecutor(max_workers=1) as executor:
    future = executor.submit(req, "/probe/upload", b"\x00" * 1048576,
                             {"Content-Type": "application/octet-stream"}, 210)
    deadline = time.monotonic() + 10
    while time.monotonic() < deadline:
        s, _ = status()
        if s["active"]:
            break
        if future.done():
            future.result()
        time.sleep(0.2)
    assert s["active"], "Upload was not admitted"
    observe(s["job"])
    future.result()
for cancel in (False, True, False):
    job = json.loads(req("/probe/pull", b""))["job"]
    observe(job, cancel=cancel)
print("PASS synthetic transport probe; no actual OTA verified")
