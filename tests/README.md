**English** | [Español](README.es.md)

# Firebird ODBC Driver — Test Suite

Google Test-based test suite for the Firebird ODBC driver. Tests the driver through the **standard ODBC API** via the Driver Manager, connecting to a real Firebird database.

## Prerequisites

1. **Firebird Server** — a running Firebird 3.0+ instance with a test database  
2. **Firebird ODBC Driver** — pre-built and registered as an ODBC data source (or referenced via a `Driver=` connection string)  
3. **CMake** ≥ 3.14  
4. **C++17 compiler** (MSVC 2022, GCC 9+, Clang 10+)
5. **Google Test** — installed or available via the CMake FetchContent fallback

### Windows-specific

- For manual runs without the isolated runner, register the driver DLL. Use `Invoke-Build install` to register, or manually via `odbcconf`.
- Google Test can be installed via [vcpkg](https://vcpkg.io/): `vcpkg install gtest:x64-windows`, then pass `-DCMAKE_TOOLCHAIN_FILE=.../vcpkg/scripts/buildsystems/vcpkg.cmake` to CMake. Or build from source and pass `-DCMAKE_PREFIX_PATH=<gtest-install-dir>`.

### Linux-specific

- `unixODBC` development headers (`unixodbc-dev` / `unixODBC-devel`)  
- The driver `.so` must be registered in `/etc/odbcinst.ini`
- Google Test can be installed via your package manager: `apt install libgtest-dev` / `dnf install gtest-devel`

## Building the tests

For the isolated runner, build the root project with BUILD_TESTING=ON. To build only the tests against an existing driver, use the standalone project.

```bash
# From the repository root:
cmake -B build-tests -S tests
cmake --build build-tests --config Release
```

## Running the tests

On Windows, an already-built driver and installed Firebird 3+ can be tested in
isolation without a permanent driver registration:

```powershell
python tests/run_isolated_audit.py --firebird-home 'C:\Program Files\Firebird\Firebird_3_0' --build-dir build-audit --ctest 'C:\path\to\ctest.exe'
```

The runner creates a fresh UTF8 embedded database and a temporary per-user DSN,
executes CTest with a per-test timeout and removes only its own DSN on exit.
The database, logs, JUnit and summary remain under build-audit/audit-runs.
It propagates CTest's exit code, including 8 when contract tests fail.
See [the retained audit evidence](../docs/audit/reports/2026-12-20/evidence-index.md).

For the [supported Firebird test matrix](../docs/firebird-matrix.md), extract
each official x64 ZIP into its own directory. Verify the release digest before use.
Keep the matching archive in build-audit. The optional --auth-zip flag executes
the server and isql from a temporary extraction, with a separate security database,
a random 48-character password and a loopback port. The runner stops that server on exit. Use each package's matching
`isql.exe` and `fbclient.dll`. Run the same built DLL against each engine.

```powershell
foreach ($version in '3.0.14', '4.0.7', '5.0.4') {
    $archive = (Get-Item "build-audit/Firebird-$version.*x64.zip").FullName
    python tests/run_isolated_audit.py --build-dir build-audit --firebird-home "build-audit/v$version" --auth-zip $archive --single-process
    if ($LASTEXITCODE) { throw "Firebird $version validation failed" }
}
```

For Windows Firewall, the disposable server has a repeatable path under
`<build-dir>/audit-runs/login-fb<major>/firebird.exe`. It listens on
`127.0.0.1` only. A local inbound block rule can be scoped to each exact
executable path. Keep the same build directory to reuse those rules.
The runner removes the extraction on exit and refuses to reuse an existing
directory. Run one login test per major per build directory at a time.

`--single-process` runs GoogleTest directly with a five-minute limit and writes
`gtest.xml` and `gtest.log`. Omit it for CTest isolation per test. Both modes
record the engine reported by isql in `summary.json`. The full suite checks
that value through ODBC in `ServerVersionTest.EngineVersionFromSQL`. The runner
sets `FIREBIRD_ODBC_TEST_DLL` so direct export tests load the built DLL.
Treat a missing XML report, zero passed tests or an unexpected skip as a
reason to investigate before accepting a run.

Set the `FIREBIRD_ODBC_CONNECTION` environment variable with a valid ODBC connection string, then run with CTest:

### Windows (PowerShell)

```powershell
$env:FIREBIRD_ODBC_CONNECTION = "Driver={Firebird ODBC Driver};Dbname=localhost:C:\path\to\test.fdb;Uid=SYSDBA;Pwd=masterkey;"
ctest --test-dir build-tests --output-on-failure -C Release
```

### Windows (cmd.exe)

```cmd
set FIREBIRD_ODBC_CONNECTION=Driver={Firebird ODBC Driver};Dbname=localhost:C:\path\to\test.fdb;Uid=SYSDBA;Pwd=masterkey;
ctest --test-dir build-tests --output-on-failure -C Release
```

### Linux

```bash
export FIREBIRD_ODBC_CONNECTION="Driver=Firebird;Dbname=localhost:/path/to/test.fdb;Uid=SYSDBA;Pwd=masterkey;"
ctest --test-dir build-tests --output-on-failure
```

### Running the test executable directly

```bash
./build-tests/firebird_odbc_tests --gtest_output=xml:test-results.xml
```

## Contract and interpretation of results

Tests use the documented ODBC contract as the primary reference for types,
lengths, diagnostics, state transitions and escapes. If that contract leaves an
ambiguity, the Microsoft ODBC Driver for SQL Server is a useful interoperability
reference; SQL Server extensions and engine-specific behavior are not Firebird
requirements. Driver Manager behavior must be distinguished from driver behavior.

Relevant references:

- [SQLNativeSql](https://learn.microsoft.com/en-us/sql/odbc/reference/syntax/sqlnativesql-function)
- [Escape sequences](https://learn.microsoft.com/en-us/sql/odbc/reference/develop-app/escape-sequences-in-odbc)
- [SQLGetInfo capability bits](https://learn.microsoft.com/en-us/sql/odbc/reference/syntax/sqlgetinfo-function)
- [Scalar string functions](https://learn.microsoft.com/en-us/sql/odbc/reference/appendixes/string-functions)
- [Scalar date/time functions](https://learn.microsoft.com/en-us/sql/odbc/reference/appendixes/time-date-and-interval-functions)
- [Scalar numeric functions](https://learn.microsoft.com/en-us/sql/odbc/reference/appendixes/numeric-functions)

The scalar escape tests exercise SQLExecDirect and SQLPrepare/SQLExecute as
independent cases, compare values with native reference expressions, check
lengths/null indicators and exhaust the result set. Samples cover every scalar
function bit currently advertised in InfoItems.h, with extra cases for nested
escapes, empty/NULL strings, trailing blanks and leap-year boundaries. This is
not exhaustive testing of every argument combination or every possible optional
ODBC scalar function. An optional function is skipped only when its SQLGetInfo bit
is absent; an advertised function that fails execution fails the test.

SQLNativeSql and SQLNativeSqlW are tested with SQL_NTS, explicit-length
nonterminated input and both even and odd input lengths. The
returned SQL is executed with SQL_ATTR_NOSCAN=SQL_NOSCAN_ON so a second translation
cannot hide an incomplete first translation. Input preservation and the returned
length/terminator are checked without assuming a particular spelling of native SQL.

The WCHAR parameter and populated-descriptor copy cases now run on Windows. Their
existing non-Windows skips remain until the conversion/deadlock issues are addressed.
The descriptor copy test verifies types, data/indicator pointers, full-width buffer
lengths and independence after rebinding the source, rather than just the record count.

## Linux sanitizer CI

[Linux sanitizers](https://github.com/jabrugger/firebird-odbc-driver/actions/workflows/linux-sanitizers.yml)
runs on branch pushes, pull requests and manual dispatch. To repeat a run,
select **Run workflow** or run `gh workflow run linux-sanitizers.yml --ref master`
in the fork. **Build and Test** remains independently dispatchable.

Each Ubuntu x64 job builds the driver and test executable with AddressSanitizer
and UndefinedBehaviorSanitizer. It checks the downloaded archive against its
SHA-256 digest, extracts Firebird 3.0.14, 4.0.7 or 5.0.4 in the runner's
temporary directory and creates a fresh embedded UTF8 database. unixODBC
loads the local build. The server version test compares the actual engine
version against the matrix entry. Embedded runs exclude remote login checks.

CTest runs cases serially in separate processes. Sanitized builds return
normally from main so static destructors and leak checks can run. A sanitizer
report, a failed test or empty discovery fails the job. Download the
`linux-sanitizers-<version>` artifact for JUnit results and CTest logs
when available. Reports expire after 14 days. For earlier setup or build
failures inspect the failed step in the Actions log.

## Reading output

See the [matrix](../docs/firebird-matrix.md) and [individual results](../docs/audit/evidence/2026-12-20/data/firebird-matrix-typeinfo-lists.json).
The Windows run includes 550 cases. Five cases added after the 545-case integration run cover binding lists, transaction buffers and SQLGetTypeInfo across ODBC versions. Eight regressions cover Unicode input, encoding and fixed CHAR retrieval. Six direct diagnostic regressions cover records, fields, legacy reads and UTF8 engine messages. The runner supplies a unique path for
DirectDriverTest.CreateDatabaseWithQuotedPath via FIREBIRD_ODBC_CREATE_TEST.
It leaves the additional UTF8 database alongside the main database under the
run UUID. Outside this harness the creation case skips if that variable is absent.
The test uses the direct DLL and does not need a registered driver.
DirectDriverTest creates a temporary file DSN,
checks removal of dummy credentials, then deletes the file. Completed strings omit
passwords. Reconnect with a separately supplied literal credential.
Only the seven Fb4PlusTest cases on Firebird 3 should skip in the full Windows matrix.
Without --auth-zip the embedded runner also skips BadPasswordReturnsValidDiagRec.
A valid login first proves that the database and the credentials work. The test then
changes only the password and requires SQL_ERROR and SQLSTATE 28000.
Outside the runner, use a password-authenticated test database with PWD, or explicitly
set FIREBIRD_ODBC_EMBEDDED=1 for embedded connections. Set FIREBIRD_ODBC_TEST_DLL
to the absolute path of the DLL for direct Windows tests.

## Connection string format

The `FIREBIRD_ODBC_CONNECTION` environment variable should contain a standard ODBC connection string. Common parameters:

| Parameter | Example | Description |
|-----------|---------|-------------|
| `Driver` | `{Firebird ODBC Driver}` | Registered driver name |
| `Dbname` | `localhost:C:\data\test.fdb` | Server:path to database |
| `Uid` | `SYSDBA` | Username |
| `Pwd` | `masterkey` | Password |
| `Role` | `RDB$ADMIN` | Role (optional) |
| `CharacterSet` | `UTF8` | Character set (optional) |

## Architecture

- Tests link against the **ODBC Driver Manager** (`odbc32`/`odbccp32` on Windows, `libodbc` on Linux) via `find_package(ODBC REQUIRED)`
- They do **not** link against the driver DLL directly (except `test_null_handles.cpp` which uses `LoadLibrary`)
- The isolated Windows runner creates its own temporary DSN pointing to the built DLL
- Google Test is located with `find_package` or downloaded by FetchContent
