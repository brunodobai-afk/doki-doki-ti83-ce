import zlib, pickle, struct, io, os

class PyExpr(str):
    def __new__(cls, s, filename='', linenumber=0, *args):
        obj = super().__new__(cls, s)
        obj.filename = filename
        obj.linenumber = linenumber
        return obj

class RevertableList(list): pass
class RevertableDict(dict): pass
class RevertableSet(set): pass

class RenpyNode:
    def __init__(self, *a, **k):
        self._init_args = a
    def __setstate__(self, state):
        if isinstance(state, dict):
            self.__dict__.update(state)
        elif isinstance(state, tuple):
            self._raw_state = state
            for s in state:
                if isinstance(s, dict):
                    self.__dict__.update(s)
        else:
            self._raw_state = state

class RenpyUnpickler(pickle.Unpickler):
    def find_class(self, module, name):
        if name == 'PyExpr': return PyExpr
        if name == 'RevertableList': return RevertableList
        if name == 'RevertableDict': return RevertableDict
        if name == 'RevertableSet': return RevertableSet
        if module.startswith('renpy') or module.startswith('store'):
            return type(name, (RenpyNode,), {'__module__': module})
        return super().find_class(module, name)

def read_rpyc(path):
    with open(path, 'rb') as f:
        data = f.read()
    pos = 10
    chunks = {}
    while pos + 12 <= len(data):
        slot, start, length = struct.unpack('<III', data[pos:pos+12])
        pos += 12
        if slot == 0: break
        chunks[slot] = zlib.decompress(data[start:start+length])
    return RenpyUnpickler(io.BytesIO(chunks[1]), encoding='utf-8').load()

def get_pycode_src(code):
    if code is None: return ''
    rs = getattr(code, '_raw_state', None)
    if isinstance(rs, tuple) and len(rs) >= 2 and isinstance(rs[1], str):
        return rs[1]
    return getattr(code, 'source', '') or ''

def fmt_imspec(imspec):
    if not imspec: return ''
    name = ' '.join(str(x) for x in imspec[0])
    parts = [name]
    if len(imspec) > 1 and imspec[1]: parts.append(f'expression {imspec[1]}')
    if len(imspec) > 2 and imspec[2]: parts.append(f'as {imspec[2]}')
    if len(imspec) > 3 and imspec[3]: parts.append('at ' + ', '.join(str(x) for x in imspec[3]))
    if len(imspec) > 5 and imspec[5]: parts.append(f'zorder {imspec[5]}')
    if len(imspec) > 6 and imspec[6]: parts.append('behind ' + ', '.join(str(x) for x in imspec[6]))
    return ' '.join(parts)

def dump_atl(atl, out, ind):
    pad = '    ' * ind
    if not hasattr(atl, 'statements'):
        out.append(f'{pad}# ATL {type(atl).__name__}')
        return
    for st in atl.statements:
        tn = type(st).__name__
        if tn == 'RawMultipurpose':
            parts = []
            if getattr(st, 'warper', None): parts.append(f'{st.warper} {st.duration}')
            elif getattr(st, 'duration', None) and str(st.duration) != '0': parts.append(f'linear {st.duration}')
            for prop, expr in getattr(st, 'properties', []):
                parts.append(f'{prop} {expr}')
            for expr, _ in getattr(st, 'expressions', []):
                parts.append(str(expr))
            if getattr(st, 'revolution', None): parts.append(str(st.revolution))
            if getattr(st, 'splines', None): parts.append('splines')
            out.append(f'{pad}' + (' '.join(parts) if parts else 'pass'))
        elif tn == 'RawBlock':
            out.append(f'{pad}block:')
            dump_atl(st, out, ind+1)
        elif tn == 'RawParallel':
            out.append(f'{pad}parallel:')
            for b in getattr(st, 'blocks', []):
                out.append(f'{pad}    # branch')
                dump_atl(b, out, ind+1)
        elif tn == 'RawChoice':
            for chance, b in getattr(st, 'choices', []):
                out.append(f'{pad}choice {chance}:')
                dump_atl(b, out, ind+1)
        elif tn == 'RawRepeat':
            out.append(f'{pad}repeat {getattr(st, "repeats", "")}')
        elif tn == 'RawTime':
            out.append(f'{pad}time {getattr(st, "time", "")}')
        elif tn == 'RawFunction':
            out.append(f'{pad}function {getattr(st, "expr", "")}')
        elif tn == 'RawContainsExpr':
            out.append(f'{pad}contains {getattr(st, "expr", "")}')
        elif tn == 'RawChild':
            for c in getattr(st, 'children', []):
                out.append(f'{pad}contains:')
                dump_atl(c, out, ind+1)
        elif tn == 'RawOn':
            for h, b in getattr(st, 'handlers', {}).items():
                out.append(f'{pad}on {h}:')
                dump_atl(b, out, ind+1)
        else:
            out.append(f'{pad}# {tn}')

