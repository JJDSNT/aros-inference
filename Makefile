.DEFAULT_GOAL := help
PYTHON ?= python3
AROS_SDK ?= $(HOME)/aros-sdk/hosted-x86_64/current
BUILD_JOBS ?= 6
export AROS_SDK BUILD_JOBS INFERENCE_TEST_ALLOCATIONS INFERENCE_TRACE_REQUESTS

HOSTED_COMPONENTS := onnxruntime webrtc speexdsp jvscribe-frontend
HOSTED_TARGETS := $(addprefix hosted-x86_64-,core language $(HOSTED_COMPONENTS))
HOSTED_TARGETS += hosted-x86_64-jvscribe-ort hosted-x86_64-stt
HOSTED_CHECKS := $(addprefix check-,$(HOSTED_TARGETS))
HOSTED_SMOKE_CHECKS := $(filter-out check-hosted-x86_64-jvscribe-ort check-hosted-x86_64-stt,$(HOSTED_CHECKS))

.PHONY: help $(HOSTED_TARGETS) hosted-x86_64-all $(HOSTED_CHECKS) check-hosted-x86_64-all clean distclean
help:
	@printf "%s\n" "make hosted-x86_64-core       ncnn and SNN" \
		"make hosted-x86_64-language  core plus the static llama.cpp backend" \
		"make hosted-x86_64-onnxruntime  reduced static CPU control" \
		"make hosted-x86_64-webrtc       AEC3 and VAD controls" \
		"make hosted-x86_64-speexdsp     fixed and floating point AEC controls" \
		"make hosted-x86_64-jvscribe-frontend  PCM feature extraction control" \
		"make hosted-x86_64-jvscribe-ort  experimental JVscribe CPU graph" \
		"make hosted-x86_64-stt       core plus the reduced ONNX Runtime backend" \
		"make hosted-x86_64-all       build every hosted profile and control" \
		"make check-hosted-x86_64-all  acquire fixtures and run native smoke regressions" \
		"make check-hosted-x86_64-jvscribe-ort  compare both known utterances on AROS and Linux" \
		"make check-hosted-x86_64-stt  qualify native transcriptions through inference.library" \
		"make clean                   remove builds, keep verified downloads" \
		"make distclean               also remove downloaded archives"

hosted-x86_64-all: $(HOSTED_TARGETS)
check-hosted-x86_64-all: $(HOSTED_SMOKE_CHECKS)

hosted-x86_64-stt: hosted-x86_64-jvscribe-ort
check-hosted-x86_64-stt check-hosted-x86_64-jvscribe-ort: hosted-x86_64-jvscribe-frontend

$(HOSTED_CHECKS): check-%: %
	$(PYTHON) tests/hosted.py $(patsubst check-hosted-x86_64-%,%,$@)

$(HOSTED_TARGETS) clean distclean:
	$(PYTHON) build_support/driver.py $@

.DEFAULT:
	@printf "%s\n" "Unsupported target: $@. Run make help for qualified targets." >&2
	@exit 2
