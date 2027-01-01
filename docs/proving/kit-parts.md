# Kit parts workflow checks

## Approved project worker on 2027-01-01

One owner-requested Qwen Token Plan call through the local bridge on port 8096 completed a synthetic
`web/library@1` consumer. The standard process used a human-supplied plan in a new installation.
The daemon froze only `demo/step@1` and restarted before plan adoption. The operator provided the same
one-call approval again. The worker received the interface and three consumer tests. It wrote only
`src/advance.js`. The local gate and integration passed for zero, negative and fractional inputs. The
delivered `src/step.js` matched the checked release byte for byte. No repair or second call was needed.

| Evidence | Value |
| --- | --- |
| Worker | `qwen4-35b-a3b`, two bridge slots, one worker, provider default seed |
| Request | Apply a single step twice in an ES module |
| Released manifest SHA-256 | `b60891fd20a79eade3b826f6b94093dd4fd6bb143e58f8091c13dbbff4f0a21b` |
| Kit content hash | `03b3b6d34eff2f9b1b0040c9d6350164b144c07a` |
| Sub0Canvas revision | `73873bbc66f4b22a26d1372aa1842341dbe87bf8` |
| Bridge counter changes | 1 call, 1,480 input tokens, 39 output tokens, 0 cached tokens |

The plan chose the approved step over duplicating the increment. This checks contract reuse and the
permission boundary for one worker. It does not measure time or token savings, automate selection,
authorise external sources or establish isolation for untrusted code.

## Local development

On 2027-01-01 `test_part_development` used a scripted loopback engine with the real daemon, Node gate
and integration on Sub0Canvas `73873bbc66f4b22a26d1372aa1842341dbe87bf8`. It created a doubling library,
repaired a refinement that broke doubling, stopped at the component, restarted, refused a damaged lock
and resumed after restoration. The fork used Canvas. Independent replacement used a session worker.
Each retained the original tests and left the base unchanged. Skipped-only and comment-only change
files failed the gate. A separate planned workflow read the frozen brief, assigned a tester and a
developer, added string rejection and passed five tests. The operator captured the new version.

`test_planner` covers a per-module fork without a replacement stub. `test_part_workflow` checks direct
and transitive consumer lookup. `test_hosted_parts` checks that an approved worker cannot adopt a
development plan. These scripted tests require no hosted provider. They exercise the workflow and
permissions without measuring a model's ability to select a part.

## Reproduction

After [building every target under the machine lease](../dev/dev-setup.md), run the offline CTest
`test_hosted_parts` on a Unix host. The recording adapter inspects the actual worker prompt and writable
paths. Separate installations check missing grants, transitive pins, licence restrictions, restart,
changed approvals and a changed lock while the worker is queued. `test_part_workflow` exercises the
personal catalogue and the browser consumer. Neither CTest contacts a model.

Only on a fresh owner request, follow the [host and provider checks](../dev/model-providers.md) and
run the following under the machine lease. The fixture uses the Token Plan adapter, runs preflight
and allows one synthetic worker call. It removes its disposable installation on exit.

```bash
python3 -I tests/test_hosted_parts.py out/build/default/sub0squad --live-token-plan
```
