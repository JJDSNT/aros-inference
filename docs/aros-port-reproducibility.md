# Reproducibility of external AROS ports

This owner-approved requirement applies to every new or changed port or adaptation of an external library for AROS, including experiments and work that stops at a compiler or linker checkpoint. Include its recipe with the increment that introduces the adaptation.

Version these inputs in this repository:

- Exact upstream revisions, archive URLs and integrity hashes, including transitive sources and host generators. Identify the matching AROS source, SDK, architecture, image and toolchain.
- All project-specific changes, including patches, generated configuration inputs, dependency options, compiler/linker flags and build order. Record upstream and local patches separately.
- Scripts that acquire and verify inputs, apply the patches and configure and build from fresh source trees. Document licensed or separately supplied prerequisites and their identities.
- Licensing and notice locations for each input, along with any redistribution constraints. Retain attribution for copied code and generated packages where required.
- Commands and expected outcomes for a clean rebuild and a smoke test or a known blocked checkpoint. Record what was executed, on which target and where it stopped.

Ignored work directories such as `.voice-work` may hold verified downloads, extracted sources, generated outputs and raw logs. Keep prerequisite patches, source changes, commands and configuration in Git. A developer should be able to remove the build cache and recreate the documented result using the checkout, the specified AROS SDK and the pinned inputs. A failed experimental port can meet this requirement by reliably reproducing its current checkpoint.

[ONNX Runtime build recipe](../ports/onnxruntime/README.md) · [Earlier port regularization backlog](../AI_context/issues/ISSUE-0024.md)
