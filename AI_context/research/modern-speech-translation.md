# Modern speech translation — technology survey

2026-12-11 | Research reference only; not a roadmap, API proposal, or implementation commitment.

## 1. Scope and terminology

Machine translation (MT) changes linguistic meaning representation between languages, unlike classic Amiga translator.library, which converts text to phonetic notation. Text-to-text (T2TT), speech-to-text translation (S2TT), text-to-speech translation (T2ST), and speech-to-speech translation (S2ST) are distinct tasks. Language identification, ASR, phonemization, synthesis and playback are separate capabilities. Accent resources affect pronunciation rather than semantic translation; see [accent research](classic-amiga-accent-support.md).

## 2. Technology landscape

- General-purpose LLMs (e.g. Qwen): contextual translation, terminology and dialogue context; risks include omissions, additions and instruction-following instead of faithful translation.
- Dedicated MT: Marian/OPUS-MT, M2M-100, NLLB, MADLAD-400. Pair-specific and multilingual encoder-decoder models have different tokenization and language-control requirements.
- Translation-specialized decoder models (e.g. TranslateGemma, Hy-MT): candidates for reuse of general inference engines. GGUF packaging alone does not establish architecture, tokenizer, template or operator compatibility.
- CTranslate2 supports Marian, M2M-100, NLLB, MADLAD-400 and selected decoder-only architectures, with conversion to its own runtime format and CPU/GPU optimization. This is a reference, not a port proposal.
- Whisper supports multilingual transcription and speech translation into English; arbitrary target-language translation requires a separate capability.
- Meta SeamlessM4T v2, SeamlessStreaming and SeamlessExpressive illustrate integrated multimodal, incremental and expressive translation. Meta reports roughly two seconds of latency for SeamlessStreaming in its own conditions, not an AROS measurement. Output speech languages are more restricted than input languages. Expressivity and speaker identity preservation are distinct properties.

Check model-weight, runtime, tokenizer, dataset and redistribution licenses individually, including noncommercial restrictions. No model compatibility or performance has been qualified here.

## 3. Modular and integrated pipelines

A modular cascade is PCM -> ASR -> stable source segments -> MT -> stable target segments -> target-language phonemization/TTS -> PCM. Text-only applications can enter or exit at text boundaries. Integrated speech models may instead use learned speech representations and a vocoder, without exposing an intermediate transcript. The modular path favors component substitution, terminology controls and diagnostics; integrated models may preserve more expressive information.

For AROS, JVscribe, Qwen, eSpeak NG and Piper Faber are conceptual candidates from the voice work, not a verified translation configuration. A specialized model could reuse an existing backend if its exact architecture and operators are supported. Local, remote and hybrid execution are all possible; remote processing adds network latency, privacy and availability concerns. Keep model selection independent of application integration. No new library or API is prescribed.

## 4. Simultaneous translation

Consecutive translation waits for an utterance or clause. Simultaneous translation emits stable target segments while the speaker continues. Source and target word order differ; simply streaming tokens is insufficient. SimulStreaming demonstrates a Whisper/EuroLLM cascade using AlignAtt and LocalAgreement policies. These are references for stability and latency trade-offs, not necessarily directly reusable code.

Track provisional versus committed text, source/target language, utterance IDs, timestamps, revision and cancellation. Only committed target segments should enter irreversible audio playback. Maintain bounded context and queues; handle pauses, overlapping speakers, code-switching, interruption, stale results and overload. Translation can be longer than the original; avoid unbounded audio backlog. Preserve names, numbers, negation and terminology; never silently invent missing speech. Expressive translation may carry rate, pauses, emotional tone and style, subject to model capability and consent.

## 5. Hypothetical case study: Linphone SIP calls

Upstream Linphone uses Mediastreamer2, whose MSFilter graph handles capture, encoding, RTP, decoding and playback. Its documented MSTicker cadence is 10 ms. The upstream filter API supports additional plugin filters; registration alone does not prove insertion into the call graph is available in a particular port.

A possible endpoint-local bidirectional arrangement:

- TX: AHI microphone -> existing capture/echo-processing path -> PCM translation adapter (ASR -> MT -> TTS) -> resampling/format adaptation -> encoder -> RTP.
- RX: RTP -> jitter buffer/decoder -> PCM translation adapter (ASR -> MT -> TTS) -> playback/mixing -> AHI.
- Original audio may be retained as an optional local monitor or mixed with translation, with explicit routing. Captions-only mode is another option.

The peer can use ordinary SIP/RTP and need not install AI software if the translated audio replaces the outgoing media. SIP signaling and negotiated codecs need not change in principle. The actual AROS Linphone version, graph insertion hooks, AHI routing, plugin loading, and licensing have not been inspected. A source modification, supported callback, or external audio bridge may be needed; no specific integration mechanism is selected.

Never run blocking inference on MSTicker. Copy PCM into bounded worker queues; return synthesized PCM asynchronously, with proper sample rate, channels, frame cadence and silence handling. Keep RTP timing independent of inference. Maintain separate TX/RX state and prevent translated playback from being recaptured or translated again. Echo cancellation must use the actual rendered signal; assess VAD, comfort noise, DTMF, packet loss, hold/resume, codec changes and call teardown. Full duplex requires simultaneous workloads and explicit interruption policy; half-duplex consecutive mode is a simpler reference experiment, not a required product limitation. Avoid silent fallback to untranslated transmission; make mode and failures visible and obtain participant consent, especially for remote inference or voice imitation. Endpoint encryption does not protect audio sent to a separate remote inference service.

## 6. Evaluation references

Use FLORES-200, SacreBLEU/chrF and COMET for text quality; SimulEval for latency/quality trade-offs; BLASER 2.0 as a multimodal evaluation reference. Include bilingual human evaluation for names, numbers, negation, omissions, accents, noise and conversational turn-taking. Measure source speech onset/end, ASR commitment, MT commitment, TTS first PCM, queue delay and first audible translated output; report p50/p95, real-time factor, memory, CPU/GPU and sustained bidirectional load. Distinguish translation delay from network and playback delay. Test under realistic telephony codecs, jitter, echo and overlapping speech. No benchmarks were run for this survey.

## 7. Primary references

- CTranslate2: https://github.com/OpenNMT/CTranslate2
- Supported Transformers models: https://opennmt.net/CTranslate2/guides/transformers
- Marian: https://marian-nmt.github.io/
- OPUS-MT: https://github.com/Helsinki-NLP/Opus-MT-train
- SimulStreaming: https://github.com/ufal/SimulStreaming
- Seamless: https://ai.meta.com/research/seamless-communication/
- Mediastreamer2 architecture: https://www.linphone.org/en/voip-media-engine/
- Filter documentation (2.15.1): https://download.linphone.org/releases/docs/mediastreamer/html/group__filters.html
- SimulEval: https://github.com/facebookresearch/SimulEval
- SacreBLEU: https://github.com/mjpost/sacrebleu
- COMET: https://github.com/Unbabel/COMET

The generic translation capability remains independent of Linphone. This case study establishes an upstream architectural rationale, not proof of compatibility with the AROS port. No roadmap, milestone, issue, or implementation change is implied.
