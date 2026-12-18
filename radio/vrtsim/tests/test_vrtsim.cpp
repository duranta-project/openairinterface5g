/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "common_lib.h"
#include <gtest/gtest.h>
#include "common/config/config_userapi.h"
#include <thread>
#include <vector>
#include <string>
#include "../vrtsim_time.h"

configmodule_interface_t *uniqCfg = NULL;

extern "C" {
#include "common/config/config_userapi.h"
#include "openair1/SIMULATION/TOOLS/sim.h"
extern int device_init(openair0_device_t *device, openair0_config_t *openair0_cfg);
extern void vrtsim_produce_samples(openair0_device_t *device, size_t num_samples);
static softmodem_params_t softmodem_params;
softmodem_params_t *get_softmodem_params(void)
{
  return &softmodem_params;
}
}

struct VRTSIMTestCase {
  int server_tx;
  int server_rx;
  int client_tx;
  int client_rx;
  std::string ue_antennas;
  std::string rx_helper_cores = ""; // server RX helpers ("-1": not pinned); empty: none
};

class VRTSIMTest : public ::testing::TestWithParam<VRTSIMTestCase> {
 protected:
  configmodule_interface_t *cfg1 = nullptr;
  configmodule_interface_t *cfg2 = nullptr;
  openair0_device_t server_device = {0};
  openair0_device_t client_device = {0};
  openair0_config_t server_config = {0};
  openair0_config_t client_config = {0};
  std::string socket_path;
  std::string shm_name;

  void SetUp() override
  {
    const auto &param = GetParam();

    std::string unique_suffix = std::to_string(getpid()) + "_" + std::to_string(rand());
    socket_path = "/tmp/vrtsim_connection_" + unique_suffix;
    shm_name = "vrtsim_channel_" + unique_suffix;

    // Setup server
    std::vector<const char *> server_argv = {"--vrtsim.role",
                                             "server",
                                             "--vrtsim.disable-timing-thread",
                                             "1",
                                             "--vrtsim.connection_descriptor",
                                             socket_path.c_str(),
                                             "--vrtsim.shm_channel_name",
                                             shm_name.c_str(),
                                             "--vrtsim.ue_config.[0].antennas",
                                             param.ue_antennas.c_str()};
    if (!param.rx_helper_cores.empty()) {
      server_argv.push_back("--vrtsim.rx_helper_cores");
      server_argv.push_back(param.rx_helper_cores.c_str());
    }
    cfg1 = load_configmodule(server_argv.size(), (char **)server_argv.data(), CONFIG_ENABLECMDLINEONLY);
    uniqCfg = cfg1;
    server_config.tx_num_channels = param.server_tx;
    server_config.rx_num_channels = param.server_rx;
    server_config.sample_rate = 30.72e6;
    ASSERT_EQ(device_init(&server_device, &server_config), 0);
    ASSERT_EQ(server_device.trx_start_func(&server_device), 0);

    // Setup client
    std::vector<const char *> client_argv = {"--vrtsim.role",
                                             "client",
                                             "--vrtsim.connection_descriptor",
                                             socket_path.c_str(),
                                             "--vrtsim.shm_channel_name",
                                             shm_name.c_str()};
    cfg2 = load_configmodule(client_argv.size(), (char **)client_argv.data(), CONFIG_ENABLECMDLINEONLY);
    uniqCfg = cfg2;
    client_config.tx_num_channels = param.client_tx;
    client_config.rx_num_channels = param.client_rx;
    client_config.sample_rate = 30.72e6;
    ASSERT_EQ(device_init(&client_device, &client_config), 0);
    ASSERT_EQ(client_device.trx_start_func(&client_device), 0);
  }

  void TearDown() override
  {
    if (server_device.trx_end_func)
      server_device.trx_end_func(&server_device);
    if (client_device.trx_end_func)
      client_device.trx_end_func(&client_device);
    if (cfg1)
      end_configmodule(cfg1);
    if (cfg2)
      end_configmodule(cfg2);
    uniqCfg = nullptr;
  }
};

