{{! The one copy of the plan-4 item form for an author who divides the work: the planner, the architect's division and the triage packet render it (a module's author is given planner/module-card-form). Its gate names the test files only: the harness sets how many tests it asks for. }}
  {"id":"test-<area>","title":"<short title>","goal":"<one sentence>","files":["tests/<area><test suffix>"],"deps":[],"complexity":1,
   "card":{"context":"<what the piece is for, 1-2 sentences>","contract":"<the exact interface and behaviour>","acceptance":["<an observable check>"],"include":[],"notes":[],"examples":["<input> = <exact result>"]},
   "gate":{"tests":["tests/<area><test suffix>"]}},
  {"id":"dev-<area>","title":"<short title>","goal":"<one sentence>","files":["<source file>"],"deps":["test-<area>"],"complexity":2,
   "card":{"context":"<1-2 sentences>","contract":"<the same contract>","acceptance":["every test in tests/<area><test suffix> passes"],"include":["tests/<area><test suffix>"],"notes":[],"examples":["<the same worked examples>"]},
   "gate":{"tests":["tests/<area><test suffix>"]}}

