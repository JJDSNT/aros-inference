.DEFAULT_GOAL := help
PYTHON ?= python3
AROS_SDK ?= $(HOME)/aros-sdk/hosted-x86_64/current
BUILD_JOBS ?= 6
export AROS_SDK BUILD_JOBS INFERENCE_TEST_ALLOCATIONS INFERENCE_TRACE_REQUESTS

.PHONY: help hosted-x86_64-core hosted-x86_64-language clean distclean
help:
	@printf "%s\n" "make hosted-x86_64-core       ncnn and SNN" \
		"make hosted-x86_64-language  core plus the static llama.cpp backend" \
		"make clean                   remove builds, keep verified downloads" \
		"make distclean               also remove downloaded archives"

hosted-x86_64-core hosted-x86_64-language clean distclean:
	$(PYTHON) build_support/driver.py $@

.DEFAULT:
	@printf "%s\n" "Unsupported target: $@. Run make help for qualified targets." >&2
	@exit 2
