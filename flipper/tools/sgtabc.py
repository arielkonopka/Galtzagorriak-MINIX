#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""sgtabc: compile the Sub-GHz protocol descriptions into sgtab byte code.

    sgtabc.py protocols.sgt sgtab_gen.c sgtab_gen.h     write both
    sgtabc.py --check protocols.sgt sgtab_gen.c sgtab_gen.h
                                    fail when they are not what it would write

protocols.sgt is written in Python syntax but never run: this script reads
its syntax tree.  One class per protocol; the byte code is described in
src/lib/subghz/sgtab/sgtab.h and the language in the head of protocols.sgt.
"""
import ast
import sys

# ---- the byte code (sgtab.h) ----
SGC = dict(low=0, high=1, dn=2, dge=3, tn=4, sn=5, ceq=6, cge=7, last=8,
           expr=9, hook=10, auxeq=11, tge=12, auxge=13)
SGC_NEG = 0x10
SGA = dict(ret=0, clr=1, b0=2, b1=3, save=4, teset=5, teadd=6, tezero=7,
           tediv=8, emit=9, last=10, lastz=11, go=12, jmp=13, auxinc=14,
           auxz=15, shin=16, hook=17, teaddf=18, setout=19)
SGE = {n: i for i, n in enumerate(
    "end data out bits cnt te k8 k16 k32 k64 serial btn name shr shl and or "
    "xor add sub mul not eq ne lt rev par lnot setser setbtn fmt jz jmp gbtn "
    "last u32 u8 u16 str setcnt cntf gcounter drop".split())}
SGN = dict(end=0, pulse=1, bits=2, bit=3, top=4, loop=5, endl=6, pulset=7, pulseb=8, te=9)
TYPES = dict(static="SubGhzProtocolTypeStatic", dynamic="SubGhzProtocolTypeDynamic")
FLAGS = dict(TE=1, TEREQ=2, RSTLAST=4, LAST32=8, HASHN=16, TENOLOAD=32, NOREPEAT=64)


class Err(Exception):
    pass


def err(node, msg):
    raise Err("line %d: %s" % (getattr(node, "lineno", 0), msg))


class Asm:
    """Bytes with forward labels: rel(label) is one byte, the distance from
    after it to the label."""

    def __init__(self):
        self.items = []
        self.n = 0

    def label(self):
        return [None]

    def put(self, *bs):
        for b in bs:
            if not 0 <= b <= 255:
                raise Err("byte out of range: %r" % b)
            self.items.append(b)

    def u16(self, v, node=None):
        if not 0 <= v <= 0xFFFF:
            err(node, "value %d does not fit 16 bits" % v)
        self.put(v & 0xFF, v >> 8)

    def rel(self, lab):
        self.items.append(("rel", lab))

    def here(self, lab):
        self.items.append(("lab", lab))

    def bytes(self):
        pos, out, fix = 0, [], []
        for it in self.items:
            if isinstance(it, tuple) and it[0] == "lab":
                it[1][0] = pos
            elif isinstance(it, tuple):
                fix.append((len(out), it[1]))
                out.append(0)
                pos += 1
            else:
                out.append(it)
                pos += 1
        for at, lab in fix:
            if lab[0] is None:
                raise Err("label never placed")
            r = lab[0] - (at + 1)
            if not 0 <= r <= 255:
                raise Err("jump of %d bytes" % r)
            out[at] = r
        return out


class Proto:
    def __init__(self, cls):
        self.cls = cls
        self.attrs = {}
        self.consts = {}
        self.funcs = {}
        self.states = []
        for st in cls.body:
            if isinstance(st, ast.Assign):
                for t in st.targets:
                    names = t.elts if isinstance(t, ast.Tuple) else [t]
                    vals = st.value.elts if isinstance(t, ast.Tuple) else [st.value]
                    for n, v in zip(names, vals):
                        self.attrs[n.id] = v
            elif isinstance(st, ast.FunctionDef):
                self.funcs[st.name] = st
                if st.name not in ("encode", "text"):
                    self.states.append(st.name)
            elif isinstance(st, ast.Expr) and isinstance(st.value, ast.Constant):
                pass
            else:
                err(st, "unexpected statement in a protocol")
        for k, v in self.attrs.items():
            if k.isupper():
                self.consts[k] = self.const(v)
        self.edges = set()
        self.name = self.lit("name")
        self.ident = self.lit("ident", None) or cls.name

    def lit(self, k, default=Ellipsis):
        if k not in self.attrs:
            if default is Ellipsis:
                err(self.cls, "%s: no %s" % (self.cls.name, k))
            return default
        return ast.literal_eval(self.attrs[k])

    def const(self, node):
        """An integer constant, with C's integer division."""
        if isinstance(node, ast.Constant) and isinstance(node.value, int):
            return node.value
        if isinstance(node, ast.Name):
            if node.id in self.consts:
                return self.consts[node.id]
            err(node, "unknown constant %s" % node.id)
        if isinstance(node, ast.BinOp):
            a, b = self.const(node.left), self.const(node.right)
            op = type(node.op)
            if op is ast.Add: return a + b
            if op is ast.Sub: return a - b
            if op is ast.Mult: return a * b
            if op in (ast.Div, ast.FloorDiv): return a // b
            if op is ast.LShift: return a << b
            if op is ast.RShift: return a >> b
            if op is ast.BitOr: return a | b
            if op is ast.BitAnd: return a & b
        if isinstance(node, ast.UnaryOp) and isinstance(node.op, ast.USub):
            return -self.const(node.operand)
        err(node, "not a constant")

    def is_const(self, node):
        try:
            self.const(node)
            return True
        except Err:
            return False