def dump_blk(blk, out, ind=0):
    pad = '    ' * ind
    for s in blk:
        t = type(s).__name__
        if t == 'Init':
            out.append(f'{pad}init {getattr(s, "priority", 0)}:')
            dump_blk(s.block, out, ind+1)
        elif t == 'Label':
            params = ''
            p = getattr(s, 'parameters', None)
            if p and getattr(p, 'parameters', None):
                params = '(' + ', '.join(f'{k}={v}' if v else k for k, v in p.parameters) + ')'
            out.append(f'{pad}label {s.name}{params}:')
            dump_blk(s.block, out, ind+1)
        elif t in ('Python', 'EarlyPython'):
            src = get_pycode_src(getattr(s, 'code', None))
            lines = src.splitlines()
            if len(lines) <= 1 and t == 'Python':
                out.append(f'{pad}$ {src.strip()}')
            else:
                out.append(f'{pad}python{" early" if t=="EarlyPython" else ""}:')
                for l in lines:
                    out.append(f'{pad}    {l}')
        elif t == 'Define':
            src = get_pycode_src(getattr(s, 'code', None))
            st = getattr(s, 'store', 'store')
            prefix = st.replace('store.', '') + '.' if st != 'store' else ''
            out.append(f'{pad}define {prefix}{s.varname} = {src}')
        elif t == 'Default':
            src = get_pycode_src(getattr(s, 'code', None))
            out.append(f'{pad}default {s.varname} = {src}')
        elif t == 'Image':
            name = ' '.join(str(x) for x in s.imgname)
            src = get_pycode_src(getattr(s, 'code', None))
            if src:
                out.append(f'{pad}image {name} = {src}')
            else:
                out.append(f'{pad}image {name}:')
            if getattr(s, 'atl', None):
                dump_atl(s.atl, out, ind+1)
        elif t == 'Transform':
            out.append(f'{pad}transform {s.varname}:')
            if getattr(s, 'atl', None):
                dump_atl(s.atl, out, ind+1)
        elif t == 'Say':
            who = f'{s.who} ' if getattr(s, 'who', None) else ''
            what = s.what.replace('\\', '\\\\').replace('"', '\\"').replace('\n', '\\n')
            out.append(f'{pad}{who}"{what}"')
        elif t == 'Scene':
            out.append(f'{pad}scene {fmt_imspec(getattr(s, "imspec", None))}')
        elif t == 'Show':
            out.append(f'{pad}show {fmt_imspec(getattr(s, "imspec", None))}')
            if getattr(s, 'atl', None):
                dump_atl(s.atl, out, ind+1)
        elif t == 'Hide':
            out.append(f'{pad}hide {fmt_imspec(getattr(s, "imspec", None))}')
        elif t == 'With':
            out.append(f'{pad}with {s.expr}')
        elif t == 'Call':
            args = ''
            a = getattr(s, 'arguments', None)
            if a and getattr(a, 'arguments', None):
                args = '(' + ', '.join(f'{k}={v}' if k else str(v) for k, v in a.arguments) + ')'
            out.append(f'{pad}call {"expression " if getattr(s, "expression", False) else ""}{s.label}{args}')
        elif t == 'Jump':
            out.append(f'{pad}jump {"expression " if getattr(s, "expression", False) else ""}{s.target}')
        elif t == 'If':
            for idx, (cond, blk2) in enumerate(s.entries):
                kw = 'if' if idx == 0 else ('else' if cond == 'True' else 'elif')
                hdr = f'{kw}:' if kw == 'else' else f'{kw} {cond}:'
                out.append(f'{pad}{hdr}')
                dump_blk(blk2, out, ind+1)
        elif t == 'While':
            out.append(f'{pad}while {s.condition}:')
            dump_blk(s.block, out, ind+1)
        elif t == 'Menu':
            out.append(f'{pad}menu:')
            for lbl, cond, blk2 in s.items:
                c = f' if {cond}' if cond and cond != 'True' else ''
                if blk2 is None:
                    out.append(f'{pad}    "{lbl}"{c}')
                else:
                    out.append(f'{pad}    "{lbl}"{c}:')
                    dump_blk(blk2, out, ind+2)
        elif t == 'UserStatement':
            out.append(f'{pad}{getattr(s, "line", "")}')
        elif t == 'Return':
            expr = f' {s.expression}' if getattr(s, 'expression', None) else ''
            out.append(f'{pad}return{expr}')
        elif t == 'Pass':
            out.append(f'{pad}pass')
        elif t == 'Screen':
            sc = getattr(s, 'screen', None)
            out.append(f'{pad}# screen {getattr(sc, "name", "?")}')
        elif t == 'Style':
            out.append(f'{pad}# style {getattr(s, "style_name", "?")}')
        else:
            out.append(f'{pad}# [{t}]')

if __name__ == '__main__':
    _root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    sdir = os.path.join(_root, '_extracted', 'scripts')
    ddir = os.path.join(_root, '_extracted', 'decompiled')
    os.makedirs(ddir, exist_ok=True)

    for fn in sorted(os.listdir(sdir)):
        if not fn.endswith('.rpyc'): continue
        _, stmts = read_rpyc(os.path.join(sdir, fn))
        out = []
        dump_blk(stmts, out, 0)
        out_path = os.path.join(ddir, fn[:-5] + '.rpy')
        with open(out_path, 'w', encoding='utf-8') as f:
            f.write('\n'.join(out) + '\n')
    print('Decompiled all .rpyc files to', ddir)
