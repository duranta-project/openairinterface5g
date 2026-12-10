#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-CSSL-1.0
"""Write the fuzz seed corpora under corpus/<target>/ from the golden PDUs
of ../vectors, in the input format of each target (see the target sources).
--check exits 1 if the corpora differ from what would be written."""

import argparse
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
VECTORS = os.path.join(HERE, "..", "vectors")


def load(name):
    """[(fields, pdu)] of a golden file"""
    out = []
    fields = {}
    with open(os.path.join(VECTORS, name)) as f:
        for line in f:
            line = line.strip()
            if line.startswith("# fields:"):
                fields = dict(kv.split("=", 1) for kv in line[len("# fields:"):].split())
            elif line and not line.startswith("#"):
                out.append((fields, bytes.fromhex(line)))
                fields = {}
    return out


def records(config, pdus):
    """configuration byte, then each PDU preceded by its length byte"""
    out = bytes([config])
    for p in pdus:
        assert len(p) < 256
        out += bytes([len(p)]) + p
    return out


def by_chain(vectors):
    """PDUs grouped by their chain field, PDUs without one alone"""
    groups = []
    chains = {}
    for f, pdu in vectors:
        if "chain" not in f:
            groups.append((f, [pdu]))
        elif f["chain"] in chains:
            chains[f["chain"]][1].append(pdu)
        else:
            chains[f["chain"]] = (f, [pdu])
            groups.append(chains[f["chain"]])
    return groups


def corpora():
    c = {"fuzz_l2_mac_dl": {}, "fuzz_l2_rlc_um": {}, "fuzz_l2_rlc_am": {}, "fuzz_l2_pdcp": {}}
    for name in ("mac_dl.hex", "mac_dl_elcid.hex"):
        for i, (f, pdu) in enumerate(load(name)):
            c["fuzz_l2_mac_dl"][f"{name[:-4]}-{i:02d}"] = pdu
    for i, (f, pdus) in enumerate(by_chain(load("rlc_um.hex"))):
        c["fuzz_l2_rlc_um"][f"rlc_um-{i:02d}"] = records(1 if f["sn_len"] == "12" else 0, pdus)
    for i, (f, pdus) in enumerate(by_chain(load("rlc_am.hex"))):
        c["fuzz_l2_rlc_am"][f"rlc_am-{i:02d}"] = records(1 if f["sn_len"] == "18" else 0, pdus)
    for i, (f, pdu) in enumerate(load("rlc_status.hex")):
        # bit 1: SDUs transmitted before, bit 2: generate PDUs after each one
        c["fuzz_l2_rlc_am"][f"rlc_status-{i:02d}"] = records((1 if f["sn_len"] == "18" else 0) | 2 | 4, [pdu])
    for i, (f, pdu) in enumerate(load("pdcp.hex")):
        config = 3 if f["rb"] == "srb" else 1 if f["sn_len"] == "18" else 0
        c["fuzz_l2_pdcp"][f"pdcp-{i:02d}"] = records(config, [pdu])
        c["fuzz_l2_pdcp"][f"pdcp-{i:02d}-security"] = records(config | 4, [pdu])
    for i, (f, pdu) in enumerate(load("sdap.hex")):
        # DRB 12-bit SN 0 data PDU carrying the SDAP PDU
        c["fuzz_l2_pdcp"][f"sdap-{i:02d}"] = records(8, [b"\x80\x00" + pdu])
    return c


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--check", action="store_true")
    args = ap.parse_args()
    ok = True
    for target, files in corpora().items():
        d = os.path.join(HERE, "corpus", target)
        if args.check:
            have = set(os.listdir(d)) if os.path.isdir(d) else set()
            if have != set(files):
                print(f"{d}: files differ", file=sys.stderr)
                ok = False
            for name, data in files.items():
                p = os.path.join(d, name)
                if os.path.exists(p) and open(p, "rb").read() != data:
                    print(f"{p} differs", file=sys.stderr)
                    ok = False
            continue
        os.makedirs(d, exist_ok=True)
        for name in os.listdir(d):
            if name not in files:
                os.remove(os.path.join(d, name))
        for name, data in files.items():
            with open(os.path.join(d, name), "wb") as f:
                f.write(data)
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
