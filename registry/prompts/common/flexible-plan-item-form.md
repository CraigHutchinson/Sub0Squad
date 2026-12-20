{{! The flexible division item form allows a part to own code and tests together. }}
  {"id":"<part>","title":"<short title>","goal":"<one deliverable>","files":["<owned source or test files>"],"deps":["<other part ids when needed>"],"complexity":2,
   "card":{"context":"<part purpose>","contract":"<exact interface and behaviour>","acceptance":["<observable check>"],"include":["<external test or interface path when needed>"],"notes":[],"examples":["<input> = <exact result>"]},
   "gate":{"tests":["<owned or eligible test path>"],"minTests":1}}
