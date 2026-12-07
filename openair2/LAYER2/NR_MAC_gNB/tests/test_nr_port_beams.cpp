/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include <string>
#include <utility>
#include <vector>
#include "gtest/gtest.h"

#define MAX_TEST_BEAMS 64
#define MAX_TEST_PORTS 8
// nr_beam_channel_t
enum { SSB, PDCCH, PDSCH, PUCCH, PUSCH, NUM_CHANNELS };

extern "C" {
int parse_beam_lists(const char *ext,
                     const char *const *keys,
                     const char *const *values,
                     int n,
                     int pdsch_ports,
                     int pusch_ports,
                     int ids[NUM_CHANNELS][MAX_TEST_BEAMS * MAX_TEST_PORTS],
                     int cols[NUM_CHANNELS]);
void fill_beams(const int *ssb,
                int num_beams,
                int channel,
                const int *ids,
                int cols,
                bool to_ru,
                int beam,
                int num_ports,
                int *out);
bool test_channel_beams_fapi(bool per_channel, int *counts);
}

using Param = std::pair<const char *, const char *>;

struct ParsedBeams {
  int num_ssb;
  int cols[NUM_CHANNELS];
  std::vector<int> ids[NUM_CHANNELS];
};

// parse MACRLCs @p params from a ".conf" or ".yaml" file, with 4 PDSCH and 2 PUSCH ports
static ParsedBeams parse(const char *ext, const std::vector<Param> &params)
{
  std::vector<const char *> keys, values;
  for (const Param &p : params) {
    keys.push_back(p.first);
    values.push_back(p.second);
  }
  static int ids[NUM_CHANNELS][MAX_TEST_BEAMS * MAX_TEST_PORTS];
  ParsedBeams b;
  b.num_ssb = parse_beam_lists(ext, keys.data(), values.data(), keys.size(), 4, 2, ids, b.cols);
  for (int c = 0; c < NUM_CHANNELS; c++)
    b.ids[c] = std::vector<int>(ids[c], ids[c] + b.num_ssb * b.cols[c]);
  return b;
}

TEST(beam_lists, absent)
{
  for (const char *ext : {".conf", ".yaml"}) {
    const ParsedBeams b = parse(ext, {});
    EXPECT_EQ(b.num_ssb, 0) << ext;
    for (int c = 0; c < NUM_CHANNELS; c++)
      EXPECT_EQ(b.cols[c], 0) << ext << " channel " << c;
  }
}

// one beam ID per SSB, as a libconfig array or list, or a YAML sequence; no other channel list
TEST(beam_lists, ssb_beams_only)
{
  for (const auto &[ext, value] : {Param{".conf", "[1, 2]"}, Param{".conf", "(1, 2)"}, Param{".yaml", "[1, 2]"}}) {
    const ParsedBeams b = parse(ext, {{"ssb_beams", value}});
    EXPECT_EQ(b.num_ssb, 2) << value;
    EXPECT_EQ(b.cols[SSB], 1) << value;
    EXPECT_EQ(b.ids[SSB], (std::vector<int>{1, 2})) << value;
    for (int c = PDCCH; c < NUM_CHANNELS; c++)
      EXPECT_EQ(b.cols[c], 0) << value << " channel " << c;
  }
}

// libconfig: a list of arrays or of lists, YAML: a sequence of sequences
TEST(beam_lists, per_channel)
{
  const std::vector<std::pair<const char *, std::vector<Param>>> syntaxes = {
      {".conf",
       {{"ssb_beams", "(1, 6)"},
        {"pdcch_beams", "(1, 6)"},
        {"pdsch_beams", "((2, 3, 4, 5), (7, 8, 9, 10))"},
        {"pucch_beams", "(1, 6)"},
        {"pusch_beams", "((3, 4), (8, 9))"}}},
      {".conf",
       {{"ssb_beams", "[1, 6]"},
        {"pdcch_beams", "[1, 6]"},
        {"pdsch_beams", "([2, 3, 4, 5], [7, 8, 9, 10])"},
        {"pucch_beams", "[1, 6]"},
        {"pusch_beams", "([3, 4], [8, 9])"}}},
      {".yaml",
       {{"ssb_beams", "[1, 6]"},
        {"pdcch_beams", "[1, 6]"},
        {"pdsch_beams", "[[2, 3, 4, 5], [7, 8, 9, 10]]"},
        {"pucch_beams", "[1, 6]"},
        {"pusch_beams", "[[3, 4], [8, 9]]"}}},
  };
  for (const auto &[ext, params] : syntaxes) {
    const ParsedBeams b = parse(ext, params);
    ASSERT_EQ(b.num_ssb, 2) << ext;
    const int cols[NUM_CHANNELS] = {1, 1, 4, 1, 2};
    for (int c = 0; c < NUM_CHANNELS; c++)
      EXPECT_EQ(b.cols[c], cols[c]) << ext << " channel " << c;
    EXPECT_EQ(b.ids[SSB], (std::vector<int>{1, 6})) << ext;
    EXPECT_EQ(b.ids[PDCCH], (std::vector<int>{1, 6})) << ext;
    EXPECT_EQ(b.ids[PDSCH], (std::vector<int>{2, 3, 4, 5, 7, 8, 9, 10})) << ext;
    EXPECT_EQ(b.ids[PUCCH], (std::vector<int>{1, 6})) << ext;
    EXPECT_EQ(b.ids[PUSCH], (std::vector<int>{3, 4, 8, 9})) << ext;
  }
}

