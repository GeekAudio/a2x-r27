Candidate-only process routing used for the official sample tests.

This source is test infrastructure, excluded from the runtime repair build.
The original local test executable linked this library with LC_LOAD_DYLIB so
SwiftPM environment cleanup did not drop candidate selection. It preserved
argv, file actions, spawn attributes and normal sandbox restrictions. Thin
ordinary ARM64 macOS executables only; native/fat/script/suid paths pass through.
Do not deploy it as a system dispatcher or re-inject stripped environment keys.

To compile for a private workspace, define A2X_TEST_CANDIDATE_ROOT to the exact
absolute candidate directory (without trailing slash) and A2X_LINKED_TEST_HOST
to the exact absolute workspace test host. Without A2X_LINKED_TEST_HOST it uses
A2X_TEST_HOST from the caller's environment, which does not cover cleaned child
environments. The host must be inside that root and must match the actual
executable path. The only packaging change is replacing the original local
root literal with A2X_TEST_CANDIDATE_ROOT; this portable copy has not been rerun
because the owner requested a pause. The tested local hashes and coverage are
in evidence/process-test-manifest.json and the official build records.

The linked test host differs from v45 by a test LC_LOAD_DYLIB and a fresh ad-hoc
signature; interpreter code bytes were unchanged before signing. The tested
repair library remained candidate/v45-foundation-collections/liba2x-long-double.dylib.
This repository does not include the linked test host or any generated binary.
