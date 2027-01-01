"""Select references for implementation-defined C behavior in differential tests."""
import subprocess
import sys


def is_gcc(compiler):
    if sys.platform != 'linux':
        return False
    macros = subprocess.check_output([compiler, '-dM', '-E', '-x', 'c', '-'],
                                     input=b'', timeout=10)
    return b'__GNUC__' in macros and b'__clang__' not in macros


def clang_reference(compiler):
    # Preserve the Darwin wrapper's -arch x86_64.
    return 'clang' if is_gcc(compiler) else compiler
