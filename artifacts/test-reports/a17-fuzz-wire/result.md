# A-17: wire parser fuzzing (host, not QNX)

`make -C qnx fuzz`: 2 000 000 seeded mutations of valid frames through the framer and `wire_parse()`
(every role), gcc with ASan and UBSan. Result: no sanitizer findings.

Not coverage-guided: the harness also exposes `LLVMFuzzerTestOneInput` for libFuzzer once clang is available.

D-04 (fast-stop vs lease-only stop) comparison: not run. It needs the QNX target.
