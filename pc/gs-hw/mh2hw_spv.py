#!/usr/bin/env python3
"""Our own renderer's shaders (shaders/) compiled into mh2hw_spv.inc, the words it is built with, so that the build needs no shader compiler.

    python3 pc/gs-hw/mh2hw_spv.py LIBSHADERC [--check]

LIBSHADERC: a libshaderc shared library (Apache-2.0; any recent one). Run it after a change of a shader. --check compares with the file and writes nothing.
Part of the port (CC0 1.0)."""
import ctypes
import pathlib
import sys

HERE = pathlib.Path(__file__).resolve().parent
KINDS = {".vert": 0, ".frag": 1, ".comp": 2}
MORE = {"gs.frag": (("gs_one_frag", b"ONE"),)}     # a shader compiled once more with a macro defined, under another name


def compile_all(lib):
    so = ctypes.CDLL(lib)
    for fn in ("shaderc_compiler_initialize", "shaderc_compile_options_initialize", "shaderc_compile_into_spv", "shaderc_result_get_bytes"):
        getattr(so, fn).restype = ctypes.c_void_p
    so.shaderc_result_get_length.restype = ctypes.c_size_t
    so.shaderc_result_get_error_message.restype = ctypes.c_char_p
    comp = ctypes.c_void_p(so.shaderc_compiler_initialize())
    out = ["/* Made by mh2hw_spv.py from shaders/. CC0 1.0. */"]
    for path in sorted((HERE / "shaders").iterdir()):
        src = path.read_bytes()
        for name, macro in ((path.name.replace(".", "_"), None),) + MORE.get(path.name, ()):
            opt = ctypes.c_void_p(so.shaderc_compile_options_initialize())
            so.shaderc_compile_options_set_optimization_level(opt, 2)
            so.shaderc_compile_options_set_target_env(opt, 0, (1 << 22) | (1 << 12))
            if macro:
                so.shaderc_compile_options_add_macro_definition(opt, macro, ctypes.c_size_t(len(macro)), b"1", ctypes.c_size_t(1))
            res = ctypes.c_void_p(so.shaderc_compile_into_spv(comp, src, ctypes.c_size_t(len(src)), KINDS[path.suffix], path.name.encode(), b"main", opt))
            if so.shaderc_result_get_compilation_status(res):
                sys.exit(so.shaderc_result_get_error_message(res).decode())
            n = so.shaderc_result_get_length(res)
            words = memoryview(ctypes.string_at(so.shaderc_result_get_bytes(res), n)).cast("I")
            out.append("static const uint32_t spv_%s[] = {" % name)
            out += ["    " + ", ".join("0x%08x" % w for w in words[i:i + 12]) + "," for i in range(0, len(words), 12)]
            out.append("};")
    return "\n".join(out) + "\n"


if __name__ == "__main__":
    text = compile_all(sys.argv[1])
    inc = HERE / "mh2hw_spv.inc"
    if "--check" in sys.argv:
        sys.exit(0 if inc.read_text() == text else "mh2hw_spv.inc is not what the shaders give")
    inc.write_text(text, newline="\n")
    print("%s: %d bytes" % (inc, len(text)))
