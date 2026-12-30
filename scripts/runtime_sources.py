"""Freestanding C archive members in link order, shared by both builders."""

runtime_sources = ('string', 'io', 'heap', 'math', 'format', 'files', 'convert',
                   'exit', 'sort', 'calendar', 'process', 'scan', 'multibyte')

def runtime_flags(name):
    return ['-DIRON_ASM_STRING'] if name == 'string' else []
