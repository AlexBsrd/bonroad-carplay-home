#!/usr/bin/env python3
"""Write a Qt .qm translation catalogue (what lrelease does) from a JSON list.

Usage: qmwrite.py in.json out.qm
in.json: [{"ctx": "ComBar", "src": "HOME", "tr": "Accueil", "cmt": ""}, ...]
"""
import json
import struct
import sys

MAGIC = bytes.fromhex('3CB86418CAEF9C95CD211CBF60A1BDDD')
TAG_END, TAG_TRANSLATION, TAG_HASH, TAG_SOURCE, TAG_CONTEXT, TAG_COMMENT = 1, 3, 5, 6, 7, 8
SEC_HASHES, SEC_MESSAGES, SEC_LANGUAGE = 0x42, 0x69, 0xA7


def elf_hash(data: bytes) -> int:
    h = 0
    for c in data:
        h = ((h << 4) + c) & 0xFFFFFFFF
        g = h & 0xF0000000
        if g:
            h ^= g >> 24
        h &= ~g & 0xFFFFFFFF
    return h or 1


def blob(tag, data):
    return bytes([tag]) + struct.pack('>I', len(data)) + data


def write(entries, out, lang='fr_FR'):
    msgs = []
    for e in entries:
        src = e['src'].encode('utf-8')
        cmt = (e.get('cmt') or '').encode('utf-8')
        h = elf_hash(src + cmt)
        m = bytes([TAG_TRANSLATION]) + struct.pack('>I', len(e['tr'].encode('utf-16-be'))) + e['tr'].encode('utf-16-be')
        m += bytes([TAG_HASH]) + struct.pack('>I', h)
        m += blob(TAG_SOURCE, src)
        m += blob(TAG_CONTEXT, e['ctx'].encode('utf-8'))
        if cmt:
            m += blob(TAG_COMMENT, cmt)
        m += bytes([TAG_END])
        msgs.append((h, m))
    msgs.sort(key=lambda x: x[0])
    body, hashes = b'', b''
    for h, m in msgs:
        hashes += struct.pack('>II', h, len(body))
        body += m
    data = MAGIC
    data += bytes([SEC_LANGUAGE]) + struct.pack('>I', len(lang)) + lang.encode()
    data += bytes([SEC_HASHES]) + struct.pack('>I', len(hashes)) + hashes
    data += bytes([SEC_MESSAGES]) + struct.pack('>I', len(body)) + body
    open(out, 'wb').write(data)
    return len(msgs)


if __name__ == '__main__':
    entries = [e for e in json.load(open(sys.argv[1])) if e.get('tr')]
    n = write(entries, sys.argv[2])
    print('%d messages -> %s' % (n, sys.argv[2]))
