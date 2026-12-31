"""telling - the player's name in the texts of Galtzagorriak (namecore.h), for the tools
that make the game's files.  In a source "Loti" is the player's name, and ~he, ~him, ~his,
~He and ~His mean the player too; ~letters and ~gaps are for the crossword."""
import re
import sys

MARK = {"Loti": 1, "~he": 2, "~him": 3, "~his": 4, "~He": 5, "~His": 6, "~letters": 7, "~gaps": 8}
WIDE = {1: 8, 2: 3, 3: 3, 4: 3, 5: 3, 6: 3, 7: 5, 8: 8}	# the longest each can become
PAD = "\x10"


def marked(text, where):
    """The text with its marks, each padded to the longest word it can become, so that
    len() and textwrap see the widest case.  packed() takes the padding out."""
    def put(m):
        n = MARK[m[0]]
        return chr(n) + PAD * (WIDE[n] - 1)
    text = re.sub(r"\bLoti\b|~letters\b|~gaps\b|~(?:he|him|his|He|His)(?=self\b|\b)", put, text)
    if "~" in text or "LOTI" in text:
        sys.exit("%s: ~ and no word of namecore.h, or the name in capitals" % where)
    return text


def packed(text):
    return text.replace(PAD, "").encode("ascii")