# ---- expressions ----
EXPR_NAMES = dict(data="data", out="out", bits="bits", cnt="cnt", te="te",
                  serial="serial", btn="btn", name="name", last="last",
                  gcnt="cntf")


def expr(p, a, node):
    if p.is_const(node):
        v = p.const(node) & 0xFFFFFFFFFFFFFFFF
        if v <= 0xFF:
            a.put(SGE["k8"], v)
        elif v <= 0xFFFF:
            a.put(SGE["k16"]); a.u16(v)
        elif v <= 0xFFFFFFFF:
            a.put(SGE["k32"]); a.u16(v & 0xFFFF); a.u16(v >> 16)
        else:
            a.put(SGE["k64"])
            for i in range(4):
                a.u16((v >> (16 * i)) & 0xFFFF)
        return
    if isinstance(node, ast.Name):
        if node.id not in EXPR_NAMES:
            err(node, "unknown name %s" % node.id)
        a.put(SGE[EXPR_NAMES[node.id]])
        return
    if isinstance(node, ast.Constant) and isinstance(node.value, str):
        a.put(SGE["str"]); a.put(*node.value.encode("latin-1")); a.put(0)
        return
    if isinstance(node, ast.BinOp):
        op = type(node.op)
        if op in (ast.RShift, ast.LShift):
            expr(p, a, node.left)
            a.put(SGE["shr" if op is ast.RShift else "shl"], p.const(node.right))
            return
        expr(p, a, node.left)
        expr(p, a, node.right)
        m = {ast.BitAnd: "and", ast.BitOr: "or", ast.BitXor: "xor",
             ast.Add: "add", ast.Sub: "sub", ast.Mult: "mul"}
        if op not in m:
            err(node, "operator not supported")
        a.put(SGE[m[op]])
        return
    if isinstance(node, ast.UnaryOp):
        expr(p, a, node.operand)
        if isinstance(node.op, ast.Invert):
            a.put(SGE["not"])
        elif isinstance(node.op, ast.Not):
            a.put(SGE["lnot"])
        else:
            err(node, "operator not supported")
        return
    if isinstance(node, ast.BoolOp):
        expr(p, a, node.values[0])
        a.put(SGE["lnot"], SGE["lnot"])
        for v in node.values[1:]:
            expr(p, a, v)
            a.put(SGE["lnot"], SGE["lnot"])
            a.put(SGE["and" if isinstance(node.op, ast.And) else "or"])
        return
    if isinstance(node, ast.Compare):
        if len(node.ops) != 1:
            err(node, "one comparison at a time")
        l, r, op = node.left, node.comparators[0], type(node.ops[0])
        if op in (ast.Gt, ast.LtE):
            l, r = r, l
            op = ast.Lt if op is ast.Gt else ast.GtE
        expr(p, a, l)
        expr(p, a, r)
        if op is ast.Eq: a.put(SGE["eq"])
        elif op is ast.NotEq: a.put(SGE["ne"])
        elif op is ast.Lt: a.put(SGE["lt"])
        elif op is ast.GtE: a.put(SGE["lt"], SGE["lnot"])
        else: err(node, "comparison not supported")
        return
    if isinstance(node, ast.IfExp):
        other, end = a.label(), a.label()
        expr(p, a, node.test)
        a.put(SGE["jz"]); a.rel(other)
        expr(p, a, node.body)
        a.put(SGE["jmp"]); a.rel(end)
        a.here(other)
        expr(p, a, node.orelse)
        a.here(end)
        return
    if isinstance(node, ast.Call) and isinstance(node.func, ast.Name):
        f = node.func.id
        if f == "ch":  # '1' when set, else '0'
            expr(p, a, node.args[0])
            a.put(SGE["k8"], 0, SGE["ne"], SGE["k8"], 0x30, SGE["add"])
            return
        if f in ("rev", "parity"):
            expr(p, a, node.args[0])
            expr(p, a, node.args[1])
            a.put(SGE["rev" if f == "rev" else "par"])
            return
        if f in ("u32", "u16", "u8"):
            expr(p, a, node.args[0])
            a.put(SGE[f])
            return
    err(node, "expression not supported")


