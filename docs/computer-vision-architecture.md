# Computer vision architecture

Proposal under [CV roadmap](computer-vision-roadmap.md). Keep model/session/request lifetimes, explicit tensor ownership and backend capabilities. Prefer existing ABI; add capabilities only on demonstrated gaps. ORT vision profile is a candidate, not a mandatory backend; compare ncnn and OpenCV DNN. Do not mandate a universal graph IR.

Capture belongs to VHI/Poseidon; consumers negotiate formats and own frame lifetimes. OpenCV provides reusable classical processing and optional DNN independently of inference.library. A pipeline may wrap VHI buffers in cv::Mat only while ownership, stride and lifetime permit, convert to model-specific tensors, execute inference and decode outputs. Avoid mandatory OpenCV dependency in the inference core. Compare direct OpenCV facial APIs against inference-backed pipelines.

Bound image dimensions, byte arithmetic, queues and allocations. Define timestamps, stale-frame/drop policy, cancellation and quiescence. Audit the shared execution gate and synchronous named-tensor path before promising asynchronous vision or parallel execution. Measure voice/vision/language contention. Preserve backend-specific state in sessions, not global application state.

Biometric enrollment, template storage, thresholds, liveness policy and login decisions belong outside the generic inference runtime. Integrate through audited native authentication contracts. No agent, MCP, network or KITT dependency.

[OpenCV sub-roadmap](opencv-roadmap.md) · [Authentication](facial-authentication.md)
