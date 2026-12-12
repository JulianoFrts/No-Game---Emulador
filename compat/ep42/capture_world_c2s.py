"""Linha do tempo C2S + S2C de um canal (mundo) EP42 numa captura PCAPNG.

O C2S do canal nao comeca com CONNECT: o 1o quadro (C2S 140) usa um indice inicial da tabela de chaves sorteado pelo cliente
(VA 0x140440680) e os seguintes usam a semente do S2C 140 {u32 xor, u32 auth, u16 conexao, u16 indice}, como o CONNECT do Auth.
Uso: python3 -I capture_world_c2s.py <pcapng> <porta do canal> [opcodes,separados] [--all]
Sem rede, sem replay: so le o arquivo.
"""
import sys, struct, collections
sys.path.insert(0, __file__.rsplit('/', 1)[0])
import capture_protocol as cp

NOISE = {190, 191, 192, 193, 194, 195, 196, 197, 200, 201, 202, 210, 211, 212, 213, 214, 215, 216, 391, 392, 405, 406, 2558, 3154}

def tcp_stream(packets, port, direction):
    segs, syn = [], None
    for t in packets:
        mine = t['destination'][1] == port if direction == 'c2s' else t['source'][1] == port
        if not mine: continue
        if t['flags'] & 2: syn = t['sequence'] + 1
        if t['data']: segs.append((t['sequence'], t['data'], t['timestamp']))
    if not segs: return b'', []
    start = syn if syn is not None else min(s[0] for s in segs)
    segs.sort(key=lambda s: (s[0] - start) & cp.MASK)
    out, times = bytearray(), []
    for seq, d, ts in segs:
        pos = (seq - start) & cp.MASK
        if pos > len(out): break
        ov = len(out) - pos
        if ov < len(d): times.append((len(out), ts)); out.extend(d[ov:])
    return bytes(out), times

def ts_lookup(times):
    offs = [o for o, _ in times]
    import bisect
    def f(p):
        i = bisect.bisect_right(offs, p) - 1
        return times[max(i, 0)][1]
    return f

def decode(path, port):
    packets = [t for t in (cp.tcp_packet(p) for p in cp.parse_pcapng(open(path, 'rb').read())) if t]
    keys = cp.make_keys()
    s2c, stimes = tcp_stream(packets, port, 's2c')
    sts = ts_lookup(stimes)
    events, pos = [], 0
    while pos < len(s2c):
        n = cp.server_length(s2c[pos:], keys)
        if n is None or n < 6 or pos + n > len(s2c): pos += 1; continue
        plain = cp.decode_server_packet(s2c[pos:pos+n], keys)
        ext = struct.unpack_from('<H', plain)[0] == 0xc8f3
        events.append((sts(pos), 'S2C', struct.unpack_from('<H', plain, 6 if ext else 4)[0], plain)); pos += n
    first = next(p for t, d, op, p in events if op == 140)
    xor_key, auth_key, conn, index = struct.unpack_from('<IIHH', first, 6)
    data, ctimes = tcp_stream(packets, port, 'c2s')
    cts = ts_lookup(ctimes)
    w = struct.unpack_from('<I', data, 0)[0]
    start_idx = next(i for i, k in enumerate(keys) if (w ^ k) & 0xffff == 0xb7e2 and 10 <= ((w ^ k) >> 16) <= 64)
    pos, mul, table, header_xor, step, count = 0, 1, keys, keys[start_idx], 0, 0
    while pos + 4 <= len(data):
        cipher = data[pos:]
        header = struct.unpack_from('<I', cipher, 0)[0] ^ header_xor
        if header & 0xffff != 0xb7e2: raise ValueError('C2S header mismatch at %d' % pos)
        n = header >> 16
        if n < 10 or pos + n > len(data): break
        frame = cipher[:n]; out = bytearray(frame)
        struct.pack_into('<I', out, 0, (n << 16) | 0xb7e2); out[4:8] = b'\0' * 4
        key = table[(struct.unpack_from('<I', frame, 0)[0] & 0x3fff) * mul]
        for p in range(8, n, 4):
            chunk = frame[p:p+4]; word = int.from_bytes(chunk, 'little')
            out[p:p+len(chunk)] = (word ^ key).to_bytes(4, 'little')[:len(chunk)]
            key = table[(word & 0x3fff) * mul]
        events.append((cts(pos), 'C2S', struct.unpack_from('<H', out, 8)[0], bytes(out)))
        pos += n; count += 1
        if count == 1: table = keys + cp.make_keys(xor_key); step = (index - 1) & 0x3fff; mul = 2
        else: step = (step + 1) & 0x3fff
        header_xor = table[step * mul]
    events.sort(key=lambda e: e[0])
    return events

if __name__ == '__main__':
    path, port = sys.argv[1], int(sys.argv[2])
    want = set(int(x) for x in sys.argv[3].split(',')) if len(sys.argv) > 3 and sys.argv[3] not in ('', '--all') else None
    show_all = '--all' in sys.argv
    ev = decode(path, port)
    t0 = ev[0][0]
    for t, d, op, b in ev:
        if want is not None and op not in want: continue
        if want is None and not show_all and op in NOISE: continue
        print('%8.3f %s op=%d len=%d %s' % (t - t0, d, op, len(b), b[:96].hex()))