# ---- the decoder ----
def edge(p, *vs):
    for v in vs:
        if v > 0:
            p.edges.add(v)


def cond_prim(p, node):
    """(code, neg, operand bytes as an Asm) for a primitive condition."""
    o = Asm()
    if isinstance(node, ast.UnaryOp) and isinstance(node.op, ast.Not):
        c, neg, ops = cond_prim(p, node.operand)
        return c, not neg, ops
    if isinstance(node, ast.Name) and node.id in ("low", "high"):
        return SGC[node.id], False, o
    if isinstance(node, ast.Call) and isinstance(node.func, ast.Name):
        f, args = node.func.id, node.args
        if f in ("dn", "tn", "sn"):
            x, y = p.const(args[0]), p.const(args[1])
            edge(p, x - y, x - y + 1, x + y - 1, x + y, x)
            if f == "sn":
                edge(p, (x - y) // 2, (x + y) // 2, x // 2)
            o.u16(x, node); o.u16(y, node)
            return SGC[f], False, o
        if f == "last_match":
            return SGC["last"], False, o
        if f == "hook":
            o.put(p.const(args[0]))
            return SGC["hook"], False, o
    if isinstance(node, ast.Compare) and len(node.ops) == 1 and \
            isinstance(node.left, ast.Name) and p.is_const(node.comparators[0]):
        v, op, var = p.const(node.comparators[0]), type(node.ops[0]), node.left.id
        if var in ("d", "te_last"):
            edge(p, v - 1, v, v + 1)
            code = SGC["dge" if var == "d" else "tge"]
            if op is ast.GtE: o.u16(v, node); return code, False, o
            if op is ast.Gt: o.u16(v + 1, node); return code, False, o
            if op is ast.Lt: o.u16(v, node); return code, True, o
            if op is ast.LtE: o.u16(v + 1, node); return code, True, o
        if var in ("cnt", "aux"):
            eq, ge = (SGC["ceq"], SGC["cge"]) if var == "cnt" else (SGC["auxeq"], SGC["auxge"])
            if op is ast.Eq: o.put(v); return eq, False, o
            if op is ast.NotEq: o.put(v); return eq, True, o
            if ge is not None:
                if op is ast.GtE: o.put(v); return ge, False, o
                if op is ast.Lt: o.put(v); return ge, True, o
                if op is ast.Gt: o.put(v + 1); return ge, False, o
    # anything else: an expression
    expr(p, o, node)
    o.put(SGE["end"])
    return SGC["expr"], False, o


def cond(p, a, node, false_lab):
    """Code that falls through when node is true, jumps to false_lab when not."""
    if isinstance(node, ast.BoolOp) and isinstance(node.op, ast.And):
        for v in node.values:
            cond(p, a, v, false_lab)
        return
    if isinstance(node, ast.BoolOp) and isinstance(node.op, ast.Or):
        body = a.label()
        for v in node.values[:-1]:
            if isinstance(v, ast.BoolOp):
                err(v, "nested and/or inside or")
            c, neg, ops = cond_prim(p, v)
            # negated: false (that is, v true) jumps into the body
            a.put(0x80 | c | (0 if neg else SGC_NEG))
            a.items.extend(ops.items)
            a.rel(body)
        cond(p, a, node.values[-1], false_lab)
        a.here(body)
        return
    c, neg, ops = cond_prim(p, node)
    a.put(0x80 | c | (SGC_NEG if neg else 0))
    a.items.extend(ops.items)
    a.rel(false_lab)


def dec_stmt(p, a, st):
    def call(name):
        return isinstance(st, ast.Expr) and isinstance(st.value, ast.Call) and \
            isinstance(st.value.func, ast.Name) and st.value.func.id == name

    if isinstance(st, ast.Pass):
        return
    if isinstance(st, ast.Return):
        a.put(SGA["ret"])
        return
    if isinstance(st, ast.If):
        end = a.label()
        while True:
            nxt = a.label()
            cond(p, a, st.test, nxt)
            for s in st.body:
                dec_stmt(p, a, s)
            if not (st.body and isinstance(st.body[-1], ast.Return)) and st.orelse:
                a.put(SGA["jmp"]); a.rel(end)
            a.here(nxt)
            if len(st.orelse) == 1 and isinstance(st.orelse[0], ast.If):
                st = st.orelse[0]
                continue
            for s in st.orelse:
                dec_stmt(p, a, s)
            break
        a.here(end)
        return
    if isinstance(st, ast.Expr) and isinstance(st.value, ast.Call):
        f, args = st.value.func.id, st.value.args
        if f == "go":
            if args[0].id not in p.states:
                err(st, "no state %s" % args[0].id)
            a.put(SGA["go"], p.states.index(args[0].id))
        elif f == "bit":
            a.put(SGA["b0"] if p.const(args[0]) == 0 else SGA["b1"])
        elif f in ("clr", "save", "emit", "tezero"):
            a.put(SGA[f])
        elif f in ("tediv", "teaddf", "shin"):
            a.put(SGA[f], p.const(args[0]), p.const(args[1]))
        elif f == "hook":
            a.put(SGA["hook"], p.const(args[0]))
        else:
            err(st, "unknown action %s" % f)
        return
    if isinstance(st, (ast.Assign, ast.AugAssign)):
        t = st.targets[0] if isinstance(st, ast.Assign) else st.target
        v = st.value
        aug = isinstance(st, ast.AugAssign)
        if t.id == "te" and not aug and isinstance(v, ast.Name) and v.id == "d":
            a.put(SGA["teset"]); return
        if t.id == "te" and not aug and p.is_const(v) and p.const(v) == 0:
            a.put(SGA["tezero"]); return
        if t.id == "te" and aug and isinstance(v, ast.Name) and v.id == "d":
            a.put(SGA["teadd"]); return
        if t.id == "last" and not aug and isinstance(v, ast.Name) and v.id == "data":
            a.put(SGA["last"]); return
        if t.id == "last" and not aug and p.is_const(v) and p.const(v) == 0:
            a.put(SGA["lastz"]); return
        if t.id == "aux" and aug and p.const(v) == 1:
            a.put(SGA["auxinc"]); return
        if t.id == "aux" and not aug and p.const(v) == 0:
            a.put(SGA["auxz"]); return
        if t.id == "out" and not aug:
            a.put(SGA["setout"]); expr(p, a, v); a.put(SGE["end"]); return
    err(st, "statement not supported in a state")


def decoder(p):
    if not p.states:
        err(p.cls, "no states")
    parts = []
    for s in p.states:
        a = Asm()
        for st in p.funcs[s].body:
            dec_stmt(p, a, st)
        a.put(SGA["ret"])
        parts.append(a.bytes())
    head = Asm()
    at = 2 * len(parts)
    for part in parts:
        head.u16(at)
        at += len(part)
    return head.bytes() + [b for part in parts for b in part]


# ---- the encoder ----
def te_mult(p, node):
    """k when node is te * k (or k * te), else None."""
    if isinstance(node, ast.Name) and node.id == "te":
        return 1
    if isinstance(node, ast.BinOp) and isinstance(node.op, ast.Mult):
        for x, y in ((node.left, node.right), (node.right, node.left)):
            if isinstance(x, ast.Name) and x.id == "te":
                return p.const(y)
    return None


def pulse_word(p, t, node):
    """In a program with te_from_file(), every bit pulse is te * k (and the
    word holds k); else us."""
    lvl = p.const(t.elts[0])
    k = te_mult(p, t.elts[1])
    if (k is not None) != p.enc_te:
        err(node, "bit pulses are all te * k with te_from_file(), all us without")
    dur = k if k is not None else p.const(t.elts[1])
    if lvl not in (0, 1) or not 0 <= dur <= 0x7FFF:
        err(node, "pulse (%d, %d) out of range for a bit" % (lvl, dur))
    return lvl << 15 | dur


def enc_stmts(p, a, body):
    for st in body:
        if isinstance(st, ast.For):
            # for _ in range(n): ...
            n = p.const(st.iter.args[0])
            if not 1 <= n <= 255:
                err(st, "loop count %d" % n)
            a.put(SGN["loop"], n)
            enc_stmts(p, a, st.body)
            a.put(SGN["endl"])
            continue
        if not (isinstance(st, ast.Expr) and isinstance(st.value, ast.Call)):
            err(st, "encoder: only pulse/bits/bit/top calls and for loops")
        c = st.value
        name = c.func.id
        kw = {k.arg: k.value for k in c.keywords}
        if name == "pulse":
            k = te_mult(p, c.args[1])
            if k is not None:
                a.put(SGN["pulset"], p.const(c.args[0])); a.u16(k, st)
            else:
                a.put(SGN["pulse"], p.const(c.args[0])); a.u16(p.const(c.args[1]), st)
            continue
        if name == "pulse_by_bits":
            # pulse_by_bits(level, default_us, (bits, us), ...)
            a.put(SGN["pulseb"], p.const(c.args[0]))
            a.u16(p.const(c.args[1]), st)
            a.put(len(c.args) - 2)
            for t in c.args[2:]:
                a.put(p.const(t.elts[0]))
                a.u16(p.const(t.elts[1]), st)
            continue
        if name == "te_from_file":
            # te_from_file(): required;  te_from_file(default, lo, hi)
            if len(c.args) == 1:  # optional, any value is taken
                a.put(SGN["te"], 3, 0, 0, 0, 0)
                a.u16(p.const(c.args[0]), st)
            elif c.args:
                a.put(SGN["te"], 2)
                for v in (c.args[1], c.args[2], c.args[0]):
                    a.u16(p.const(v), st)
            else:
                a.put(SGN["te"], 1, 0, 0, 0, 0, 0, 0)
            continue
        if name == "bits":
            a.put(SGN["bits"], p.const(kw["skip"]) if "skip" in kw else 0, p.const(c.args[0]))
        elif name in ("bit", "top"):
            a.put(SGN[name], p.const(c.args[0]))
        else:
            err(st, "encoder: unknown %s" % name)
        for which in ("one", "zero"):
            seq = kw[which].elts
            a.put(len(seq))
            for t in seq:
                a.u16(pulse_word(p, t, st))


def encoder(p):
    f = p.funcs.get("encode")
    if f is None:
        return None
    a = Asm()
    p.enc_te = any(isinstance(st, ast.Expr) and isinstance(st.value, ast.Call) and
                   st.value.func.id == "te_from_file" for st in f.body)
    enc_stmts(p, a, f.body)
    a.put(SGN["end"])
    return a.bytes()


# ---- the text ----
def txt_stmt(p, a, st):
    if isinstance(st, ast.Pass):
        return
    if isinstance(st, ast.Assign):
        t = st.targets[0].id
        m = dict(serial="setser", btn="setbtn", gcnt="setcnt")
        if t not in m:
            err(st, "text: cannot set %s" % t)
        expr(p, a, st.value)
        a.put(SGE[m[t]])
        return
    if isinstance(st, ast.If):
        end = a.label()
        while True:
            nxt = a.label()
            expr(p, a, st.test)
            a.put(SGE["jz"]); a.rel(nxt)
            for s in st.body:
                txt_stmt(p, a, s)
            if st.orelse:
                a.put(SGE["jmp"]); a.rel(end)
            a.here(nxt)
            if len(st.orelse) == 1 and isinstance(st.orelse[0], ast.If):
                st = st.orelse[0]
                continue
            for s in st.orelse:
                txt_stmt(p, a, s)
            break
        a.here(end)
        return
    if isinstance(st, ast.Expr) and isinstance(st.value, ast.Call):
        c = st.value
        if c.func.id == "fmt":
            args = []
            for arg in c.args[1:]:
                # dips(x, m1, m2, ...): one ch(x & m) per mask
                if isinstance(arg, ast.Call) and getattr(arg.func, "id", "") == "trits":
                    # trits(x, v, s1, s2...): '*' if (x >> s) & 3 == v else '_'
                    for sh in arg.args[2:]:
                        args.append(ast.IfExp(
                            test=ast.Compare(left=ast.BinOp(left=ast.BinOp(
                                left=arg.args[0], op=ast.RShift(), right=sh), op=ast.BitAnd(),
                                right=ast.Constant(3)), ops=[ast.Eq()], comparators=[arg.args[1]]),
                            body=ast.Constant(ord("*")), orelse=ast.Constant(ord("_"))))
                    continue
                if isinstance(arg, ast.Call) and getattr(arg.func, "id", "") == "ndips":
                    # '0' when set, else '1'
                    for m in arg.args[1:]:
                        args.append(ast.IfExp(test=ast.BinOp(left=arg.args[0], op=ast.BitAnd(),
                                                              right=m),
                                              body=ast.Constant(ord("0")),
                                              orelse=ast.Constant(ord("1"))))
                    continue
                if isinstance(arg, ast.Call) and getattr(arg.func, "id", "") == "dips":
                    for m in arg.args[1:]:
                        args.append(ast.Call(func=ast.Name(id="ch"), keywords=[], args=[
                            ast.BinOp(left=arg.args[0], op=ast.BitAnd(), right=m)]))
                else:
                    args.append(arg)
            segs = fmt_split(c.args[0].value)
            if len(segs) - 1 != len(args):
                err(st, "fmt: %d conversions, %d arguments" % (len(segs) - 1, len(args)))
            # one argument per piece, so the stack stays shallow
            for i, arg in enumerate(args):
                expr(p, a, arg)
                piece = segs[i] + (segs[-1] if i == len(args) - 1 else "")
                a.put(SGE["fmt"]); a.put(*piece.encode("latin-1")); a.put(0)
            if not args:
                a.put(SGE["fmt"]); a.put(*segs[0].encode("latin-1")); a.put(0)
            return
        if c.func.id == "gbtn":
            a.put(SGE["gbtn"], p.const(c.args[0]), p.const(c.args[1]))
            return
        if c.func.id == "gcounter":
            a.put(SGE["gcounter"], p.const(c.args[0]), p.const(c.args[1]))
            return
    err(st, "statement not supported in text")


def fmt_split(f):
    """Pieces that each end with one conversion, then the tail."""
    segs, cur, i = [], "", 0
    while i < len(f):
        if f[i] == "%" and f[i + 1:i + 2] == "%":
            cur += "%%"; i += 2; continue
        if f[i] == "%":
            j = i + 1
            while f[j] in "-+ #0123456789.lh":
                j += 1
            segs.append(cur + f[i:j + 1]); cur = ""; i = j + 1; continue
        cur += f[i]; i += 1
    return segs + [cur]


def text(p):
    a = Asm()
    for st in p.funcs["text"].body:
        txt_stmt(p, a, st)
    a.put(SGE["end"])
    return a.bytes()


def cident(s):
    if not any(ch.islower() for ch in s):
        return s.upper()
    out = ""
    for i, ch in enumerate(s):
        if ch.isupper() and i and (s[i - 1].islower() or s[i - 1].isdigit()):
            out += "_"
        out += ch.upper() if ch.isalnum() else "_"
    return out


def compile_all(src):
    tree = ast.parse(src)
    code = [0]  # offset 0 means "none"
    rows = []
    for cls in tree.body:
        if isinstance(cls, ast.Expr):
            continue
        if not isinstance(cls, ast.ClassDef):
            err(cls, "only protocol classes at the top")
        p = Proto(cls)
        try:
            dec = decoder(p)
            o_dec = len(code); code += dec
            enc = encoder(p)
            o_enc = 0
            if enc is not None:
                o_enc = len(code); code += enc
            txt = text(p)
            o_txt = len(code); code += txt
        except Err as e:
            raise Err("%s: %s" % (cls.name, e))
        m = p.lit("M")
        lo, hi = p.lit("keybits", (m, m))
        flags = 0
        for f in p.lit("flags", "").split():
            flags |= FLAGS[f]
        flag = " | ".join("SubGhzProtocolFlag_" + f for f in p.lit("flag").split())
        rows.append(dict(edges=sorted(p.edges), ident=cident(p.ident), name=p.name, type=TYPES[p.lit("type")],
                         flag=flag, dec=o_dec, enc=o_enc, txt=o_txt,
                         maxup=p.lit("maxup", 0), lo=lo, hi=hi,
                         repeat=p.lit("repeat", 0), flags=flags))
    if len(code) > 0xFFFF:
        raise Err("code over 64 KB")
    return code, rows


HEAD = "/* Generated by flipper/tools/sgtabc.py from protocols.sgt: do not edit. */\n"


def emit_c(code, rows):
    out = [HEAD, '#include "sgtab.h"\n\n', "const uint8_t sgtab_code[%d] = {\n" % len(code)]
    for i in range(0, len(code), 16):
        out.append("    " + ", ".join("%d" % b for b in code[i:i + 16]) + ",\n")
    out.append("};\n\nconst SgTabDesc sgtab_desc[SGTAB_COUNT] = {\n")
    for r in rows:
        out.append("    [SGTAB_%(ident)s] = {%(dec)d, %(enc)d, %(txt)d, %(maxup)d, %(lo)d, %(hi)d, "
                   "%(repeat)d, %(flags)d},\n" % r)
    out.append("};\n\nconst SubGhzProtocol sgtab_protocols[SGTAB_COUNT] = {\n")
    for r in rows:
        out.append("    [SGTAB_%s] =\n        {.name = \"%s\",\n         .type = %s,\n"
                   "         .flag = %s,\n         .decoder = &sgtab_decoder,\n"
                   "         .encoder = %s},\n" % (r["ident"], r["name"], r["type"], r["flag"],
                                                   "&sgtab_encoder" if r["enc"] else "NULL"))
    out.append("};\n")
    return "".join(out)


def emit_h(rows):
    out = [HEAD, "#pragma once\n\nenum {\n"]
    for i, r in enumerate(rows):
        out.append("    SGTAB_%s = %d,\n" % (r["ident"], i))
    out.append("    SGTAB_COUNT = %d,\n};\n" % len(rows))
    return "".join(out)


def main(argv):
    if argv[1:2] == ["--edges"]:
        # the durations at the edges of every decoder condition, per
        # protocol, for the host test sgdiff
        code, rows = compile_all(open(argv[2]).read())
        for r in rows:
            print("%s\t%s" % (r["name"], " ".join(str(v) for v in r["edges"])))
        return 0
    check = argv[1:2] == ["--check"]
    args = argv[2:] if check else argv[1:]
    if len(args) != 3:
        sys.stderr.write(__doc__)
        return 2
    try:
        code, rows = compile_all(open(args[0]).read())
    except Err as e:
        sys.stderr.write("sgtabc: %s: %s\n" % (args[0], e))
        return 1
    outs = {args[1]: emit_c(code, rows), args[2]: emit_h(rows)}
    bad = 0
    for path, text_ in outs.items():
        if check:
            try:
                same = open(path).read() == text_
            except OSError:
                same = False
            if not same:
                sys.stderr.write("sgtabc: %s is stale: run make -C flipper sgtab\n" % path)
                bad = 1
        else:
            with open(path, "w") as f:
                f.write(text_)
    if not check:
        print("sgtabc: %d protocols, %d bytes of code" % (len(rows), len(code)))
    return bad


if __name__ == "__main__":
    sys.exit(main(sys.argv))
