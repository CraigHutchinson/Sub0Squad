import math


class _Parser:
    def __init__(self, text, degrees):
        self.s, self.degrees, self.pos = text, degrees, 0

    def run(self):
        v = self.expr()
        self.skip()
        if self.pos != len(self.s):
            raise ValueError("unexpected '%s'" % self.s[self.pos])
        return v

    def skip(self):
        while self.pos < len(self.s) and self.s[self.pos].isspace():
            self.pos += 1

    def eat(self, c):
        self.skip()
        if self.pos < len(self.s) and self.s[self.pos] == c:
            self.pos += 1
            return True
        return False

    def expr(self):
        v = self.term()
        while True:
            if self.eat("+"):
                v += self.term()
            elif self.eat("-"):
                v -= self.term()
            else:
                return v

    def term(self):
        v = self.unary()
        while True:
            if self.eat("*"):
                v *= self.unary()
            elif self.eat("/"):
                d = self.unary()
                if d == 0:
                    raise ValueError("division by zero")
                v /= d
            elif self.eat("%"):
                d = self.unary()
                if d == 0:
                    raise ValueError("modulo by zero")
                v = math.fmod(v, d)
            else:
                return v

    # Unary minus binds looser than ^, so -2^2 is -4; the exponent may itself be unary and ^ is right associative.
    def unary(self):
        if self.eat("-"):
            return -self.unary()
        if self.eat("+"):
            return self.unary()
        base = self.postfix()
        if self.eat("^"):
            return math.pow(base, self.unary())
        return base

    def postfix(self):
        v = self.primary()
        while self.eat("!"):
            v = self.factorial(v)
        return v

    @staticmethod
    def factorial(v):
        if v < 0 or v != math.floor(v) or v > 170:
            raise ValueError("factorial needs an integer from 0 to 170")
        return float(math.factorial(int(v)))

    def primary(self):
        self.skip()
        if self.pos >= len(self.s):
            raise ValueError("unexpected end of expression")
        if self.eat("("):
            v = self.expr()
            if not self.eat(")"):
                raise ValueError("missing closing parenthesis")
            return v
        c = self.s[self.pos]
        if c.isdigit() or c == ".":
            return self.number()
        if c.isalpha():
            return self.name()
        raise ValueError("unexpected '%s'" % c)

    def number(self):
        start = self.pos
        while self.pos < len(self.s) and (self.s[self.pos].isdigit() or self.s[self.pos] == "."):
            self.pos += 1
        if self.pos < len(self.s) and self.s[self.pos] in "eE" and self.pos + 1 < len(self.s) and (self.s[self.pos + 1].isdigit() or self.s[self.pos + 1] in "+-"):
            self.pos += 2
            while self.pos < len(self.s) and self.s[self.pos].isdigit():
                self.pos += 1
        try:
            return float(self.s[start:self.pos])
        except ValueError:
            raise ValueError("bad number '%s'" % self.s[start:self.pos])

    def name(self):
        start = self.pos
        while self.pos < len(self.s) and (self.s[self.pos].isalnum() or self.s[self.pos] == "_"):
            self.pos += 1
        ident = self.s[start:self.pos]
        consts = {"pi": math.pi, "e": math.e, "tau": math.tau}
        self.skip()
        if ident in consts and not (self.pos < len(self.s) and self.s[self.pos] == "("):
            return consts[ident]
        if not self.eat("("):
            raise ValueError("unknown name '%s'" % ident)
        args = []
        if not self.eat(")"):
            args.append(self.expr())
            while self.eat(","):
                args.append(self.expr())
            if not self.eat(")"):
                raise ValueError("missing closing parenthesis")
        return self.call(ident, args)

    def call(self, f, a):
        if f in ("pow", "min", "max"):
            if len(a) != 2:
                raise ValueError(f + " takes two arguments")
            return math.pow(a[0], a[1]) if f == "pow" else min(a) if f == "min" else max(a)
        if len(a) != 1:
            raise ValueError(f + " takes one argument")
        x = a[0]
        rad = (lambda v: math.radians(v)) if self.degrees else (lambda v: v)
        deg = (lambda v: math.degrees(v)) if self.degrees else (lambda v: v)
        table = {
            "sin": lambda: math.sin(rad(x)), "cos": lambda: math.cos(rad(x)), "tan": lambda: math.tan(rad(x)),
            "asin": lambda: deg(math.asin(x)), "acos": lambda: deg(math.acos(x)), "atan": lambda: deg(math.atan(x)),
            "sinh": lambda: math.sinh(x), "cosh": lambda: math.cosh(x), "tanh": lambda: math.tanh(x),
            "ln": lambda: math.log(x), "log": lambda: math.log10(x), "log2": lambda: math.log2(x),
            "sqrt": lambda: math.sqrt(x), "cbrt": lambda: math.cbrt(x), "abs": lambda: abs(x),
            "exp": lambda: math.exp(x), "floor": lambda: float(math.floor(x)), "ceil": lambda: float(math.ceil(x)),
            "round": lambda: float(math.floor(abs(x) + 0.5)) * (1 if x >= 0 else -1), "fact": lambda: self.factorial(x),
        }
        if f not in table:
            raise ValueError("unknown function '%s'" % f)
        return table[f]()


def evaluate(expr, degrees=False):
    try:
        return _Parser(expr, degrees).run()
    except (ArithmeticError, RecursionError) as e:
        raise ValueError(str(e))
