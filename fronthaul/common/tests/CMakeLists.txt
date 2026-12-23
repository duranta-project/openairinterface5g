# SPDX-License-Identifier: LicenseRef-CSSL-1.0

set(DPDK_TEST_ARGS "--no-huge" "--iova-mode=va" "--no-pci")

add_executable(test_fh_timer test_fh_timer.c)
target_link_libraries(test_fh_timer PRIVATE fh_timer PkgConfig::dpdk)
add_dependencies(tests test_fh_timer)
add_test(NAME test_fh_timer COMMAND test_fh_timer ${DPDK_TEST_ARGS} "--file-prefix=test_fh_timer")
set_property(TEST test_fh_timer PROPERTY LABELS fronthaul)
set_property(TEST test_fh_timer PROPERTY RUN_SERIAL TRUE)

add_executable(test_fh_timer_jumps test_fh_timer_jumps.c)
target_link_libraries(test_fh_timer_jumps PRIVATE fh_timer PkgConfig::dpdk "-Wl,--wrap=clock_gettime")
add_dependencies(tests test_fh_timer_jumps)
add_test(NAME test_fh_timer_jumps COMMAND test_fh_timer_jumps ${DPDK_TEST_ARGS} "--file-prefix=test_fh_timer_jumps")
set_property(TEST test_fh_timer_jumps PROPERTY LABELS fronthaul)

add_executable(test_fh_timer_drift test_fh_timer_drift.c)
target_link_libraries(test_fh_timer_drift PRIVATE fh_timer PkgConfig::dpdk m)
add_dependencies(tests test_fh_timer_drift)
#add_test(NAME test_fh_timer_drift COMMAND test_fh_timer_drift ${DPDK_TEST_ARGS} "--file-prefix=test_fh_timer_drift")
#set_property(TEST test_fh_timer_drift PROPERTY LABELS fronthaul)

add_executable(test_fh_recv_drift test_fh_recv_drift.c)
target_link_libraries(test_fh_recv_drift PRIVATE fh_recv fh_timer PkgConfig::dpdk m)
add_dependencies(tests test_fh_recv_drift)
#add_test(NAME test_fh_recv_drift COMMAND test_fh_recv_drift ${DPDK_TEST_ARGS} "--file-prefix=test_fh_recv_drift" "--vdev=net_null0" "--vdev=net_null1")
#set_property(TEST test_fh_recv_drift PROPERTY LABELS fronthaul)

add_executable(test_fh_send test_fh_send.c)
target_link_libraries(test_fh_send PRIVATE fh_send PkgConfig::dpdk)
add_dependencies(tests test_fh_send)
add_test(NAME test_fh_send COMMAND test_fh_send ${DPDK_TEST_ARGS} "--file-prefix=test_fh_send" "--vdev=net_null0")
set_property(TEST test_fh_send PROPERTY LABELS fronthaul)

add_executable(test_fh_send_backlog test_fh_send_backlog.c)
target_link_libraries(test_fh_send_backlog PRIVATE fh_send PkgConfig::dpdk rte_net_ring)
add_dependencies(tests test_fh_send_backlog)
add_test(NAME test_fh_send_backlog COMMAND test_fh_send_backlog ${DPDK_TEST_ARGS} "--file-prefix=test_fh_send_backlog")
set_property(TEST test_fh_send_backlog PROPERTY LABELS fronthaul)

add_executable(test_fh_recv test_fh_recv.c)
target_link_libraries(test_fh_recv PRIVATE fh_recv PkgConfig::dpdk)
add_dependencies(tests test_fh_recv)
add_test(NAME test_fh_recv COMMAND test_fh_recv ${DPDK_TEST_ARGS} "--file-prefix=test_fh_recv" "--vdev=net_null0" "--vdev=net_null1")
set_property(TEST test_fh_recv PROPERTY LABELS fronthaul)

add_executable(test_fh_io test_fh_io.c)
target_link_libraries(test_fh_io PRIVATE fh_io UTIL PkgConfig::dpdk)
add_dependencies(tests test_fh_io)
add_test(NAME test_fh_io COMMAND test_fh_io ${DPDK_TEST_ARGS} "-m" "1024" "--file-prefix=test_fh_io" "--vdev=net_null0" "--vdev=net_null1")
set_property(TEST test_fh_io PROPERTY LABELS fronthaul)

add_executable(test_fh_symbol test_fh_symbol.c)
target_link_libraries(test_fh_symbol PRIVATE fh_common)
add_dependencies(tests test_fh_symbol)
add_test(NAME test_fh_symbol COMMAND test_fh_symbol)
set_property(TEST test_fh_symbol PROPERTY LABELS fronthaul)

add_executable(test_fh_compression test_fh_compression.c)
target_link_libraries(test_fh_compression PRIVATE fh_compression)
add_dependencies(tests test_fh_compression)
add_test(NAME test_fh_compression COMMAND test_fh_compression)
set_property(TEST test_fh_compression PROPERTY LABELS fronthaul)
