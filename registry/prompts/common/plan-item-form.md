{{! The one copy of the plan-4 item form: the planner, the architect's division and the triage packet render it. Its minTests is the value checkPlan always accepts. }}
  {"id":"test-<area>","title":"<short title>","goal":"<one sentence>","files":["tests/<area><test suffix>"],"deps":[],"complexity":1,
   "card":{"context":"<what the piece is for, 1-2 sentences>","contract":"<the exact interface and behaviour>","acceptance":["<an observable check>"],"include":[],"notes":[],"examples":["<input> = <exact result>"]},
   "gate":{"tests":["tests/<area><test suffix>"],"minTests":3}},
  {"id":"dev-<area>","title":"<short title>","goal":"<one sentence>","files":["<source file>"],"deps":["test-<area>"],"complexity":2,
   "card":{"context":"<1-2 sentences>","contract":"<the same contract>","acceptance":["every test in tests/<area><test suffix> passes"],"include":["tests/<area><test suffix>"],"notes":[],"examples":["<the same worked examples>"]},
   "gate":{"tests":["tests/<area><test suffix>"],"minTests":3}}

