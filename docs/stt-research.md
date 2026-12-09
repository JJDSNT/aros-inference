# Speech-to-text research

2026-12-09. Exploratory only; E6 and Pestinha priorities unchanged. Independent offline and live recognition paths, optional integration with KWS/VAD/TTS and agents. Native AROS recognition initiatives remain to be audited; absence not established.

## Candidates and evidence
- [sherpa-ncnn](https://github.com/k2-fsa/sherpa-ncnn/blob/master/README.md): upstream documents streaming ASR, Piper/VITS TTS and Silero VAD, C/C++ APIs. AROS not listed. Strong reference for existing ncnn backend, not proof of compatibility with reduced AROS build. [Model catalog](https://k2-fsa.github.io/sherpa/ncnn/pretrained_models/index.html) includes 20M English Zipformer, no compact Portuguese model identified in consulted list. [Export examples](https://github.com/k2-fsa/sherpa/blob/master/docs/source/ncnn/pretrained_models/zipformer-transucer-models.rst) use separate encoder/decoder/joiner ncnn graphs, tokens, greedy/beam decoding; chunk length trades latency for throughput. Audit custom layers, state tensors, feature extraction, integer tokens and decoder orchestration.
- [whisper.cpp](https://github.com/ggml-org/whisper.cpp): multilingual offline reference and segmented live recognition candidate, not inherently causal streaming. [Published sizes](https://github.com/ggml-org/whisper.cpp/blob/master/models/README.md): tiny 75 MiB, base 142 MiB, small 466 MiB. [README memory estimates](https://github.com/ggml-org/whisper.cpp/blob/master/README.md): ~273/388/852 MB respectively, not AROS measurements. Use multilingual not .en variants for pt-BR. Quantized variants and ggml portability audit separately; no new backend without approval.
- [Vosk](https://alphacephei.com/vosk/models): small Portuguese model 31M, Apache 2.0 listed, WER 68.92% CORAA dev and 32.60% Common Voice test; larger 1.6G GPLv3 model 54.34/27.70%. Small models generally ~300 MB runtime per vendor. Useful streaming baseline but quality and Kaldi dependencies make it secondary.
- [sherpa-onnx](https://k2-fsa.github.io/sherpa/onnx/pretrained_models/): wider model catalog; investigate Portuguese CTC/transducer candidates and conversion; no specific Portuguese streaming model selected. PocketSphinx constrained grammar and Portuguese acoustic model availability are additional unverified leads.

## Proposed boundaries
PCM file or consented capture -> bounded resampling/feature adapter -> model execution -> decoder -> partial/final UTF-8 transcript events. Separate model-specific state and decoder from generic inference execution; do not require agents/MCP. Reuse capture contract from wake-word architecture, not necessarily features. Push-to-talk and file input independent of KWS. Optional VAD endpointing and bounded pre-roll; distinguish true streaming from repeated window/utterance decoding. Partial results replace prior hypotheses by sequence, never trigger irreversible actions by default. Final transcript carries sample interval, generation, language and optional confidence/timestamps only if supported. Gap/reset invalidates state; bounded queue, explicit loss, cancel/drain before free. No recording persistence/network by default. Silence hallucinations, prompt-like spoken content and uncertain transcripts are not authorization.

## Preliminary gates (not official roadmap)
S0 pin source/model/license/corpus and audit reduced ncnn operators, AHI capture and native ASR landscape.
S1 host English Zipformer reference plus multilingual Whisper and Portuguese candidate comparison; freeze held-out evaluation and resource budgets.
S2 native prerecorded PCM CLI, ncnn streaming model first if compatible; test feature/state/token parity, bounded outputs and lifecycle. Separate ggml proposal only if justified.
S3 live capture and partial/final events, endpointing, gaps and cancellation.
S4 pt-BR quality qualification, offline long-form and true streaming separately.
S5 optional KWS/VAD/agents consumers, coexistence with TTS and generation; early contention probe in S2.
S6 soak, rights, packaging and API review.
Metrics WER/CER, silence false transcripts, command exact match, first partial/final latency, endpoint latency, RTF, peak RAM/CPU/stack, gaps and cancellation/quiescence. Use held-out pt-BR accents, noise and English control; CORAA/Common Voice/FLEURS candidates subject to corpus rights audit. Hosted x86_64 matching SDK/image first. No model downloaded, converted or executed; no native tests, full source/license audit or ABI decision. See [wake word](wake-word-architecture.md) and [TTS](tts-architecture.md).

## Portuguese model research increment

- [JVscribe PT-BR Zipformer-CTC 64M](https://huggingface.co/paulohenriquevn/jvscribe): author reports 15.99% WER, 7.30% CER and 40x audio-duration/compute-time on 100 FLEURS pt_br test clips, four threads, i7, ORT dynamic INT8 (2026-07-30). 80-bin log-mel, 16 kHz, 500-unit SentencePiece, greedy CTC. Promising specialized candidate; no independent replication, causal streaming evidence or ncnn conversion. License inherited from training corpora, not cleared. Audit FP32 export availability and quantization operators before conversion. Do not compare WER directly to Vosk on different corpora.
- [Sherpa Portuguese NeMo FastConformer](https://k2-fsa.github.io/sherpa/onnx/tauri/app/vad-asr-file.html): catalog lists Portuguese CTC and transducer branches; offline catalog does not establish causal streaming. Audit artifacts, parameter count, license and frontend.
- [Nemotron 3.5 streaming 0.6B](https://k2-fsa.github.io/sherpa/onnx/nemo/nemotron-streaming.html): multilingual streaming release includes pt-BR; advanced comparison, not compact first target.
- [Qwen3-ASR 0.6B](https://github.com/k2-fsa/sherpa/blob/master/docs/source/onnx/qwen3-asr/pretrained.rst): Portuguese multilingual comparison, not first target.

Prioritize English sherpa-ncnn streaming control and JVscribe Portuguese CTC conversion investigation in parallel, Whisper multilingual host quality baseline. Separate causal streaming, segmented offline and file transcription. No new backend or model import authorized. See [architecture](stt-architecture.md) and [roadmap](stt-roadmap.md).
