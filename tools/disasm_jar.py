"""Disassemble all .class files in the Diamond Rush JAR to readable bytecode."""

from pathlib import Path
from struct import unpack_from
from zipfile import ZipFile
import sys

OPCODES = {
    0x00: ("nop", ""), 0x01: ("aconst_null", ""), 0x02: ("iconst_m1", ""),
    0x03: ("iconst_0", ""), 0x04: ("iconst_1", ""), 0x05: ("iconst_2", ""),
    0x06: ("iconst_3", ""), 0x07: ("iconst_4", ""), 0x08: ("iconst_5", ""),
    0x09: ("lconst_0", ""), 0x0a: ("lconst_1", ""), 0x0b: ("fconst_0", ""),
    0x0c: ("fconst_1", ""), 0x0d: ("fconst_2", ""), 0x0e: ("dconst_0", ""),
    0x0f: ("dconst_1", ""), 0x10: ("bipush", "b"), 0x11: ("sipush", "h"),
    0x12: ("ldc", "c1"), 0x13: ("ldc_w", "c2"), 0x14: ("ldc2_w", "c2"),
    0x15: ("iload", "B"), 0x16: ("lload", "B"), 0x17: ("fload", "B"),
    0x18: ("dload", "B"), 0x19: ("aload", "B"),
    0x1a: ("iload_0", ""), 0x1b: ("iload_1", ""), 0x1c: ("iload_2", ""), 0x1d: ("iload_3", ""),
    0x1e: ("lload_0", ""), 0x1f: ("lload_1", ""), 0x20: ("lload_2", ""), 0x21: ("lload_3", ""),
    0x22: ("fload_0", ""), 0x23: ("fload_1", ""), 0x24: ("fload_2", ""), 0x25: ("fload_3", ""),
    0x26: ("dload_0", ""), 0x27: ("dload_1", ""), 0x28: ("dload_2", ""), 0x29: ("dload_3", ""),
    0x2a: ("aload_0", ""), 0x2b: ("aload_1", ""), 0x2c: ("aload_2", ""), 0x2d: ("aload_3", ""),
    0x2e: ("iaload", ""), 0x2f: ("laload", ""), 0x30: ("faload", ""), 0x31: ("daload", ""),
    0x32: ("aaload", ""), 0x33: ("baload", ""), 0x34: ("caload", ""), 0x35: ("saload", ""),
    0x36: ("istore", "B"), 0x37: ("lstore", "B"), 0x38: ("fstore", "B"),
    0x39: ("dstore", "B"), 0x3a: ("astore", "B"),
    0x3b: ("istore_0", ""), 0x3c: ("istore_1", ""), 0x3d: ("istore_2", ""), 0x3e: ("istore_3", ""),
    0x3f: ("lstore_0", ""), 0x40: ("lstore_1", ""), 0x41: ("lstore_2", ""), 0x42: ("lstore_3", ""),
    0x43: ("fstore_0", ""), 0x44: ("fstore_1", ""), 0x45: ("fstore_2", ""), 0x46: ("fstore_3", ""),
    0x47: ("dstore_0", ""), 0x48: ("dstore_1", ""), 0x49: ("dstore_2", ""), 0x4a: ("dstore_3", ""),
    0x4b: ("astore_0", ""), 0x4c: ("astore_1", ""), 0x4d: ("astore_2", ""), 0x4e: ("astore_3", ""),
    0x4f: ("iastore", ""), 0x50: ("lastore", ""), 0x51: ("fastore", ""), 0x52: ("dastore", ""),
    0x53: ("aastore", ""), 0x54: ("bastore", ""), 0x55: ("castore", ""), 0x56: ("sastore", ""),
    0x57: ("pop", ""), 0x58: ("pop2", ""), 0x59: ("dup", ""), 0x5a: ("dup_x1", ""),
    0x5b: ("dup_x2", ""), 0x5c: ("dup2", ""), 0x5d: ("dup2_x1", ""), 0x5e: ("dup2_x2", ""),
    0x5f: ("swap", ""), 0x60: ("iadd", ""), 0x61: ("ladd", ""), 0x62: ("fadd", ""),
    0x63: ("dadd", ""), 0x64: ("isub", ""), 0x65: ("lsub", ""), 0x66: ("fsub", ""),
    0x67: ("dsub", ""), 0x68: ("imul", ""), 0x69: ("lmul", ""), 0x6a: ("fmul", ""),
    0x6b: ("dmul", ""), 0x6c: ("idiv", ""), 0x6d: ("ldiv", ""), 0x6e: ("fdiv", ""),
    0x6f: ("ddiv", ""), 0x70: ("irem", ""), 0x71: ("lrem", ""), 0x72: ("frem", ""),
    0x73: ("drem", ""), 0x74: ("ineg", ""), 0x75: ("lneg", ""), 0x76: ("fneg", ""),
    0x77: ("dneg", ""), 0x78: ("ishl", ""), 0x79: ("lshl", ""), 0x7a: ("ishr", ""),
    0x7b: ("lshr", ""), 0x7c: ("iushr", ""), 0x7d: ("lushr", ""), 0x7e: ("iand", ""),
    0x7f: ("land", ""), 0x80: ("ior", ""), 0x81: ("lor", ""), 0x82: ("ixor", ""),
    0x83: ("lxor", ""), 0x84: ("iinc", "Bb"),
    0x85: ("i2l", ""), 0x86: ("i2f", ""), 0x87: ("i2d", ""), 0x88: ("l2i", ""),
    0x89: ("l2f", ""), 0x8a: ("l2d", ""), 0x8b: ("f2i", ""), 0x8c: ("f2l", ""),
    0x8d: ("f2d", ""), 0x8e: ("d2i", ""), 0x8f: ("d2l", ""), 0x90: ("d2f", ""),
    0x91: ("i2b", ""), 0x92: ("i2c", ""), 0x93: ("i2s", ""),
    0x94: ("lcmp", ""), 0x95: ("fcmpl", ""), 0x96: ("fcmpg", ""), 0x97: ("dcmpl", ""), 0x98: ("dcmpg", ""),
    0x99: ("ifeq", "br"), 0x9a: ("ifne", "br"), 0x9b: ("iflt", "br"), 0x9c: ("ifge", "br"),
    0x9d: ("ifgt", "br"), 0x9e: ("ifle", "br"),
    0x9f: ("if_icmpeq", "br"), 0xa0: ("if_icmpne", "br"), 0xa1: ("if_icmplt", "br"),
    0xa2: ("if_icmpge", "br"), 0xa3: ("if_icmpgt", "br"), 0xa4: ("if_icmple", "br"),
    0xa5: ("if_acmpeq", "br"), 0xa6: ("if_acmpne", "br"),
    0xa7: ("goto", "br"), 0xa8: ("jsr", "br"), 0xa9: ("ret", "B"),
    0xaa: ("tableswitch", "ts"), 0xab: ("lookupswitch", "ls"),
    0xac: ("ireturn", ""), 0xad: ("lreturn", ""), 0xae: ("freturn", ""),
    0xaf: ("dreturn", ""), 0xb0: ("areturn", ""), 0xb1: ("return", ""),
    0xb2: ("getstatic", "c2"), 0xb3: ("putstatic", "c2"),
    0xb4: ("getfield", "c2"), 0xb5: ("putfield", "c2"),
    0xb6: ("invokevirtual", "c2"), 0xb7: ("invokespecial", "c2"),
    0xb8: ("invokestatic", "c2"), 0xb9: ("invokeinterface", "c2BB"),
    0xbb: ("new", "c2"), 0xbc: ("newarray", "B"), 0xbd: ("anewarray", "c2"),
    0xbe: ("arraylength", ""), 0xbf: ("athrow", ""), 0xc0: ("checkcast", "c2"),
    0xc1: ("instanceof", "c2"), 0xc2: ("monitorenter", ""), 0xc3: ("monitorexit", ""),
    0xc4: ("wide", "wide"), 0xc5: ("multianewarray", "c2B"),
    0xc6: ("ifnull", "br"), 0xc7: ("ifnonnull", "br"),
    0xc8: ("goto_w", "br4"), 0xc9: ("jsr_w", "br4"),
}

