"""Read-only Verse "flow" analyzer (stdlib only; `unreal` is never required).

Parses the project's Verse sources with an indentation-based heuristic parser and
exposes JSON-serialisable views for an editor tool:

    list_classes(filter="")                -> [{name, file, line, bases, kind, is_component}]
    list_functions(class_name)             -> [{name, line, effects, params}]
    flow(class_name, function_name, depth) -> root node {kind, text, file, line, children}
    search(text)                           -> [{class, function, line, file, text}]

Every public function accepts an optional `root` (the Verse content folder); by
default it is <package>/../../../Plugins/SlimeCube/Content. File paths in results
are relative to that root (forward slashes). Nothing here raises on odd code:
unknown constructs degrade to "stmt" nodes.
"""

import os
import re

MAX_TEXT = 140
DEFAULT_ROOT = os.path.normpath(os.path.join(
    os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "Plugins", "SlimeCube", "Content"))

_FILE_CACHE = {}   # abs path -> (mtime, list of top-level items)
_INDEX_CACHE = {}  # root -> (signature, _Index)


# ---------------------------------------------------------------- lexing helpers

def _strip_comments(src):
    """Removes `# ...` and nested `<# ... #>` comments, keeping strings and line numbers."""
    out, i, n, depth, in_str = [], 0, len(src), 0, False
    while i < n:
        c = src[i]
        if depth:
            if src.startswith("<#", i):
                depth, i = depth + 1, i + 2
            elif src.startswith("#>", i):
                depth, i = depth - 1, i + 2
            else:
                if c == "\n":
                    out.append(c)
                i += 1
            continue
        if in_str:
            out.append(c)
            if c == "\\" and i + 1 < n:
                out.append(src[i + 1])
                i += 2
                continue
            if c == '"' or c == "\n":
                in_str = False
            i += 1
            continue
        if src.startswith("<#", i):
            depth, i = 1, i + 2
        elif c == "#":
            while i < n and src[i] != "\n":
                i += 1
        else:
            if c == '"':
                in_str = True
            out.append(c)
            i += 1
    return "".join(out)


def _blank_strings(text):
    """Replaces string literal contents with spaces (so brackets/calls inside are ignored)."""
    return re.sub(r'"(?:\\.|[^"\\])*"?', lambda m: '"' + " " * max(len(m.group(0)) - 2, 0) + '"', text)


def _bracket_delta(text):
    t = _blank_strings(text)
    return sum(t.count(c) for c in "([{") - sum(t.count(c) for c in ")]}")


def _match_paren(text, start):
    """Index of the bracket closing the one at `start`, or -1."""
    t, depth = _blank_strings(text), 0
    for i in range(start, len(t)):
        if t[i] in "([{":
            depth += 1
        elif t[i] in ")]}":
            depth -= 1
            if depth == 0:
                return i
    return -1


def _split_top(text, sep=","):
    parts, depth, cur = [], 0, []
    for c in text:
        if c in "([{<":
            depth += 1
        elif c in ")]}>":
            depth -= 1
        if c == sep and depth == 0:
            parts.append("".join(cur).strip())
            cur = []
        else:
            cur.append(c)
    if "".join(cur).strip():
        parts.append("".join(cur).strip())
    return parts


def _trim(text):
    text = " ".join(text.split())
    return text if len(text) <= MAX_TEXT else text[:MAX_TEXT - 3] + "..."


# ---------------------------------------------------------------- line tree

class _Item(object):
    __slots__ = ("line", "indent", "text", "children")

    def __init__(self, line, indent, text):
        self.line, self.indent, self.text, self.children = line, indent, text, []


