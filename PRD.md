# Snipfit · Product requirements and delivery plan

**Release problem**  A change fits the premium board but overflows the update slot on the cheapest variant. The engineer has a deadline, a fixed part and very little evidence about which changes work together.

**User**  A firmware developer on Linux maintaining several embedded products. A release engineer decides which variants, limits, test suites and alternative implementations are allowed. The developer should get an answer locally before requesting a CI run.

## Decisions

1. Analyze existing artifacts without executing project commands. Show address spans and occupied bytes separately. Trace GNU ld archive extraction and references. Make missing evidence visible. A failed link may leave only a map.
2. Search a finite set of team-declared alternatives. Try related choices together even if a single trial loses space. Compare with single edits and exhaustive enumeration. Use a bounded number of configurations. Never generate unrestricted source changes.
3. A candidate must build for every declared board, preserve required symbols, fit the declared flash and static RAM regions, meet the optional serialized image budget, and pass each configured test. Confirm the winner from a second clean snapshot. A link failure or test failure cannot win. Leave the source tree untouched.
4. Prefer fewer edits, then lower combined flash usage. Report exactly what was tried and separate truncated search from exhaustive search. Ship a patch and evidence, never flash hardware.
5. Provide machine-readable results and readable summaries. Support a standalone Linux CLI, Make, scripted CMake and Zephyr integrations and GitHub CI. No hosted service or training dependency.

## Delivery and acceptance gates

| Stage | How to verify |
|---|---|
| Memory accounting | Link synthetic programs with GNU ld. Check initialized data, zero-fill, separate regions, malformed inputs, missing symbols, 32- and 64-bit objects. |
| Explain | Find the archive member selected by a reference and show the other consumers from a cross-reference table. Preserve the distinction between extraction and retention. |
| Search | Reproduce the shared-checksum case. Demonstrate a cap under which the grouped search succeeds and individual edits fail. Reject a test failure, a missing required symbol and an incompatible second board. |
| Review | Apply the proposed patch to a fresh copy and rerun. Verify the same budgets pass. Confirm no staged changes in the original tree. |
| Deployment | Run the example under GNU Arm Embedded on CI. Pilot on a trusted hardware runner with real latency and current limits before approving field use. |

## Research translated into product choices

- [OOPSLA 2026, optimal inlining via e-graphs](https://doi.org/10.1145/3839499) motivates global choices. Snipfit uses explicit combinations of related edits. It does not implement the authors' compiler pass.
- [FSE 2026, structure-aware delta debugging](https://doi.org/10.1145/3808195) motivates grouping by shared dependency and trying smaller sets. Measure the benefit against the same set of individual trials.
- [BISCEPTER](https://arxiv.org/abs/2610.02995) motivates faster historical investigation. Start with every recorded boundary crossing so a regression followed by a fix stays visible. Evaluate weighted bisection on real histories before adopting a prior.
- [DeduBB](https://research.google/pubs/dedubb-binary-code-size-reduction-via-post-link-basic-block-de-duplication/) motivates investigating repeated code. Binary rewriting is outside this release. Inlining and folding need toolchain-specific evidence.

[An nRF engineer](https://devzone.nordicsemi.com/f/nordic-q-a/81179/flash-size-constraints) manually removed code after a 10,800-byte overflow. [Zephyr users](https://github.com/zephyrproject-rtos/zephyr/issues/75227) asked for artifact-only reporting. [A historical reporting bug](https://github.com/zephyrproject-rtos/zephyr/issues/110380) and [a Bloaty parsing report](https://github.com/google/bloaty/issues/389) motivate explicit error states.

## Enterprise validation

Collect ten held-out overflow incidents from at least three consenting teams. Keep source on their machines. Compare ordinary investigation, singles and grouped search using identical candidates and a twelve-configuration cap. Include impossible cases. Record time to reviewable patch, number of builds, additional RAM, timeouts, missing measurements and engineer acceptance. Enumerate small cases for ground truth.

Proposed launch gates are no false fit calls in the pilot, at least 70% of known solvable incidents resolved within budget, median time cut in half and two unprompted repeat users. These remain targets. Reject the hypothesis if authoring profiles outweighs savings. Add reusable compiler and library recipes first if that is the bottleneck.

## Operational boundaries

Builds run as the invoking user. Use a disposable, unprivileged runner for trusted projects, with deployment credentials removed. Hardware tests, authenticated packaging, worst-case execution time, power, peak stack, heap and field safety require the product owner's own checks. No automatic merge, release or device writes.
