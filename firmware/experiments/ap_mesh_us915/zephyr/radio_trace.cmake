# Instrument only the AP relay bench. Keep the pinned SDK checkout pristine.
function(relay_trace_source relative anchor insertion)
  set(source "${SDK}/framework/morselib/src/driver/${relative}")
  file(READ "${source}" content)
  string(FIND "${content}" "${anchor}" offset)
  get_target_property(sources morselib SOURCES)
  if(offset EQUAL -1 OR NOT source IN_LIST sources)
    message(FATAL_ERROR "Relay trace: unsupported SDK source ${relative}")
  endif()
  string(REPLACE "${anchor}" "${insertion}" content "${content}")
  get_filename_component(name "${source}" NAME)
  get_filename_component(folder "${source}" DIRECTORY)
  set(copy "${CMAKE_CURRENT_BINARY_DIR}/relay_trace_${name}")
  file(WRITE "${copy}" "${content}")
  list(REMOVE_ITEM sources "${source}")
  set_property(TARGET morselib PROPERTY SOURCES "${sources};${copy}")
  target_include_directories(morselib PRIVATE "${folder}")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${source}")
endfunction()

# The transport collapses all CMD53 errors into MORSE_FAILED. Capture the
# original HAL status and response before it is lost. No packet data is logged.
relay_trace_source(transport/sdio_spi.c
  [=[    ret = mmhal_wlan_sdio_cmd(SDIO_CMD53, args->sdio_arg, NULL);
    if (ret != 0)
    {
        return ret;
    }

    if (args->transfer_length > 0)
    {
        ret = morse_cmd53_put_data(args);
    }]=]
  [=[    uint32_t response = 0xffffffff;
    ret = mmhal_wlan_sdio_cmd(SDIO_CMD53, args->sdio_arg, &response);
    const char *phase = "command";
    if (ret == 0 && args->transfer_length > 0)
    {
        phase = "data";
        ret = morse_cmd53_put_data(args);
    }
    if (ret != 0)
    {
        static unsigned failures;
        if (failures++ < 8)
            MMLOG_ERR("relay CMD53 write phase=%s arg=%08lx response=%08lx block=%u count=%lu hal_rc=%d\n",
                      phase, (unsigned long)args->sdio_arg, (unsigned long)response,
                      (unsigned)args->block_size, (unsigned long)args->transfer_length, ret);
    }]=])

relay_trace_source(morse_driver/mm8108/yaps-hw.c
  [=[    mmpkt_remove_from_start(view, sizeof(delim));]=]
  [=[    extern void relay_record_beacon(unsigned length, int status);
    if (tc_queue == MORSE_YAPS_BEACON_Q)
        relay_record_beacon(mmpkt_get_data_length(view), ret);
    if (ret != 0)
    {
        static unsigned failures;
        if (failures++ < 8)
            MMLOG_ERR("relay YAPS write q=%u len=%lu address=%08lx rc=%d\n",
                      (unsigned)tc_queue, (unsigned long)mmpkt_get_data_length(view),
                      (unsigned long)yaps->aux_data->yds_addr, ret);
    }
    mmpkt_remove_from_start(view, sizeof(delim));]=])

# Both calls execute on the Morse driver task. Preserve Beacon history even
# when the first observable fault is a chip STOP notification.
relay_trace_source(driver_task.c
  "                coredump_log_assert_info(driverd);"
  "                extern void relay_report_beacons(void);
                relay_report_beacons();
                coredump_log_assert_info(driverd);")
target_sources(morselib PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../src/relay_beacon_trace.c")