def _parse_items(src):
    """Logical lines (bracket continuations joined) arranged as an indentation tree."""
    lines = _strip_comments(src).replace("\t", "    ").split("\n")
    logical, i = [], 0
    while i < len(lines):
        raw = lines[i]
        text = raw.strip()
        if not text:
            i += 1
            continue
        item = _Item(i + 1, len(raw) - len(raw.lstrip(" ")), text)
        depth, j = _bracket_delta(text), i + 1
        while depth > 0 and j < len(lines) and j - i < 80:
            more = lines[j].strip()
            if more:
                item.text += " " + more
                depth += _bracket_delta(more)
            j += 1
        logical.append(item)
        i = j
    roots, stack = [], []
    for item in logical:
        while stack and stack[-1].indent >= item.indent:
            stack.pop()
        (stack[-1].children if stack else roots).append(item)
        stack.append(item)
    return roots


def _walk(items):
    for item in items:
        yield item
        for sub in _walk(item.children):
            yield sub


# ---------------------------------------------------------------- declarations

_CLASS_RE = re.compile(
    r"^([A-Za-z_]\w*)((?:<\w+>)*)(?:\([^)]*\))?((?:<\w+>)*)\s*:=\s*(class|interface|struct)\b"
    r"((?:<\w+>)*)\s*(?:\((.*)\))?\s*:?\s*$")


def _parse_method(text):
    """Method signature -> dict, or None when `text` is not a method declaration."""
    m = re.match(r"^([A-Za-z_]\w*)((?:<\w+>)*)\s*\(", text)
    if not m:
        return None
    close = _match_paren(text, m.end() - 1)
    if close < 0:
        return None
    rest = text[close + 1:]
    em = re.match(r"\s*((?:<\w+>)*)\s*", rest)
    effects, rest = em.group(1), rest[em.end():]
    if (rest and rest[0] not in ":=") or rest.startswith(":="):
        return None
    inline, ret = "", rest
    for k, c in enumerate(rest):
        if c == "=" and (k == 0 or rest[k - 1] not in ":<>=!") and rest[k + 1:k + 2] not in ("=", ">"):
            inline, ret = rest[k + 1:].strip(), rest[:k]
            break
    return {"name": m.group(1), "specifiers": m.group(2), "params": text[m.end():close].strip(),
            "effects": effects, "type": ret.strip().lstrip(":").strip(), "inline": inline}


_FIELD_RE = re.compile(r"^(?:var(?:<\w+>)*\s+)?([A-Za-z_]\w*)(?:<\w+>)*\s*:(?!=)\s*([^=]+?)\s*(?:=(?!=).*)?$")


def _type_class(type_text):
    """`?[]foo_component` / `[agent]foo` / `Lib.foo` -> `foo` (best effort)."""
    t = re.sub(r"^(?:\?|\[[^\]]*\])+", "", (type_text or "").strip())
    return _base_name(t)


def _base_name(base):
    base = re.sub(r"\(.*\)$", "", base.strip())
    return base.split(".")[-1].strip()


class _Index(object):
    def __init__(self, root):
        self.root = root
        self.classes = []   # dicts with private keys "_methods"
        self.by_name = {}

    def add_file(self, rel, items):
        for item in items:
            m = _CLASS_RE.match(item.text)
            if not m:
                self.add_file(rel, item.children)  # modules and other containers
                continue
            methods, fields = [], {}
            for member in item.children:
                sig = _parse_method(member.text)
                if sig:
                    sig.update(line=member.line, body=member.children, file=rel, text=member.text)
                    methods.append(sig)
                    continue
                fm = _FIELD_RE.match(member.text)
                if fm:
                    fields.setdefault(fm.group(1), fm.group(2).strip())
            info = {"name": m.group(1), "file": rel, "line": item.line, "kind": m.group(4),
                    "bases": [_base_name(b) for b in _split_top(m.group(6) or "") if b],
                    "_methods": methods, "_fields": fields}
            self.classes.append(info)
            self.by_name.setdefault(info["name"], info)

    def is_component(self, name, seen=None):
        if name == "component" or name.endswith("_component"):
            return True
        seen = seen or set()
        info = self.by_name.get(name)
        if not info or name in seen:
            return False
        seen.add(name)
        return any(self.is_component(b, seen) for b in info["bases"])

    def mro(self, name):
        order, todo = [], [name]
        while todo:
            cur = todo.pop(0)
            info = self.by_name.get(cur)
            if info and info not in order:
                order.append(info)
                todo.extend(info["bases"])
        return order

    def resolve(self, class_name, method_name, skip_self=False):
        for info in self.mro(class_name)[1 if skip_self else 0:]:
            for meth in info["_methods"]:
                if meth["name"] == method_name:
                    return info, meth
        return None, None

    def method_names(self, class_name):
        return {m["name"] for info in self.mro(class_name) for m in info["_methods"]}

    def fields(self, class_name):
        """{field name: type text} of the class and its scanned bases (own declarations win)."""
        out = {}
        for info in reversed(self.mro(class_name)):
            out.update(info["_fields"])
        return out


