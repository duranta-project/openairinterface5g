<!-- SPDX-License-Identifier: CC-BY-4.0 -->

# L2 fuzz targets

libFuzzer targets for the L2 receive paths:

| Target | Code under test | Input |
|--------|-----------------|-------|
| `fuzz_l2_mac_dl` | UE MAC DL-SCH demultiplexing, `nr_ue_send_sdu()` (through `../ue_mac_dl`) | one transport block |
| `fuzz_l2_rlc_am` | RLC AM entity `recv_pdu()`, then timers and generated STATUS/retransmissions | configuration byte, PDUs |
| `fuzz_l2_rlc_um` | RLC UM entity `recv_pdu()`, then t-Reassembly | configuration byte, PDUs |
| `fuzz_l2_pdcp` | PDCP entity `recv_pdu()`: DRB AM/UM, SRB, with or without NEA2/NIA2, SDAP header | configuration byte, PDUs |

In the "configuration byte, PDUs" format every PDU is preceded by its length
byte; the meaning of the configuration bits is in each target's source.

`corpus/<target>/` holds the seed corpus, made from the golden PDUs of
`../vectors` by `make_corpus.py` (`--check`: ctest `l2_fuzz_corpus_up_to_date`).

With `ENABLE_TESTS=ON`, every target is also built as `<target>_replay`
(`replay_main.cpp`), which runs it once over each file of its corpus: ctest
`<target>_replay`, label `l2`, with any compiler.

The libFuzzer executables need clang and `-DENABLE_L2_FUZZ=ON`. For coverage
of the code under test, build it with `-fsanitize=fuzzer-no-link`:

```bash
mkdir build-fuzz && cd build-fuzz
CC=clang CXX=clang++ cmake .. -GNinja -DENABLE_TESTS=ON -DENABLE_L2_FUZZ=ON \
  -DSANITIZE_ADDRESS=ON -DSANITIZE_UNDEFINED=ON \
  -DCMAKE_C_FLAGS=-fsanitize=fuzzer-no-link -DCMAKE_CXX_FLAGS=-fsanitize=fuzzer-no-link
ninja fuzz_l2_rlc_am
mkdir -p corpus && ./openair2/LAYER2/tests/fuzz/fuzz_l2_rlc_am -max_total_time=60 \
  corpus ../openair2/LAYER2/tests/fuzz/corpus/fuzz_l2_rlc_am
```

New inputs go to the first directory (`corpus`); the checked-in seeds are
read only.

`crashes/<target>/` holds inputs that make OAI crash under ASan/UBSan (not
replayed by ctest):

- `fuzz_l2_pdcp/pdu-shorter-than-header`: `nr_pdcp_entity_recv_pdu()` reads
  the SN octets before checking the PDU size (heap overflow read).
- `fuzz_l2_rlc_am/poll-retransmit-empty-wait-list`: t-PollRetransmit expires
  with an empty wait list after a STATUS PDU; `check_t_poll_retransmit()`
  dereferences `wait_list` (NULL).
