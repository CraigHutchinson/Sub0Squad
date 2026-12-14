import test from 'node:test';
import assert from 'node:assert/strict';
import { evaluate } from '../src/calc.js';

const near = (a, b) => assert.ok(Math.abs(a - b) <= 1e-9 * (1 + Math.abs(b)), `${a} is not near ${b}`);

test('arithmetic and precedence', () => {
  near(evaluate('2+3*4'), 14);
  near(evaluate('(2+3)*4'), 20);
  near(evaluate('10/4'), 2.5);
  near(evaluate('10%3'), 1);
  near(evaluate('2*(3+(4-1)*2)'), 18);
});
test('power is right associative and binds tighter than unary minus', () => {
  near(evaluate('2^3^2'), 512);
  near(evaluate('-2^2'), -4);
  near(evaluate('2^-1'), 0.5);
  near(evaluate('2^10'), 1024);
});
test('factorial', () => { near(evaluate('5!'), 120); near(evaluate('0!'), 1); near(evaluate('3!!'), 720); });
test('decimals and exponents', () => { near(evaluate('.5+.5'), 1); near(evaluate('1.5e2+1'), 151); });
test('unary signs', () => { near(evaluate('--3'), 3); near(evaluate('+4'), 4); });
test('trigonometry in radians', () => {
  near(evaluate('sin(pi/6)'), 0.5); near(evaluate('cos(0)'), 1); near(evaluate('tan(pi/4)'), 1);
});
test('trigonometry in degrees', () => {
  near(evaluate('sin(30)', { degrees: true }), 0.5); near(evaluate('cos(60)', { degrees: true }), 0.5);
  near(evaluate('asin(1)', { degrees: true }), 90); near(evaluate('atan(1)', { degrees: true }), 45);
});
test('logarithms and roots', () => {
  near(evaluate('ln(e)'), 1); near(evaluate('log(1000)'), 3); near(evaluate('log2(8)'), 3);
  near(evaluate('sqrt(16)'), 4); near(evaluate('cbrt(27)'), 3);
});
test('rounding and other functions', () => {
  near(evaluate('abs(-7.5)'), 7.5); near(evaluate('floor(2.7)'), 2); near(evaluate('ceil(2.1)'), 3); near(evaluate('round(2.5)'), 3);
  near(evaluate('pow(2,8)'), 256); near(evaluate('max(3,7)'), 7); near(evaluate('min(3,7)'), 3); near(evaluate('fact(6)'), 720);
});
test('constants', () => { near(evaluate('pi*2'), 6.283185307179586); near(evaluate('tau/2'), Math.PI); });
test('nested calls', () => { near(evaluate('max(sin(pi/2),cos(0))+1'), 2); near(evaluate('sqrt(pow(3,2)+pow(4,2))'), 5); });
test('invalid input throws', () => {
  for (const bad of ['1/0', '5%0', '2+', '(1+2', 'foo(1)', 'sin(1,2)', '2 $ 3', 'sqrt(-1)', 'unknown', '1.5!', '()'])
    assert.throws(() => evaluate(bad), Error, bad);
});
