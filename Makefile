.DEFAULT_GOAL := help
PYTHON ?= python3
AROS_SDK ?= $(HOME)/aros-sdk/hosted-x86_64/current
BUILD_JOBS ?= 6
export AROS_SDK BUILD_JOBS INFERENCE_TEST_ALLOCATIONS INFERENCE_TRACE_REQUESTS INFERENCE_LLAMA_SIMD

HOSTED_COMPONENTS := piper-phonemizer onnxruntime webrtc speexdsp jvscribe-frontend
HOSTED_TARGETS := $(addprefix hosted-x86_64-,core language $(HOSTED_COMPONENTS))
HOSTED_TARGETS += hosted-x86_64-jvscribe-ort hosted-x86_64-stt hosted-x86_64-tts
HOSTED_CHECKS := $(addprefix check-,$(filter-out hosted-x86_64-piper-phonemizer,$(HOSTED_TARGETS)))
HOSTED_SMOKE_CHECKS := $(filter-out check-hosted-x86_64-jvscribe-ort check-hosted-x86_64-stt check-hosted-x86_64-tts,$(HOSTED_CHECKS))

.PHONY: help check-hosted-x86_64-voice-dialogue-ptbr hosted-x86_64-voice-dialogue check-hosted-x86_64-voice-dialogue check-hosted-x86_64-half-duplex check-hosted-x86_64-full-duplex hosted-x86_64-piper-ort $(HOSTED_TARGETS) hosted-x86_64-all $(HOSTED_CHECKS) check-hosted-x86_64-all clean distclean hosted-x86_64-piper-text check-hosted-x86_64-piper-text
help:
	@printf "%s\n" "make hosted-x86_64-core       ncnn and SNN" \
		"make hosted-x86_64-language  core plus the static llama.cpp backend" \
		"make check-hosted-x86_64-language-admission  check language memory admission" \
		"make check-hosted-x86_64-language-reuse  check KV prefix reuse against fresh sessions" \
		"make check-hosted-x86_64-model-query  check the model query on llama.cpp and ORT (dialogue profile)" \
		"make hosted-x86_64-tts       core plus the reduced ORT CPU backend for Piper" \
		"make hosted-x86_64-onnxruntime  reduced static CPU control" \
		"make hosted-x86_64-webrtc       AEC3 and VAD controls" \
		"make hosted-x86_64-speexdsp     fixed and floating point AEC controls" \
		"make hosted-x86_64-jvscribe-frontend  PCM feature extraction control" \
		"make hosted-x86_64-jvscribe-ort  experimental JVscribe CPU graph" \
		"make hosted-x86_64-stt       core plus the reduced ONNX Runtime backend" \
		"make hosted-x86_64-piper-text  native Piper text frontend and PCM renderer" \
		"make check-hosted-x86_64-piper-text  compare native UTF-8 to PCM with Linux" \
		"make hosted-x86_64-all       build every hosted profile and control" \
		"make check-hosted-x86_64-all  acquire fixtures and run native smoke regressions" \
		"make check-hosted-x86_64-jvscribe-ort  compare both known utterances on AROS and Linux" \
		"make check-hosted-x86_64-stt  qualify native transcriptions through inference.library" \
		"make check-hosted-x86_64-tts  qualify Piper Faber synthesis through inference.library" \
		"make check-hosted-x86_64-half-duplex  qualify one controlled live AHI turn" \
		"make check-hosted-x86_64-full-duplex  exercise monitored echo and live barge-in" \
		"make check-hosted-x86_64-voice-dialogue  check native context and reset" \
		"make check-hosted-x86_64-voice-dialogue-ptbr  check Qwen local Portuguese dialogue" \
		"make hosted-x86_64-spoken-dialogue  build Qwen, Piper and AHI dialogue tools" \
		"make check-hosted-x86_64-spoken-dialogue  check generated replies on the AHI monitor" \
		"make check-hosted-x86_64-worker-control  stop the voice worker in every stage and restart it" \
		"make check-hosted-x86_64-kitty  KITTY (aros-kitt, KITTY_BINARY) on the voice worker" \
		"make check-hosted-x86_64-handsfree  Wake word and hands-free turns (replay)" \
		"make check-hosted-x86_64-full-duplex-route  Barge-in on a route without echo (virtual microphone)" \
		"make check-hosted-x86_64-live-dialogue  check two controlled AHI half-duplex turns" \
		"make clean                   remove builds, keep verified downloads" \
		"make distclean               also remove downloaded archives"

hosted-x86_64-all: $(HOSTED_TARGETS) hosted-x86_64-piper-text
check-hosted-x86_64-all: $(HOSTED_SMOKE_CHECKS)

