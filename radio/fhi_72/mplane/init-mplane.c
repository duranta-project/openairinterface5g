/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "init-mplane.h"
#include "radio/fhi_72/oran-params.h"
#include "get-mplane.h"
#include "subscribe-mplane.h"
#include "config-mplane.h"
#include "xml/get-xml.h"
#include "yang/get-yang.h"
#include "yang/create-yang-config.h"
#include "common/utils/threadPool/pthread_utils.h"

#include <libyang/libyang.h>
#include <nc_client.h>

static void lnc2_print_clb(NC_VERB_LEVEL level, const char *msg)
{
  switch (level) {
    case NC_VERB_ERROR:
      MP_LOG_I("[LIBNETCONF2] ERROR: %s.\n", msg);
      break;
    case NC_VERB_WARNING:
      MP_LOG_I("[LIBNETCONF2] WARNING: %s.\n", msg);
      break;
    case NC_VERB_VERBOSE:
      MP_LOG_I("[LIBNETCONF2] VERBOSE: %s.\n", msg);
      break;
    case NC_VERB_DEBUG:
    case NC_VERB_DEBUG_LOWLVL:
      MP_LOG_I("[LIBNETCONF2] DEBUG: %s.\n", msg);
      break;
    default:
      assert(false && "[LIBNETCONF2] Unknown log level.");
  }
}

static void ly_print_clb(LY_LOG_LEVEL level, const char *msg, const char *path)
{
  switch (level) {
    case LY_LLERR:
      MP_LOG_I("[LIBYANG] ERROR: %s (path: %s).\n", msg, path);
      break;
    case LY_LLWRN:
      MP_LOG_I("[LIBYANG] WARNING: %s (path: %s).\n", msg, path);
      break;
    case LY_LLVRB:
      MP_LOG_I("[LIBYANG] VERBOSE: %s (path: %s).\n", msg, path);
      break;
    case LY_LLDBG:
      MP_LOG_I("[LIBYANG] DEBUG: %s (path: %s).\n", msg, path);
      break;
    default:
      assert(false && "[LIBYANG] Unknown log level.");
  }
}

// deadlines of wait_ru_notif() must not move with the wall clock
static void cond_init_monotonic(pthread_cond_t *cond)
{
  pthread_condattr_t attr;
  int ret = pthread_condattr_init(&attr);
  AssertFatal(ret == 0, "ret=%d\n", ret);
  ret = pthread_condattr_setclock(&attr, CLOCK_MONOTONIC);
  AssertFatal(ret == 0, "ret=%d\n", ret);
  ret = pthread_cond_init(cond, &attr);
  AssertFatal(ret == 0, "ret=%d\n", ret);
  ret = pthread_condattr_destroy(&attr);
  AssertFatal(ret == 0, "ret=%d\n", ret);
}

