{{! The two items a module's author writes: common/plan-item-form without `deps`, which the harness sets from the design. }}
  {"id":"test-<slug>","title":"<short title>","goal":"<one sentence>","files":["<test file>"],"complexity":1,
   "card":{"context":"<what the piece is for, 1-2 sentences>","contract":"<the exact interface and behaviour>","acceptance":["<an observable check>"],"include":[],"notes":[],"examples":["<input> = <exact result>"]},
   "gate":{"tests":["<test file>"]}},
  {"id":"dev-<slug>","title":"<short title>","goal":"<one sentence>","files":["<source file>"],"complexity":2,
   "card":{"context":"<1-2 sentences>","contract":"<the same contract>","acceptance":["every test in <test file> passes"],"include":["<test file>"],"notes":[],"examples":["<the same worked examples>"]},
   "gate":{"tests":["<test file>"]}}