hosted-x86_64-stt: hosted-x86_64-jvscribe-ort
hosted-x86_64-tts: hosted-x86_64-piper-ort
check-hosted-x86_64-stt check-hosted-x86_64-jvscribe-ort: hosted-x86_64-jvscribe-frontend

hosted-x86_64-piper-text: hosted-x86_64-tts hosted-x86_64-piper-phonemizer
	$(PYTHON) build_support/driver.py $@

check-hosted-x86_64-piper-text: hosted-x86_64-piper-text
	$(PYTHON) tests/hosted.py piper-text

check-hosted-x86_64-half-duplex: hosted-x86_64-stt hosted-x86_64-tts hosted-x86_64-jvscribe-frontend
	$(PYTHON) tests/hosted.py half-duplex

check-hosted-x86_64-full-duplex: hosted-x86_64-stt hosted-x86_64-tts hosted-x86_64-jvscribe-frontend hosted-x86_64-speexdsp
	$(PYTHON) tests/hosted.py full-duplex

hosted-x86_64-voice-dialogue: hosted-x86_64-language
	$(PYTHON) build_support/driver.py $@

check-hosted-x86_64-voice-dialogue: hosted-x86_64-voice-dialogue
	$(PYTHON) tests/hosted.py voice-dialogue

check-hosted-x86_64-voice-dialogue-ptbr: hosted-x86_64-voice-dialogue
	$(PYTHON) tests/hosted.py voice-dialogue-ptbr

$(HOSTED_CHECKS): check-%: %
	$(PYTHON) tests/hosted.py $(patsubst check-hosted-x86_64-%,%,$@)

$(HOSTED_TARGETS) hosted-x86_64-piper-ort clean distclean:
	$(PYTHON) build_support/driver.py $@

.DEFAULT:
	@printf "%s\n" "Unsupported target: $@. Run make help for qualified targets." >&2
	@exit 2

.PHONY: hosted-x86_64-dialogue hosted-x86_64-spoken-dialogue check-hosted-x86_64-spoken-dialogue
hosted-x86_64-dialogue-ort:
	$(PYTHON) build_support/driver.py $@

hosted-x86_64-dialogue: hosted-x86_64-dialogue-ort
	$(PYTHON) build_support/driver.py $@

hosted-x86_64-spoken-dialogue: hosted-x86_64-webrtc hosted-x86_64-jvscribe-frontend hosted-x86_64-dialogue hosted-x86_64-voice-dialogue hosted-x86_64-piper-text

check-hosted-x86_64-spoken-dialogue: hosted-x86_64-spoken-dialogue
	$(PYTHON) tests/hosted.py spoken-dialogue

.PHONY: hosted-x86_64-dialogue-ort check-hosted-x86_64-live-dialogue
check-hosted-x86_64-live-dialogue: hosted-x86_64-spoken-dialogue
	$(PYTHON) tests/hosted.py live-dialogue

.PHONY: check-hosted-x86_64-automatic-dialogue
check-hosted-x86_64-automatic-dialogue: hosted-x86_64-spoken-dialogue
	$(PYTHON) tests/hosted.py automatic-dialogue

.PHONY: check-hosted-x86_64-dialogue-stop
check-hosted-x86_64-dialogue-stop: hosted-x86_64-spoken-dialogue
	$(PYTHON) tests/hosted.py dialogue-stop

.PHONY: check-hosted-x86_64-kitty
check-hosted-x86_64-kitty: hosted-x86_64-spoken-dialogue
	$(PYTHON) tests/hosted.py kitty

.PHONY: check-hosted-x86_64-handsfree
check-hosted-x86_64-handsfree: hosted-x86_64-spoken-dialogue
	$(PYTHON) tests/hosted.py handsfree

.PHONY: check-hosted-x86_64-full-duplex-route
check-hosted-x86_64-full-duplex-route: hosted-x86_64-spoken-dialogue
	$(PYTHON) tests/hosted.py full-duplex-route

.PHONY: check-hosted-x86_64-worker-control
check-hosted-x86_64-worker-control: hosted-x86_64-spoken-dialogue
	$(PYTHON) tests/hosted.py worker-control

.PHONY: check-hosted-x86_64-language-admission
check-hosted-x86_64-language-admission: hosted-x86_64-language
	$(PYTHON) tests/hosted.py language-admission

.PHONY: check-hosted-x86_64-language-reuse
check-hosted-x86_64-language-reuse: hosted-x86_64-language
	$(PYTHON) tests/hosted.py language-reuse

.PHONY: check-hosted-x86_64-model-query
check-hosted-x86_64-model-query: hosted-x86_64-dialogue
	$(PYTHON) tests/hosted.py model-query
