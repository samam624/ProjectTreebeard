"""Sample the main receiver's TLS and history health every ten minutes for 72 hours."""
import csv
import json
import sys
import time
from datetime import datetime, timezone
from pathlib import Path
from urllib.request import ProxyHandler, build_opener

BASE = "http://10.0.0.35"
RECEIVER = "MSV2088A3104A7AC"
FIELDS = ("utc", "receiver", "build", "reset_reason", "allocator", "upload_http", "last_upload_ms",
          "display_http", "last_display_ms", "tls_failures_this_boot", "stall_restart",
          "upload_failures", "queue", "dropped", "journal_errors", "internal_block_bytes", "sample_error")
http = build_opener(ProxyHandler({}))


def read(path):
    with http.open(BASE + path, timeout=8) as response:
        return json.load(response)


def sample():
    device = read("/device")
    if device["receiverId"] != RECEIVER:
        raise ValueError("Unexpected receiver ID")
    cloud = read("/cloud")
    upload, display = cloud["upload"], cloud["displaySync"]
    health, queue = device["health"], device["cloud"]
    return dict(receiver=RECEIVER, build=device["build"], reset_reason=health["resetReason"],
                allocator=health["tlsAllocator"],
                upload_http=upload["lastHttpStatus"], last_upload_ms=upload["lastSuccessMs"],
                display_http=display["lastHttpStatus"], last_display_ms=display["lastSuccessMs"],
                tls_failures_this_boot=upload["lastTlsFailure"]["countThisBoot"],
                stall_restart=upload["stallRestart"]["bootWasStallRestart"],
                upload_failures=health["cloudConsecutiveUploadFailures"], queue=queue["queuedHistory"],
                dropped=queue["historyQueueDropped"], journal_errors=queue["historyJournalStorageErrors"],
                internal_block_bytes=health["largestFreeBlockInternalBytes"])


if __name__ == "__main__":
    output = Path(sys.argv[1])
    start = time.time()
    deadline = start + 72 * 3600
    with output.open("x", newline="", encoding="utf-8") as stream:
        writer = csv.DictWriter(stream, fieldnames=FIELDS)
        writer.writeheader()
        while True:
            stamp = datetime.now(timezone.utc).isoformat(timespec="seconds")
            try:
                row = sample()
            except (OSError, KeyError, ValueError) as exc:
                row = {"sample_error": str(exc)}
            writer.writerow({"utc": stamp, **row})
            stream.flush()
            remaining = deadline - time.time()
            if remaining <= 0:
                break
            time.sleep(min(600, remaining))