bool init_mplane(ru_session_list_t *ru_session_list)
{
  paramdef_t fhip[] = ORAN_GLOBALPARAMS_DESC;
  int nump = sizeofArray(fhip);
  int ret = config_get(config_get_if(), fhip, nump, CONFIG_STRING_ORAN);
  if (ret <= 0) {
    MP_LOG_I("Problem reading section \"%s\".\n", CONFIG_STRING_ORAN);
    return false;
  }

  ru_session_list->du_key_pair = gpd(fhip, nump, ORAN_CONFIG_DU_KEYPAIR)->strlistptr;
  int num_keys = gpd(fhip, nump, ORAN_CONFIG_DU_KEYPAIR)->numelt;
  AssertError(num_keys == 2, return false, "[MPLANE] Expected {pub-key-path, priv-key-path}. Loaded {%s, %s}.\n", ru_session_list->du_key_pair[0], ru_session_list->du_key_pair[1]);

  char **ru_ip_addrs = gpd(fhip, nump, ORAN_CONFIG_RU_IP_ADDR)->strlistptr;
  int num_rus = gpd(fhip, nump, ORAN_CONFIG_RU_IP_ADDR)->numelt;
  char **ru_usernames = gpd(fhip, nump, ORAN_CONFIG_RU_USERNAME)->strlistptr;
  int num_ru_users = gpd(fhip, nump, ORAN_CONFIG_RU_USERNAME)->numelt;
  char **du_mac_addr = gpd(fhip, nump, ORAN_CONFIG_DU_ADDR)->strlistptr;
  int num_dus = gpd(fhip, nump, ORAN_CONFIG_DU_ADDR)->numelt;
  int32_t *vlan_tag = gpd(fhip, nump, ORAN_CONFIG_VLAN_TAG)->iptr;
  int num_vlan_tags = gpd(fhip, nump, ORAN_CONFIG_VLAN_TAG)->numelt;

  AssertError(num_rus == num_ru_users, return false, "[MPLANE] Number of RUs should be equal to the number of users, one for each.\n");
  AssertError(num_dus == num_vlan_tags, return false, "[MPLANE] Number of DU MAC addresses should be equal to the number of VLAN tags.\n");
 
  int num_cu_planes = num_dus / num_rus;

  ru_session_list->num_rus = num_rus;
  ru_session_list->ru_session = calloc(num_rus, sizeof(ru_session_t));
  for (size_t i = 0; i < num_rus; i++) {
    ru_session_t *ru_session = &ru_session_list->ru_session[i];
    ru_session->session = NULL;
    ru_session->ru_ip_add = calloc(strlen(ru_ip_addrs[i]) + 1, sizeof(char));
    memcpy(ru_session->ru_ip_add, ru_ip_addrs[i], strlen(ru_ip_addrs[i]) + 1);
    ru_session->username = calloc(strlen(ru_usernames[i]) + 1, sizeof(char));
    memcpy(ru_session->username, ru_usernames[i], strlen(ru_usernames[i]) + 1);
    mutexinit(ru_session->ru_notif.mutex);
    cond_init_monotonic(&ru_session->ru_notif.cond);

    // store DU MAC addresses and VLAN tags
    ru_session->ru_mplane_config.num_cu_planes = num_cu_planes;
    ru_session->ru_mplane_config.du_mac_addr = calloc_or_fail(num_cu_planes, sizeof(char*));
    ru_session->ru_mplane_config.vlan_tag = calloc_or_fail(num_cu_planes, sizeof(int32_t));
    for (int j = 0; j < num_cu_planes; j++) {
      const int idx = i*num_cu_planes+j;
      ru_session->ru_mplane_config.du_mac_addr[j] = calloc(1, strlen(du_mac_addr[idx]) + 1);
      memcpy(ru_session->ru_mplane_config.du_mac_addr[j], du_mac_addr[idx], strlen(du_mac_addr[idx]) + 1);
      ru_session->ru_mplane_config.vlan_tag[j] = vlan_tag[idx];
    }

    // get compression parameters from the config file, if any
    paramdef_t rup[] = ORAN_RU_DESC;
    int nru = sizeofArray(rup);
    int comp_type_idx = config_paramidx_fromname(rup, nru, ORAN_RU_COMP_HDR_TYPE);
    AssertError(comp_type_idx >= 0, return false, "[MPLANE] Index for %s config option not found!\n", ORAN_RU_COMP_HDR_TYPE);
    const paramdef_t *comp_type_pd = gpd(rup, nru, ORAN_RU_COMP_HDR_TYPE);
    ru_session->xran_mplane.comp_hdr_type = comp_type_pd->paramflags & PARAMFLAG_PARAMSET ? config_get_processedint(config_get_if(), &rup[comp_type_idx]) : 1; // 0 -> XRAN_COMP_HDR_TYPE_DYNAMIC, 1 -> XRAN_COMP_HDR_TYPE_STATIC
    const paramdef_t *iq_pd = gpd(rup, nru, ORAN_RU_CONFIG_IQWIDTH);
    ru_session->xran_mplane.iq_width = iq_pd->paramflags & PARAMFLAG_PARAMSET ? *iq_pd->u8ptr : 255; // 255 if nothing set via config file
    AssertError(ru_session->xran_mplane.iq_width <= 16 || ru_session->xran_mplane.iq_width == 255, return false, "[MPLANE] IQ bitwidth cannot be higher than 16.\n");
  }

  nc_client_init();
  int keypair_ret = nc_client_ssh_add_keypair(ru_session_list->du_key_pair[0], ru_session_list->du_key_pair[1]);
  AssertError(keypair_ret == 0, return false, "[MPLANE] Unable to add DU ssh key pair.\n");

  // logs for netconf2 and yang libraries
  nc_set_print_clb(lnc2_print_clb); 
  ly_set_log_clb(ly_print_clb, 1);

  return true;
}

