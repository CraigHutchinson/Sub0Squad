import test from 'node:test';
import assert from 'node:assert/strict';
import { words, textStats } from '../src/stats.js';

test('words are split on any white space', () => assert.deepEqual(words('one  two\nthree\tfour'), ['one', 'two', 'three', 'four']));
test('an empty text has no words', () => assert.deepEqual(words('   '), []));
test('words and characters are counted', () => assert.deepEqual(textStats('to be or'), { words: 3, characters: 8, longest: 'to' }));
test('the longest word is the first of equals', () => assert.equal(textStats('aa bbb ccc').longest, 'bbb'));
test('an empty text has no longest word', () => assert.deepEqual(textStats(''), { words: 0, characters: 0, longest: '' }));