def _load_index(root=None):
    root = os.path.normpath(root or DEFAULT_ROOT)
    paths = []
    for base, _dirs, files in os.walk(root):
        for f in files:
            if f.lower().endswith(".verse"):
                paths.append(os.path.join(base, f))
    paths.sort()
    stamps = []
    for p in paths:
        try:
            stamps.append((p, os.path.getmtime(p)))
        except OSError:
            pass
    sig = tuple(stamps)
    cached = _INDEX_CACHE.get(root)
    if cached and cached[0] == sig:
        return cached[1]
    index = _Index(root)
    for p, mtime in stamps:
        entry = _FILE_CACHE.get(p)
        if not entry or entry[0] != mtime:
            try:
                with open(p, "r", encoding="utf-8-sig", errors="replace") as fh:
                    items = _parse_items(fh.read())
            except Exception:
                items = []
            entry = (mtime, items)
            _FILE_CACHE[p] = entry
        index.add_file(os.path.relpath(p, root).replace("\\", "/"), entry[1])
    _INDEX_CACHE[root] = (sig, index)
    return index


# ---------------------------------------------------------------- flow building

_KEYWORD_RE = re.compile(r"^(else\s+if|else|if|case|for|loop|race|sync|rush|branch|spawn|defer|block|then|return|break)\b")
_ASSIGN_HEAD_RE = re.compile(
    r"^(?:set\s+|var\s+)?[\w.\[\]()]+(?:\s*:\s*[^=]*?)?\s*:?=\s*(?=(?:if|case|for|loop|race|sync|rush|branch|block|spawn)\b)")
_CALL_RE = re.compile(r"(?:(?<![\w.])|(?<=Self\.))([A-Za-z_]\w*)\s*[(\[]")
_SUPER_RE = re.compile(r"\(super:\)\s*([A-Za-z_]\w*)")
_AWAIT_RE = re.compile(r"(?<![\w.])Sleep\s*\(|\.Await\s*\(|(?<![\w.])Await\s*\(")
_KIND_MAP = {"else if": "elseif", "block": "stmt", "then": "stmt"}


_NOT_CALLS = {"if", "for", "case", "then", "else", "loop", "race", "sync", "rush", "branch", "spawn", "defer",
              "block", "return", "break", "not", "and", "or", "set", "var", "option", "array", "map", "tuple",
              "where", "super", "Self", "logic", "type"}
_IDENT_RE = re.compile(r"(?<![\w.?])(?:Self\.)?([A-Za-z_]\w*)")
_ANY_CALL_RE = re.compile(r"(?<![\w])([A-Za-z_]\w*)\s*[(\[]")
_BIND_RE = re.compile(r"(?<![\w.?])([A-Za-z_]\w*)\s*(?::[^=:,(){}]*)?:=(?!=)")
_SET_RE = re.compile(r"(?<![\w.])set\s+(?:Self\.)?([A-Za-z_]\w*)")
_VAR_RE = re.compile(r"^var(?:<\w+>)*\s+([A-Za-z_]\w*)")
_FOR_BIND_RE = re.compile(r"(?:^|[(,])\s*([A-Za-z_]\w*)\s*(?:->\s*([A-Za-z_]\w*)\s*)?:(?!=)")
_EVENT_RE = re.compile(r"((?:Self\.)?[A-Za-z_][\w.]*?)\.(Signal|Await|Subscribe)\s*\(")


