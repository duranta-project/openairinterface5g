/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

/*
 * Intra-frequency neighbor search and measurement of the nrUE PHY (nr_ue_measurements.c), on SSBs of a serving cell
 * and two neighbors generated with the gNB TX functions: blind search, known PCIs and the per-cell measurement period.
 */

#include "gtest/gtest.h"
#include <cstdint>
#include <memory>
#include <vector>

#include "test_nr_neighbor_search_env.h"

namespace {

struct FrameDeleter {
  void operator()(neighbor_test_frame_t *f) const
  {
    neighbor_test_free_frame(f);
  }
};
struct UeDeleter {
  void operator()(neighbor_test_ue_t *ue) const
  {
    neighbor_test_free_ue(ue);
  }
};
using Frame = std::unique_ptr<neighbor_test_frame_t, FrameDeleter>;
using Ue = std::unique_ptr<neighbor_test_ue_t, UeDeleter>;

Frame frame_of(const std::vector<neighbor_test_cell_t> &cells)
{
  return Frame(neighbor_test_generate_frame(cells.data(), cells.size()));
}

Ue new_ue()
{
  return Ue(neighbor_test_new_ue());
}

constexpr uint64_t pcis(std::initializer_list<int> list)
{
  uint64_t bitmap = 0;
  for (int pci : list)
    bitmap |= 1ULL << pci;
  return bitmap;
}

// SSB indexes 0, 1 (slot 0) and 2 (slot 1) of case C, as three DUs with SSB bitmaps 1, 2 and 4
const neighbor_test_cell_t serving = {.pci = NEIGHBOR_TEST_SERVING_PCI, .ssb_index = 0, .gain_dB = 0, .delay = 0};
const neighbor_test_cell_t pci1 = {.pci = 1, .ssb_index = 1, .gain_dB = -3, .delay = 7};
const neighbor_test_cell_t pci2 = {.pci = 2, .ssb_index = 2, .gain_dB = -3, .delay = 13};

class NrNeighborSearch : public ::testing::Test {
 protected:
  static void SetUpTestSuite()
  {
    neighbor_test_init();
  }
  // Same noise whether a test runs alone (one process per test under ctest) or with the others
  void SetUp() override
  {
    neighbor_test_seed(1);
  }
};

// With the serving PCI excluded, SSS detection on the stronger serving PSS returns a false PCI: the search must move on
// to the neighbors' PSS peaks and find exactly PCIs 1 and 2
TEST_F(NrNeighborSearch, BlindSearchFindsNeighbors)
{
  Frame frame = frame_of({serving, pci1, pci2});
  Ue ue = new_ue();
  neighbor_test_add_neighbor(ue.get(), 0, -1);

  neighbor_test_blind_search(ue.get(), frame.get(), 0, 0);
  EXPECT_EQ(neighbor_test_found_pcis(ue.get()), pcis({1}));
  neighbor_test_blind_search(ue.get(), frame.get(), 0, 1);
  EXPECT_EQ(neighbor_test_found_pcis(ue.get()), pcis({1, 2}));
}

TEST_F(NrNeighborSearch, BlindSearchNoNeighbor)
{
  Frame frame = frame_of({serving});
  Ue ue = new_ue();
  neighbor_test_add_neighbor(ue.get(), 0, -1);

  neighbor_test_blind_search(ue.get(), frame.get(), 0, 0);
  neighbor_test_blind_search(ue.get(), frame.get(), 0, 1);
  EXPECT_EQ(neighbor_test_found_pcis(ue.get()), 0u);
}

// A known PCI is measured, and its PSS search window follows a timing drift within ±64 samples
TEST_F(NrNeighborSearch, KnownPciPresent)
{
  Ue ue = new_ue();
  neighbor_test_add_neighbor(ue.get(), 0, pci1.pci);

  Frame frame = frame_of({serving, pci1});
  neighbor_test_measure(ue.get(), frame.get(), 0, 0);
  const int rsrp = neighbor_test_reported_rsrp(pci1.pci);
  EXPECT_NE(rsrp, NEIGHBOR_TEST_NO_REPORT);
  EXPECT_NE(rsrp, INT32_MAX);
  neighbor_test_cell_state_t state = neighbor_test_cell_state(ue.get(), 0);
  EXPECT_TRUE(state.valid_meas);
  EXPECT_EQ(state.ssb_slot, 0);

  neighbor_test_cell_t drifted = pci1;
  drifted.delay += 40;
  frame = frame_of({serving, drifted});
  neighbor_test_measure(ue.get(), frame.get(), neighbor_test_meas_period_ms() / 10, 0);
  const int rsrp_drifted = neighbor_test_reported_rsrp(pci1.pci);
  ASSERT_NE(rsrp_drifted, NEIGHBOR_TEST_NO_REPORT);
  EXPECT_NE(rsrp_drifted, INT32_MAX);
  EXPECT_NEAR(rsrp_drifted, rsrp, 1);
  EXPECT_EQ(neighbor_test_cell_state(ue.get(), 0).consec_fail, 0);
}

// Known PCIs that are not on the air, e.g. a neighbor DU not started yet: their PSS and SSS still match on the SSBs of
// the other cells. Checked at two received levels, as the rejection must not depend on the absolute DM-RS metric.
TEST_F(NrNeighborSearch, KnownPciAbsent)
{
  for (double level_dB : {0.0, 24.0}) {
    neighbor_test_cell_t cells[] = {serving, pci1};
    for (neighbor_test_cell_t &c : cells)
      c.gain_dB += level_dB;
    Frame frame = frame_of({cells[0], cells[1]});
    for (int pci : {2, 5}) {
      for (int slot = 0; slot < 2; slot++) {
        SCOPED_TRACE(testing::Message() << "level " << level_dB << " dB, PCI " << pci << ", slot " << slot);
        Ue ue = new_ue();
        neighbor_test_add_neighbor(ue.get(), 0, pci);
        neighbor_test_measure(ue.get(), frame.get(), 0, slot);
        EXPECT_EQ(neighbor_test_reported_rsrp(pci), NEIGHBOR_TEST_NO_REPORT);
        EXPECT_FALSE(neighbor_test_cell_state(ue.get(), 0).valid_meas);
      }
    }
  }
}

TEST_F(NrNeighborSearch, MeasPeriodPerCell)
{
  const int spf = neighbor_test_slots_per_frame();
  const int period_frames = neighbor_test_meas_period_ms() / 10;
  {
    Ue ue = new_ue();
    neighbor_test_add_neighbor(ue.get(), 0, 1);
    neighbor_test_add_neighbor(ue.get(), 1, 2);
    neighbor_test_set_measured(ue.get(), 0, 0, -1);
    neighbor_test_set_measured(ue.get(), 1, 1, -1);

    // Each neighbor is due in its own SSB slot only, and its period does not delay the other one
    EXPECT_TRUE(neighbor_test_meas_due(ue.get(), 0, 0, 0));
    EXPECT_FALSE(neighbor_test_meas_due(ue.get(), 0, 0, 1));
    neighbor_test_set_measured(ue.get(), 0, 0, 0 * spf + 0);
    EXPECT_TRUE(neighbor_test_meas_due(ue.get(), 1, 0, 1));
    neighbor_test_set_measured(ue.get(), 1, 1, 0 * spf + 1);
    EXPECT_FALSE(neighbor_test_meas_due(ue.get(), 0, period_frames - 1, 0));
    EXPECT_TRUE(neighbor_test_meas_due(ue.get(), 0, period_frames, 0));
    EXPECT_TRUE(neighbor_test_meas_due(ue.get(), 1, period_frames, 1));

    // Across the frame number wrap-around
    neighbor_test_set_measured(ue.get(), 0, 0, (1024 - period_frames / 2) * spf);
    EXPECT_FALSE(neighbor_test_meas_due(ue.get(), 0, period_frames / 2 - 1, 0));
    EXPECT_TRUE(neighbor_test_meas_due(ue.get(), 0, period_frames / 2, 0));

    // Neither the serving PCI nor an unknown one is measured
    neighbor_test_add_neighbor(ue.get(), 2, NEIGHBOR_TEST_SERVING_PCI);
    neighbor_test_add_neighbor(ue.get(), 3, -1);
    EXPECT_FALSE(neighbor_test_meas_due(ue.get(), 2, 0, 0));
    EXPECT_FALSE(neighbor_test_meas_due(ue.get(), 3, 0, 0));
  }

  // A candidate not yet validated that fails, here in a slot without its SSB, is retried before a whole period
  Frame frame = frame_of({serving, pci2});
  Ue ue = new_ue();
  neighbor_test_add_neighbor(ue.get(), 0, pci2.pci);
  neighbor_test_measure(ue.get(), frame.get(), 0, 0);
  EXPECT_EQ(neighbor_test_reported_rsrp(pci2.pci), NEIGHBOR_TEST_NO_REPORT);
  EXPECT_TRUE(neighbor_test_meas_due(ue.get(), 0, 0, 1));
  neighbor_test_measure(ue.get(), frame.get(), 0, 1);
  EXPECT_NE(neighbor_test_reported_rsrp(pci2.pci), NEIGHBOR_TEST_NO_REPORT);
  EXPECT_EQ(neighbor_test_cell_state(ue.get(), 0).ssb_slot, 1);
}

} // namespace

int main(int argc, char **argv)
{
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
