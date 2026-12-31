"""Makes two pretend languages, to see what does not fit before there are real translations.

    python pretend.py <lupdate> <folder for the files>

aac_pl.ts has every word about 40 percent longer, with accents on all its vowels, so a plain vowel
on the screen is English that was missed. aac_ar.ts reads from right to left. They use the codes
of Polish and Arabic for their many forms of a count, but no word is real. Build them in with
-DAAC_EXTRA_TRANSLATIONS="<folder>/aac_pl.ts;<folder>/aac_ar.ts", never for people who use the app.
"""
import math
import os
import re
import subprocess
import sys
import xml.etree.ElementTree as ET

KEEP = re.compile(r"(%L?\d+|%n|<[^>]+>|&\w+;|\bF\d{1,2}\b|\n)")
ACCENTS = str.maketrans("aeiouyAEIOUY", "áéíóúýÁÉÍÓÚÝ")
ARABIC = str.maketrans("abcdefghijklmnopqrstuvwxyz", "ابكدعفغهيجقلمنوبقرستوفوخيز")


def longer(word):
    extra = math.ceil(len(word) * 0.4)
    out = []
    for i, c in enumerate(word):
        out.append(c)
        if c.lower() in "aeiouy" and extra:
            n = math.ceil(extra / max(1, sum(x.lower() in "aeiouy" for x in word[i:])))
            out.append(c.lower() * n)
            extra -= n
    return ("".join(out) + "n" * extra).translate(ACCENTS)


def arabic(word):
    return word.lower().translate(ARABIC)


def pretend(text, change):
    parts = KEEP.split(text)
    return "".join(p if i % 2 else re.sub(r"[A-Za-z]+", lambda m: change(m.group()), p)
                   for i, p in enumerate(parts))


def main(lupdate, folder):
    here = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    for code, change, forms in (("pl", longer, 3), ("ar", arabic, 6)):
        ts = os.path.abspath(os.path.join(folder, f"aac_{code}.ts"))
        if os.path.exists(ts):
            os.remove(ts)
        subprocess.run([lupdate, "-silent", "aac", "main.cpp", "-target-language", code, "-ts", ts],
                       cwd=here, check=True)
        tree = ET.parse(ts)
        for message in tree.getroot().iter("message"):
            to = message.find("translation")
            to.attrib.pop("type", None)
            words = pretend(message.findtext("source"), change)
            if message.get("numerus") == "yes":
                for old in list(to):
                    to.remove(old)
                for _ in range(forms):
                    ET.SubElement(to, "numerusform").text = words
            else:
                to.text = words
        tree.write(ts, encoding="utf-8", xml_declaration=True)
        print(ts)


if __name__ == "__main__":
    main(*sys.argv[1:3])
