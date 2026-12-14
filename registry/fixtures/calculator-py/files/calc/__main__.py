import sys

from calc.engine import evaluate


def screen(expr, result):
    rule = "+" + "-" * 38 + "+"
    row = lambda text: "| " + text[:36].ljust(36) + " |"
    return "\n".join([rule, row(expr), row("= " + result), rule]) + "\n"


def main(argv):
    degrees = "--degrees" in argv
    framed = "--screen" in argv
    expr = " ".join(a for a in argv if a not in ("--degrees", "--screen"))
    if not expr:
        expr = sys.stdin.readline().rstrip("\n")
    try:
        result = format(evaluate(expr, degrees), ".12g")
    except Exception as e:
        if framed:
            sys.stdout.write(screen(expr, "Error: " + str(e)))
        else:
            sys.stderr.write("Error: %s\n" % e)
        return 1
    sys.stdout.write(screen(expr, result) if framed else result + "\n")
    return 0


sys.exit(main(sys.argv[1:]))