TEST_P(VRTSIMTest, TransparentChannel)
{
  const auto &param = GetParam();
  const int nsamps = 1024;

  // Prepare TX samples for client (UL)
  std::vector<std::vector<c16_t>> client_tx_samples(param.client_tx, std::vector<c16_t>(nsamps));
  std::vector<void *> client_tx_ptrs(param.client_tx);
  for (int a = 0; a < param.client_tx; a++) {
    for (int i = 0; i < nsamps; i++) {
      client_tx_samples[a][i] = {(int16_t)(i + a * 100), (int16_t) - (i + a * 100)};
    }
    client_tx_ptrs[a] = client_tx_samples[a].data();
  }

  // Prepare TX samples for server (DL)
  std::vector<std::vector<c16_t>> server_tx_samples(param.server_tx, std::vector<c16_t>(nsamps));
  std::vector<void *> server_tx_ptrs(param.server_tx);
  for (int a = 0; a < param.server_tx; a++) {
    for (int i = 0; i < nsamps; i++) {
      server_tx_samples[a][i] = {(int16_t)(i + a * 200), (int16_t)(i + a * 200 + 10)};
    }
    server_tx_ptrs[a] = server_tx_samples[a].data();
  }

  // Both sides write at timestamp 0
  ASSERT_EQ(client_device.trx_write_func(&client_device, 0, client_tx_ptrs.data(), nsamps, param.client_tx, 0), nsamps);
  ASSERT_EQ(server_device.trx_write_func(&server_device, 0, server_tx_ptrs.data(), nsamps, param.server_tx, 0), nsamps);

  // Server produces samples (advances time to nsamps)
  vrtsim_produce_samples(&server_device, nsamps);

  // Server reads from client (UL) at timestamp 0
  std::vector<std::vector<c16_t>> server_rx_samples(param.server_rx, std::vector<c16_t>(nsamps));
  std::vector<void *> server_rx_ptrs(param.server_rx);
  for (int a = 0; a < param.server_rx; a++)
    server_rx_ptrs[a] = server_rx_samples[a].data();

  openair0_timestamp_t rx_ts;
  ASSERT_EQ(server_device.trx_read_func(&server_device, &rx_ts, server_rx_ptrs.data(), nsamps, param.server_rx), nsamps);
  EXPECT_EQ(rx_ts, 0);

  // Verify UL mapping (Order mapping: min(client_tx, server_rx))
  int num_ul_mapped = std::min(param.client_tx, param.server_rx);
  for (int a = 0; a < num_ul_mapped; a++) {
    for (int i = 0; i < nsamps; i++) {
      EXPECT_EQ(server_rx_samples[a][i].r, client_tx_samples[a][i].r) << "UL Mismatch at index " << i << " antenna " << a;
      EXPECT_EQ(server_rx_samples[a][i].i, client_tx_samples[a][i].i) << "UL Mismatch at index " << i << " antenna " << a;
    }
  }

  // Client reads from server (DL) at timestamp 0
  std::vector<std::vector<c16_t>> client_rx_samples(param.client_rx, std::vector<c16_t>(nsamps));
  std::vector<void *> client_rx_ptrs(param.client_rx);
  for (int a = 0; a < param.client_rx; a++)
    client_rx_ptrs[a] = client_rx_samples[a].data();

  ASSERT_EQ(client_device.trx_read_func(&client_device, &rx_ts, client_rx_ptrs.data(), nsamps, param.client_rx), nsamps);
  EXPECT_EQ(rx_ts, 0);

  // Verify DL mapping (Order mapping: min(server_tx, client_rx))
  int num_dl_mapped = std::min(param.server_tx, param.client_rx);
  for (int a = 0; a < num_dl_mapped; a++) {
    for (int i = 0; i < nsamps; i++) {
      EXPECT_EQ(client_rx_samples[a][i].r, server_tx_samples[a][i].r) << "DL Mismatch at index " << i << " antenna " << a;
      EXPECT_EQ(client_rx_samples[a][i].i, server_tx_samples[a][i].i) << "DL Mismatch at index " << i << " antenna " << a;
    }
  }
}

INSTANTIATE_TEST_SUITE_P(AntennaVariations,
                         VRTSIMTest,
                         ::testing::Values(VRTSIMTestCase{2, 2, 1, 1, "1x1"},
                                           VRTSIMTestCase{8, 8, 1, 1, "1x1"},
                                           VRTSIMTestCase{8, 8, 2, 2, "2x2"},
                                           VRTSIMTestCase{1, 1, 2, 2, "2x2"},
                                           VRTSIMTestCase{8, 8, 4, 4, "4x4", "-1"},
                                           VRTSIMTestCase{8, 8, 4, 4, "4x4", "-1,-1,-1"},
                                           VRTSIMTestCase{8, 8, 1, 1, "1x1", "-1,-1,-1"}));

