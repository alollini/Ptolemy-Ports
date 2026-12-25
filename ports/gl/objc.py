# SPDX-License-Identifier: GPL-2.0-or-later
# objc.py FILE.mm > FILE.cpp, objc.py renderer.h > structs.h: upstream's front end of the card (src/optics/frontend_metal.mm), whole, as C++ for every host, at each
# build: so its work comes with each merge and is not copied. It knows as much Objective-C as that file uses:
#   [a do:x with:y]   a->do_with(x, y)        [Class make:x]   Class::make(x)       @"text", @autoreleasepool, ^{ block }, nil
#   Class *p          Class_p p               p.member         p->member            (a shared pointer: what ARC does)
# foundation.h has the few classes, renderer.h the renderer in OpenGL. A line of RULES that no longer matches stops the build:
# upstream has changed, look at it.
import re, sys
CLASSES = 'NSError NSData NSMutableData NSDictionary NSString NSMutableString NSMutableArray NSCharacterSet NSNull ' \
          'PtR2Renderer PtR2Program PtR2Target PtR2Texture PtR2Readback PtR2Frame PtR2Depth'.split()
RULES = [  # what is said otherwise in C++: from, to, how many times
    (r'#import <Metal/Metal.h>\n', '#include "foundation.h"\n', 1),
    (r'#import "diagnostics_metal.h"\n', '', 1),
    (r'id<MTLDevice>', 'MTLDevice_p', 1),
    (r'NSArray<PtR2Texture \*> \*', 'NSMutableArray_p', 1),
    # the empty units of a draw: the first texture there is stands in for them
    (r'for \(NSUInteger i = 0; i < textures\.count; i\+\+\)\n.*?\n            \}\n', 'if (textures)\n            textures->fill();\n', 1),
    (r'\(__bridge void \*\)f\.texture', '(void *)(uintptr_t)f->texture', 1),
    (r'\(__bridge_retained void \*\)f', 'new PtR2Frame_p(f)', 1),
    (r'CFRelease\(handle\)', 'delete (PtR2Frame_p *)handle', 1),
    (r'optics_metal_executor', 'optics_gl_executor', 1),
    (r'__attribute__\(\(constructor\)\) static void install\(void\) \{\n.*?\n\}\n', '', 1),
    (r'if \(NSDictionary \*breaks = .*?;\n(?=        NSLog\(@"optics-frontend: full GPU)', '', 1),
    (r'\bg\[(@"\w+")\]', r'g->at(\1)', None),
    (r'NSError \*__strong \*', 'NSError_p *', 1),
    (r'\(\*e\)\.code', '(*e)->code', None),
    (r'\b(e|c|local)\.(code|localizedDescription)\b(?!\.sequence)', r'\1->\2', None),
    (r'\btarget\.(samples|scale)\b', r'target->\1', None),
    (r'\b(data|rgba|m)\.(length|bytes|mutableBytes)\b', r'\1->\2()', None),
    (r'renderer\.gpuCaps', 'renderer->gpuCaps', None),
    (r'@autoreleasepool', '', None), (r'__block ', '', None),
]
def skip(s, i):
    """past the text, character or comment that begins at i; else i"""
    if s.startswith('//', i):
        return s.index('\n', i)
    if s.startswith('/*', i):
        return s.index('*/', i) + 2
    if s[i] in '"\'' and not (s[i] == "'" and i and s[i - 1].isalnum()):
        q = s[i]; i += 1
        while s[i] != q:
            i += 2 if s[i] == '\\' else 1
        return i + 1
    return i
def close(s, i):
    """the bracket that closes the one at i"""
    depth = 0
    while True:
        j = skip(s, i)
        if j > i:
            i = j; continue
        depth += (s[i] in '([{') - (s[i] in ')]}')
        if not depth:
            return i
        i += 1
def message(t):
    """what stands between [ and ], as a call"""
    i = 0
    while t[i].isspace(): i += 1
    j = i
    while j < len(t) and not t[j].isspace():
        j = close(t, j) + 1 if t[j] in '([{' else j + 1
    who, rest = t[i:j], t[j:]
    parts, k, begin = [], 0, None
    while k < len(rest):
        n = skip(rest, k)
        if n > k: k = n; continue
        if rest[k] in '([{': k = close(rest, k) + 1; continue
        m = re.compile(r'([A-Za-z_]\w*):(?!:)').match(rest, k)
        if m and (k == 0 or rest[k - 1].isspace()):
            if parts: parts[-1][1] = rest[begin:k]
            parts.append([m[1], None]); k = begin = m.end(); continue
        k += 1
    dot = '::' if who in CLASSES else '->'
    if not parts:
        return convert(who) + dot + rest.strip() + '()'
    parts[-1][1] = rest[begin:]
    return convert(who) + dot + '_'.join(p[0] for p in parts) + '(' + ', '.join(convert(p[1]).strip() for p in parts) + ')'
def convert(s):
    out, i = [], 0
    while i < len(s):
        if s.startswith('@"', i): i += 1; continue
        j = skip(s, i)
        if j > i: out.append(s[i:j]); i = j; continue
        if s[i] == '[' and not s.startswith('[[', i) or s.startswith('[[', i) and not re.match(r'\[\[\w+\]\]', s[i:]):
            j = close(s, i); inner = s[i + 1:j]
            index = i and re.match(r'[\w)\]]', s[i - 1])
            capture = re.fullmatch(r'[&=]?|[\w&]+(, ?&?\w+)*', inner) and s[j + 1:].lstrip()[:1] in ('(', '{')
            out.append('[' + convert(inner) + ']' if index or capture else message(inner)); i = j + 1; continue
        if s[i] == '^' and re.match(r'\^\s*\{', s[i:]): out.append('[=, this] '); i += 1; continue
        out.append(s[i]); i += 1
    return ''.join(out)
s = open(sys.argv[1], encoding='utf-8').read()
if sys.argv[1].endswith('.h'): # renderer.h: its structures, as they are
    s = s[s.index('typedef struct {'):s.index('@class')]
    print("#pragma once\n" + re.sub(r'(?m)^.*id<MTLDevice>.*\n', '', s))
    sys.exit()
for a, b, n in RULES:
    s, k = re.subn(a, b, s, flags=re.S)
    if n is not None and k != n:
        sys.exit(f'objc.py: {k} times, not {n}: {a}')
s = re.sub(r'\bnil\b', 'nullptr', convert(s))
s = re.sub(r'\b(' + '|'.join(CLASSES) + r') \*(?=[\w,>*)])', r'\1_p ', s)
sys.stdout.write('/* made by ports/gl/objc.py from ' + sys.argv[1] + ' */\n' + s)
