# Native facial biometric authentication

Culminating reference delivery of [Computer Vision](computer-vision-roadmap.md), not its scope limit. Planned only.

Prefer local one-to-one verification of a claimed account, with explicit enrollment and consent, multiple-face rejection, quality checks, alignment, embeddings and calibrated decision thresholds. Audit AROS PAM/security/login and trust boundaries before choosing integration. Do not claim OS protection if only a desktop lock is enforced.

Require protected templates, restricted access, revocation/deletion, secure enrollment and recovery, no raw image retention by default, bounded attempts, password fallback and fail-closed biometric decisions on camera/model/service errors. Assess whether the OS can actually enforce template and process isolation; document residual limitations.

Test presentation attacks (photos, screens, replay and relevant masks), capture injection and tampering; RGB liveness alone is not proof of security. Evaluate IR/depth and emitter capabilities where available. Measure false acceptance/rejection and presentation attack error rates across representative users, lighting and devices; document dataset, thresholds, sample sizes and uncertainty. Establish acceptance thresholds before production qualification. Do not claim Windows Hello equivalence.

CV15 requires native end-to-end login, enrollment/revocation, offline operation, failure recovery, security review and regression evidence. Experimental demonstrations must be labeled as such and must not replace existing authentication until qualified.
