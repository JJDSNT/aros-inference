# Vision

Enable AROS applications to execute inference through native services independent of a particular model runtime or accelerator vendor. The intended production deliverable is the inference layer, with model/session lifecycle, backend selection, capability negotiation and safe execution. AROS agents are one consumer, not a dependency.

Investigate the supporting heterogeneous compute architecture through representative CPU, GPU, NPU and virtual accelerator cases. Use bounded PoCs to demonstrate feasible native abstractions and identify missing OS services. Do not build a complete production compute subsystem within this project. Support for additional physical hardware is evidence- and feasibility-driven, not a promise.