static void init_ru_notif(ru_session_t *ru_session, const char* buffer)
{
  char *oper_state = get_ru_xml_node(buffer, "oper-state");
  ru_session->ru_notif.hardware.oper_state = (str_to_enum_oper(oper_state) != OPER_COUNT) ? str_to_enum_oper(oper_state) : ENABLED_OPER;

  char *admin_state = get_ru_xml_node(buffer, "admin-state");
  ru_session->ru_notif.hardware.admin_state = (str_to_enum_admin(admin_state) != ADMIN_COUNT) ? str_to_enum_admin(admin_state) : UNLOCKED_ADMIN;

  char *avail_state = get_ru_xml_node(buffer, "availability-state");
  ru_session->ru_notif.hardware.avail_state = (str_to_enum_avail(avail_state) != AVAIL_COUNT) ? str_to_enum_avail(avail_state) : NORMAL_AVAIL;

  char *ptp_state = get_ru_xml_node(buffer, "sync-state");
  ru_session->ru_notif.ptp_state = str_to_enum_ptp(ptp_state);
  MP_LOG_I("RU is in \"%s\" sync state.\n", ptp_state);

  free(oper_state);
  free(admin_state);
  free(avail_state);
  free(ptp_state);
}

static bool ru_state_ok(const ru_notif_t *notif, const void *arg)
{
  (void)arg;
  return notif->ptp_state == LOCKED_PTP && notif->hardware.oper_state == ENABLED_OPER && notif->hardware.admin_state == UNLOCKED_ADMIN
         && notif->hardware.avail_state == NORMAL_AVAIL;
}

typedef struct {
  carrier_state_e state;
  const ru_mplane_config_t *config;
} carriers_wait_t;

static bool notified_in_state(const carriers_notif_t *notified, char **names, const size_t num, const carrier_state_e state)
{
  for (size_t i = 0; i < num; i++) {
    const size_t j = find_notif_carrier(notified, names[i]);
    if (j == notified->num || notified->carrier[j].state != state)
      return false;
  }
  return true;
}

// all configured array carriers, not only the last one notified
static bool carriers_in_state(const ru_notif_t *notif, const void *arg)
{
  const carriers_wait_t *w = arg;
  return notified_in_state(&notif->rx_carriers, w->config->rx_carriers.name, w->config->num_rx_carriers, w->state)
         && notified_in_state(&notif->tx_carriers, w->config->tx_carriers.name, w->config->num_tx_carriers, w->state);
}

bool wait_carriers_state(ru_session_t *ru_session, const carrier_state_e state)
{
  MP_LOG_I("Waiting for array carriers of RU \"%s\" to be %s.\n", ru_session->ru_ip_add, state == READY_CARRIER ? "READY" : "DISABLED");
  const carriers_wait_t w = {.state = state, .config = &ru_session->ru_mplane_config};
  return wait_ru_notif(ru_session, carriers_in_state, &w);
}

