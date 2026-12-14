const CONST = { pi: Math.PI, e: Math.E, tau: 2 * Math.PI };

function factorial(n) {
  if (!Number.isInteger(n) || n < 0 || n > 170) throw new Error('factorial needs an integer in 0..170');
  let r = 1;
  for (let i = 2; i <= n; i++) r *= i;
  return r;
}

function tokenize(s) {
  const out = [];
  let i = 0;
  while (i < s.length) {
    const c = s[i];
    if (/\s/.test(c)) { i++; continue; }
    if (/[0-9.]/.test(c)) {
      let j = i;
      while (j < s.length && /[0-9.]/.test(s[j])) j++;
      if ((s[j] === 'e' || s[j] === 'E') && /[0-9+\-]/.test(s[j + 1] || '')) {
        let k = j + 1;
        if (s[k] === '+' || s[k] === '-') k++;
        if (/[0-9]/.test(s[k] || '')) { while (/[0-9]/.test(s[k] || '')) k++; j = k; }
      }
      out.push({ t: 'num', v: parseFloat(s.slice(i, j)) });
      i = j;
      continue;
    }
    if (/[A-Za-z_]/.test(c)) {
      let j = i;
      while (j < s.length && /[A-Za-z0-9_]/.test(s[j])) j++;
      out.push({ t: 'id', v: s.slice(i, j) });
      i = j;
      continue;
    }
    if ('+-*/^%!(),'.includes(c)) { out.push({ t: c }); i++; continue; }
    throw new Error(`unexpected character '${c}'`);
  }
  out.push({ t: 'end' });
  return out;
}

export function evaluate(expr, options = {}) {
  const k = options.degrees ? Math.PI / 180 : 1;
  const t = tokenize(String(expr));
  let p = 0;
  const isOp = (o) => t[p].t === o;
  const f1 = {
    sin: (a) => Math.sin(a * k), cos: (a) => Math.cos(a * k), tan: (a) => Math.tan(a * k),
    asin: (a) => Math.asin(a) / k, acos: (a) => Math.acos(a) / k, atan: (a) => Math.atan(a) / k,
    sinh: Math.sinh, cosh: Math.cosh, tanh: Math.tanh, ln: Math.log, log: Math.log10, log2: Math.log2,
    sqrt: (a) => { if (a < 0) throw new Error('sqrt of a negative number'); return Math.sqrt(a); },
    cbrt: Math.cbrt, abs: Math.abs, exp: Math.exp, floor: Math.floor, ceil: Math.ceil, round: Math.round, fact: factorial,
  };
  const f2 = { pow: Math.pow, min: Math.min, max: Math.max };

  function expression() {
    let l = term();
    while (isOp('+') || isOp('-')) { const o = t[p++].t; const r = term(); l = o === '+' ? l + r : l - r; }
    return l;
  }
  function term() {
    let l = unary();
    while (isOp('*') || isOp('/') || isOp('%')) {
      const o = t[p++].t;
      const r = unary();
      if (o === '*') l *= r;
      else { if (r === 0) throw new Error(o === '/' ? 'division by zero' : 'modulo by zero'); l = o === '/' ? l / r : l % r; }
    }
    return l;
  }
  function unary() {
    if (isOp('-')) { p++; return -unary(); }
    if (isOp('+')) { p++; return unary(); }
    return power();
  }
  function power() {
    const b = postfix();
    if (isOp('^')) { p++; return Math.pow(b, unary()); }
    return b;
  }
  function postfix() {
    let v = primary();
    while (isOp('!')) { p++; v = factorial(v); }
    return v;
  }
  function primary() {
    const tok = t[p];
    if (tok.t === 'num') { p++; return tok.v; }
    if (tok.t === 'id') {
      p++;
      if (isOp('(')) {
        p++;
        const args = [];
        if (!isOp(')')) { args.push(expression()); while (isOp(',')) { p++; args.push(expression()); } }
        if (!isOp(')')) throw new Error("expected ')'");
        p++;
        if (f1[tok.v]) { if (args.length !== 1) throw new Error(`${tok.v} takes 1 argument`); return f1[tok.v](args[0]); }
        if (f2[tok.v]) { if (args.length !== 2) throw new Error(`${tok.v} takes 2 arguments`); return f2[tok.v](args[0], args[1]); }
        throw new Error(`unknown function '${tok.v}'`);
      }
      if (tok.v in CONST) return CONST[tok.v];
      throw new Error(`unknown name '${tok.v}'`);
    }
    if (tok.t === '(') { p++; const v = expression(); if (!isOp(')')) throw new Error("expected ')'"); p++; return v; }
    throw new Error(`unexpected token '${tok.t}'`);
  }

  const v = expression();
  if (t[p].t !== 'end') throw new Error(`unexpected token '${t[p].t}'`);
  return v;
}