struct VRTSIMMultiTestCase {
  int server_tx;
  int server_rx;
  int num_ues;
  std::vector<std::string> ue_antennas;
  std::string rx_helper_cores = ""; // server RX helpers ("-1": not pinned); empty: none
};

class VRTSIMMultiUETest : public ::testing::TestWithParam<VRTSIMMultiTestCase> {
 protected:
  configmodule_interface_t *cfg_server = nullptr;
  std::vector<configmodule_interface_t *> cfg_clients;
  openair0_device_t server_device = {0};
  std::vector<openair0_device_t> client_devices;
  openair0_config_t server_config = {0};
  std::vector<openair0_config_t> client_configs;
  std::string socket_path;
  std::string shm_name;

  void SetUp() override
  {
    const auto &param = GetParam();

    std::string unique_suffix = std::to_string(getpid()) + "_" + std::to_string(rand());
    socket_path = "/tmp/vrtsim_connection_" + unique_suffix;
    shm_name = "vrtsim_channel_" + unique_suffix;

    // Setup server
    std::vector<std::string> server_args_store = {"test_vrtsim",
                                                  "--vrtsim.role",
                                                  "server",
                                                  "--vrtsim.disable-timing-thread",
                                                  "1",
                                                  "--vrtsim.connection_descriptor",
                                                  socket_path,
                                                  "--vrtsim.shm_channel_name",
                                                  shm_name,
                                                  "--vrtsim.num_ues",
                                                  std::to_string(param.num_ues)};
    for (int i = 0; i < param.num_ues; i++) {
      server_args_store.push_back("--vrtsim.ue_config.[" + std::to_string(i) + "].antennas");
      server_args_store.push_back(param.ue_antennas[i]);
    }
    if (!param.rx_helper_cores.empty()) {
      server_args_store.push_back("--vrtsim.rx_helper_cores");
      server_args_store.push_back(param.rx_helper_cores);
    }

    std::vector<const char *> server_argv;
    for (const auto &arg : server_args_store) {
      server_argv.push_back(arg.c_str());
    }

    cfg_server = load_configmodule(server_argv.size(), (char **)server_argv.data(), CONFIG_ENABLECMDLINEONLY);
    uniqCfg = cfg_server;
    server_config.tx_num_channels = param.server_tx;
    server_config.rx_num_channels = param.server_rx;
    server_config.sample_rate = 30.72e6;
    ASSERT_EQ(device_init(&server_device, &server_config), 0);
    ASSERT_EQ(server_device.trx_start_func(&server_device), 0);

    // Setup clients
    client_devices.resize(param.num_ues);
    client_configs.resize(param.num_ues);
    cfg_clients.resize(param.num_ues);

    for (int i = 0; i < param.num_ues; i++) {
      std::vector<std::string> client_args_store = {"test_vrtsim",
                                                    "--vrtsim.role",
                                                    "client",
                                                    "--vrtsim.connection_descriptor",
                                                    socket_path,
                                                    "--vrtsim.shm_channel_name",
                                                    shm_name,
                                                    "--vrtsim.ue_id",
                                                    std::to_string(i)};
      std::vector<const char *> client_argv;
      for (const auto &arg : client_args_store) {
        client_argv.push_back(arg.c_str());
      }
      cfg_clients[i] = load_configmodule(client_argv.size(), (char **)client_argv.data(), CONFIG_ENABLECMDLINEONLY);
      uniqCfg = cfg_clients[i];

      int client_tx = 0, client_rx = 0;
      sscanf(param.ue_antennas[i].c_str(), "%dx%d", &client_tx, &client_rx);

      client_configs[i].tx_num_channels = client_tx;
      client_configs[i].rx_num_channels = client_rx;
      client_configs[i].sample_rate = 30.72e6;
      ASSERT_EQ(device_init(&client_devices[i], &client_configs[i]), 0);
      ASSERT_EQ(client_devices[i].trx_start_func(&client_devices[i]), 0);
    }
  }

