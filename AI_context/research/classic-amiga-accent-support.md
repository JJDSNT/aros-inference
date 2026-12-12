# Classic Amiga accent resources in modern speech pipelines

Research reference — non-roadmap — 2026-12-11

## Purpose
Assess technical feasibility of reusing linguistic knowledge from Translator V42/V43 `.accent` resources in contemporary speech pipelines. Direct consumption is desirable but not required; conversion, compilation and selective adaptation are equally legitimate. This is not an implementation commitment, issue, milestone or change to SpeechCore. Hardware optimization is outside scope.

## Primary sample
The supplied `deutsch.accent` is a 20,393-byte text file identifying itself as German pronunciation rules for translator.library V42, version 1.1 (7 July 1997), by Damian Stolarek. Its header declares digit, nonzero, cons, vowel, operator and komma classes, plus `%stress -2` and `%emphasis 2`. It includes non-ASCII German letters. Exact original encoding and redistribution permission remain to be established; the sample is not redistributed here.

Observed syntax includes bracketed input, left/right context, class references, quoted outputs, and apparent repetition and boundary operators. Examples include `[AI] = AAY`, `[EU] = AOIY`, `(vowel)[B] = BB`, `[CH](cons) = /H/H`, `[CH] = /H/H/H`, and `$(digit*)(cons*)[B](cons*)(digit*)$ = " BAE "`. Abbreviation and number rules indicate that the resource combines normalization and grapheme-to-phoneme conversion. Do not assume regex semantics for `$`, `*`, `+`, escaping, case folding or rule priority without the original manual or executable reference. Prosodic directive semantics remain unverified.

## Reuse routes

| Route | Feasibility and limitations |
|---|---|
| Direct interpreter | Textual declarative input makes this plausible; requires grammar, precedence, normalization and output semantics. |
| Conversion to eSpeak NG | Strong structural correspondence for literal and contextual rules, classes and dictionary exceptions; not a lossless mechanical translation by default. |
| Selective import / hybrid | Adapt useful lexical and phonological rules into an existing language profile, preserving modern normalization where appropriate. |
| Intermediate representation / finite-state compilation | Plausible for regular contextual rules; verify ordering, repetition and any stateful operations before claiming equivalence. |
| Reference corpus | Use original translator with original resource to obtain text/phoneme pairs for differential validation, subject to access and rights. |

## eSpeak NG correspondence
The upstream dictionary documentation defines pre-context, consumed graphemes, post-context, letter groups, pronunciation dictionaries and conditional rules. Its matching engine scores candidates; classic priority is not established. For example, a classic `[CH](cons)` rule could structurally become `ch (L01 OUTPUT` with a corresponding `.L01` class, but OUTPUT must be translated to the target language's phoneme mnemonics and precedence must be checked. eSpeak rule mnemonics are not interchangeable with IPA strings. Cross-token number and abbreviation rules may need a separate normalization stage rather than word-level rules. A converter should report unsupported constructs and conflicts rather than silently drop them.

## Phonetic and prosodic fidelity
Separate historical symbolic fidelity from modern linguistic fidelity. German `EU` maps to `AOIY` in the sample; modern German /ɔʏ̯/ is a possible intended pronunciation, not a verified literal mapping. Repeated `/H` in CH rules may approximate sounds absent from the classic inventory; do not assume that repetition maps to a modern fricative. Tokenize classic phoneme mnemonics before mapping; retain boundaries, stress and punctuation separately. Establish mappings from the Narrator documentation, then validate with language-specific examples and listening. Stress and emphasis cannot automatically be equated with neural pitch/duration controls.

## Pipeline integration
The primary target is the modern voice pipeline. A direct interpreter can feed a phonetic adapter producing the symbols accepted by a modern model. SpeechCore is not a proposed pipeline dependency or integration target. Alternatively convert rules to eSpeak NG and use its existing frontend. Upstream Piper documents raw phoneme input; this does not establish support in the AROS Piper Faber integration. Check the exact frontend API, model phoneme-ID map, normalization, stress and boundary symbols. Unsupported symbols must be diagnosed. A compatible model may synthesize converted phonemes without retraining, but a phoneme sequence alone cannot guarantee a regional accent, rhythm or intonation. A model trained on another language is not made multilingual by changing the frontend.

## SpeechCore: lateral reference only

The AROS [translator implementation](https://github.com/aros-development-team/AROS/blob/master/workbench/libs/speechcore/translate.c) was inspected separately. SCTranslateWith accepts SCTranslatorData tables; SCTranslate uses SCDefaultTranslator. TryRules walks bucket entries and accepts the first matching literal and contexts. MatchContext and Wildcard implement fixed contextual operators; StressPass inserts a default stress marker under certain conditions. Normalise maps bytes >= 0x80 to spaces and uppercases ASCII. Thus the current translator cannot directly preserve German non-ASCII graphemes, and its fixed operator semantics cannot be assumed equivalent to V42/V43 accent syntax. No .accent loader is evident in this inspected translation unit; a full subsystem audit was not performed.

These algorithms and table structures are optional references for reuse, not reasons to extend SpeechCore or introduce it into modern voice processing. The research remains focused on native interpretation, conversion or selective adaptation for modern frontends and neural synthesis. No dependency audit of the current AROS modern pipeline has been completed, and no code reuse decision is made.

## Validation reference
Compare original translator output, converted output and native modern frontend output on a shared corpus. Include Haus, heute, ich, Bach, abbreviations such as bzw., year ranges and subtraction expressions. Test competing rules, class repetitions, boundaries, case, encoding, empty outputs, punctuation and prosody. Record rule coverage, unsupported constructs, phoneme inventory coverage and pronunciation differences; distinguish symbolic comparison from native-speaker listening and actual audio synthesis. No conversion or synthesis experiment has yet been performed.

## Historical resources and references
- Translator V42 archive: https://aminet.net/package/util/libs/translator42
- V43 update: https://aminet.net/package/util/libs/Tran43pch
- https://wiki.amigaos.net/wiki/Translator_Library
- https://wiki.amigaos.net/wiki/Narrator_Device
- https://github.com/espeak-ng/espeak-ng/blob/master/docs/dictionary.md
- https://github.com/espeak-ng/espeak-ng/blob/master/docs/voices.md
- https://github.com/OHF-Voice/piper1-gpl/blob/main/docs/CLI.md
- https://github.com/OHF-Voice/piper1-gpl/blob/main/docs/TRAINING.md
- https://github.com/kylebgorman/pynini

Historical Portuguese and other language resources have been reported in archive listings; exact contents, variants and licenses require independent inspection. Related research: [historical survey](classic-amiga-speech-survey.md) and [evolution](classic-amiga-speech-evolution.md).

## Conclusion
Reuse is technically well motivated, especially for lexical and contextual pronunciation knowledge. Neither native interpretation nor conversion is mandatory. Exact compatibility, acoustic fidelity, full grammar, original licensing and local backend integration remain open. Preserve provenance and obtain appropriate permission before redistributing originals or derived linguistic resources. No roadmap or implementation changes follow from this research alone.
