# Classic Amiga Speech: Historical and Technological Survey

Research reference — non-roadmap. 2026-12-11.

Purpose: preserve knowledge for future compatibility or evolution decisions. No implementation commitment, issue, milestone, or change to SpeechCore is implied.

## Historical baseline

The Commodore speech system separated English text-to-phonetic translation (translator.library, Translate()) from phonetic-input synthesis (narrator.device, CMD_WRITE). Applications could supply phonetic strings directly. Translation used context-sensitive rules and exceptions, including stress assignment. See [Translator Library](https://wiki.amigaos.net/wiki/Translator_Library).

The [Narrator device manual](https://wiki.amigaos.net/wiki/Narrator_Device) describes ASCII phonetic notation, rate (40–400 words/minute), baseline pitch (65–320 Hz), volume, male/female formant targets, natural and robotic pitch modes. V37 added manual pitch contours, F0enthusiasm and F0perturb, F1–F3 frequency and amplitude adjustments, articulation transition scaling, vowel centralization and voicing/frication biases. These are independent controls, not equivalent to selecting a neural speaker.

## Synchronization

Earlier Narrator versions supplied mouth width/height changes via CMD_READ and mouth_rb. V37 added word and syllable onset events (NDB_WORDSYNC, NDB_SYLSYNC). Reads are associated with a speech write; flags can coalesce, and ND_NoWrite signals completion. Historical behavior should not be mistaken for a lossless timestamp stream. Applications could animate faces and highlight text. See [RKM Devices, chapter 8](https://amigadev.elowar.com/read/ADCD_2.1/Devices_Manual_guide/node0113.html).

## Community extensions and accents

Distinguish Commodore's English translator from Francesco Devitt's later third-party V42/V43 translator. The latter supports interchangeable accent files in LOCALE:Accents and preferences; [V42 archive](https://aminet.net/package/util/libs/translator42), [V43 patch](https://aminet.net/package/util/libs/Tran43pch), [Say V43](https://aminet.net/package/util/sys/SayV43), [installation tutorial](https://am1ga.com/articles/speech.htm). Accent-file grammar, binary compatibility, exact language inventory and redistribution terms require archive inspection; not established here. Also preserve SPEAK: handler and Say command as historical application-facing integration references. Do not equate stress marks in Narrator with regional accents.

## AROS baseline

See [speech.device source](https://github.com/aros-development-team/AROS/blob/master/workbench/devs/speech/speech.c), [public header](https://github.com/aros-development-team/AROS/blob/master/compiler/include/devices/speech.h), [device README](https://github.com/aros-development-team/AROS/blob/master/workbench/devs/speech/README.md) and [voice roadmap](../../docs/voice-roadmap.md). Existing project notes describe shared SpeechCore translation, normalization and synthesis and internal PCM sink callbacks; engine discovery currently describes Narrator. Exact classic parameter and event parity, accent-file support and behavior on each architecture remain unverified; absence of evidence is not evidence of absence. [Narrator TS](https://github.com/bitplane/narrator-ts) is a related modern reference. The inference project separately qualifies native eSpeak NG text processing and Piper Faber synthesis; these do not imply classic API parity.

## Technology landscape

Symbolic representations (IPA, X-SAMPA, ARPAbet, Narrator notation), articulatory feature vectors, acoustic measurements, temporal annotations and visual mouth shapes are distinct layers. Text-to-phoneme rules, lexicons, statistical/weighted finite-state and neural G2P are alternative or complementary approaches. Synthesis includes formant, diphone/concatenative, statistical parametric, physical articulatory and neural methods. Recognition and forced alignment are separate tasks. See [Part II](classic-amiga-speech-evolution.md) for references and tradeoffs.

No source code or historical assets are imported. This is a documentary baseline, not an audit of all current AROS implementations.
