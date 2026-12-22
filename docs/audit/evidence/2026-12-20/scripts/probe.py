import ctypes as c
import json
import os
import argparse
from pathlib import Path

parser = argparse.ArgumentParser()
parser.add_argument('--build-dir', type=Path,
                    default=Path(__file__).resolve().parents[2] / 'build-audit')
parser.add_argument('--database', type=Path)
parser.add_argument('--dsn', default='Firebird ODBC Audit 35fae3e')
parser.add_argument('--firebird-home', type=Path,
                    default=Path(r'C:\Program Files\Firebird\Firebird_3_0'))
args = parser.parse_args()
root = args.build_dir.resolve()
db = args.database.resolve() if args.database else root / 'integration/audit-utf8.fdb'
dll = root / 'Release' / 'FirebirdODBC.dll'
client = args.firebird_home / 'fbclient.dll'
connection = f'DSN={args.dsn};DATABASE={db};UID=SYSDBA;PWD=audit-local-only;CHARSET=UTF8;CLIENT={client};'
odbc = c.WinDLL(str(dll) if os.environ.get('AUDIT_DIRECT_DRIVER') else 'odbc32')
H = c.c_void_p
S = c.c_short
I = c.c_int
def fn(name, types):
    f = getattr(odbc, name)
    f.restype = S
    f.argtypes = types
    return f
alloc = fn('SQLAllocHandle', [S,H,c.POINTER(H)])
free = fn('SQLFreeHandle', [S,H])
setenv = fn('SQLSetEnvAttr', [H,I,H,I])
connect = fn('SQLDriverConnect', [H,H,c.c_char_p,S,H,S,c.POINTER(S),c.c_ushort])
disconnect = fn('SQLDisconnect', [H])
diag = fn('SQLGetDiagRec', [S,H,S,H,c.POINTER(I),H,S,c.POINTER(S)])
info = fn('SQLGetInfo', [H,c.c_ushort,H,S,c.POINTER(S)])
native_sql = fn('SQLNativeSql', [H,c.c_char_p,I,H,I,c.POINTER(I)])
native_sql_w = fn('SQLNativeSqlW', [H,c.c_wchar_p,I,H,I,c.POINTER(I)])
env, dbc = H(), H()
assert alloc(1,None,c.byref(env)) == 0
assert setenv(env,200,H(3),0) == 0
assert alloc(2,env,c.byref(dbc)) == 0
out = c.create_string_buffer(2048)
length = S()
rc = connect(dbc,None,connection.encode(),-3,out,len(out),c.byref(length),0)
result = {'connection_rc':rc,'driver_path':str(dll),'database':str(db)}
if rc not in (0,1):
    state, msg, native, msglen = c.create_string_buffer(6),c.create_string_buffer(2048),I(),S()
    diag(2,dbc,1,state,c.byref(native),msg,len(msg),c.byref(msglen))
    result['diagnostic'] = state.value.decode() + ' ' + msg.value.decode(errors='replace')
else:
    for key,code in [('driver_name',6),('driver_version',7),('dbms_version',18)]:
        buf = c.create_string_buffer(1024)
        result[key] = {'rc':info(dbc,code,buf,len(buf),c.byref(length)), 'value':buf.value.decode(errors='replace')}
    translated = c.create_string_buffer(512)
    translated_length = I(-1)
    rc_native = native_sql(dbc,b"SELECT {fn UCASE('hello')} FROM RDB$DATABASE",-3,
                           translated,len(translated),c.byref(translated_length))
    result['native_sql'] = {'rc':rc_native,'reported_length':translated_length.value,
                            'actual_length':len(translated.value),
                            'sql':translated.value.decode(errors='replace'),
                            'direct_driver':bool(os.environ.get('AUDIT_DIRECT_DRIVER'))}
    wide_sql = c.create_unicode_buffer(512)
    wide_length = I(-1)
    rc_wide = native_sql_w(dbc,"SELECT {fn UCASE('hello')} FROM RDB$DATABASE",-3,
                           wide_sql,len(wide_sql),c.byref(wide_length))
    result['native_sql_w'] = {'rc':rc_wide,'reported_characters':wide_length.value,
                              'actual_characters':len(wide_sql.value),
                              'direct_driver':bool(os.environ.get('AUDIT_DIRECT_DRIVER'))}
    disconnect(dbc)
free(2,dbc)
free(1,env)
print(json.dumps(result,indent=2))
raise SystemExit(0 if rc in (0,1) else 1)