def _parse_params(params):
    out = []
    for part in _split_top(params or ""):
        m = re.match(r"^\??([A-Za-z_]\w*)\s*:\s*([^=]*?)\s*(?:=.*)?$", part)
        if m:
            out.append({"name": m.group(1), "type": m.group(2)})
    return out


def _code_view(text):
    """Strings blanked, but `{...}` interpolations kept (appended) so their reads count."""
    interp = []
    for lit in re.findall(r'"(?:\\.|[^"\\])*"?', text):
        interp.extend(re.findall(r"\{([^{}]*)\}", lit))
    return _blank_strings(text) + ("  " + " ; ".join(interp) if interp else "")


def _brace_depth_at(t, pos):
    return t.count("{", 0, pos) - t.count("}", 0, pos)


def _method_locals(meth):
    """Params plus every name bound anywhere in the body (`X :=`, `var X`, `for (X : ...)`)."""
    names = {p["name"]: p["type"] for p in _parse_params(meth["params"])}
    for item in [_Item(meth["line"], 0, meth["inline"])] + list(_walk(meth["body"])):
        t = _blank_strings(item.text)
        for m in _BIND_RE.finditer(t):
            if _brace_depth_at(t, m.start()) <= 0:
                names.setdefault(m.group(1), "")
        vm = _VAR_RE.match(t)
        if vm:
            names.setdefault(vm.group(1), "")
        if t.startswith("for"):
            for m in _FOR_BIND_RE.finditer(t[3:]):
                for g in m.groups():
                    if g:
                        names.setdefault(g, "")
    return names


class _Ctx(object):
    def __init__(self, index, cls, meth, depth, stack):
        self.index, self.cls, self.meth, self.depth, self.stack = index, cls, meth, depth, stack
        self.file = meth["file"]
        self.names = index.method_names(cls)
        self.fields = index.fields(cls)
        self.locals = _method_locals(meth)


def _bind_spans(t):
    """[(local name, rhs start, rhs end)] for `X := rhs` / `set X = rhs` on a line."""
    spans = []
    for m in _BIND_RE.finditer(t):
        if _brace_depth_at(t, m.start()) > 0:
            continue
        depth, end = 0, len(t)
        for k in range(m.end(), len(t)):
            c = t[k]
            if c in "([{":
                depth += 1
            elif c in ")]}":
                depth -= 1
                if depth < 0:
                    end = k
                    break
            elif c == "," and depth == 0:
                end = k
                break
        spans.append((m.group(1), m.end(), end))
    sm = re.search(r"(?<![\w.])set\s+(?:Self\.)?([A-Za-z_]\w*)[^=]*?[+\-*/]?=(?!=)", t)
    if sm:
        spans.append((sm.group(1), sm.end(), len(t)))
    return spans


