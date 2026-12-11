#!/usr/bin/env python3
"""Strict paired ABI regression without needing to execute a Windows image."""
from pathlib import Path
import struct
import tempfile
from verify_windows_outputs import (
    ASSIST_PROTOCOL, ASSIST_SHARED_BYTES, ASSIST_MAPPING,
    verify_source_assist_protocol, verify_assist_abi,
)

def info(version, size):
    return struct.pack('<II', version, size)

def reject(callback):
    try:
        callback()
    except ValueError:
        return
    raise AssertionError('incompatible or stale ABI accepted')

verify_source_assist_protocol()
current = info(133, 23456216)
previous = info(131, 23456216)
legacy = info(130, 23325144)
wrong_size = info(133, 23325144)
assert (ASSIST_PROTOCOL, ASSIST_SHARED_BYTES) == (133, 23456216)
assert ASSIST_MAPPING == r'Local\RA2Assist_v133_'
assert verify_assist_abi(current, current) == (133, 23456216)
for host, runtime in ((current, previous), (previous, current), (previous, previous),
                       (legacy, legacy), (current, wrong_size), (wrong_size, wrong_size)):
    reject(lambda: verify_assist_abi(host, runtime))
with tempfile.TemporaryDirectory() as tmp:
    stale = Path(tmp) / 'protocol.h'
    stale.write_text('constexpr uint32_t Magic=0, Version=134;\n', encoding='utf-8')
    reject(lambda: verify_source_assist_protocol(stale))
print('PASS protocol133 / Shared23456216; old, mixed, stale and size-mismatched ABI rejected')