ATYPES = {4: "boolean", 5: "char", 6: "float", 7: "double", 8: "byte", 9: "short", 10: "int", 11: "long"}


def parse_class(data):
    pos = 8  # magic + minor + major
    cp_count = unpack_from(">H", data, pos)[0]; pos += 2
    cp = [None] * cp_count
    i = 1
    while i < cp_count:
        tag = data[pos]; pos += 1
        if tag == 1:
            ln = unpack_from(">H", data, pos)[0]; pos += 2
            cp[i] = ("Utf8", data[pos:pos+ln].decode("utf-8", "replace")); pos += ln
        elif tag == 3:
            cp[i] = ("Int", unpack_from(">i", data, pos)[0]); pos += 4
        elif tag == 4:
            cp[i] = ("Float", unpack_from(">f", data, pos)[0]); pos += 4
        elif tag == 5:
            cp[i] = ("Long", unpack_from(">q", data, pos)[0]); pos += 8; i += 1
        elif tag == 6:
            cp[i] = ("Double", unpack_from(">d", data, pos)[0]); pos += 8; i += 1
        elif tag in (7, 8):
            cp[i] = ("Class" if tag == 7 else "String", unpack_from(">H", data, pos)[0]); pos += 2
        elif tag in (9, 10, 11, 12):
            names = {9: "Field", 10: "Method", 11: "IMethod", 12: "NameAndType"}
            cp[i] = (names[tag], unpack_from(">HH", data, pos)); pos += 4
        else:
            raise ValueError(f"Unknown CP tag {tag}")
        i += 1

    def resolve(idx):
        entry = cp[idx]
        if entry is None: return f"#{idx}"
        tag, val = entry
        if tag == "Utf8": return val
        if tag in ("Int", "Float", "Long", "Double"): return repr(val)
        if tag == "String": return repr(resolve(val))
        if tag == "Class": return resolve(val)
        if tag == "NameAndType": return f"{resolve(val[0])}:{resolve(val[1])}"
        if tag in ("Field", "Method", "IMethod"):
            return f"{resolve(val[0])}.{resolve(val[1])}"
        return str(entry)

    acc, this_c, super_c = unpack_from(">HHH", data, pos); pos += 6
    if_cnt = unpack_from(">H", data, pos)[0]; pos += 2
    ifaces = [resolve(unpack_from(">H", data, pos + 2*k)[0]) for k in range(if_cnt)]; pos += 2*if_cnt

    def read_attrs(p):
        cnt = unpack_from(">H", data, p)[0]; p += 2
        attrs = {}
        for _ in range(cnt):
            n_idx, ln = unpack_from(">HI", data, p); p += 6
            attrs[resolve(n_idx)] = data[p:p+ln]; p += ln
        return attrs, p

    f_cnt = unpack_from(">H", data, pos)[0]; pos += 2
    fields = []
    for _ in range(f_cnt):
        fa, fn, fd = unpack_from(">HHH", data, pos); pos += 6
        attrs, pos = read_attrs(pos)
        fields.append((fa, resolve(fn), resolve(fd), attrs))

    m_cnt = unpack_from(">H", data, pos)[0]; pos += 2
    methods = []
    for _ in range(m_cnt):
        ma, mn, md = unpack_from(">HHH", data, pos); pos += 6
        attrs, pos = read_attrs(pos)
        methods.append((ma, resolve(mn), resolve(md), attrs))

    out = []
    out.append(f"class {resolve(this_c)} extends {resolve(super_c)}" + (f" implements {', '.join(ifaces)}" if ifaces else ""))
    out.append(f"// {len(fields)} fields, {len(methods)} methods")
    for fa, fn, fd, attrs in fields:
        st = "static " if fa & 8 else ""
        fnl = "final " if fa & 16 else ""
        cv = ""
        if "ConstantValue" in attrs:
            cv = " = " + resolve(unpack_from(">H", attrs["ConstantValue"], 0)[0])
        out.append(f"  {st}{fnl}{fd} {fn}{cv};")
    out.append("")

    for ma, mn, md, attrs in methods:
        st = "static " if ma & 8 else ""
        out.append(f"{st}{mn}{md}")
        if "Code" not in attrs:
            out.append("  <no code>\n")
            continue
        code_attr = attrs["Code"]
        max_stack, max_locals, code_len = unpack_from(">HHI", code_attr, 0)
        code = code_attr[8:8+code_len]
        out.append(f"  // stack={max_stack} locals={max_locals} len={code_len}")
        pc = 0
        while pc < code_len:
            op = code[pc]
            name, fmt = OPCODES.get(op, (f"op_{op:02x}", ""))
            start = pc
            pc += 1
            arg = ""
            if fmt == "b":
                arg = str(unpack_from(">b", code, pc)[0]); pc += 1
            elif fmt == "B":
                v = code[pc]; pc += 1
                arg = ATYPES.get(v, str(v)) if op == 0xbc else str(v)
            elif fmt == "h":
                arg = str(unpack_from(">h", code, pc)[0]); pc += 2
            elif fmt == "c1":
                arg = resolve(code[pc]); pc += 1
            elif fmt == "c2":
                arg = resolve(unpack_from(">H", code, pc)[0]); pc += 2
            elif fmt == "c2B":
                c = resolve(unpack_from(">H", code, pc)[0])
                b = code[pc+2]; pc += 3
                arg = f"{c} {b}"
            elif fmt == "c2BB":
                c = resolve(unpack_from(">H", code, pc)[0])
                b = code[pc+2]; pc += 4
                arg = f"{c} {b}"
            elif fmt == "Bb":
                v, d = unpack_from(">Bb", code, pc); pc += 2
                arg = f"{v}, {d}"
            elif fmt == "br":
                off = unpack_from(">h", code, pc)[0]; pc += 2
                arg = str(start + off)
            elif fmt == "br4":
                off = unpack_from(">i", code, pc)[0]; pc += 4
                arg = str(start + off)
            elif fmt == "ts":
                pad = (4 - (pc % 4)) % 4; pc += pad
                dflt, lo, hi = unpack_from(">iii", code, pc); pc += 12
                pairs = []
                for k in range(lo, hi + 1):
                    off = unpack_from(">i", code, pc)[0]; pc += 4
                    pairs.append(f"{k}:{start+off}")
                arg = f"default:{start+dflt} " + " ".join(pairs)
            elif fmt == "ls":
                pad = (4 - (pc % 4)) % 4; pc += pad
                dflt, npairs = unpack_from(">ii", code, pc); pc += 8
                pairs = []
                for _ in range(npairs):
                    k, off = unpack_from(">ii", code, pc); pc += 8
                    pairs.append(f"{k}:{start+off}")
                arg = f"default:{start+dflt} " + " ".join(pairs)
            elif fmt == "wide":
                op2 = code[pc]; pc += 1
                n2, _ = OPCODES[op2]
                idx = unpack_from(">H", code, pc)[0]; pc += 2
                if op2 == 0x84:
                    d = unpack_from(">h", code, pc)[0]; pc += 2
                    arg = f"{n2} {idx}, {d}"
                else:
                    arg = f"{n2} {idx}"
            out.append(f"  {start:5d}: {name:16s} {arg}".rstrip())
        out.append("")
    return "\n".join(out)


if __name__ == "__main__":
    jar = Path(sys.argv[1])
    out_dir = Path(sys.argv[2])
    out_dir.mkdir(parents=True, exist_ok=True)
    with ZipFile(jar) as z:
        for info in sorted(z.infolist(), key=lambda x: x.filename):
            if info.filename.endswith(".class"):
                txt = parse_class(z.read(info.filename))
                dest = out_dir / (info.filename[:-6] + ".javap")
                dest.write_text(txt)
                print(f"Disassembled {info.filename:18s} -> {dest} ({len(txt.splitlines())} lines)")
