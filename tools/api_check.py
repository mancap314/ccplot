"""
Compares ccplot's public API (include/ccplot.h) with ggplot2's: the fields
of each function's argument struct against the function's formals in R,
and the explicit defaults. Used for the API review (docs/api_review.md).

    Rscript tools/api_formals.R names.txt formals.tsv aesthetics.txt
    python tools/api_check.py include/ccplot.h formals.tsv aesthetics.txt [names.txt]

With a fourth argument it only writes the names to give api_formals.R.
Prints a Markdown report: fields ggplot2 does not have, defaults side by
side, and ggplot2 arguments ccplot does not take.
SPDX-License-Identifier: MIT
"""
import re
import sys
from collections import defaultdict

header, formals_tsv, aes_txt = sys.argv[1], sys.argv[2], sys.argv[3]

src = open(header, encoding='utf-8').read()
# drop comments
nocom = re.sub(r'/\*.*?\*/', lambda m: ' ' * 0, src, flags=re.S)

structs = {}
for m in re.finditer(r'typedef struct(?: \w+)? \{(.*?)\} (\w+);', nocom, flags=re.S):
    body, name = m.group(1), m.group(2)
    fields = []
    for decl in body.split(';'):
        decl = ' '.join(decl.split())
        if not decl or decl.startswith('CC_') or '(' in decl and '(*' not in decl:
            continue
        # function pointer members: name inside (*name)
        fp = re.search(r'\(\*\s*(\w+)\)', decl)
        if fp:
            fields.append(fp.group(1))
            continue
        decl = re.sub(r'\[[^\]]*\]', '', decl)
        parts = decl.split(',')
        first = parts[0].split()
        names = [first[-1].lstrip('*')] + [p.strip().lstrip('*') for p in parts[1:]]
        fields += [n for n in names if re.match(r'^\w+$', n)]
    structs[name] = fields

# argument macros: #define CC_X_ARGS(...) ((Type){ defaults, ._cc = 0, __VA_ARGS__ })
argmacros = {}
for m in re.finditer(r'#define (CC_\w+_ARGS)\(\.\.\.\)\s*\\?\s*\(\((\w+)\)\{(.*?)\}\)', nocom, flags=re.S):
    name, typ, body = m.group(1), m.group(2), m.group(3)
    body = body.replace('\\\n', ' ')
    defaults = dict(re.findall(r'\.(\w+)\s*=\s*([^,]+?)\s*(?=,|$)', ' '.join(body.split())))
    argmacros[name] = {'type': typ, 'defaults': defaults}

# short names: #define geom_point(...) geom_point_(CC_LAYER_ARGS(...))
funcs = {}
for m in re.finditer(r'#define (\w+)\(\.\.\.\)\s*\\?\s*(\w+)\((CC_\w+_ARGS)\((.*?)\)\)\s*$', nocom, flags=re.M | re.S):
    short, impl, macro, extra = m.group(1), m.group(2), m.group(3), m.group(4)
    extra_defaults = dict(re.findall(r'\.(\w+)\s*=\s*([^,]+?)\s*(?=,|$)', ' '.join(extra.split())))
    funcs[short] = {'impl': impl, 'macro': macro, 'extra_defaults': extra_defaults}
# CC_ARGS(Type, ...) forms
for m in re.finditer(r'#define (\w+)\(\.\.\.\)\s*\\?\s*(\w+)\(CC_ARGS\((\w+),\s*(.*?)\)\)\s*$', nocom, flags=re.M):
    funcs[m.group(1)] = {'impl': m.group(2), 'type': m.group(3), 'extra_defaults': {}}

# compound literals: #define aes(...) ((CcAes){ defaults, __VA_ARGS__ })
for m in re.finditer(r'#define (\w+)\(\.\.\.\)\s*\\?\s*\(\((\w+)\)\s*\{(.*?)\}\)\s*$', nocom, flags=re.M | re.S):
    if m.group(1) in funcs:
        continue
    body = ' '.join(m.group(3).replace('\\\n', ' ').split())
    funcs[m.group(1)] = {'type': m.group(2), 'extra_defaults': dict(re.findall(r'\.(\w+)\s*=\s*([^,]+?)\s*(?=,|$)', body))}

# bare CC_ARGS: #define aes(...) CC_ARGS(CcAes, __VA_ARGS__)
for m in re.finditer(r'#define (\w+)\(\.\.\.\)\s*CC_ARGS\((\w+),\s*__VA_ARGS__\)', nocom):
    funcs.setdefault(m.group(1), {'type': m.group(2), 'extra_defaults': {}})
# aliases: #define element_text(...) cc_element_text(__VA_ARGS__)
for m in re.finditer(r'#define (\w+)\(\.\.\.\)\s*(\w+)\(__VA_ARGS__\)', nocom):
    short, target = m.group(1), m.group(2)
    if short not in funcs and target in funcs:
        funcs[short] = dict(funcs[target], alias_of=target)
