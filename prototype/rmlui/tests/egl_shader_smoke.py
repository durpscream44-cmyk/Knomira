"""Optional Linux EGL shader smoke test. Does not exercise the Qt window."""
import argparse
import ctypes as c
from pathlib import Path


def function(library, name, result, arguments):
    fn = getattr(library, name)
    fn.restype = result
    fn.argtypes = arguments
    return fn


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("shader_dir", type=Path)
    root = parser.parse_args().shader_dir
    integer, pointer, unsigned = c.c_int, c.c_void_p, c.c_uint
    egl_lib = c.CDLL("libEGL.so.1")

    def egl(name, result, arguments):
        return function(egl_lib, name, result, arguments)

    def attributes(*values):
        return (integer * len(values))(*values)

    display = egl("eglGetDisplay", pointer, [pointer])(None)
    major, minor = integer(), integer()
    initialize = egl("eglInitialize", unsigned, [pointer, c.POINTER(integer), c.POINTER(integer)])
    bind = egl("eglBindAPI", unsigned, [unsigned])
    if not initialize(display, c.byref(major), c.byref(minor)) or not bind(0x30A2):
        raise RuntimeError("Could not initialize EGL desktop OpenGL")
    context = surface = None
    make_current = egl("eglMakeCurrent", unsigned, [pointer, pointer, pointer, pointer])
    try:
        config, count = pointer(), integer()
        choose = egl("eglChooseConfig", unsigned, [
            pointer, c.POINTER(integer), c.POINTER(pointer), integer, c.POINTER(integer)])
        if not choose(display, attributes(0x3033, 1, 0x3040, 8, 0x3038),
                      c.byref(config), 1, c.byref(count)) or not count.value:
            raise RuntimeError("No EGL OpenGL pbuffer configuration")
        create_context = egl("eglCreateContext", pointer, [
            pointer, pointer, pointer, c.POINTER(integer)])
        context = create_context(display, config, None,
                                 attributes(0x3098, 4, 0x30FB, 3, 0x30FD, 1, 0x3038))
        create_surface = egl("eglCreatePbufferSurface", pointer, [
            pointer, pointer, c.POINTER(integer)])
        surface = create_surface(display, config, attributes(0x3057, 32, 0x3056, 32, 0x3038))
        if not context or not surface or not make_current(display, surface, surface, context):
            raise RuntimeError("Could not make an OpenGL 4.3 context current")

        gl_lib = c.CDLL("libGL.so.1")

        def gl(name, result, arguments):
            return function(gl_lib, name, result, arguments)

        get_string = gl("glGetString", c.c_char_p, [unsigned])
        print("OpenGL", get_string(0x1F02).decode(), get_string(0x1F01).decode())
        create_shader = gl("glCreateShader", unsigned, [unsigned])
        source = gl("glShaderSource", None, [unsigned, integer, c.POINTER(c.c_char_p), c.POINTER(integer)])
        compile_shader = gl("glCompileShader", None, [unsigned])
        shader_status = gl("glGetShaderiv", None, [unsigned, unsigned, c.POINTER(integer)])
        shader_log = gl("glGetShaderInfoLog", None, [unsigned, integer, c.POINTER(integer), c.c_char_p])
        delete_shader = gl("glDeleteShader", None, [unsigned])
        create_program = gl("glCreateProgram", unsigned, [])
        attach = gl("glAttachShader", None, [unsigned, unsigned])
        link = gl("glLinkProgram", None, [unsigned])
        program_status = gl("glGetProgramiv", None, [unsigned, unsigned, c.POINTER(integer)])
        delete_program = gl("glDeleteProgram", None, [unsigned])
        is_program = gl("glIsProgram", c.c_ubyte, [unsigned])

        def build(name, invalid=False):
            stages = [("c", 0x91B9)] if name == "worldupdate" else [("v", 0x8B31), ("f", 0x8B30)]
            shaders = []
            program = 0
            try:
                for suffix, kind in stages:
                    data = (b"invalid shader syntax" if invalid and name == "world" and suffix == "v"
                            else (root / f"{name}_{suffix}.glsl").read_bytes())
                    shader = create_shader(kind)
                    shaders.append(shader)
                    source_text = c.c_char_p(data)
                    source(shader, 1, c.byref(source_text), None)
                    compile_shader(shader)
                    ok = integer()
                    shader_status(shader, 0x8B81, c.byref(ok))
                    if not ok.value:
                        message = c.create_string_buffer(2048)
                        shader_log(shader, len(message), None, message)
                        print(f"{name}_{suffix}: {message.value.decode(errors='replace')}")
                        return 0
                program = create_program()
                for shader in shaders:
                    attach(program, shader)
                link(program)
                ok = integer()
                program_status(program, 0x8B82, c.byref(ok))
                if not ok.value:
                    delete_program(program)
                    print(f"Link failed for {name}")
                    return 0
                return program
            finally:
                for shader in shaders:
                    delete_shader(shader)

        names = ["world", "worldupdate", "thoughtbubble", "selection", "axle"]
        allocated = []
        try:
            active = [build(name) for name in names]
            allocated.extend(active)
            if not all(active):
                raise RuntimeError("Initial shader compilation or link failed")
            print("All five original programs compiled and linked")
            candidates = [build(name, invalid=True) for name in names]
            allocated.extend(candidates)
            if candidates[0] or not all(candidates[1:]) or not all(is_program(p) for p in active):
                raise RuntimeError("Invalid shader was not isolated as expected")
            print("Invalid vertex shader rejected; smoke-test programs retained")
            replacements = [build(name) for name in names]
            allocated.extend(replacements)
            if not all(replacements):
                raise RuntimeError("Valid shader replacement failed")
            print("Valid shader replacement compiled and linked all five programs")
        finally:
            for program in allocated:
                if program:
                    delete_program(program)
    finally:
        make_current(display, None, None, None)
        if surface:
            egl("eglDestroySurface", unsigned, [pointer, pointer])(display, surface)
        if context:
            egl("eglDestroyContext", unsigned, [pointer, pointer])(display, context)
        egl("eglTerminate", unsigned, [pointer])(display)


if __name__ == "__main__":
    main()