// a single beam ID is carried by every port
TEST(beam_lists, mixed)
{
  for (const auto &[ext, value] : {Param{".conf", "([2, 3, 4, 5], 9)"}, Param{".yaml", "[[2, 3, 4, 5], 9]"}}) {
    const ParsedBeams b = parse(ext, {{"ssb_beams", "[1, 6]"}, {"pdsch_beams", value}});
    EXPECT_EQ(b.cols[PDSCH], 4) << value;
    EXPECT_EQ(b.ids[PDSCH], (std::vector<int>{2, 3, 4, 5, 9, 9, 9, 9})) << value;
  }
}

TEST(beam_lists, same_spatial_beam_on_two_ssbs)
{
  const ParsedBeams b = parse(".conf", {{"ssb_beams", "[1, 1]"}, {"pdsch_beams", "([2, 3, 4, 5], [2, 3, 4, 5])"}});
  EXPECT_EQ(b.ids[SSB], (std::vector<int>{1, 1}));
  EXPECT_DEATH(parse(".conf", {{"ssb_beams", "[1, 1]"}, {"pdsch_beams", "([2, 3, 4, 5], [2, 3, 4, 6])"}}),
               "both on beam 1 but differ in pdsch_beams");
}

// SSB and PDCCH have a single port
TEST(beam_lists, list_for_single_port_channel)
{
  EXPECT_DEATH(parse(".conf", {{"ssb_beams", "([1, 3, 5, 7], [2, 4, 6, 8])"}}),
               "ssb_beams\\[0\\] has 4 beam IDs, expected 1");
  EXPECT_DEATH(parse(".yaml", {{"ssb_beams", "[1, 2]"}, {"pdcch_beams", "[[1, 3], 2]"}}),
               "pdcch_beams\\[0\\] has 2 beam IDs, expected 1");
}

// the logical antenna ports of the channel set the IDs per entry: one per PDSCH/PUSCH layer, or a single one
TEST(beam_lists, single_logical_antenna_port)
{
  std::vector<const char *> keys = {"ssb_beams", "pdsch_beams", "pusch_beams"};
  std::vector<const char *> values = {"[1, 6]", "(2, 7)", "([3], 8)"};
  static int ids[NUM_CHANNELS][MAX_TEST_BEAMS * MAX_TEST_PORTS];
  int cols[NUM_CHANNELS];
  ASSERT_EQ(parse_beam_lists(".conf", keys.data(), values.data(), keys.size(), 1, 1, ids, cols), 2);
  EXPECT_EQ(cols[PDSCH], 1);
  EXPECT_EQ(std::vector<int>(ids[PDSCH], ids[PDSCH] + 2), (std::vector<int>{2, 7}));
  EXPECT_EQ(cols[PUSCH], 1);
  EXPECT_EQ(std::vector<int>(ids[PUSCH], ids[PUSCH] + 2), (std::vector<int>{3, 8}));
  values[1] = "((2, 3, 4, 5), 7)";
  EXPECT_DEATH(parse_beam_lists(".conf", keys.data(), values.data(), keys.size(), 1, 1, ids, cols),
               "pdsch_beams\\[0\\] has 4 beam IDs, expected 1");
}

TEST(beam_lists, entries_per_ssb)
{
  EXPECT_DEATH(parse(".conf", {{"ssb_beams", "[1, 2]"}, {"pusch_beams", "([3, 4])"}}), "pusch_beams has 1 entries, ssb_beams has 2");
  EXPECT_DEATH(parse(".conf", {{"pdcch_beams", "[1, 2]"}}), "pdcch_beams has 2 entries, ssb_beams has 0");
}

TEST(beam_lists, wrong_number_of_beam_ids)
{
  EXPECT_DEATH(parse(".conf", {{"ssb_beams", "[1, 2]"}, {"pdsch_beams", "([2, 3, 4, 5], [7, 8])"}}),
               "pdsch_beams\\[1\\] has 2 beam ID");
  EXPECT_DEATH(parse(".yaml", {{"ssb_beams", "[1]"}, {"pusch_beams", "[[3, 4, 5]]"}}), "pusch_beams\\[0\\] has 3 beam ID");
}

