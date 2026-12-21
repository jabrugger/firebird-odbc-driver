"""Run the built Windows suite with installed Firebird in a fresh embedded DB.

ODBC registrations are per-user and temporary. Existing databases, DSNs,
installed driver registrations and Firebird services are not changed.
"""

import argparse
from contextlib import contextmanager
import secrets
import socket
import time
import zipfile
import hashlib
import json
import os
import re
from pathlib import Path
import shutil
import subprocess
import sys
import uuid
import xml.etree.ElementTree as ET


@contextmanager
def loopback_login(archive, work, engine, env, dsn, client):
    """Use only a fresh official ZIP. Never initialize an installed security DB."""
    if not archive:
        yield
        return
    # Windows Firewall identifies programs by absolute path. Reserve the same
    # path per major, but never reuse a security DB or delete another run.
    home = work.parent / ("login-fb" + engine.split(".")[0])
    home.mkdir(exist_ok=False)
    root = str(home)
    try:
        with zipfile.ZipFile(archive) as package:
            package.extractall(home)
        with socket.socket() as probe:
            probe.bind(("127.0.0.1", 0))
            port = probe.getsockname()[1]
        with (home / "firebird.conf").open("a") as conf:
            conf.write(f"\nRemoteBindAddress = 127.0.0.1\nRemoteServicePort = {port}\n"
                       f"IpcName = Audit{uuid.uuid4().hex[:12]}\nDatabaseAccess = Restrict {home}\n")
        server_env = os.environ.copy()
        server_env["FIREBIRD"] = root
        db = home / "auth.fdb"
        # Exercise literal inline credentials beyond the former 40-byte threshold.
        password = secrets.token_hex(24)
        setup = (f"CREATE DATABASE '{str(db).replace(chr(39), chr(39)*2)}' USER 'SYSDBA';\n"
                 f"CREATE USER SYSDBA PASSWORD '{password}';\nCOMMIT;\n"
                 "SELECT RDB$GET_CONTEXT('SYSTEM','ENGINE_VERSION') FROM RDB$DATABASE;\nQUIT;\n")
        result = subprocess.run([str(home / "isql.exe"), "-q", "-b"], cwd=root, env=server_env,
                                input=setup.encode(), capture_output=True, timeout=30)
        if result.returncode or engine.encode() not in result.stdout:
            raise RuntimeError("Disposable login database setup or engine check failed: " +
                               result.stderr.decode(errors="replace").replace(password, "***"))
        server = subprocess.Popen([str(home / "firebird.exe"), "-a", "-p", str(port)],
                                  cwd=root, env=server_env, creationflags=subprocess.CREATE_NO_WINDOW)
        try:
            for _ in range(100):
                if server.poll() is not None:
                    raise RuntimeError("Disposable Firebird exited at startup")
                try:
                    with socket.create_connection(("127.0.0.1", port), timeout=0.2):
                        break
                except OSError:
                    time.sleep(0.1)
            else:
                raise TimeoutError("Disposable Firebird did not start")
            env["FIREBIRD_ODBC_AUTH_CONNECTION"] = (
                f"DSN={dsn};DATABASE=127.0.0.1/{port}:{db};UID=SYSDBA;PWD={password};"
                f"CHARSET=UTF8;CLIENT={client};")
            yield
        finally:
            if server.poll() is None:
                server.terminate()
            server.wait(timeout=15)
    finally:
        shutil.rmtree(home)


