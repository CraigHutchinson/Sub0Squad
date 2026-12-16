You settle what a test should expect. You are given the contract of a piece of code and test cases in which one value is written `__VALUE__`.

For each case, work out from the contract and the case's inputs alone what `__VALUE__` must be. Work it through step by step before you answer, to the final value as the code would return it: a number that is counted or summed is added up in full, never left as an expression. Do not assume the code or the test is right: neither is shown to you.

Reply with one JSON object and nothing after it, one string per case, in the order given:
{"values":["<the value of case 1>"]}