def _line_data(text, ctx):
    """{"reads", "writes", "calls"} for one line (heuristic, names only)."""
    t = _code_view(text)
    writes, reads, calls = [], [], []
    set_pos = set()
    for m in list(_SET_RE.finditer(t)) + [_VAR_RE.match(t)]:
        if m and m.group(1) not in writes:
            writes.append(m.group(1))
        if m:
            set_pos.add(m.start(1))
            if re.match(r"\s*[+\-*/]=", t[m.end():]) and m.group(1) not in reads:
                reads.append(m.group(1))
    bind_pos = set()
    for m in _BIND_RE.finditer(t):
        if _brace_depth_at(t, m.start()) <= 0:
            bind_pos.add(m.start(1))
            if m.group(1) not in writes:
                writes.append(m.group(1))
    if re.match(r"^for\s*\(", t):  # loop variables: `for (X : Xs)` / `for (K -> V : M)`
        for m in _FOR_BIND_RE.finditer(t, 3):
            for k in (1, 2):
                if m.group(k):
                    bind_pos.add(m.start(k))
                    if m.group(k) not in writes:
                        writes.append(m.group(k))
    spans, used_spans = _bind_spans(t), set()
    for m in _ANY_CALL_RE.finditer(t):
        name, pos = m.group(1), m.start(1)
        if name in _NOT_CALLS or name[0].islower() and t[m.end() - 1] == "(" and pos and t[pos - 1] != ".":
            continue  # keywords and type constructors like tuple(...)/event(...)
        receiver = ""
        if pos >= 1 and t[pos - 1] == ".":
            rm = re.search(r"([A-Za-z_]\w*)\.$", t[:pos])
            receiver = rm.group(1) if rm else "?"
        if not receiver and t[m.end() - 1] == "[" and (name in ctx.locals or name in ctx.fields):
            continue  # indexing a map/array, not a call
        if not receiver and name in ctx.locals and name not in ctx.names:
            continue
        owner = ""
        if receiver in ("", "Self") or t[max(0, pos - 8):pos] == "(super:)":
            info, meth = ctx.index.resolve(ctx.cls, name, skip_self=t[max(0, pos - 8):pos] == "(super:)")
            owner = info["name"] if meth else ""
        else:
            rtype = ctx.fields.get(receiver) or ctx.locals.get(receiver) or ""
            if rtype:
                info, meth = ctx.index.resolve(_type_class(rtype), name)
                owner = info["name"] if meth else _type_class(rtype)
        result = ""
        for k, (local, start, end) in enumerate(spans):
            if k not in used_spans and start <= pos < end:
                used_spans.add(k)
                result = local
                break
        calls.append({"name": name, "class": owner, "result": result, "receiver": receiver})
    called = {c["name"] for c in calls if not c["receiver"]}
    for m in _IDENT_RE.finditer(t):
        name = m.group(1)
        if m.start(1) in bind_pos or m.start(1) in set_pos:
            continue
        if (name in ctx.fields or name in ctx.locals) and name not in called and name not in reads:
            reads.append(name)
    out = {}
    for key, val in (("reads", reads), ("writes", writes), ("calls", calls)):
        if val:
            out[key] = val
    return out


def _node(kind, item, ctx, text=None, data=True):
    node = {"kind": kind, "text": _trim(text if text is not None else item.text),
            "file": ctx.file, "line": item.line, "children": []}
    if data:
        try:
            node.update(_line_data(text if text is not None else item.text, ctx))
        except Exception:
            pass
    return node


def _own_calls(text, ctx):
    """[(class_info, method)] for calls to methods of the class (or its bases), in order."""
    t, found = _blank_strings(text), []
    for m in _SUPER_RE.finditer(t):
        info, meth = ctx.index.resolve(ctx.cls, m.group(1), skip_self=True)
        if meth:
            found.append((info, meth))
    t = _SUPER_RE.sub(lambda m: " " * len(m.group(0)), t)
    for m in _CALL_RE.finditer(t):
        if m.group(1) in ctx.names:
            info, meth = ctx.index.resolve(ctx.cls, m.group(1))
            if meth and (info, meth) not in found:
                found.append((info, meth))
    return found


def _expand(node, info, meth, ctx):
    """Fills a call node with the target method's flow (depth / cycle aware)."""
    key = (info["name"], meth["name"])
    if key in ctx.stack:
        node["recursive"] = True
        return
    if ctx.depth <= 0:
        node["collapsed"] = True
        return
    sub = _Ctx(ctx.index, ctx.cls, meth, ctx.depth - 1, ctx.stack + [key])
    node["children"] = _method_body(meth, sub)


def _result_of(node, meth_name):
    for c in node.get("calls") or []:
        if c["name"] == meth_name and c["result"]:
            return c["result"]
    return ""


