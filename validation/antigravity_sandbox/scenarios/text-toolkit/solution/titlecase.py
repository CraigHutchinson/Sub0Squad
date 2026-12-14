SMALL_WORDS = frozenset("a an and as at but by for in of on or the to".split())


def title_case(text: str) -> str:
    words = text.split(" ")
    last = len(words) - 1
    out = []
    for i, word in enumerate(words):
        lower = word.lower()
        if 0 < i < last and lower in SMALL_WORDS:
            out.append(lower)
        else:
            out.append("-".join(part[:1].upper() + part[1:].lower() for part in lower.split("-")))
    return " ".join(out)
