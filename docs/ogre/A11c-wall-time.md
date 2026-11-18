# Frame timing verification

Ran the A06 Compound command with --fixed-step and --perf. The timer starts
before simulation and closes after EndDrawing returns. Samples are buffered
before screenshot readback, PNG compression and reporting.

Validated all 210 one-based frame IDs against the contiguous sequence 31–240.
Mean of the printed samples was 20.333730 ms. The section report printed
20.334 ms. This supersedes the incomplete wall interval in A06.
Full output is local at build/ogre-baseline/followup/c.log.

