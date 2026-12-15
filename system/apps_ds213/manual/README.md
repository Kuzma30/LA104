# User manual of the DS203 applications (miniosc.elf, logic.elf, ftime.elf, web pages)

`manual_en.tex` (English) and `manual_uk.tex` (Ukrainian), XeLaTeX with the DejaVu fonts:

    ./build.sh          # xelatex twice: manual_en.pdf, manual_uk.pdf

Needs `texlive-xetex`, `texlive-latex-extra` (titlesec, enumitem), `texlive-lang-cyrillic`
(Ukrainian hyphenation) and `fonts-dejavu`.

`figs/en`, `figs/uk`: the screen images (400 × 240 enlarged two times), `title*.png` of the
title page. The screens come from the real code of the applications built on a PC with a
simulated BIOS.

The sources were restored on 2026-12-15 from the PDF of 2026-12-10 (the original sources were
lost): text, tables, figures and cross references (`\label{sec:…}`, `fig:…`, `tab:…` keep the
numbers of that edition). Since then: GPS NMEA decoder (section 4.7.2).
