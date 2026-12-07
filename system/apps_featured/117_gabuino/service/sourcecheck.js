// Check of the user source before the service compiles it (after the idea of
// gabonator/LA104 pull request 142: the include check alone let inline
// assembly through, and `.incbin "/path"` in it puts any file of the server
// into the ELF that goes back to the user).
//
// The source is read the way the preprocessor reads it: line splices
// (backslash newline) joined, the digraph %: and the trigraph ??= are #,
// comments are removed (a string or a character literal is not a comment).
// Then:
//   - directives: only #include <library.h> / <math.h>, #define, #undef,
//     #if, #ifdef, #ifndef, #elif, #else, #endif, #error, #warning (no
//     #pragma, #line, #embed, #include_next, #import, #ident ...)
//   - no token pasting (##): it builds any keyword from pieces
//   - no asm / __asm / __asm__ / _Pragma / __attribute__((section ...))
//     and alike in the code outside of strings (a section name can carry
//     assembler lines too); no __has_include (it tells whether a file of
//     the server exists)
//   - no assembler directive that reads a file (.incbin, .include) in any
//     string of the source
// Keywords in strings and comments are fine ("asm" as a text).
//
// check(code) -> null when the code may be compiled, else the reason.
'use strict';

const AllowedIncludes = ['<library.h>', '<math.h>'];
const AllowedDirectives = ['include', 'define', 'undef', 'if', 'ifdef', 'ifndef', 'elif', 'else', 'endif', 'error', 'warning'];
// the attribute names are refused as any identifier: a macro can hide them
// from a check of the attributes alone (#define S section)
const ForbiddenWords = ['asm', '__asm', '__asm__', '_Pragma', '__pragma', 'section', '__section__',
  'naked', '__naked__', 'alias', '__alias__', 'weakref', '__weakref__', 'symver', '__symver__',
  '__has_include', '__has_include_next'];

// line splices, digraph and trigraph of #
function normalize(code)
{
  return code.replace(/\r\n?/g, '\n').replace(/\?\?\//g, '\\').replace(/\\[ \t]*\n/g, '')
    .replace(/%:/g, '#').replace(/\?\?=/g, '#');
}

// code -> { code: without comments, bare: also without the contents of
// strings and characters, strings: the string literals }
function strip(code)
{
  let out = '', bare = '';
  const strings = [];
  let i = 0;
  const n = code.length;
  while (i < n)
  {
    const c = code[i], d = code[i + 1];
    if (c === '/' && d === '/')
    {
      while (i < n && code[i] !== '\n') i++;
      continue;
    }
    if (c === '/' && d === '*')
    {
      const e = code.indexOf('*/', i + 2);
      i = e < 0 ? n : e + 2;
      out += ' '; bare += ' ';
      continue;
    }
    // raw string R"delim( ... )delim"
    if (c === 'R' && d === '"' && !/[A-Za-z0-9_]/.test(code[i - 1] || ''))
    {
      const open = code.indexOf('(', i + 2);
      if (open > 0)
      {
        const delim = ')' + code.slice(i + 2, open) + '"';
        const e = code.indexOf(delim, open);
        const end = e < 0 ? n : e + delim.length;
        strings.push(code.slice(open + 1, e < 0 ? n : e));
        out += code.slice(i, end); bare += '""';
        i = end;
        continue;
      }
    }
    if (c === '"' || c === "'")
    {
      let j = i + 1, s = '';
      while (j < n && code[j] !== c && code[j] !== '\n')
      {
        if (code[j] === '\\' && j + 1 < n) { s += code[j] + code[j + 1]; j += 2; continue; }
        s += code[j++];
      }
      if (c === '"') strings.push(s);
      out += code.slice(i, j + 1); bare += c + c;
      i = j + 1;
      continue;
    }
    out += c; bare += c;
    i++;
  }
  return { code: out, bare, strings };
}

function check(code)
{
  if (typeof code !== 'string') return 'no source';
  if (/\0/.test(code)) return 'a zero byte in the source';
  const s = strip(normalize(code));

  // directives
  const lines = s.code.split('\n');
  for (const raw of lines)
  {
    const m = /^\s*#\s*([A-Za-z_]\w*)?(.*)$/.exec(raw);
    if (!m) continue;
    const dir = m[1] || '';
    if (!dir) continue;                         // a null directive
    if (AllowedDirectives.indexOf(dir) < 0) return '#' + dir + ' is not allowed';
    if (dir === 'include')
    {
      const what = m[2].trim();
      if (AllowedIncludes.indexOf(what) < 0) return '#include ' + what + ' is not allowed';
    }
  }

  if (s.bare.indexOf('##') >= 0) return 'token pasting (##) is not allowed';

  const words = s.bare.match(/[A-Za-z_]\w*/g) || [];
  for (const w of words)
    if (ForbiddenWords.indexOf(w) >= 0) return '"' + w + '" is not allowed';

  for (const str of s.strings.concat(s.code))
    if (/(^|[^A-Za-z0-9_])\.(incbin|include)\b/i.test(str)) return 'assembler file directive in a string';

  return null;
}

module.exports = { check, normalize, strip };
