# Classic Amiga Speech: Modernization and Evolution References

Research reference — non-roadmap. 2026-12-11.

Companion to [Part I](classic-amiga-speech-survey.md). Consult only if a future need arises. No proposed implementation, new milestones, or change to SpeechCore or inference.library scope.

## Functional correspondence

| Need | References | Caveats |
|---|---|---|
| Regional accents and language packs | [eSpeak NG](https://github.com/espeak-ng/espeak-ng), [Gruut](https://github.com/rhasspy/gruut), [Epitran](https://github.com/dmort27/epitran) | Separate locale, dialect, lexicon, voice identity and prosody; not drop-in .accent readers |
| Pronunciation exceptions | [CMUdict](https://github.com/cmusphinx/cmudict), eSpeak dictionaries | CMUdict is English ARPAbet; data licensing and locale coverage differ |
| Rule/statistical G2P | [Pynini](https://github.com/kylebgorman/pynini), [Phonetisaurus](https://github.com/AdolfVonKleist/Phonetisaurus) | Weighted transducers; training and runtime can be separated |
| Symbol conversion | [IPA](https://www.internationalphoneticassociation.org/content/ipa-chart), X-SAMPA, ARPAbet, [Phonemizer](https://github.com/bootphon/phonemizer) | Mapping may be lossy; preserve stress, length, tone and boundaries |
| Articulatory features | [PanPhon](https://github.com/dmort27/panphon), [PHOIBLE](https://phoible.org/) | Feature vectors and inventories are not synthesis engines; suprasegmentals need separate treatment |
| Classic/formant synthesis | [Narrator TS](https://github.com/bitplane/narrator-ts), eSpeak NG, Klatt formant synthesis literature | Preserve parameter semantics separately from acoustic similarity |
| Lightweight/concatenative synthesis | [Flite](https://github.com/festvox/flite), [MBROLA](https://github.com/numediart/MBROLA), [Festival](https://www.cstr.ed.ac.uk/projects/festival/) | Voice assets and code have separate terms; resource usage varies |
| Physical articulation | [VocalTractLab](https://www.vocaltractlab.de/) | Physical modeling, not a simple replacement for formant controls |
| Neural synthesis | Piper (existing inference project profile) | Model-specific phoneme IDs and controls; do not assume formant or accent control |
| Acoustic/prosodic analysis | [Praat](https://github.com/praat/praat), ToBI, [SSML](https://www.w3.org/TR/speech-synthesis11/) | Annotation, markup and acoustic analysis serve different roles |
| Phonetic recognition | [Allosaurus](https://github.com/xinjli/allosaurus) | Neural phone recognition is not G2P |
| Alignment | [Montreal Forced Aligner](https://github.com/MontrealCorpusTools/Montreal-Forced-Aligner), [WhisperX](https://github.com/m-bain/whisperX) | MFA can align phones with suitable models/dictionaries; WhisperX primarily provides word alignment |
| Visual speech | [Rhubarb Lip Sync](https://github.com/DanielSWolf/rhubarb-lip-sync) | Discrete mouth shapes are not equivalent to continuous Narrator width/height |

## Accent preservation

If needed, first inspect original V42/V43 archives and test legal fixtures. Distinguish file-format compatibility from reproducing pronunciation. A modern language pack could conceptually contain grapheme rules, lexicon, phoneme inventory, stress, allophones and dialect metadata; this is a comparison model, not a proposed API. Brazilian Portuguese should distinguish regional variation (e.g. vowel reduction, palatalization and rhotic realization) from speaker identity. IPA mapping must preserve original symbols where conversion is ambiguous.

## Synchronization and speech events

Classic mouth, word and syllable events can be compared with native synthesis callbacks (eSpeak NG), SSML marks, model duration estimates, forced alignment and viseme inference. Synthesis-time timestamps are not playback timestamps. For future evaluation, distinguish sample offsets, sample rate, queued audio, device playback clock, resampling, latency, cancellation and underruns. Word/syllable events may be derived from linguistic boundaries plus aligned phones, but accuracy must be measured. A legacy compatibility adapter would need to preserve coalescing and completion semantics rather than silently promise lossless events. Offline alignment can serve as a reference even when too expensive for live use.

## Portability and licensing screening

C engines such as eSpeak NG and Flite are plausible native research candidates; Python-oriented tools (Gruut, PanPhon, Epitran, MFA, WhisperX) may instead be useful offline to produce data or reference fixtures. Pynini/Phonetisaurus have substantial toolchain dependencies. Neural recognition/synthesis and physical modeling require measured resource budgets. No m68k, x86-64 or AArch64 portability claim is made without builds and tests. Check upstream pinned revisions, code licenses (including copyleft obligations), model/voice/data terms, attribution and redistribution separately before importing anything. No per-version license audit or benchmark was performed for this survey.

## Future evaluation only if needed

Compare against legally obtained historical behavior and current AROS source at a pinned revision. Measure phonetic output, accent behavior, controls, event ordering and audible timing independently. Distinguish API compatibility, perceptual resemblance and new capabilities. Preserve standalone classic speech and optional interoperability; consult existing voice roadmap for actual commitments.

Open research questions: original .accent grammar and licensing, exact SpeechCore parity, historical voice asset rights, and quantitative resource/quality comparison. No implementation work is authorized by this document.
