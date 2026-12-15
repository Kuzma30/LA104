#!/bin/sh
# manual_en.pdf, manual_uk.pdf (xelatex twice; DejaVu fonts, texlive-lang-cyrillic for the hyphenation)
cd "$(dirname "$0")"
for l in en uk; do
  xelatex -interaction=nonstopmode -halt-on-error manual_$l.tex >/dev/null || { tail -20 manual_$l.log; exit 1; }
  xelatex -interaction=nonstopmode -halt-on-error manual_$l.tex >/dev/null || exit 1
  echo "manual_$l.pdf: $(grep -c '^!' manual_$l.log) errors, $(grep -c Overfull manual_$l.log) overfull, $(grep -c 'undefined' manual_$l.log) undefined"
done
