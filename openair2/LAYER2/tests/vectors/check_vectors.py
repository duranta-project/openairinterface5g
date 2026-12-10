#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-CSSL-1.0
"""Check the golden PDU files against Wireshark's NR dissectors.

Every PDU is wrapped in the UDP framing of the mac-nr, rlc-nr or pdcp-nr
heuristic dissector (SDAP PDUs inside a PDCP DRB data PDU with the SDAP
header flag), written to a pcap and dissected by tshark. Each field value of
the '# fields:' and '# part:' comments must appear in the dissection, and the
dissection must have no malformed packet or error-level expert item.
Needs tshark (Wireshark 4.x). Exits 1 on any mismatch.
"""

import argparse
import json
import os
import struct
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))


def load(path):
    """[(desc, fields, parts, pdu)] from a golden file"""
    out = []
    desc, fields, parts = "", {}, []
    with open(path) as f:
        for line in f:
            line = line.strip()
            if not line:
                continue
            if line.startswith("# fields:"):
                fields = kv(line[len("# fields:"):])
            elif line.startswith("# part:"):
                parts.append(kv(line[len("# part:"):]))
            elif line.startswith("#"):
                desc = line[1:].strip()
            else:
                out.append((desc, fields, parts, bytes.fromhex(line)))
                desc, fields, parts = "", {}, []
    return out


def kv(s):
    return dict(item.split("=", 1) for item in s.split())


# --- framing (packet-mac-nr.h, packet-rlc-nr.h, packet-pdcp-nr.h) ----------

def mac_frame(direction, pdu):
    # radioType FDD, direction, rntiType C-RNTI, RNTI tag 0x4601, payload tag
    return b"mac-nr" + bytes([1, 1 if direction == "dl" else 0, 3, 0x02, 0x46, 0x01, 0x01]) + pdu


def rlc_frame(mode, sn_len, pdu):
    # mode (UM 2, AM 4), SN length, direction DL, bearer DRB 1, payload tag
    return b"rlc-nr" + bytes([2 if mode == "um" else 4, sn_len, 0x02, 1, 0x04, 5, 0x05, 1, 0x01]) + pdu


def pdcp_frame(rb, sn_len, direction, pdu, sdap=0):
    # plane (signalling 1, user 2), SN length tag, direction tag, MAC-I tag
    # for SRBs, SDAP header tag for DRBs, payload tag
    plane = 1 if rb == "srb" else 2
    f = b"pdcp-nr" + bytes([plane, 0x02, sn_len, 0x03, 1 if direction == "dl" else 0])
    if rb == "srb":
        f += bytes([0x0F])
    if sdap:
        f += bytes([0x10, sdap])
    return f + bytes([0x01]) + pdu


def write_pcap(path, payloads):
    def ip_checksum(h):
        s = sum(struct.unpack("!10H", h))
        s = (s >> 16) + (s & 0xFFFF)
        s += s >> 16
        return ~s & 0xFFFF

    with open(path, "wb") as f:
        f.write(struct.pack("<IHHiIII", 0xA1B2C3D4, 2, 4, 0, 0, 65535, 101))  # LINKTYPE_RAW
        for i, p in enumerate(payloads):
            udp = struct.pack("!HHHH", 40000, 9999, 8 + len(p), 0) + p
            ip = bytearray(struct.pack("!BBHHHBBH4s4s", 0x45, 0, 20 + len(udp), 0, 0, 64, 17, 0,
                                       bytes([127, 0, 0, 1]), bytes([127, 0, 0, 1])))
            struct.pack_into("!H", ip, 10, ip_checksum(bytes(ip)))
            d = bytes(ip) + udp
            f.write(struct.pack("<IIII", i, 0, len(d), len(d)) + d)