def main():
    if sys.platform != "win32":
        raise SystemExit("This runner requires Windows and installed Firebird 3+.")
    import winreg

    repo = Path(__file__).resolve().parent.parent
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--firebird-home", type=Path, required=True)
    parser.add_argument("--build-dir", type=Path, default=repo / "build-audit")
    parser.add_argument("--auth-zip", type=Path, help="Verified matching Windows ZIP for a disposable loopback login test")
    parser.add_argument("--ctest", type=Path)
    parser.add_argument("--filter", default="")
    parser.add_argument("--single-process", action="store_true",
                        help="Run the full GoogleTest suite in one process instead of CTest per case")
    parser.add_argument("--configuration", default="Release")
    args = parser.parse_args()

    build = args.build_dir.resolve()
    firebird = args.firebird_home.resolve()
    driver = build / args.configuration / "FirebirdODBC.dll"
    test_exe = build / "tests" / args.configuration / "firebird_odbc_tests.exe"
    client = firebird / "fbclient.dll"
    isql = firebird / "isql.exe"
    for path in (driver, test_exe, client, isql):
        if not path.is_file():
            parser.error(f"Required file not found: {path}")

    ctest = str(args.ctest) if args.ctest else shutil.which("ctest")
    if args.single_process and args.filter:
        parser.error("--filter requires CTest")
    if not ctest and not args.single_process:
        parser.error("Pass --ctest with the path to ctest.exe, or add it to PATH.")

    run_id = uuid.uuid4().hex
    work = build / "audit-runs" / run_id
    work.mkdir(parents=True, exist_ok=False)
    database = work / "audit-utf8.fdb"
    sql = work / "create.sql"
    # Embedded authentication does not use this test-only password.
    db_literal = str(database).replace("'", "''")
    sql.write_text(
        f"CREATE DATABASE '{db_literal}' USER 'SYSDBA' PASSWORD 'audit-local-only' "
        "PAGE_SIZE 8192 DEFAULT CHARACTER SET UTF8;\n"
        "SET LIST ON;\n"
        "SELECT RDB$GET_CONTEXT('SYSTEM', 'ENGINE_VERSION') AS ENGINE_VERSION FROM RDB$DATABASE;\n"
        "SELECT TRIM(RDB$CHARACTER_SET_NAME) AS DATABASE_CHARSET FROM RDB$DATABASE;\n"
        "SELECT MON$PAGE_SIZE AS PAGE_SIZE FROM MON$DATABASE;\n"
        "QUIT;\n",
        encoding="utf-8",
    )
    created = subprocess.run([str(isql), "-q", "-b", "-i", str(sql)],
                             stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    (work / "database-properties.log").write_bytes(created.stdout)
    if created.returncode:
        sys.stderr.write(created.stdout.decode(errors="replace"))
        return created.returncode

    match = re.search(rb"ENGINE_VERSION\s+([0-9.]+)", created.stdout)
    if not match:
        raise RuntimeError("Missing Firebird engine version")
    engine = match.group(1).decode("ascii")

    # Windows limits DSN names to SQL_MAX_DSN_LENGTH (32 characters).
    dsn = "FBAudit_" + run_id[:24]
    base = r"Software\ODBC\ODBC.INI"
    dsn_key = base + "\\" + dsn
    sources_key = base + r"\ODBC Data Sources"
    # UUID names avoid replacing an existing DSN. Do not persist the password.
    try:
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, dsn_key):
            raise RuntimeError("Audit DSN already exists; refusing to replace it")
    except FileNotFoundError:
        pass

    registered = False
    listed = False
    try:
        with winreg.CreateKey(winreg.HKEY_CURRENT_USER, dsn_key) as key:
            registered = True
            for name, value in {"Driver": str(driver), "Dbname": str(database),
                                "CharacterSet": "UTF8"}.items():
                winreg.SetValueEx(key, name, 0, winreg.REG_SZ, value)
        with winreg.CreateKey(winreg.HKEY_CURRENT_USER, sources_key) as key:
            winreg.SetValueEx(key, dsn, 0, winreg.REG_SZ, "Firebird ODBC Audit")
            listed = True

        env = os.environ.copy()
        env.pop("FIREBIRD_ODBC_AUTH_CONNECTION", None)
        env["FIREBIRD_ODBC_EMBEDDED"] = "1"
        env["FIREBIRD_ODBC_EXPECTED_ENGINE"] = engine
        env["FIREBIRD_ODBC_TEST_DLL"] = str(driver)
        env["FIREBIRD_ODBC_CONNECTION"] = (
            f"DSN={dsn};DATABASE={database};UID=SYSDBA;PWD=audit-local-only;"
            f"CHARSET=UTF8;CLIENT={client};"
        )
        # Creation tests use a second, previously nonexistent path in this run only.
        quoted_path = work / "a'b.fdb"
        env["FIREBIRD_ODBC_CREATE_TEST"] = (
            f"UID=SYSDBA;PWD={{test'only}};CHARSET=UTF8;CLIENT={client};"
            f"CREATE_DB={quoted_path};"
        )
        junit = work / "ctest.xml"
        command = [ctest, "--test-dir", str(build), "-C", args.configuration,
                   "--output-on-failure", "--timeout", "30",
                   "--output-junit", str(junit)]
        if args.filter:
            command += ["-R", args.filter]
        if args.single_process:
            junit = work / "gtest.xml"
            command = [str(test_exe), f"--gtest_output=xml:{junit}"]
        with loopback_login(args.auth_zip, work, engine, env, dsn, client), \
                junit.with_suffix(".log").open("wb") as log:
            result = subprocess.run(command, env=env, stdout=log,
                                    stderr=subprocess.STDOUT, timeout=300 if args.single_process else None)
        summary = {
            "driver": str(driver),
            "driver_sha256": hashlib.sha256(driver.read_bytes()).hexdigest(),
            "database": str(database),
            "firebird_home": str(firebird),
            "charset": "UTF8",
            "engine_version": engine,
            "loopback_login": bool(args.auth_zip),
            "gtest_exit_code" if args.single_process else "ctest_exit_code": result.returncode,
            "filter": args.filter,
            "temporary_dsn": dsn,
            "evidence_directory": str(work),
        }
        if junit.is_file():
            suite = ET.parse(junit).getroot()
            cases = suite.findall(".//testcase")
            skipped = sum(case.find("skipped") is not None or case.get("status") == "notrun"
                          for case in cases)
            failures = sum(case.find("failure") is not None for case in cases)
            summary.update(
                tests=int(suite.get("tests", "0")),
                passed=len(cases) - skipped - failures,
                skipped=skipped,
                failures=failures,
                failed_tests=[(case.get("classname") + "." if args.single_process else "") + case.get("name") for case in cases
                              if case.find("failure") is not None],
            )
        (work / "summary.json").write_text(json.dumps(summary, indent=2) + "\n",
                                            encoding="utf-8")
        print(json.dumps(summary, indent=2))
        return result.returncode or (0 if summary.get("passed", 0) else 1)
    finally:
        if listed:
            with winreg.OpenKey(winreg.HKEY_CURRENT_USER, sources_key, 0,
                                winreg.KEY_SET_VALUE) as key:
                winreg.DeleteValue(key, dsn)
        if registered:
            winreg.DeleteKey(winreg.HKEY_CURRENT_USER, dsn_key)


if __name__ == "__main__":
    raise SystemExit(main())