  void TearDown() override
  {
    for (auto &client_device : client_devices) {
      if (client_device.trx_end_func) {
        client_device.trx_end_func(&client_device);
      }
    }
    if (server_device.trx_end_func) {
      server_device.trx_end_func(&server_device);
    }
    for (auto *cfg : cfg_clients) {
      if (cfg) {
        end_configmodule(cfg);
      }
    }
    if (cfg_server) {
      end_configmodule(cfg_server);
    }
    uniqCfg = nullptr;
  }
};

TEST_P(VRTSIMMultiUETest, TransparentChannel)
{
  const auto &param = GetParam();
  const int nsamps = 1024;

  // Prepare TX samples for each client (UL)
  std::vector<std::vector<std::vector<c16_t>>> client_tx_samples(param.num_ues);
  std::vector<std::vector<void *>> client_tx_ptrs(param.num_ues);
  for (int u = 0; u < param.num_ues; u++) {
    int client_tx = 0, client_rx = 0;
    sscanf(param.ue_antennas[u].c_str(), "%dx%d", &client_tx, &client_rx);

    client_tx_samples[u].resize(client_tx, std::vector<c16_t>(nsamps));
    client_tx_ptrs[u].resize(client_tx);
    for (int a = 0; a < client_tx; a++) {
      for (int i = 0; i < nsamps; i++) {
        client_tx_samples[u][a][i] = {(int16_t)(i + u * 1000 + a * 100), (int16_t) - (i + u * 1000 + a * 100)};
      }
      client_tx_ptrs[u][a] = client_tx_samples[u][a].data();
    }
  }

  // Prepare TX samples for server (DL)
  std::vector<std::vector<c16_t>> server_tx_samples(param.server_tx, std::vector<c16_t>(nsamps));
  std::vector<void *> server_tx_ptrs(param.server_tx);
  for (int a = 0; a < param.server_tx; a++) {
    for (int i = 0; i < nsamps; i++) {
      server_tx_samples[a][i] = {(int16_t)(i + a * 200), (int16_t)(i + a * 200 + 10)};
    }
    server_tx_ptrs[a] = server_tx_samples[a].data();
  }

  // All clients write at timestamp 0
  for (int u = 0; u < param.num_ues; u++) {
    int client_tx = 0, client_rx = 0;
    sscanf(param.ue_antennas[u].c_str(), "%dx%d", &client_tx, &client_rx);
    ASSERT_EQ(client_devices[u].trx_write_func(&client_devices[u], 0, client_tx_ptrs[u].data(), nsamps, client_tx, 0), nsamps);
  }
  // Server writes at timestamp 0
  ASSERT_EQ(server_device.trx_write_func(&server_device, 0, server_tx_ptrs.data(), nsamps, param.server_tx, 0), nsamps);

  // Server produces samples
  vrtsim_produce_samples(&server_device, nsamps);

  // Server reads from clients (UL combined) at timestamp 0
  std::vector<std::vector<c16_t>> server_rx_samples(param.server_rx, std::vector<c16_t>(nsamps));
  std::vector<void *> server_rx_ptrs(param.server_rx);
  for (int a = 0; a < param.server_rx; a++) {
    server_rx_ptrs[a] = server_rx_samples[a].data();
  }

  openair0_timestamp_t rx_ts;
  ASSERT_EQ(server_device.trx_read_func(&server_device, &rx_ts, server_rx_ptrs.data(), nsamps, param.server_rx), nsamps);
  EXPECT_EQ(rx_ts, 0);

  // Verify UL combining (Order mapping)
  for (int aarx = 0; aarx < param.server_rx; aarx++) {
    for (int i = 0; i < nsamps; i++) {
      int32_t expected_r = 0;
      int32_t expected_i = 0;
      for (int u = 0; u < param.num_ues; u++) {
        int client_tx = 0, client_rx = 0;
        sscanf(param.ue_antennas[u].c_str(), "%dx%d", &client_tx, &client_rx);
        if (aarx < client_tx) {
          expected_r += client_tx_samples[u][aarx][i].r;
          expected_i += client_tx_samples[u][aarx][i].i;
        }
      }
      int16_t sat_r = (int16_t)((expected_r > 32767) ? 32767 : (expected_r < -32768) ? -32768 : expected_r);
      int16_t sat_i = (int16_t)((expected_i > 32767) ? 32767 : (expected_i < -32768) ? -32768 : expected_i);
      EXPECT_EQ(server_rx_samples[aarx][i].r, sat_r) << "UL Mismatch at sample " << i << " rx_ant " << aarx;
      EXPECT_EQ(server_rx_samples[aarx][i].i, sat_i) << "UL Mismatch at sample " << i << " rx_ant " << aarx;
    }
  }

  // Each client reads from server (DL) at timestamp 0
  for (int u = 0; u < param.num_ues; u++) {
    int client_tx = 0, client_rx = 0;
    sscanf(param.ue_antennas[u].c_str(), "%dx%d", &client_tx, &client_rx);

    std::vector<std::vector<c16_t>> client_rx_samples(client_rx, std::vector<c16_t>(nsamps));
    std::vector<void *> client_rx_ptrs(client_rx);
    for (int a = 0; a < client_rx; a++) {
      client_rx_ptrs[a] = client_rx_samples[a].data();
    }

    ASSERT_EQ(client_devices[u].trx_read_func(&client_devices[u], &rx_ts, client_rx_ptrs.data(), nsamps, client_rx), nsamps);
    EXPECT_EQ(rx_ts, 0);

    // Verify DL mapping for UE u
    int num_dl_mapped = std::min(param.server_tx, client_rx);
    for (int a = 0; a < num_dl_mapped; a++) {
      for (int i = 0; i < nsamps; i++) {
        EXPECT_EQ(client_rx_samples[a][i].r, server_tx_samples[a][i].r)
            << "DL Mismatch UE " << u << " ant " << a << " sample " << i;
        EXPECT_EQ(client_rx_samples[a][i].i, server_tx_samples[a][i].i)
            << "DL Mismatch UE " << u << " ant " << a << " sample " << i;
      }
    }
  }
}

