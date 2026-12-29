# Firebird ODBC Driver — Test Suite

Google Test-based test suite for the Firebird ODBC driver. Tests the driver through the **standard ODBC API** via the Driver Manager, connecting to a real Firebird database.

## Prerequisites

1. **Firebird Server** — a running Firebird 3.0+ instance with a test database  
2. **Firebird ODBC Driver** — pre-built and registered as an ODBC data source (or referenced via a `Driver=` connection string)  
3. **CMake** ≥ 3.14  
4. **C++20 compiler** (Visual Studio 2022, GCC 11+, Clang 14+)
5. **Google Test** — installed and discoverable via `find_package(GTest CONFIG REQUIRED)`

### Windows-specific

- The driver DLL (built via `Invoke-Build install`) must be registered as an ODBC driver. Use `Invoke-Build install` to register, or manually via `odbcconf`.
- Google Test can be installed via [vcpkg](https://vcpkg.io/): `vcpkg install gtest:x64-windows`, then pass `-DCMAKE_TOOLCHAIN_FILE=.../vcpkg/scripts/buildsystems/vcpkg.cmake` to CMake. Or build from source and pass `-DCMAKE_PREFIX_PATH=<gtest-install-dir>`.

### Linux-specific

- `unixODBC` development headers (`unixodbc-dev` / `unixODBC-devel`)  
- The driver `.so` must be registered in `/etc/odbcinst.ini`
- Google Test can be installed via your package manager: `apt install libgtest-dev` / `dnf install gtest-devel`

## Building the tests

The test suite is a standalone CMake project. Google Test and ODBC are found via `find_package()`.

```bash
# From the repository root:
cmake -B build-tests -S tests
cmake --build build-tests --config Release
```

## Running the tests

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

### Against a server

Most tests don't care where the database is. With a server in the connection string, such as `Database=localhost:/path/to/test.fdb`, the tests in `test_network.cpp` run too: lost connections, failed logins, and cancels that arrive together with an execution. `Invoke-Build test -Server` starts a server on port 3055 and runs everything against it.

### Python

`tests/python/test_pyodbc.py` uses the driver as Python programs do, through [pyodbc](https://github.com/mkleehammer/pyodbc). It needs `CHARSET=UTF8` in `FIREBIRD_ODBC_CONNECTION`:

```bash
pip install -r tests/python/requirements.txt
python tests/python/test_pyodbc.py
```

`Invoke-Build test -Python` runs it after the other tests.

### .NET

`tests/dotnet` uses the driver as .NET programs do, through `System.Data.Odbc`. It needs the .NET SDK 10, and `CHARSET=UTF8` in `FIREBIRD_ODBC_CONNECTION`:

```bash
dotnet run --project tests/dotnet
```

An argument such as `-- Isolation` runs only the tests with that in their name. For another SDK add `-p:TestFramework=net8.0`. `Invoke-Build test -DotNet` runs them after the other tests.

### Several threads

`test_threads.cpp` uses the driver in several threads at once. `Invoke-Build test -Configuration Debug -Sanitizer Tsan` runs it with ThreadSanitizer, which also finds accesses without a lock that did no harm this time (Linux only).

### odbc-crusher

`Invoke-Build test -Crusher` also checks the driver with [odbc-crusher](https://github.com/fdcastel/odbc-crusher), a tool that compares ODBC drivers with the specification. It needs Windows or Linux on x64 (glibc 2.38 or later).

The checks that fail and are accepted are in `odbc-crusher/known-failures.txt`, each with its reason. The run fails if another check fails, or if one of these passes. To use a new version of the tool, change the version and the two hashes in `firebird-odbc-driver.build.ps1`.

## Test categories

Tests are organized into two categories, by what is expected of the driver in master:

### Category A — Pass (~166 tests)

Standard ODBC functionality that the current driver supports. These tests are expected to **pass**.

| File | Tests | Description |
|------|-------|-------------|
| `test_data_types.cpp` | ~18 | SMALLINT, INTEGER, BIGINT, FLOAT, DOUBLE, NUMERIC, VARCHAR, DATE, TIME, TIMESTAMP |
| `test_result_conversions.cpp` | ~35 | SQLGetData type conversions |
| `test_param_conversions.cpp` | ~18 | SQLBindParameter type conversions |
| `test_prepare.cpp` | ~10 | SQLPrepare / SQLExecute lifecycle |
| `test_cursors.cpp` | ~7 | Cursor behavior, commit/rollback, close/re-execute |
| `test_cursor_commit.cpp` | ~6 | Cursor behavior across transactions |
| `test_cursor_name.cpp` | ~9 | SQLSetCursorName / SQLGetCursorName |
| `test_data_at_execution.cpp` | ~6 | SQL_DATA_AT_EXEC / SQLPutData |
| `test_array_binding.cpp` | ~17 | Column-wise + row-wise parameter arrays |
| `test_bindcol.cpp` | ~5 | Dynamic unbind/rebind mid-fetch |
| `test_descrec.cpp` | ~10 | SQLGetDescRec for all column types |
| `test_blob.cpp` | ~3 | Small/large/null BLOB read/write |
| `test_multi_statement.cpp` | ~4 | Multiple statement handles on one connection |
| `test_stmthandles.cpp` | ~4 | 100+ simultaneous statement handles |
| `test_wchar.cpp` | ~8 | SQL_C_WCHAR bind/fetch, truncation |
| `test_escape_sequences.cpp` | ~6 | Escape sequences, and every function that SQLGetInfo reports |

### Skipped tests

No test waits for something that the driver doesn't have yet. Tests are skipped only where they can't run: with an older version of Firebird, or because the driver manager of Windows or unixODBC does the work itself. New tests for behaviour that is still missing belong into the pull request that adds it.

### Excluded

| File | Reason |
|------|--------|
| `bench_fetch.cpp` | Benchmark, not a test — deferred to performance work |

## Expected output

You should see output like:

```
[==========] N tests from M test suites ran.
[  PASSED  ] ~<pass_count> tests.
[  SKIPPED ] ~<skip_count> tests.
[  FAILED  ] 0 tests.
```

**Zero failures** are expected.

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
SHA-256 digest, extracts Firebird 3.0.15, 4.0.8 or 5.0.5 in the runner's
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

The [matrix](../docs/firebird-matrix.md) has the results and the tests that are skipped on each system.
The runner supplies a unique path for
DirectDriverTest.CreateDatabaseWithQuotedPath via FIREBIRD_ODBC_CREATE_TEST.
It leaves the additional UTF8 database alongside the main database under the
run UUID. Outside this harness the creation case skips if that variable is absent.
The test uses the direct DLL and does not need a registered driver.
DirectDriverTest creates a temporary file DSN,
checks removal of dummy credentials, then deletes the file. Completed strings omit
passwords. Reconnect with a separately supplied literal credential.
On Windows with --auth-zip, only the tests that need Firebird 4 should skip, on Firebird 3.
Without --auth-zip the embedded runner also skips the two tests that need a password.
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
- The driver must be registered as an ODBC driver for the connection string to work
- Google Test is found via `find_package(GTest CONFIG REQUIRED)` — must be pre-installed
