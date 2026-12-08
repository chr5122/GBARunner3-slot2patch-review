#!/usr/bin/env python3
"""
Copyright (c) 2026 chr5122
GBARunner3 Online UDP Relay Server (MAX_ROOMS=30, rate-limited, NAT-deduped)
Original project: https://github.com/chr5122/GBARunner3-slot2patch-review
Zero external dependencies (Python 3 stdlib only).
"""
import argparse, socket, struct, time

MAGIC, VERSION = b"G3", 1
HDR_FMT = "<2sBBIHH"
HDR_LEN = struct.calcsize(HDR_FMT)
MSG_ECHO_REQ, MSG_ECHO_ACK, MSG_DATA, MSG_PING, MSG_PONG = 1, 2, 3, 4, 5
PEER_TIMEOUT, MAX_PEERS, MAX_ROOMS, MAX_PKT = 30.0, 4, 30, 540
MAX_PPS, MAX_TOTAL_PPS = 1000, 5000


def run_server(host: str, port: int, verbose: bool) -> None:
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    sock.bind((host, port))
    sock.settimeout(5.0)
    print(
        f"[gbr3-relay] UDP {host}:{port} ready "
        f"(max_rooms={MAX_ROOMS}, max_peers={MAX_PEERS}, max_pps={MAX_PPS}, max_total_pps={MAX_TOTAL_PPS})",
        flush=True,
    )
    rooms, rates, last_gc = {}, {}, time.monotonic()
    total_win_t, total_cnt = last_gc, 0

    while True:
        now = time.monotonic()
        if now - last_gc >= 10.0:
            last_gc = now
            for rid in list(rooms.keys()):
                peers = rooms[rid]
                for a in [k for k, (_, ts) in peers.items() if now - ts > PEER_TIMEOUT]:
                    del peers[a]
                if not peers:
                    del rooms[rid]
            for ip in [k for k, (t, _) in rates.items() if now - t > 5.0]:
                del rates[ip]
        try:
            data, addr = sock.recvfrom(1500)
        except socket.timeout:
            continue
        except KeyboardInterrupt:
            break
        if len(data) < HDR_LEN or len(data) > MAX_PKT:
            continue

        if now - total_win_t >= 1.0:
            total_win_t, total_cnt = now, 0
        total_cnt += 1
        if total_cnt > MAX_TOTAL_PPS:
            continue

        ip = addr[0]
        win_t, cnt = rates.get(ip, (now, 0))
        if now - win_t >= 1.0:
            win_t, cnt = now, 0
        cnt += 1
        rates[ip] = (win_t, cnt)
        if cnt > MAX_PPS:
            continue

        magic, ver, mtype, room_id, cid, seq = struct.unpack_from(HDR_FMT, data, 0)
        if magic != MAGIC or ver != VERSION:
            continue
        if room_id not in rooms and len(rooms) >= MAX_ROOMS:
            continue
        peers = rooms.setdefault(room_id, {})
        for old_addr in [k for k, (old_cid, _) in peers.items() if old_cid == cid and k != addr]:
            del peers[old_addr]
        if addr not in peers and len(peers) >= MAX_PEERS:
            del peers[min(peers.items(), key=lambda kv: kv[1][1])[0]]
        peers[addr] = (cid, now)
        n = len(peers)

        if mtype == MSG_ECHO_REQ:
            sock.sendto(struct.pack(HDR_FMT, MAGIC, VERSION, MSG_ECHO_ACK, room_id, cid, seq) + bytes([n]) + data[HDR_LEN:], addr)
            if verbose:
                print(f"[echo] room={room_id} from={addr} peers={n}", flush=True)
        elif mtype == MSG_PING:
            sock.sendto(struct.pack(HDR_FMT, MAGIC, VERSION, MSG_PONG, room_id, cid, seq) + bytes([n]), addr)
        elif mtype == MSG_DATA:
            for p in list(peers.keys()):
                if p != addr:
                    sock.sendto(data, p)


def run_test(server_ip: str, port: int, room_id: int) -> None:
    s1 = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s2 = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s1.settimeout(3.0); s2.settimeout(3.0)
    t0 = time.monotonic()
    s1.sendto(struct.pack(HDR_FMT, MAGIC, VERSION, MSG_ECHO_REQ, room_id, 0x1111, 1) + b"HI", (server_ip, port))
    ack, _ = s1.recvfrom(1500)
    print(f"[test 1/2] ECHO OK RTT={(time.monotonic()-t0)*1000:.1f} ms peers={ack[HDR_LEN]}")
    s2.sendto(struct.pack(HDR_FMT, MAGIC, VERSION, MSG_PING, room_id, 0x2222, 1), (server_ip, port))
    s2.recvfrom(1500)
    t1 = time.monotonic()
    pkt = struct.pack(HDR_FMT, MAGIC, VERSION, MSG_DATA, room_id, 0x1111, 42) + b"GBR3_LINK_FRAME"
    s1.sendto(pkt, (server_ip, port))
    got, _ = s2.recvfrom(1500)
    assert got == pkt
    print(f"[test 2/2] RELAY OK RTT={(time.monotonic()-t1)*1000:.1f} ms")


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--host", default="0.0.0.0")
    ap.add_argument("--port", type=int, default=37373)
    ap.add_argument("-v", "--verbose", action="store_true")
    ap.add_argument("--test", metavar="SERVER_IP")
    ap.add_argument("--room", type=int, default=1234)
    a = ap.parse_args()
    if a.test:
        run_test(a.test, a.port, a.room)
    else:
        run_server(a.host, a.port, a.verbose)