INSTANTIATE_TEST_SUITE_P(MultiUEVariations,
                         VRTSIMMultiUETest,
                         ::testing::Values(VRTSIMMultiTestCase{2, 2, 2, {"2x2", "1x2"}},
                                           VRTSIMMultiTestCase{2, 2, 2, {"1x2", "1x2"}},
                                           VRTSIMMultiTestCase{2, 2, 2, {"2x2", "1x2"}, "-1"},
                                           VRTSIMMultiTestCase{4, 4, 3, {"4x4", "2x4", "1x4"}, "-1,-1,-1"},
                                           VRTSIMMultiTestCase{2, 2, 2, {"1x2", "1x2"}, "-1,-1,-1,-1,-1,-1,-1"},
                                           VRTSIMMultiTestCase{8, 8, 2, {"8x8", "8x8"}, "-1,-1,-1,-1,-1,-1,-1"},
                                           VRTSIMMultiTestCase{8, 8, 2, {"8x8", "4x8"}, "-1,-1,-1"},
                                           VRTSIMMultiTestCase{4, 4, 2, {"4x4", "4x4"}, "-1,-1,-1,-1,-1"}));

// The server read sleeps to samples_to_ts(n), so the wake must never be before sample n is due.
TEST(VRTSIMTime, WakeTimeCoversSample)
{
  const double rate = 30.72e6 * 0.37; // timescale != 1, sample period about 88 ns
  const struct timespec start = {1000, 999999990}; // first wake times carry into tv_sec
  const uint64_t one_hour = rate * 3600;
  for (uint64_t base : {(uint64_t)0, (uint64_t)1000000, one_hour}) {
    for (uint64_t n = base + 1; n < base + 200000; n++) {
      const struct timespec wake = samples_to_ts(rate, &start, n);
      const struct timespec prev = samples_to_ts(rate, &start, n - 1);
      ASSERT_GE(wake.tv_nsec, 0);
      ASSERT_LT(wake.tv_nsec, 1000000000);
      const int64_t wake_ns = (wake.tv_sec - start.tv_sec) * 1000000000LL + wake.tv_nsec - start.tv_nsec;
      const int64_t prev_ns = (prev.tv_sec - start.tv_sec) * 1000000000LL + prev.tv_nsec - start.tv_nsec;
      ASSERT_GE((long double)wake_ns, n * 1e9L / rate) << "n " << n;
      ASSERT_LT(prev_ns, wake_ns) << "n " << n;
    }
  }
  EXPECT_EQ(samples_to_ts(rate, &start, 1).tv_sec, 1001);
}

int main(int argc, char **argv)
{
  logInit();
  testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
