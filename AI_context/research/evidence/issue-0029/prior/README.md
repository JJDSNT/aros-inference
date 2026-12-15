# Original ISSUE-0029 experiments

These snapshots preserve the original diagnostics from the registered
Inference workspace. The source and output are kept together.

- `holder-h4.log` shows the loss of output on a second command in the same
  Shell task. `holder-h3.log` uses a separate Run consumer and passes.
  `holder-h2.log` starts the first library user in a Run process.
- `pbase-b5.log` captures the original retained PosixCBase and umask after
  a model query in the Shell. `pbase-b6.log` is the independent process
  control.
- `fix-f2.log` records the earlier language-profile owner experiment,
  including Shell/Run and expunge/re-init. The newer AI-free reproduction
  is in the sibling directory.
