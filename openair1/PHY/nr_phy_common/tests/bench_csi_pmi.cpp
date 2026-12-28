/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

// Time per call of nr_csi_pmi_type1_single_panel() on random channels, not part of ctest
#include <chrono>
#include <cstdio>
#include <random>
#include <vector>
#include "nr_csi_pmi.h"

int main()
{
  static const int configs[][2] =
      {{1, 1}, {2, 1}, {2, 2}, {4, 1}, {3, 2}, {6, 1}, {4, 2}, {8, 1}, {4, 3}, {6, 2}, {12, 1}, {4, 4}, {8, 2}, {16, 1}};
  uint64_t all_allowed[NR_CSI_SUBSET_WORDS];
  for (auto &w : all_allowed)
    w = UINT64_MAX;
  std::mt19937 rng(1);
  std::normal_distribution<double> g(0, 1000);
  printf("ports N1 N2  rank 1 [us]  rank 2 [us]\n");
  for (auto &cfg : configs) {
    const int n1 = cfg[0], n2 = cfg[1], ports = 2 * n1 * n2;
    // R = H^H H of 2 RX antennas
    std::vector<double> h(2 * 2 * ports);
    for (auto &x : h)
      x = g(rng);
    std::vector<c64_t> R(ports * ports);
    for (int i = 0; i < ports; i++)
      for (int j = 0; j < ports; j++) {
        double re = 0, im = 0;
        for (int r = 0; r < 2; r++) {
          const double *hi = &h[(r * ports + i) * 2], *hj = &h[(r * ports + j) * 2];
          re += hi[0] * hj[0] + hi[1] * hj[1];
          im += hi[0] * hj[1] - hi[1] * hj[0];
        }
        R[i * ports + j] = {(int64_t)re, (int64_t)im};
      }
    double us[2] = {};
    for (int rank = 1; rank <= 2; rank++) {
      nr_csi_pmi_t pmi;
      int sinr;
      if (!nr_csi_pmi_type1_single_panel(n1, n2, rank, R.data(), 1, 1000, all_allowed, &pmi, &sinr)) {
        us[rank - 1] = -1;
        continue;
      }
      const int calls = 200000 / (ports * ports) + 20;
      const auto t0 = std::chrono::steady_clock::now();
      for (int k = 0; k < calls; k++)
        nr_csi_pmi_type1_single_panel(n1, n2, rank, R.data(), 1, 1000, all_allowed, &pmi, &sinr);
      us[rank - 1] = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count() / calls;
    }
    printf("%5d %2d %2d  %11.2f  %11.2f\n", ports, n1, n2, us[0], us[1]);
  }
  return 0;
}
