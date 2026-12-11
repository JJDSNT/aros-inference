# Keep the CPU proof as a static AROS executable using the production C API.
set_property(SOURCE "${ONNXRUNTIME_ROOT}/core/platform/posix/env_time.cc"
  APPEND PROPERTY COMPILE_DEFINITIONS PLATFORM_POSIX)
# The hosted ELF loader cannot apply GOTPCREL relocations in static programs.
set_target_properties(nsync_cpp PROPERTIES POSITION_INDEPENDENT_CODE OFF)
set(aros_ort_probe_source ort_port_probe.c)
if(AROS_ORT_PROFILE STREQUAL "jvscribe")
  set(aros_ort_probe_source jvscribe_ort_probe.c)
endif()
add_executable(ort-native-probe
  "${AROS_ORT_PROBE_DIR}/${aros_ort_probe_source}"
  "${AROS_ORT_PROBE_DIR}/ort_bound_run.c"
)
set_target_properties(ort-native-probe PROPERTIES LINKER_LANGUAGE CXX)
target_link_options(ort-native-probe PRIVATE "-Wl,--no-gc-sections")
target_include_directories(ort-native-probe PRIVATE
  "${REPO_ROOT}/include/onnxruntime/core/session")
# The AROS Env reports POSIX dynamic loading as unavailable.
set(aros_ort_external_libraries ${onnxruntime_EXTERNAL_LIBRARIES})
list(REMOVE_ITEM aros_ort_external_libraries dl)
target_link_libraries(ort-native-probe PRIVATE
  "-Wl,--start-group"
  onnxruntime_session onnxruntime_optimizer onnxruntime_providers
  onnxruntime_lora onnxruntime_framework onnxruntime_graph onnxruntime_util
  ${ONNXRUNTIME_MLAS_LIBS} onnxruntime_common onnxruntime_flatbuffers
  ${aros_ort_external_libraries}
  pthread
  "-Wl,--end-group"
)