bool manage_ru(ru_session_t *ru_session, const split7_config_t *s7cfg, const size_t num_rus)
{
  bool success = false;

  char *operational_ds = NULL;
  success = get_mplane(ru_session, &operational_ds);
  AssertError(success, return false, "[MPLANE] Unable to continue: could not get RU answer via get_mplane().\n");

  // init RU notifications
  init_ru_notif(ru_session, operational_ds);

  /* 1) as per M-plane spec, RU must be in supervised mode,
        where stream = NULL && filter = "/o-ran-supervision:supervision-notification";
     2) additionally, we want to subscribe to PTP state change,
        where stream = NULL && filter = "/o-ran-sync:synchronization-state-change";
    => since more than one subscription at the time within one session is not possible, we will subscribe to all notifications */
  const char *stream = "NETCONF";
  const char *filter = NULL;
  success = subscribe_mplane(ru_session, stream, filter, (void *)&ru_session->ru_notif);
  AssertError(success, return false, "[MPLANE] Unable to continue: could not get RU answer via subscribe_mplane().\n");

  // when subscribed to the supervision notification, the watchdog timer needs to be updated
  char *watchdog_answer = NULL;
  success = update_timer_mplane(ru_session, &watchdog_answer);
  AssertError(success, return false, "[MPLANE] Unable to update the watchdog timer. RU will do a reset after default supervision timer of (60+10)[s] expires.\n");
  MP_LOG_I("Watchdog timer answer: \n\t%s\n", watchdog_answer);

  // save RU info for xran
  success = get_config_for_xran(operational_ds, s7cfg->num_tx_bb / num_rus, s7cfg->num_rx_bb / num_rus, &ru_session->xran_mplane);
  AssertError(success, return false, "[MPLANE] Unable to retrieve required info for xran from RU \"%s\".\n", ru_session->ru_ip_add);

  // save the U-plane info
  success = get_uplane_info(operational_ds, &ru_session->ru_mplane_config);
  AssertError(success, return false, "[MPLANE] Unable to get U-plane info from RU operational datastore.\n");

  // Performance Management
  success = get_pm_object_list(operational_ds, &ru_session->pm_stats);
  AssertError(success, return false, "[MPLANE] Unable to retrieve performance measurement names from RU \"%s\".\n", ru_session->ru_ip_add);

  success = load_yang_models(ru_session, operational_ds);
  AssertError(success, return false, "[MPLANE] Unable to load yang models.\n");

  free(operational_ds);
  free(watchdog_answer);

  MP_LOG_I("Waiting for RU \"%s\" to be sync LOCKED, enabled, unlocked and NORMAL.\n", ru_session->ru_ip_add);
  success = wait_ru_notif(ru_session, ru_state_ok, NULL);
  AssertError(success, return false, "[MPLANE] RU \"%s\" not ready to be configured.\n", ru_session->ru_ip_add);

  success = get_running_u_plane_config(ru_session);
  AssertError(success, return false, "[MPLANE] Unable to get running U-plane configuration.\n");

  char *content = NULL;
  success = configure_ru_from_yang(ru_session, s7cfg, num_rus, &content);
  AssertError(success, return false, "[MPLANE] Unable to create content for <edit-config> RPC for start-up procedure.\n");

  // only states notified for the carriers of this configuration count
  mutexlock(ru_session->ru_notif.mutex);
  ru_session->ru_notif.rx_carriers.num = 0;
  ru_session->ru_notif.tx_carriers.num = 0;
  mutexunlock(ru_session->ru_notif.mutex);

  success = edit_val_commmit_rpc(ru_session, content, NC_RPC_EDIT_DFLTOP_MERGE);
  AssertError(success, return false, "[MPLANE] Unable to continue.\n");
  free(content);
  ru_session->carriers_active = true;
  ru_session->pm_active = ru_session->pm_stats.start_up_timing;

  ru_mplane_config_t *ru_config = &ru_session->ru_mplane_config;
  ru_config->num_tx_carriers = num_array_carriers(&ru_config->tx_carriers, s7cfg->num_tx_bb / num_rus);
  ru_config->num_rx_carriers = num_array_carriers(&ru_config->rx_carriers, s7cfg->num_rx_bb / num_rus);

  return true;
}

bool pm_conf(ru_session_t *ru_session, const char *active)
{
  char *content = get_pm_content(ru_session, active);

  clear_config_change(ru_session);
  bool success = edit_val_commmit_rpc(ru_session, content, NC_RPC_EDIT_DFLTOP_MERGE);
  free(content);
  AssertError(success, return false, "[MPLANE] Cannot continue.\n");
  ru_session->pm_active = strcmp(active, "true") == 0;

  MP_LOG_I("Waiting for RU \"%s\" to notify the PM configuration change.\n", ru_session->ru_ip_add);
  success = wait_ru_notif(ru_session, config_change_notified, NULL);
  AssertError(success, return false, "[MPLANE] RU \"%s\" did not notify the PM configuration change.\n", ru_session->ru_ip_add);

  return true;
}

bool set_carriers_active(ru_session_t *ru_session, const char *active)
{
  char *content = get_carriers_content(ru_session, active);
  AssertError(content != NULL, return false, "[MPLANE] Cannot create array carriers content.\n");

  MP_LOG_I("Setting array carriers of RU \"%s\" to %s.\n", ru_session->ru_ip_add, active);
  bool success = edit_val_commmit_rpc(ru_session, content, NC_RPC_EDIT_DFLTOP_MERGE);
  free(content);
  AssertError(success, return false, "[MPLANE] Cannot set array carriers of RU \"%s\" to %s.\n", ru_session->ru_ip_add, active);

  return true;
}
