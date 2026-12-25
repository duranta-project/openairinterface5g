# SPDX-License-Identifier: LicenseRef-CSSL-1.0

# nr_schedsim: closed-loop functional test of the gNB MAC scheduler, see README.md.
add_executable(nr_schedsim
  schedsim.c
  phy.c
  model.c
  observe.c
  invariants.c
  results.c
  metrics.c
  scenarios.c
  ${OPENAIR_DIR}/tests/common/nr_mac_test_setup.c
)
# No PHY: SIMU builds the cell configuration (fill_scc_sim()), SCHED_NR_LIB has
# set_tdd_config_nr(), which the MAC calls to build the PHY configuration.
target_link_libraries(nr_schedsim PRIVATE
  -Wl,--start-group UTIL SIMU SCHED_NR_LIB MAC_NR_COMMON CONFIG_LIB L2_NR -Wl,--end-group
  m pthread ${T_LIB} ITTI dl physim_common time_management_core softmodem_common
  asn1_nr_rrc_hdrs asn1_lte_rrc_hdrs
)

if(ENABLE_TESTS)
  add_dependencies(tests nr_schedsim)
  foreach(scenario steady_hi steady_mid step_drop step_rise first_tx_loss
                 ul_step_drop ul_first_tx_loss ul_power_limited ul_sr
                 cell_edge multi_ue_pf bidir_vs_unidir many_ue_mimo)
    add_test(NAME nr_schedsim_${scenario} COMMAND nr_schedsim -s ${scenario})
  endforeach()
endif()