TSHARK_OPTS = [
    "--enable-heuristic", "mac_nr_udp", "--enable-heuristic", "rlc_nr_udp", "--enable-heuristic", "pdcp_nr_udp",
    "-o", "mac-nr.attempt_to_dissect_srb_sdus:FALSE", "-o", "mac-nr.attempt_rrc_decode:FALSE",
    "-o", "rlc-nr.call_pdcp_for_srb:FALSE", "-o", "rlc-nr.reassemble_am_frames:FALSE",
    "-o", "rlc-nr.call_rrc_for_ccch:FALSE",
    "-o", "pdcp-nr.show_user_plane_as_ip:FALSE", "-o", "pdcp-nr.show_signalling_plane_as_rrc:FALSE",
    "-o", "pdcp-nr.verify_integrity:FALSE",
]


def dissect(payloads):
    """per packet: the tshark JSON layers as nested lists of (key, value)"""
    with tempfile.TemporaryDirectory() as d:
        pcap = os.path.join(d, "v.pcap")
        write_pcap(pcap, payloads)
        out = subprocess.run(["tshark", "-r", pcap, "-T", "json"] + TSHARK_OPTS,
                             check=True, capture_output=True, text=True).stdout
    return [p for p in json.loads(out, object_pairs_hook=lambda pairs: pairs)]


def layers(packet):
    for k, v in packet:
        if k == "_source":
            for k2, v2 in v:
                if k2 == "layers":
                    return v2
    raise ValueError("no layers")


def flatten(tree):
    out = []
    for k, v in tree:
        if isinstance(v, list):
            out += flatten(v)
        else:
            out.append((k, v))
    return out


def subtrees(tree, name):
    """subtrees called name, depth-first in order"""
    out = []
    for k, v in tree:
        if isinstance(v, list):
            if k == name:
                out.append(v)
            out += subtrees(v, name)
    return out


def same(expected, actual):
    if isinstance(expected, bytes):
        if actual.startswith("0x"):  # 32-bit MAC-I is an integer field
            return int(actual, 16) == int.from_bytes(expected, "big")
        return actual.replace(":", "").lower() == expected.hex()
    try:
        return int(actual, 0) == expected
    except ValueError:
        return False


def match_in_order(expected, pairs):
    """each (field, value) of expected found in pairs, in order; error or None"""
    i = 0
    for name, value in expected:
        while i < len(pairs) and not (pairs[i][0] == name and same(value, pairs[i][1])):
            i += 1
        if i == len(pairs):
            got = [v for k, v in pairs if k == name]
            return f"{name}={value.hex() if isinstance(value, bytes) else value} not found (dissected: {got})"
        i += 1
    return None


def problems(pairs):
    bad = [f"{k}={v}" for k, v in pairs if k == "_ws.malformed" or k.endswith("_ws.malformed")]
    bad += [v for k, v in pairs if k == "_ws.expert.message" and v and "Malformed" in v]
    sev = [v for k, v in pairs if k == "_ws.expert.severity"]
    if any(int(s) >= 0x00800000 for s in sev):  # PI_ERROR
        bad.append("error-level expert info: " + "; ".join(v for k, v in pairs if k == "_ws.expert.message"))
    return bad


def num(fields, k):
    return int(fields[k])


def hexval(fields, k):
    return bytes.fromhex(fields[k])


# --- expected dissection per file ------------------------------------------

