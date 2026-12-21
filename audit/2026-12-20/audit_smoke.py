import ctypes as c
import json
import argparse
from pathlib import Path

parser = argparse.ArgumentParser()
parser.add_argument('--driver', type=Path,
                    default=Path(__file__).resolve().parents[2] / 'build-audit/Release/FirebirdODBC.dll')
args = parser.parse_args()
driver = c.WinDLL(str(args.driver.resolve()))
handle = c.c_void_p
small = c.c_short
integer = c.c_int

def api(name, args):
    fn = getattr(driver, name)
    fn.restype = small
    fn.argtypes = args
    return fn

alloc = api('SQLAllocHandle', [small, handle, c.POINTER(handle)])
free = api('SQLFreeHandle', [small, handle])
set_env = api('SQLSetEnvAttr', [handle, integer, handle, integer])
get_env = api('SQLGetEnvAttr', [handle, integer, handle, integer, c.POINTER(integer)])
get_conn = api('SQLGetConnectAttr', [handle, integer, handle, integer, c.POINTER(integer)])

env = handle()
dbc = handle()
assert alloc(1, None, c.byref(env)) == 0
results = []
try:
    for version in [3, 380, 999]:
        set_rc = set_env(env, 200, handle(version), 0)
        actual = integer(-1)
        length = integer(-1)
        get_rc = get_env(env, 200, c.byref(actual), c.sizeof(actual), c.byref(length))
        results.append(dict(case='environment_version', requested=version,
                            set_rc=set_rc, get_rc=get_rc, returned=actual.value))
    set_env(env, 200, handle(3), 0)
    assert alloc(2, env, c.byref(dbc)) == 0
    # Read an empty string connection attribute before connecting.
    actual = c.create_string_buffer(32)
    length = integer(777)
    rc = get_conn(dbc, 109, actual, c.sizeof(actual), c.byref(length))
    results.append(dict(case='current_catalog_length', rc=rc,
                        value=actual.value.decode('ascii'), length_after=length.value))
finally:
    if dbc.value:
        free(2, dbc)
    free(1, env)

print(json.dumps(results, indent=2))