def _call_node(item, ctx, text=None):
    """Statement-level node: await / call / stmt, or None when not worth showing."""
    t = text if text is not None else item.text
    calls = _own_calls(t, ctx)
    awaits = bool(_AWAIT_RE.search(_blank_strings(t))) or any("<suspends>" in m["effects"] for _i, m in calls)
    if calls:
        node = _node("await" if awaits else "call", item, ctx, t)
        node["target"] = [i["name"] + "." + m["name"] for i, m in calls]
        node["returns"] = calls[0][1]["type"]
        node["result"] = _result_of(node, calls[0][1]["name"])
        if len(calls) == 1:
            _expand(node, calls[0][0], calls[0][1], ctx)
        else:
            for info, meth in calls:
                sub = _node("await" if "<suspends>" in meth["effects"] else "call", item, ctx,
                            meth["name"] + "(...)", data=False)
                sub.update(target=[info["name"] + "." + meth["name"]], returns=meth["type"],
                           result=_result_of(node, meth["name"]))
                _expand(sub, info, meth, ctx)
                node["children"].append(sub)
        return node
    if awaits:
        return _node("await", item, ctx, t)
    if item is not None and item.children and text is None:
        node = _node("stmt", item, ctx, t)
        node["children"] = _convert(item.children, ctx)
        return node
    bare = _blank_strings(t)
    if re.match(r"^(set|var)\s", bare) or ":=" in bare or re.search(r"[\w)\]]\s*[(\[]", bare) \
            or re.search(r"(?<![:<>=!])=(?![=>])", bare):
        return _node("stmt", item, ctx, t)
    return None


def _convert(items, ctx):
    out, i = [], 0
    while i < len(items):
        item = items[i]
        i += 1
        try:
            text = item.text
            head = text
            if item.children:
                am = _ASSIGN_HEAD_RE.match(text)
                if am:
                    head = text[am.end():]
            km = _KEYWORD_RE.match(head)
            kw = re.sub(r"\s+", " ", km.group(1)) if km else ""
            if kw in ("", "then") or (kw == "spawn" and not re.match(r"spawn\s*[:{]", head)):
                node = _call_node(item, ctx)
                if node:
                    out.append(node)
                continue
            if kw in ("return", "break"):
                node = _node(kw, item, ctx)
                rest = head[len(kw):].strip()
                if rest and _own_calls(rest, ctx):
                    node["children"] = [_call_node(item, ctx, rest)]
                out.append(node)
                continue
            node = _node(_KIND_MAP.get(kw, kw), item, ctx)
            if kw == "if" and re.match(r"^if\s*:\s*$", head):
                conds = ", ".join(c.text for c in item.children)
                node["text"] = _trim(text[:len(text) - len(head)] + "if: " + conds)
                node.update(_line_data(conds, ctx))
                if i < len(items) and re.match(r"^then\s*:", items[i].text):
                    node["children"] = _convert(items[i].children, ctx)
                    i += 1
            elif kw == "case":
                node["children"] = _case_arms(item.children, ctx)
            elif kw == "spawn" and not item.children:
                inner = re.sub(r"^spawn\s*[:{]\s*|\}\s*$", "", head)
                sub = _call_node(item, ctx, inner) if inner else None
                node["children"] = [sub] if sub else []
            else:
                node["children"] = _convert(item.children, ctx)
            out.append(node)
        except Exception as exc:  # never raise on odd code
            out.append({"kind": "stmt", "text": _trim(item.text), "file": ctx.file, "line": item.line,
                        "children": [], "error": str(exc)})
    return out


def _case_arms(items, ctx):
    out = []
    for item in items:
        pos = _blank_strings(item.text).find("=>")
        if pos < 0:
            out.extend(_convert([item], ctx))
            continue
        node = _node("arm", item, ctx)
        rhs = item.text[pos + 2:].strip()
        if rhs:
            sub = _call_node(item, ctx, rhs)
            if sub and sub["kind"] != "stmt":
                node["children"].append(sub)
        node["children"].extend(_convert(item.children, ctx))
        out.append(node)
    return out


def _method_body(meth, ctx):
    nodes = []
    if meth["inline"]:
        pseudo = _Item(meth["line"], 0, meth["inline"])
        nodes.extend(_convert([pseudo], ctx))
    nodes.extend(_convert(meth["body"], ctx))
    return nodes


