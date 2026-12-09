# Wake-word development roadmap — proposal

2026-12-09. Companion to [research](wake-word-research.md) and [architecture](wake-word-architecture.md). W0–W9 supersedes the preliminary W0–W5 numbering in the architecture note; no completed gates or implementation authorization. Pestinha remains priority, E6 paused, E7 unchanged. No new repository or stable ABI.

## Research basis

- [ncnn PNNX conversion guide](https://github.com/Tencent/ncnn/blob/master/docs/how-to-use-and-FAQ/use-ncnn-with-pytorch-or-onnx.md) and [operator table](https://github.com/Tencent/ncnn/blob/master/tools/pnnx/README.md): use host conversion from PyTorch/ONNX, then audit the actual reduced ncnn 20250503 build. Upstream master support is not native support.
- [ESPHome model configuration](https://github.com/esphome/esphome/blob/dev/esphome/components/micro_wake_word/__init__.py) and [component docs](https://esphome.io/components/micro_wake_word/): versioned manifests, language, feature stride, arena size, threshold, smoothing, runtime model lifetime. Reuse concepts, not ESP32 dependencies.
- [MLPerf Tiny](https://mlcommons.org/benchmarks/inference-tiny/) and [rules](https://github.com/mlcommons/tiny/blob/master/benchmark/MLPerfTiny_Rules.adoc): independent fixed-window DS-CNN and streaming 1D DS-CNN benchmarks. Distinguish clip classification from continuous wake detection. Benchmark corpus-specific targets are not AROS product acceptance targets. Audit dataset/model rights and pin revisions.
- AHI recording capability and callback/stop contracts remain unverified. No source or runtime qualification of AROS capture in this increment.

## Stages and exit gates

| Stage | Deliverable | Exit evidence / dependency |
|---|---|---|
| W0 | Pinned source, license and capability audit | Model/frontend/corpus digests and rights; actual reduced ncnn operators; AHI recording source audit may run in parallel and need not block W1/W2 |
| W1 | Host reference and conversion | Independent features/logits/trigger tape, trained DS-CNN FP32 converted via PNNX or justified alternative; continuous negative/positive replay; freeze thresholds before held-out tests |
| W2 | Native replay CLI, first functional delivery | Disk-loaded inference.library on matching hosted x86_64 SDK/image; compare features, logits and decisions; malformed inputs, reset, cancellation/drain, repeat opens and measured resources. If existing backend fails, document and seek approval before new backend |
| W3 | Continuous AHI capture | Verified driver and recording contract, actual microphone samples, bounded ring, overflow/gap reset, device loss, mute and callback quiescence; replay remains fallback test source, not proof of live capture |
| W4 | Shared native owner task (wakewordd) | Two independent conventional clients, register/enable/subscribe/unregister, bounded events, slow client and stale generation tests, explicit shutdown and resource recovery; no mandatory agents dependency |
| W5 | Coexistence and performance | Early contention probe in W2, full SNN/generation overlap here; measure deadline misses, queue delay, CPU/memory/stack, accuracy under load. If serialized gate fails, compare isolated lightweight detector or bounded scheduling/parallelism proposal; no silent priority changes |
| W6 | Experimental consumer SDK | Versioned Exec protocol, optional thin wakeword.library only if justified, independent client plus optional Pestinha/agents consumer; close/acknowledge ownership tests. No MCP dependency |
| W7 | Configurable phrases | Import approved manifests/models, multiple phrases with shared compatible frontend, quotas, safe replacement and rollback; optional local MFCC/DTW enrollment separately qualified; Portuguese/English real-speaker tests |
| W8 | Acoustic interoperability | Optional VAD, consent-based bounded pre-roll/STT handoff, playback gating/TTS self-trigger tests; STT backend itself belongs to separate modality work and is not a wake-word prerequisite |
| W9 | Consolidation | Long soak, fault injection, repeated lifecycle, documented supported drivers/platforms, reproducible packaging and licenses, review API only after evidence; no claim of stable ABI without approval |

Dependencies: W0 -> W1 -> W2 -> W3 -> W4 -> W5 -> W6. W7 and W8 may proceed independently after relevant W6 contracts; W9 qualifies only implemented scope. W0 AHI audit and W2 early contention probe are parallel risk reduction. W3 is first live microphone delivery; W4 first reusable system service. W2 alone is not an always-listening product.

## Qualification policy

Use MLPerf Tiny as reproducible comparison, then a separate continuous corpus with held-out speakers, Portuguese/English, near-confusable phrases, background speech/music/noise and silence. Measure false accepts per hour (report duration and confidence), false rejects per annotated utterance, end-of-phrase to event latency p50/p95/p99, duplicate events, missed hops, capture gaps, queue wait, CPU duty cycle, peak/steady memory and stack. Measure frontend and inference separately and end-to-end. Initial engineering targets for review after W1: no unbounded growth, no stale events after reset/mute, no missed hops in qualified idle profile, no unreplied loans on normal close. Numerical accuracy/latency/resource budgets must be frozen before final held-out tests, not asserted now. Report exact counts and corpus. One-hour soak minimum candidate for lifecycle, longer negative audio exposure needed for false-accept estimates. No physical m68k/SMP or unsupported driver promises.

Keep capture and event policy outside inference.library; use native C where practical. If conversion or coexistence is blocked, stop at evidence and compare alternatives before expanding core scope. Do not train or distribute models without rights. No raw audio persistence/network by default. No experiments executed in this increment.
