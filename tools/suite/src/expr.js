// SPDX-License-Identifier: Apache-2.0
// The theme expression language: total, bounded, no I/O. Compiled to a token
// stream at pack time; the shell never parses a string at 60 Hz.

const VARS = new Set(['t', 'f', 'i', 'd', 'w', 'h']);
const FUNCS = { sin: 1, cos: 1, abs: 1, min: 2, max: 2, clamp: 3, floor: 1 };

export function compileExpr(src) {
  const toks = tokenize(src);
  const out = [];
  const ops = [];
  let prev = null;
  for (const t of toks) {
    if (t.type === 'num') out.push({ op: 'push', v: t.v });
    else if (t.type === 'var') out.push({ op: 'var', n: t.v });
    else if (t.type === 'fn') ops.push(t);
    else if (t.type === '(') ops.push(t);
    else if (t.type === ')') {
      while (ops.length && ops[ops.length - 1].type !== '(') out.push(toOp(ops.pop()));
      if (!ops.length) throw new Error('unbalanced )');
      ops.pop();
      if (ops.length && ops[ops.length - 1].type === 'fn') out.push(toOp(ops.pop()));
    } else {
      const p = prec(t.v);
      while (ops.length && ops[ops.length - 1].type === 'op' && prec(ops[ops.length - 1].v) >= p) {
        out.push(toOp(ops.pop()));
      }
      ops.push(t);
    }
    prev = t;
  }
  while (ops.length) {
    const o = ops.pop();
    if (o.type === '(') throw new Error('unbalanced (');
    out.push(toOp(o));
  }
  if (out.length === 0) throw new Error('empty expression');
  if (out.length > 64) throw new Error(`expression too long: ${out.length} ops (max 64)`);
  return out;
}

function toOp(t) {
  if (t.type === 'fn') return { op: 'call', f: t.v, n: FUNCS[t.v] };
  if (t.type === 'op') return { op: 'bin', o: t.v };
  return { op: t.v };
}

function prec(o) { return o === '+' || o === '-' ? 1 : o === '*' || o === '/' ? 2 : 3; }

function tokenize(src) {
  if (typeof src !== 'string') throw new Error('expression must be a string');
  const out = [];
  let i = 0;
  while (i < src.length) {
    const c = src[i];
    if (/\s/.test(c)) { i++; continue; }
    if (/[0-9.]/.test(c)) {
      let j = i;
      while (j < src.length && /[0-9.]/.test(src[j])) j++;
      const v = Number(src.slice(i, j));
      if (!Number.isFinite(v)) throw new Error(`bad number at ${i}`);
      out.push({ type: 'num', v });
      i = j; continue;
    }
    if (/[a-zA-Z_]/.test(c)) {
      let j = i;
      while (j < src.length && /[a-zA-Z0-9_]/.test(src[j])) j++;
      const name = src.slice(i, j);
      if (VARS.has(name)) out.push({ type: 'var', v: name });
      else if (FUNCS[name] !== undefined) out.push({ type: 'fn', v: name });
      else throw new Error(`unknown identifier '${name}'`);
      i = j; continue;
    }
    if ('+-*/'.includes(c)) { out.push({ type: 'op', v: c }); i++; continue; }
    if (c === '(') { out.push({ type: '(' }); i++; continue; }
    if (c === ')') { out.push({ type: ')' }); i++; continue; }
    throw new Error(`unexpected character '${c}' at ${i}`);
  }
  return out;
}

export function evalExpr(ast, env) {
  const st = [];
  for (const t of ast) {
    if (t.op === 'push') st.push(t.v);
    else if (t.op === 'var') st.push(env[t.n] || 0);
    else if (t.op === 'bin') {
      const b = st.pop(), a = st.pop();
      st.push(t.o === '+' ? a + b : t.o === '-' ? a - b : t.o === '*' ? a * b : a / b);
    } else if (t.op === 'call') {
      const args = st.splice(st.length - t.n, t.n);
      st.push(Math[t.f](...args));
    }
  }
  return st[0];
}