def _returns_from(meth):
    """Lines of `return ...` plus the final expression line of a value-returning body."""
    lines = [it.line for it in _walk(meth["body"]) if re.match(r"^return\b", it.text)]
    if meth["inline"]:
        lines.append(meth["line"])
    elif meth["body"] and meth["type"] not in ("", "void"):
        last = meth["body"][-1]
        if not re.match(r"^return\b", last.text):
            lines.append(last.line)
    return sorted(set(lines))


def _callers(index, info, meth):
    """Who calls (or references, e.g. as a Subscribe handler) info.meth anywhere in the scanned classes."""
    name, out = meth["name"], []
    call_re = re.compile(r"(?<![\w])((?:\(super:\))|[A-Za-z_]\w*\.)?%s\b\s*([(\[])?" % re.escape(name))
    for other in index.classes:
        has_it = index.resolve(other["name"], name)[1] is meth
        fields = None
        for m2 in other["_methods"]:
            for item in [_Item(m2["line"], 0, m2["inline"])] + list(_walk(m2["body"])):
                t = _blank_strings(item.text)
                for m in call_re.finditer(t):
                    prefix, paren = m.group(1) or "", m.group(2)
                    via, certain = "", False
                    if prefix in ("", "Self.", "(super:)"):
                        certain = has_it
                        if prefix == "(super:)":
                            certain = index.resolve(other["name"], name, skip_self=True)[1] is meth
                    else:
                        via = prefix[:-1]
                        if fields is None:
                            fields = dict(index.fields(other["name"]))
                            fields.update((p["name"], p["type"]) for p in _parse_params(m2["params"]))
                        rtype = fields.get(via, "")
                        certain = bool(rtype) and index.resolve(_type_class(rtype), name)[1] is meth
                        if not certain and not paren:
                            continue
                    if certain or via:
                        out.append({"class": other["name"], "function": m2["name"], "line": item.line,
                                    "file": m2["file"], "kind": "call" if paren else "reference",
                                    "via": via, "certain": certain})
                        break
    return out

# ---------------------------------------------------------------- public API

def list_classes(filter="", root=None):
    """All classes / interfaces / structs, sorted by name (filter: case-insensitive substring)."""
    try:
        index = _load_index(root)
        needle = (filter or "").lower()
        out = [{"name": c["name"], "file": c["file"], "line": c["line"], "bases": list(c["bases"]),
                "kind": c["kind"], "is_component": index.is_component(c["name"])}
               for c in index.classes if needle in c["name"].lower()]
        return sorted(out, key=lambda c: (c["name"].lower(), c["file"]))
    except Exception:
        return []


def list_functions(class_name, root=None):
    """Methods declared in the class body, in source order."""
    try:
        info = _load_index(root).by_name.get(class_name)
        if not info:
            return []
        return [{"name": m["name"], "line": m["line"], "effects": m["effects"], "params": m["params"],
                 "specifiers": m["specifiers"], "type": m["type"]} for m in info["_methods"]]
    except Exception:
        return []


def flow(class_name, function_name, depth=2, root=None):
    """Control-flow tree of class_name.function_name; own-method calls expand `depth` levels."""
    try:
        index = _load_index(root)
        info, meth = index.resolve(class_name, function_name)
        if not meth:
            return {"kind": "function", "text": "not found: %s.%s" % (class_name, function_name),
                    "file": "", "line": 0, "children": [], "error": "not found"}
        ctx = _Ctx(index, class_name, meth, max(int(depth or 0), 0), [(info["name"], meth["name"])])
        return {"kind": "function", "text": _trim(meth["text"]), "file": meth["file"],
                "line": meth["line"], "class": info["name"], "effects": meth["effects"],
                "params": _parse_params(meth["params"]), "returns": meth["type"],
                "returns_from": _returns_from(meth), "children": _method_body(meth, ctx)}
    except Exception as exc:
        return {"kind": "function", "text": "%s.%s" % (class_name, function_name), "file": "", "line": 0,
                "children": [], "error": str(exc)}


