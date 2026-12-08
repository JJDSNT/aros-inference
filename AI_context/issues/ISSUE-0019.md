# ISSUE-0019 — E3 asynchronous execution

Status: experimental contract research, awaiting owner approval before adding public vectors.

Introduce bounded async submission and native completion while preserving E1 and E2 synchronous behavior through shared dispatch. Validate Request ownership, cancel races, Session ordering, buffer retention, cooperative shutdown and module expunge on hosted x86_64. Preserve task affinity at public boundaries, serialize backend execution conservatively, and design ahead for iterative partial results. No language model, diffusion runtime, accelerator or agent integration is in E3 scope.

- [Experimental contract](../../docs/e3-async-proposal.md)
- [Exec and MCP audit and preflight](../research/2026-12-07-e3-async-research.md)
