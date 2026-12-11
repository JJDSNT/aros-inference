# Local GGUF candidates for Brazilian Portuguese dialogue

The existing SmolLM2-135M-Instruct is the control because its native
plain-text lifecycle and memory behavior are already recorded. The
first test changed outputs with history but failed name recall. Plan the
comparison in two parts. Hold weights, sampler and semantic history
fixed while changing prompt representation, then hold the ChatML
representation fixed while changing the model or omitting history.
[Native baseline](2026-12-11-native-voice-demonstrator.md)

| Candidate | Language and licensing | Cost and compatibility with the pinned backend |
|---|---|---|
| SmolLM2 135M Instruct Q4_K_M | The upstream card labels this model English. Apache-2.0. [Model card](https://huggingface.co/HuggingFaceTB/SmolLM2-135M-Instruct) | Existing native `llama` baseline at 320 MiB. Previous Model/Session/Context startup reduced guest free memory by 175.32 MiB. |
| Qwen2.5 0.5B Instruct Q4_K_M | Qwen lists Portuguese among its supported languages. The publisher provides an Apache-2.0 GGUF. [Model card](https://huggingface.co/Qwen/Qwen2.5-0.5B-Instruct) · [Official GGUF](https://huggingface.co/Qwen/Qwen2.5-0.5B-Instruct-GGUF) | The locked file is about 469 MiB. The pinned llama.cpp has a `qwen2` implementation. The former 112 MiB and `llama`-only admission bounds prevented this candidate from reaching inference. First choice for measured qualification. |
| Gemma 3 270M IT | Multilingual family and custom Gemma terms. [Model card](https://huggingface.co/google/gemma-3-270m-it) | Smaller nominal parameter count. It requires a separate architecture and prompt format and has no hosted measurements in this comparison. |
| Qwen2.5 1.5B Instruct | Portuguese and Apache-2.0. [Official GGUF](https://huggingface.co/Qwen/Qwen2.5-1.5B-Instruct-GGUF/tree/main) | Shares the architecture and template. The smallest publisher GGUF is 753 MB. Its memory and quality are unmeasured on hosted AROS. |
| Llama 3.2 1B Instruct | Meta explicitly lists Portuguese under its custom Llama 3.2 Community License. [Model card](https://huggingface.co/meta-llama/Llama-3.2-1B-Instruct) | 1.23B parameters and a separate instruction template. It exceeds the first candidate's model and memory scope. Hosted quality, memory and latency remain unmeasured. |

Use the exact published Qwen artifact revision and digest in the
[test fixture lock](../../tests/hosted-fixtures.tsv). The comparison uses
greedy generation and a 256-token native context. The application owns
the transcript and ChatML serialization. The library adds an opt-in
flag for tokenizing special markers in caller-formatted prompts. The
legacy request layout and literal-tokenization default are preserved.

## Matched host controls

Both models used identical Portuguese instructions, a fixed
acknowledgement in the same history and greedy sampling on the pinned
llama.cpp revision. Only the formatting changed in the first three runs.
The fourth case removed the history with the same parsed ChatML.
The Qwen model reports 630.17 million parameters in this GGUF load.
The upstream model label refers to the base model description.

| Model | Plain prompt | Literal ChatML | Parsed ChatML | Parsed ChatML, no history |
|---|---|---|---|---|
| SmolLM2 135M | Repeats “Um dia” with role labels | Repeats the acknowledgement and emits marker text | Stops cleanly after “Entendi.” without recalling the facts | Repeats filler |
| Qwen2.5 0.5B | Recalls the facts but repeats the sentence | Recalls the facts and emits a literal end marker | Recalls Helena and Recife in one sentence | Produces placeholders for name and city |

Parsing ChatML changes token counts and termination behavior for both
models. It did not recover the missing answer in SmolLM2. Qwen uses the
history in this control after correct tokenization. Its controlled host
reply used first person, which is a role-adherence limitation.

Rebuild the independent [comparison client](../../tests/voice/dialogue_prompt_probe.cpp)
against the static host archives from the source revision in
[the port lock](../../ports/sources.tsv). The internal
`build_support/build-llama.sh SOURCE OUT` recipe also builds static
archives on Linux. Link the comparison with `c++ -O2`, the upstream
`include` and `ggml/include` directories, and the generated libraries
`src/libllama.a`, `ggml/src/libggml.a`, `ggml/src/libggml-cpu.a` and
`ggml/src/libggml-base.a` in that order, followed by `-lm -ldl -pthread`.
Pass one digest-verified GGUF as the only argument.

[SmolLM2 reference trace](evidence/voice-dialogue/host-smollm2-formats.log) ·
[Qwen reference trace](evidence/voice-dialogue/host-qwen-formats.log)

## Selected native candidate

The bounded native conversation passed with the official Qwen2.5
0.5B Instruct Q4_K_M. The revised system instruction explicitly assigns
the assistant role and asks for brief second-person responses. The
model generated “Olá Helena! É um prazer cumprimentar você.”, then
“Seu nome é Helena e você mora em Recife.” The follow-up question
contained neither fact. The application cleared history and expunged
the library. The existing E4 SmolLM2 context, token and backpressure
regression also passed with the new library.

- Guest memory was 768 MiB. Free memory decreased by 580.66 MiB
  across Model, Session and Context startup and 174.25 MiB remained
  free after startup. This is a guest snapshot, without transient peaks
  or co-resident audio models. Startup took 4.75 s in this run.
- Generation took 49.86 s for 14 tokens and 76.89 s for 13 tokens.
  These intervals include full prompt replay and decoding on the
  single-threaded hosted CPU build.
- An exploratory script also generated a plausible answer to an
  explicit move to Belém. It hit the 430 s guest timeout before the
  planned independent recall of the updated city. The earlier
  prompt variants sometimes produced first-person echoes or weak
  answers. The benchmark qualifies a short textual conversation.
  Interactive voice latency and robustness across open topics remain
  unqualified.

[Native qualification and E4 regression](evidence/voice-dialogue/hosted-qwen-ptbr.log) ·
[Longer exploratory trace](evidence/voice-dialogue/hosted-qwen-longer-exploratory.log)

## Native scope and reproduction

```sh
AROS_TEST_KERNEL=/path/to/kernel make check-hosted-x86_64-voice-dialogue-ptbr
make check-hosted-x86_64-language
```

The pt-BR test boots a 768 MiB private guest, uses the qualified central
SDK and uses Xvfb. For the recorded run set `AROS_TEST_KERNEL` to the
qualified kernel from AROS PR #2659. The Make targets verify the locked
artifact. To use the staged client, open the language profile with
`voice-dialogue path/to/qwen.gguf --chatml`. ChatML is an explicit
client choice. The library backend accepts parsed special tokens for
any request using the extended options record.

The acceptance target checks a generated greeting, a follow-up answer
that recalls a name and city from the earlier turn, role adherence,
reset and normal module teardown. Other open-ended prompts and longer
dialogues were exploratory. The small model sometimes repeats
user wording, gives a weak answer or refuses benign requests. This
scope leaves general Portuguese conversational reliability and the
latency required for interactive voice open.