# drop the argument macros themselves
for k in [k for k in funcs if re.match(r'^CC_\w+_ARGS$', k)]:
    del funcs[k]

# method list (plot methods without macros)
methods = re.findall(r'M\((?:[^,]+), (\w+), \(([^)]*)\)', nocom)

d = {'structs': structs, 'argmacros': argmacros, 'funcs': funcs, 'methods': methods}

if len(sys.argv) > 4:
    names = set(k for k in d['funcs'] if not k.startswith(('cc_', 'col_')) and k != 'rownames')
    names |= {'position_dodge', 'position_dodge2', 'position_stack', 'position_fill', 'position_jitter',
              'position_nudge', 'element_text', 'element_line', 'element_rect', 'element_blank'}
    names |= {'stat_bin', 'stat_count', 'stat_density', 'stat_ydensity', 'stat_boxplot', 'stat_smooth',
              'stat_contour', 'stat_density_2d', 'stat_bin_2d', 'stat_bin_hex', 'stat_align', 'stat_identity',
              'layer', 'ggplot'}
    open(sys.argv[4], 'w').write('\n'.join(sorted(names)) + '\n')
    sys.exit(0)

r = defaultdict(dict)  # fn -> {arg: default}
for line in open(formals_tsv, encoding='utf-8'):
    fn, arg, dflt = line.rstrip('\n').split('\t')
    if arg:
        r[fn][arg.replace('.', '_')] = dflt
aes = set(a.strip().replace('.', '_') for a in open(aes_txt))

special = {f: 'CcPositionArgs' for f in ['position_dodge', 'position_dodge2', 'position_stack', 'position_fill',
                                         'position_jitter', 'position_nudge']}
special.update({f: 'CcElement' for f in ['element_text', 'element_line', 'element_rect']})


def ctype(fn):
    if fn in special:
        return special[fn]
    v = d['funcs'].get(fn)
    if not v:
        return None
    return v.get('type') or d['argmacros'][v['macro']]['type']


def cdefaults(fn):
    v = d['funcs'].get(fn, {})
    out = {}
    if 'macro' in v:
        out.update(d['argmacros'][v['macro']]['defaults'])
    out.update(v.get('extra_defaults', {}))
    out.pop('_cc', None)
    return out


def public_fields(t):
    return [f for f in d['structs'].get(t, []) if f != '_cc' and not f.endswith('_')]


report = []
# 1. the shared layer struct
layer_fields = public_fields('CcLayerArgs')
known = set(aes)
for fn, args in r.items():
    if fn.startswith(('geom_', 'stat_')) or fn in ('layer', 'annotate'):
        known |= set(args)
odd = [f for f in layer_fields if f not in known]
report.append('## CcLayerArgs (all geoms): fields no ggplot2 geom, stat or aesthetic has\n' + ', '.join(odd))

# 2. per function
fns = sorted(set(list(d['funcs']) + list(special)))
c_only = {}
missing = {}
dflt_diff = []
for fn in fns:
    if fn.startswith('cc_') or fn.startswith('col_') or fn not in r:
        continue
    t = ctype(fn)
    if not t or t == 'CcLayerArgs':
        continue
    fields = public_fields(t)
    rargs = r[fn]
    co = [f for f in fields if f not in rargs and f not in aes]
    if co:
        c_only[fn] = co
    miss = [a for a in rargs if a not in fields and a not in ('_', '___') and not a.startswith('_')]
    if miss:
        missing[fn] = miss
    for f, v in cdefaults(fn).items():
        if f in rargs:
            dflt_diff.append((fn, f, v, rargs[f]))

report.append('## Fields of a function\'s struct that its ggplot2 function does not have')
report += [f'- {fn}: {", ".join(v)}' for fn, v in sorted(c_only.items())]
report.append('## Explicit ccplot defaults next to ggplot2 defaults')
report += [f'- {fn}.{f}: ccplot `{cv}`  ggplot2 `{rv}`' for fn, f, cv, rv in dflt_diff]
report.append('## ggplot2 arguments ccplot does not take')
report += [f'- {fn}: {", ".join(v)}' for fn, v in sorted(missing.items())]
# 3. geoms: ggplot2 arguments (beyond mapping/data/stat/position/...) absent from CcLayerArgs
lm = {}
for fn in fns:
    if fn.startswith('geom_') and fn in r:
        miss = [a for a in r[fn] if a not in layer_fields and a not in ('mapping', 'data', '___')]
        if miss:
            lm[fn] = miss
report.append('## geoms: ggplot2 arguments not in CcLayerArgs')
report += [f'- {fn}: {", ".join(v)}' for fn, v in sorted(lm.items())]
print('\n'.join(report))