TEST(beam_lists, beam_id_out_of_range)
{
  EXPECT_DEATH(parse(".conf", {{"ssb_beams", "[32768]"}}), "out of range");
  EXPECT_DEATH(parse(".yaml", {{"ssb_beams", "[1]"}, {"pdsch_beams", "[[1, -1, 5, 7]]"}}), "out of range");
}

TEST(beam_lists, not_a_beam_id)
{
  EXPECT_DEATH(parse(".yaml", {{"ssb_beams", "[1]"}, {"pdsch_beams", "[[1, x, 5, 7]]"}}), "neither a beam ID nor a list");
}

TEST(beam_lists, scalar_instead_of_list)
{
  EXPECT_DEATH(parse(".conf", {{"ssb_beams", "[1]"}, {"pdcch_beams", "11"}}), "pdcch_beams must be a list");
  EXPECT_DEATH(parse(".yaml", {{"ssb_beams", "[1]"}, {"pdcch_beams", "11"}}), "pdcch_beams must be a list");
}

static std::vector<int> fill(std::vector<int> ssb, int channel, std::vector<int> ids, int cols, bool to_ru, int beam, int num_ports)
{
  std::vector<int> out(num_ports);
  fill_beams(ssb.data(), ssb.size(), channel, ids.data(), cols, to_ru, beam, num_ports, out.data());
  return out;
}

TEST(fapi_beams, spatial_beam_id_on_every_port)
{
  // no beam list at all, e.g. DAS
  EXPECT_EQ(fill({}, PDSCH, {}, 0, true, 5, 3), (std::vector<int>{0x8005, 0x8005, 0x8005}));
  // digital beam table: MSB clear
  EXPECT_EQ(fill({}, PUSCH, {}, 0, false, 5, 2), (std::vector<int>{5, 5}));
  // 8 logical antenna ports, e.g. 8x8 PDSCH
  EXPECT_EQ(fill({}, PDSCH, {}, 0, false, 0, 8), std::vector<int>(8, 0));
  // no list for the channel
  EXPECT_EQ(fill({1, 2}, PUCCH, {}, 0, true, 2, 2), (std::vector<int>{0x8002, 0x8002}));
}

TEST(fapi_beams, channel_beam_ids)
{
  const std::vector<int> ssb = {1, 6};
  const std::vector<int> pdsch = {2, 3, 4, 5, 7, 8, 9, 10};
  EXPECT_EQ(fill(ssb, PDSCH, pdsch, 4, true, 6, 4), (std::vector<int>{0x8007, 0x8008, 0x8009, 0x800a}));
  // fewer ports, e.g. a 2-layer PDSCH
  EXPECT_EQ(fill(ssb, PDSCH, pdsch, 4, true, 1, 2), (std::vector<int>{0x8002, 0x8003}));
  EXPECT_EQ(fill(ssb, PDSCH, pdsch, 4, false, 6, 4), (std::vector<int>{7, 8, 9, 10}));
  // one beam ID per spatial beam, on every port
  EXPECT_EQ(fill(ssb, PUCCH, {11, 16}, 1, true, 6, 2), (std::vector<int>{0x8010, 0x8010}));
  EXPECT_EQ(fill(ssb, SSB, ssb, 1, true, 6, 1), (std::vector<int>{0x8006}));
}

TEST(fapi_beams, invalid)
{
  EXPECT_DEATH(fill({1, 6}, PDCCH, {11, 16}, 1, true, 9, 1), "PDCCH: beam 9 is not in ssb_beams");
  EXPECT_DEATH(fill({1}, PUSCH, {3, 4}, 2, true, 1, 4), "PUSCH: 4 ports requested, beams configured for 2");
  EXPECT_DEATH(fill({}, PDSCH, {}, 0, true, 1, 17), "FAPI carries at most 16 beam IDs");
}

// scheduled PDUs carry the beam IDs of their channel, or the SSB one without list
static void check_scheduler_beams(bool per_channel)
{
  const char *pdus[] = {"SSB", "DCI", "SIB1 PDSCH", "PRACH", "UE PDSCH"};
  int counts[sizeof(pdus) / sizeof(pdus[0])];
  ASSERT_TRUE(test_channel_beams_fapi(per_channel, counts));
  for (size_t i = 0; i < sizeof(pdus) / sizeof(pdus[0]); i++) {
    EXPECT_GT(counts[i], 0) << pdus[i];
    testing::Test::RecordProperty(pdus[i], counts[i]);
  }
}

TEST(fapi_beams, scheduler_per_channel_beam_ids)
{
  check_scheduler_beams(true);
}

TEST(fapi_beams, scheduler_ssb_beam_id_on_every_channel)
{
  check_scheduler_beams(false);
}