def mac_expect(direction, part):
    ch = "dlsch" if direction == "dl" else "ulsch"
    e = [(f"mac-nr.{ch}.lcid", num(part, "lcid"))]
    if "elcid" in part:
        e.append(("mac-nr.dlsch.elcid-2oct", num(part, "elcid")))
    t = part["type"]
    if t == "sdu":
        e = [("mac-nr.subheader.f", num(part, "f"))] + e
        e += [("mac-nr.subheader.sdu-length", num(part, "l")), (f"mac-nr.{ch}.sdu", hexval(part, "data"))]
    elif t == "padding":
        if num(part, "n"):
            e.append(("mac-nr.padding", bytes(num(part, "n"))))
    elif "ta" in part:
        e += [("mac-nr.control.timing-advance.tag-id", num(part, "tag")),
              ("mac-nr.control.timing-advance.command", num(part, "ta"))]
    elif "id" in part:
        e.append(("mac-nr.control.ue-contention-resolution.identity", hexval(part, "id")))
    elif "ph" in part:
        e += [("mac-nr.control.se-phr.ph", num(part, "ph")), ("mac-nr.control.se-phr.pcmax_f_c", num(part, "pcmax"))]
    elif "crnti" in part:
        e.append(("mac-nr.control.crnti", num(part, "crnti")))
    elif "lcg" in part:
        e += [("mac-nr.control.bsr.short.lcg", num(part, "lcg")),
              (f"mac-nr.control.bsr.bs-lcg{num(part, 'lcg')}", num(part, "bs"))]
    elif "bitmap" in part:
        e.append(("mac-nr.subheader.sdu-length", num(part, "l")))
        bitmap = num(part, "bitmap")
        e += [(f"mac-nr.control.bsr.long.lcg{i}", (bitmap >> i) & 1) for i in range(7, -1, -1)]
        sizes = [tuple(map(int, s.split(":"))) for s in part["bs"].split(",")]
        if num(part, "lcid") == 60:
            e += [("mac-nr.control.bsr.trunc-bs", bs) for _, bs in sizes]
        else:
            e += [(f"mac-nr.control.bsr.bs-lcg{lcg}", bs) for lcg, bs in sizes]
    elif "data" in part:
        e.append((f"mac-nr.{ch}.sdu", hexval(part, "data")))
    return e


def check_mac(vectors):
    frames = [mac_frame(f["dir"], pdu) for _, f, _, pdu in vectors]
    errors = []
    for (desc, f, parts, _), packet in zip(vectors, dissect(frames)):
        lay = layers(packet)
        subs = subtrees(lay, "mac-nr.subheader_tree")
        err = None
        elcid = [i for i, p in enumerate(parts) if "elcid" in p]
        if elcid:
            # Wireshark takes a two-octet eLCID subheader as fixed size, without
            # L: only the subheaders up to its eLCID field can be compared
            i = elcid[0]
            err = match_in_order(sum((mac_expect(f["dir"], p) for p in parts[:i]), []) +
                                 mac_expect(f["dir"], {"type": "ce", "lcid": parts[i]["lcid"], "elcid": parts[i]["elcid"]}),
                                 flatten(lay))
            errors.append((desc, err, "partial: up to the eLCID field"))
            continue
        if len(subs) != len(parts):
            err = f"{len(subs)} subheaders dissected, {len(parts)} expected"
        for i, (part, sub) in enumerate(zip(parts, subs)):
            err = err or match_in_order(mac_expect(f["dir"], part), flatten(sub))
            if err:
                err = f"subPDU {i}: {err}"
                break
        err = err or "; ".join(problems(flatten(lay)))
        errors.append((desc, err, None))
    return errors


def rlc_expect(f, parts):
    m = "rlc-nr.um" if f["mode"] == "um" else "rlc-nr.am"
    if f.get("dc") == "0":
        e = [("rlc-nr.am.dc", 0), ("rlc-nr.am.cpt", 0), ("rlc-nr.am.ack-sn", num(f, "ack_sn")),
             ("rlc-nr.am.e1", 1 if parts else 0)]
        for i, p in enumerate(parts):
            e += [("rlc-nr.am.nack-sn", num(p, "nack_sn")), ("rlc-nr.am.e1", 1 if i + 1 < len(parts) else 0),
                  ("rlc-nr.am.e2", num(p, "e2")), ("rlc-nr.am.e3", num(p, "e3"))]
            if num(p, "e2"):
                e += [("rlc-nr.am.so-start", num(p, "so_start")), ("rlc-nr.am.so-end", num(p, "so_end"))]
            if num(p, "e3"):
                e.append(("rlc-nr.am.nack-range", num(p, "range")))
        return e
    e = []
    if f["mode"] == "am":
        e += [("rlc-nr.am.dc", 1), ("rlc-nr.am.p", num(f, "p"))]
    e.append((m + ".si", num(f, "si")))
    if "sn" in f:
        e.append((m + ".sn", num(f, "sn")))
    if "so" in f:
        e.append((m + ".so", num(f, "so")))
    e.append((m + ".data", hexval(f, "data")))
    return e


