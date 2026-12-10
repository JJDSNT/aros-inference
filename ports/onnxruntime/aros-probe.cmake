# Keep the CPU proof as a static AROS executable using the production C API.
add_executable(ort-native-probe
  "${AROS_ORT_PROBE_DIR}/ort_port_probe.c"
  "${AROS_ORT_PROBE_DIR}/ort_bound_run.c"
)
set_target_properties(ort-native-probe PROPERTIES LINKER_LANGUAGE CXX)
target_include_directories(ort-native-probe PRIVATE
  "${REPO_ROOT}/include/onnxruntime/core/session")
target_link_libraries(ort-native-probe PRIVATE
  "-Wl,--start-group"
  onnxruntime_session onnxruntime_optimizer onnxruntime_providers
  onnxruntime_lora onnxruntime_framework onnxruntime_graph onnxruntime_util
  ${ONNXRUNTIME_MLAS_LIBS} onnxruntime_common onnxruntime_flatbuffers
  ${onnxruntime_EXTERNAL_LIBRARIES}
  pthread
  "-Wl,--end-group"
)
