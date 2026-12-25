---
name: test-driven-dev
description: "Matches testing to risk for any language or stack. Reproduces bugs first, writes the failing test first for high-risk behavior, and proves the rest with end-to-end checks. Load when implementing a feature, fixing a bug, or deciding which tests a change needs."
---

# Test-Driven Development (Risk-Matched)

> **Scope:** Which proof a change needs, and when the test comes first. Any language or framework.

Match the proof to the harm of a failure, not to the size of the change. Tests that an agent writes alone repeat its own reading of the request. They can pass while the product is wrong.

## Pick The Level

| Level | Use for | Required proof |
|---|---|---|
| **Low** | Copy, styling, docs, prototypes, local scripts | Existing checks pass. Look at the result. Add no tests. |
| **Normal** | Shipped behavior that is easy to revert | One end-to-end check that acts as the user does. Add a test only for a stated requirement. |
| **High** | Money, auth, security, user data, migrations, public APIs, concurrency | Failing test first, then the cycle below, an end-to-end check, and a fresh-context review. |

- If two levels fit, use the higher level.
- State the level and the reason in the PR.
- The user or the repository can set a stricter level. Obey it.

## The Cycle (High Risk, Or On Request)

1. **RED** - Write one failing test that names the behavior. Confirm that it fails for the intended reason.
2. **GREEN** - Make the smallest change that passes.
3. **REFACTOR** - Clean up while the suite stays green.
4. **PROVE** - Observe the running product: browser, CLI, or API.

## Rules For Every Level

- **Reproduce a bug before you fix it.** Use the path of the user. The check must fail before the fix and pass after it. See `failure-to-regression`.
- Take the expected result from the requirement, never from the implementation.
- Tests that a human wrote are the source of truth. Do not edit one to get a pass. Ask first.
- Run the existing suite. A red suite stops the work.
- Test the public contract, not internals. Prefer real dependencies to mocks.
- For high risk, cover empty, null, zero, maximum, concurrent, and timeout inputs.
- Move a repeated check into lint, types, or CI.

## Anti-Patterns

| Anti-Pattern | Fix |
|---|---|
| Test that copies the implementation | Delete it, or assert the requirement |
| Test that searches source text | Run the behavior and assert the result |
| Mocks hide the failure | Use the real dependency at the boundary |
| Coverage as the goal | Cover the risks, not the lines |
| Low level chosen to save time | Name the harm if it fails, then choose again |

## Verification

- The PR names the level and shows its required proof.
- High risk: the new test fails without the implementation.
- Web: `chrome-devtools-axi` shows zero console errors. API or CLI: the real call returns the expected result.
- Open-ended output: grade it with `llm-as-verifier`, not with false binary assertions.

## Invocation

Load when:

- Implementing a feature or fixing a bug
- Deciding how much testing a change needs
- The user says "test", "TDD", "make it pass", or "prove it works"