def check_rlc(vectors):
    frames = [rlc_frame(f["mode"], num(f, "sn_len"), pdu) for _, f, _, pdu in vectors]
    errors = []
    for (desc, f, parts, _), packet in zip(vectors, dissect(frames)):
        pairs = flatten(layers(packet))
        err = match_in_order(rlc_expect(f, parts), pairs) or "; ".join(problems(pairs))
        errors.append((desc, err, None))
    return errors


def check_pdcp(vectors):
    frames = [pdcp_frame(f["rb"], num(f, "sn_len"), "dl", pdu) for _, f, _, pdu in vectors]
    errors = []
    for (desc, f, parts, _), packet in zip(vectors, dissect(frames)):
        pairs = flatten(layers(packet))
        if f.get("dc") == "0":
            e = [("pdcp-nr.pdu-type", 0), ("pdcp-nr.control-pdu-type", 0), ("pdcp-nr.fmc", num(f, "fmc"))]
            if f["bitmap"]:
                e += [("pdcp-nr.bitmap.byte", b) for b in hexval(f, "bitmap")]
        elif f["rb"] == "drb":
            e = [("pdcp-nr.pdu-type", 1), ("pdcp-nr.seq-num", num(f, "sn")), ("pdcp-nr.user-data", hexval(f, "data"))]
        else:
            e = [("pdcp-nr.seq-num", num(f, "sn")), ("pdcp-nr.signalling-data", hexval(f, "data")),
                 ("pdcp-nr.mac", hexval(f, "mac_i"))]
        errors.append((desc, match_in_order(e, pairs) or "; ".join(problems(pairs)), None))
    return errors


def check_sdap(vectors):
    # PDCP DRB data PDU, 12-bit SN 0, carrying the SDAP PDU
    frames = [pdcp_frame("drb", 12, f["dir"], b"\x80\x00" + pdu, sdap=2 if f["dir"] == "dl" else 1)
              for _, f, _, pdu in vectors]
    errors = []
    for (desc, f, parts, _), packet in zip(vectors, dissect(frames)):
        pairs = flatten(layers(packet))
        if f["dir"] == "dl":
            e = [("sdap.rdi", num(f, "rdi")), ("sdap.rqi", num(f, "rqi")), ("sdap.qfi", num(f, "qfi"))]
        else:
            e = [("sdap.pdu-type", num(f, "dc")), ("sdap.reserved", num(f, "r")), ("sdap.qfi", num(f, "qfi"))]
        if f["data"]:
            e.append(("pdcp-nr.user-data", hexval(f, "data")))
        errors.append((desc, match_in_order(e, pairs) or "; ".join(problems(pairs)), None))
    return errors


CHECKS = {
    "mac_dl.hex": check_mac,
    "mac_dl_elcid.hex": check_mac,
    "mac_ul.hex": check_mac,
    "rlc_um.hex": check_rlc,
    "rlc_am.hex": check_rlc,
    "rlc_status.hex": check_rlc,
    "pdcp.hex": check_pdcp,
    "sdap.hex": check_sdap,
}


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--dir", default=HERE)
    ap.add_argument("-v", "--verbose", action="store_true")
    args = ap.parse_args()
    failed = 0
    total = 0
    partial = 0
    for name, check in CHECKS.items():
        for desc, err, note in check(load(os.path.join(args.dir, name))):
            total += 1
            if err:
                failed += 1
                print(f"FAIL {name}: {desc}: {err}")
            elif note:
                partial += 1
                print(f"ok   {name}: {desc} ({note})")
            elif args.verbose:
                print(f"ok   {name}: {desc}")
    print(f"{total - failed}/{total} PDUs match the Wireshark dissection ({partial} partially compared)")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