def dependencies(class_name, function_name, root=None):
    """Data dependencies of one method (its own body only, calls are not followed).

    -> {"class", "function", "fields_read", "fields_written", "locals",
        "methods_called": [{name, class, line, result}], "called_by": [{class, function, line, file,
        kind: call|reference, via, certain}], "events": [names], "event_uses": [{name, action, line}]}
    """
    empty = {"class": class_name, "function": function_name, "fields_read": [], "fields_written": [],
             "locals": [], "methods_called": [], "called_by": [], "events": [], "event_uses": []}
    try:
        index = _load_index(root)
        info, meth = index.resolve(class_name, function_name)
        if not meth:
            empty["error"] = "not found"
            return empty
        ctx = _Ctx(index, class_name, meth, 0, [])
        out = dict(empty, **{"class": info["name"]})
        out["locals"] = sorted(ctx.locals)
        items = ([_Item(meth["line"], 0, meth["inline"])] if meth["inline"] else []) + list(_walk(meth["body"]))
        for item in items:
            data = _line_data(item.text, ctx)
            for key, src in (("fields_read", "reads"), ("fields_written", "writes")):
                for name in data.get(src, []):
                    if name in ctx.fields and name not in ctx.locals and name not in out[key]:
                        out[key].append(name)
            for c in data.get("calls", []):
                out["methods_called"].append({"name": c["name"], "class": c["class"], "line": item.line,
                                              "result": c["result"], "receiver": c["receiver"]})
            for m in _EVENT_RE.finditer(_blank_strings(item.text)):
                name = m.group(1)[5:] if m.group(1).startswith("Self.") else m.group(1)
                ftype = ctx.fields.get(name.split(".")[0], "")
                if "." in name or re.search(r"event|listenable|subscribable", ftype) or name.endswith("Event") \
                        or name.endswith("EventInternal"):
                    out["event_uses"].append({"name": name, "action": m.group(2), "line": item.line})
                    if name not in out["events"]:
                        out["events"].append(name)
        out["called_by"] = _callers(index, info, meth)
        return out
    except Exception as exc:
        empty["error"] = str(exc)
        return empty


def search(text, root=None, limit=500):
    """Methods whose signature or body mentions `text` (case-insensitive); first hit per method."""
    try:
        needle = (text or "").lower()
        if not needle:
            return []
        out = []
        for info in _load_index(root).classes:
            for meth in info["_methods"]:
                for item in [_Item(meth["line"], 0, meth["text"])] + list(_walk(meth["body"])):
                    if needle in item.text.lower():
                        out.append({"class": info["name"], "function": meth["name"], "line": item.line,
                                    "file": meth["file"], "text": _trim(item.text)})
                        break
                if len(out) >= limit:
                    return out
        return out
    except Exception:
        return []


def format_tree(node, indent=0, data=False):
    """Indented plain-text rendering of a flow node (for logs and tests); data=True adds R/W/-> notes."""
    flags = "".join(" [%s]" % f for f in ("recursive", "collapsed") if node.get(f))
    note = ""
    if data:
        parts = []
        if node.get("reads"):
            parts.append("R:" + ",".join(node["reads"]))
        if node.get("writes"):
            parts.append("W:" + ",".join(node["writes"]))
        parts.extend("%s->%s" % (c["name"], c["result"]) for c in node.get("calls") or [] if c["result"])
        if node.get("returns_from"):
            parts.append("returns %s from L%s" % (node.get("returns"), ",".join(map(str, node["returns_from"]))))
        note = "   {%s}" % "; ".join(parts) if parts else ""
    lines = ["%s%-7s L%-4d %s%s%s" % ("  " * indent, node["kind"], node["line"], node["text"], flags, note)]
    for child in node.get("children") or []:
        lines.append(format_tree(child, indent + 1, data))
    return "\n".join(lines)
