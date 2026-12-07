// node test/test_sourcecheck.js: the source check of the compile service
'use strict';
const { check } = require('../service/sourcecheck.js');
let fail = 0;
function ok(code, why) { const r = check(code); if (r !== null) { fail++; console.log('FAIL (refused: ' + r + '):', why); } }
function no(code, why) { const r = check(code); if (r === null) { fail++; console.log('FAIL (accepted):', why); } }

const sketch = '#include <library.h>\n#include <math.h>\n// asm in a comment\nconst char* t = "asm .incbin";\n' +
  'struct P { int x, y; };\nint main(void) { P p = { .x = 1, .y = 2 }; float s = sinf(1.0f); return p.x + (int)s; }\n';
// "asm .incbin" in a plain string is refused below (a string is checked for
// the directives); the sketch without it:
ok(sketch.replace('"asm .incbin"', '"asm text"'), 'a normal sketch, designated initializers, asm in a comment');
ok('#include <library.h>\n#define N 10\n#if N > 5\nint a[N];\n#else\nint a[1];\n#endif\nint main(){return 0;}', 'conditionals and defines');
ok('#  include   <library.h>\nint main(){return 0;}', 'spaces in the include');
ok('int main(){ const char* s = R"(a "quoted" text)"; return s[0]; }', 'raw string');
ok('int main(){ char c = \'#\'; return c; }', 'character literal #');
ok('class Obj { public: int include(int a){return a;} }; int main(){ Obj o; return o.include(1); }', 'method named include');

no('int main(){ asm volatile(".incbin \\"/etc/passwd\\""); return 0; }', 'inline assembly');
no('int main(){ __asm__("nop"); return 0; }', '__asm__');
no('int main(){ __asm("nop"); return 0; }', '__asm');
no('#include "/etc/passwd"\nint main(){return 0;}', 'include of a server file');
no('#include </etc/passwd>\n', 'include <path>');
no('# include "x.h"\n', '# include with a space');
no('#inc\\\nlude "x.h"\n', 'include over a line splice');
no('%:include "x.h"\n', 'digraph %:');
no('??=include "x.h"\n', 'trigraph ??=');
no('#pragma GCC optimize("O0")\n', '#pragma');
no('_Pragma("GCC diagnostic ignored")\nint main(){return 0;}', '_Pragma');
no('#line 1 "/etc/passwd"\n', '#line');
no('#embed "/etc/passwd"\n', '#embed');
no('#include_next <library.h>\n', '#include_next');
no('__attribute__((section(".text\\n.incbin \\"/etc/passwd\\"\\n#"))) int x;', 'section with assembler lines');
no('#define S section\n__attribute__((S(".x"))) int x;', 'section through a macro');
no('#define A(a,b) a##b\nint main(){ A(as,m)("nop"); return 0; }', 'asm built by token pasting');
no('#if __has_include("/etc/shadow")\n#error yes\n#endif\n', '__has_include probe');
no('const char* s = ".incbin \\"/etc/passwd\\"";\n', '.incbin in a string');
no('int main(){ asm/**/("nop"); return 0; }', 'asm with a comment after it');
no('int main(){ a\\\nsm("nop"); return 0; }', 'asm over a line splice');

console.log(fail ? fail + ' failed' : 'all ok');
process.exit(fail ? 1 : 0);
