**English** | [Español](firebird-matrix.es.md)

# Firebird ODBC compatibility matrix

These Windows x64 results cover [source commit ff626c1](https://github.com/jabrugger/firebird-odbc-driver/commit/ff626c1b20773b98974c1884f4efabb6e6e6c50b) of the fork. The same Release DLL ran against isolated UTF8 databases on all three Firebird major versions in the test matrix. This records a source build, not a release.

| Engine | Windows x64 build | Discovered | Passed | Skipped | Failed |
| --- | --- | ---: | ---: | ---: | ---: |
| [3.0.14](https://github.com/FirebirdSQL/firebird/releases/tag/v3.0.14) | 33856 | 550 | 543 | 7 | 0 |
| [4.0.7](https://github.com/FirebirdSQL/firebird/releases/tag/v4.0.7) | 3271 | 550 | 550 | 0 | 0 |
| [5.0.4](https://github.com/FirebirdSQL/firebird/releases/tag/v5.0.4) | 1812 | 550 | 550 | 0 | 0 |

## Binding lists and SQLGetTypeInfo

The [550-case results](audit/evidence/2026-12-20/data/firebird-matrix-typeinfo-lists.json) preserve every previous pass. Three new tests cover sorted growth, transaction buffer ownership, sparse access and reverse binding of 105 columns. Two compare SQL_ALL_TYPES with filtered rows and interleave ODBC 2, 3 and 3.8 result sets. The final run includes the schema identifier cleanup and removal of disabled statement reset code.

Two independent Windows x64 builds based on upstream 35fae3e used focused tests on each engine. For [PR #323](https://github.com/FirebirdSQL/firebird-odbc-driver/pull/323), ordering failed before the change and both metadata tests passed after it. All three list tests passed for [PR #324](https://github.com/FirebirdSQL/firebird-odbc-driver/pull/324). Linux, sanitizers and allocation failure injection remain unverified.

## Fork integration

The [545-case results](audit/evidence/2026-12-20/data/firebird-matrix-integration.json) combine the changes through #70 with fork master at ada6f81. All previous passes were retained. The 18 additional cases include connection reset, descriptor widths, numeric buffer validation, scalar escapes, memory handling and repeated savepoint rollback. The empty ConnSettings compatibility check is active again. Executing SQL on login remains unsupported.

The [upstream savepoint PR](https://github.com/FirebirdSQL/firebird-odbc-driver/pull/322) has its own validation. With the three new tests applied to upstream 35fae3e, both savepoint cases failed and the full rollback control passed on each engine. All three passed on each engine with the isolated patch. This is separate from the fork suite.

**Scope.** Track issues that apply to the current driver for Firebird 3 and later. Exclude reports confined to the legacy 2.x driver. Reproduce older reports on current source before proposing a patch. Linux and sanitizers remain unverified.

## Unicode statements and fixed CHAR data

[Draft PR #70](https://github.com/jabrugger/firebird-odbc-driver/pull/70) adds [eight passing cases](audit/evidence/2026-12-20/data/firebird-matrix-statement-text.json), including six direct DLL tests and two encoder tests. All previous passes were retained.

- [SQLPrepareW](https://learn.microsoft.com/en-us/sql/odbc/reference/syntax/sqlprepare-function?view=sql-server-ver17) and [SQLExecDirectW](https://learn.microsoft.com/en-us/sql/odbc/reference/syntax/sqlexecdirect-function?view=sql-server-ver17) accept read-only prefixes measured in SQLWCHAR units. A long query exceeds 32,767 units. Invalid pointers and lengths report HY009 and HY090. A UTF8 connection rejects an incomplete surrogate pair with 22018.
- The UTF8 and UNICODE_FSS encoders respect zero, exact and short output capacities. The FSS test covers the encoder only. The databases used UTF8.
- Before the fixed CHAR correction, all three engines returned six bytes instead of ten through SQL_C_CHAR for a six-character literal containing an accent and a supplementary character. [SQLGetData](https://learn.microsoft.com/en-us/sql/odbc/reference/syntax/sqlgetdata-function?view=sql-server-ver17) now reports remaining bytes and preserves logical spaces. The chunked test checks 01004, the next fragment and SQL_NO_DATA.

Four wide statement tests are now enabled on Linux. Linux and sanitizers were not run. Wide output, other target types and multibyte decoding need separate validation.

## Diagnostic records

[Draft PR #69](https://github.com/jabrugger/firebird-odbc-driver/pull/69) adds [six direct DLL tests](audit/evidence/2026-12-20/data/firebird-matrix-diagnostics.json). All six and every previous pass succeeded on each applicable engine. A quoted UTF8 identifier in an actual Firebird error checks message conversion and the SQLLEN row field.

[SQLGetDiagRec](https://learn.microsoft.com/en-us/sql/odbc/reference/syntax/sqlgetdiagrec-function?view=sql-server-ver17) preserves the original record on truncation and repeated reads. SQLGetDiagRecW counts SQLWCHAR units, while [SQLGetDiagField](https://learn.microsoft.com/en-us/sql/odbc/reference/syntax/sqlgetdiagfield-function?view=sql-server-ver17) uses bytes for wide string fields. Tests cover optional outputs, invalid requests, exact bounds, length probes and legacy SQLErrorW consumption.

Four diagnostic tests in test_wide_errors.cpp are enabled for Linux again. Linux and sanitizers were not run. Other Unicode APIs, invalid stale handles, complete return-code tracking and dynamic function fields remain outside this validation.

## Catalogs, database creation and streamed parameters

[Draft PR #68](https://github.com/jabrugger/firebird-odbc-driver/pull/68) adds **13 regressions**. All passed on each engine. Every previous pass was retained. The [513-case results](audit/evidence/2026-12-20/data/firebird-matrix-catalog-putdata.json) include the new names, skips, individual engine versions and hashes of the packages, executable, DLL and XML reports.

| Area | Verified behavior |
| --- | --- |
| Catalog filters (#2, #4, #7, #36) | SQLTables, SQLColumns and SQLPrimaryKeys handle apostrophes. Search patterns distinguish a single-character wildcard from an escaped underscore. Primary key names match literally. Tests cover explicit lengths, 1,400-byte inputs, a long table type list and wide input without a trailing terminator. |
| Database creation (#4) | Firebird receives the database path and typed parameters through [IProvider::createDatabase](https://github.com/FirebirdSQL/firebird/blob/master/examples/interfaces/01.create.cpp). No SQL statement embeds the password. Each run rejected a malformed page size and then created a second database at a path containing an apostrophe. SQL confirmed UTF8, 8192-byte pages and dialect 3. |
| Data at execution (#15, #19, #24, #27, #41) | Repeated execution preserves the application token and length marker. Tests cover explicit and terminated wide fragments, embedded zero in a text BLOB, empty text versus SQL NULL, cancellation and reuse, and direct driver diagnostics for bad lengths, null pointers and call sequence. |
| Parameter arrays | Ordinary arrays remain covered. Streaming a parameter array is unsupported. The driver returns HYC00 before writing the first row, including when the streamed parameter occurs later in the batch. |

For [SQLPutData](https://learn.microsoft.com/en-us/sql/odbc/reference/syntax/sqlputdata-function) and [SQLParamData](https://learn.microsoft.com/en-us/sql/odbc/reference/syntax/sqlparamdata-function), the suite checks HY009 for an invalid pointer, HY010 for a sequence error, HY019 for repeated fixed values, HY020 for concatenation with NULL and HY090 for an invalid fragment length.

**Limits.** Catalog SQL uses escaped Firebird literals and dynamically sized query strings. Non-admin privilege filters were reviewed in code but the test account was SYSDBA. The suite does not establish full SQL_ATTR_METADATA_ID behavior, remote database creation, handling a surrogate pair split across calls, Linux portability or sanitizer coverage. The isolated runner provides the separate creation path. A manual Windows run without it skips that one creation case.

## Previous connection safety and numeric conversions

[Draft PR #67](https://github.com/jabrugger/firebird-odbc-driver/pull/67) adds **13 regressions**. All 480 prior common passes remain green. The same seven version-specific tests also pass on 4 and 5. The [500-case report](audit/evidence/2026-12-20/data/firebird-matrix-connection-safety.json) records every test name, version-specific exclusions, package, DLL, executable and XML hashes.

**Application compatibility.** Supply literal passwords in PWD or Password, including values longer than 40 characters. A completed connection string or a saved file DSN no longer supplies credentials for reconnection. Applications must provide them separately. The driver still reads existing DSN settings. This change does not migrate previously saved credentials.

- **#2, #7, #21, #36.** Seven direct-export tests cover explicit input lengths without a trailing NUL, malformed browse input, a braced attribute longer than 1 KiB, character counts, truncation, password omission and file DSN reuse. A temporary Windows file started with two dummy password fields. Saving removed them and a later connection left the file untouched. Each engine accepted a random 48-character password on loopback and rejected the changed password with 28000. Connection argument logging was removed by source inspection. Debug builds were not run. See [SQLDriverConnect](https://learn.microsoft.com/en-us/sql/odbc/reference/syntax/sqldriverconnect-function) and [SQLBrowseConnect](https://learn.microsoft.com/en-us/sql/odbc/reference/syntax/sqlbrowseconnect-function).
- **#5, #39.** Exact integer and scaled integer output uses the byte capacity for both SQL_C_CHAR and SQL_C_WCHAR. Tests cover zero, signed BIGINT minimum, packed numeric magnitude, terminators and canaries. Whole-digit loss yields SQL_ERROR / 22003. Fraction-only text truncation yields SQL_SUCCESS_WITH_INFO / 01004 with the full byte length. See [SQLGetData](https://learn.microsoft.com/en-us/sql/odbc/reference/syntax/sqlgetdata-function).
- **#24, #40.** Two new fetch cases initially failed because preparing a result discarded the application's row status and count pointers. A mixed batch now reports separate SQL_ROW_SUCCESS and SQL_ROW_ERROR entries with SQL_SUCCESS_WITH_INFO. A single failing static row returns SQL_ERROR.
- **Remaining scope.** Other shared string helpers, legacy DSN handling, non-BMP Unicode portability, GUID conversions, SQLSetPos, Linux and sanitizer runs need separate work. The Windows matrix does not certify those paths.

## Previous review of all 143 common skips

[Draft PR #66](https://github.com/jabrugger/firebird-odbc-driver/pull/66) follows [PR #65](https://github.com/jabrugger/firebird-odbc-driver/pull/65). Compare the [497-case checkpoint](audit/evidence/2026-12-20/data/firebird-matrix-expanded.json) with the [487-case results and disposition of each prior skip](audit/evidence/2026-12-20/data/firebird-matrix-restored.json).

- **118** passed under the same test names, including a real login failure after a successful control login. Several assertions and fixtures changed.
- **22** were replaced or consolidated. Examples include two descriptor calls that previously used two null handles, eight invalid application reset scenarios and assumptions about optional metadata and timers. Replacements test the actual API contract. They do not establish support for the originally assumed features.
- **3** relied on an undocumented ConnSettings extension for executing SQL during login. The driver has no such option. Two duplicate source files were also removed. They were never in the build and do not affect counts.
- PR #66 retained **347** prior common passes and all **23** original regressions. That patch added 15 test names. Only seven Firebird 4+ cases skip on 3.0.14. No common skips remain.

## Defects and limits

| Area | Observed and verified in this build |
| --- | --- |
| Handles and descriptors (#6, #9, #12) | Direct exports reject null handles before locking. Descriptor tests cover count changes, independent copies and a valid peer when either copy handle is null. Arbitrary invalid pointers remain outside scope. |
| Arrays and transactions (#24, #61) | Fixed-width stride, byte offset, changed batch sizes, ignored rows, failure in the middle and reuse are exercised. ROLLBACK TO preserves earlier work in the transaction. |
| Cancellation (#43) | A second thread cancels a bounded running block. The statement returns HY008 and can be reused. Idle cancellation between fetches leaves the cursor usable. This does not cover all attachment concurrency or network races. |
| Authentication (#51) | Embedded access bypasses password checks. Each run uses a separate disposable server on 127.0.0.1 for this case. Before the fix the wrong password returned 08004 on 5.0.4. All three now report 28000 with a complete diagnostic. |
| Capabilities (#26, #42, #48) | Driver version 03.51, sorted per-result type information, async mode NONE. Nonzero query and connection timeouts return HYC00. The [reset attribute belongs to the Driver Manager](https://learn.microsoft.com/en-us/sql/odbc/reference/develop-driver/upgrading-a-3-5-driver-to-a-3-8-driver). Application rejection and unchanged state do not establish pooled connection reset support. |
| Strings and diagnostics (#7, #10, #11, #36, #38) | Full lengths on truncation at the ANSI and wide driver boundary, wide calls through the Windows manager and SQLLEN row counts. During investigation the manager returned wide byte counts on truncated ANSI requests for SQL_DBMS_NAME and SQL_ATTR_CURRENT_CATALOG. That translated path remains open. |

## Earlier fixes

The [audit baseline](audit/reports/2026-12-20/audit.es.md) on Firebird 3.0.10 had 309 passes, 158 skips and 23 failures with the corrected tests. **All 23 named failures ran and passed on all three engines.** Seven new cases passed. One previously skipped null-handle test and seven UUID and metadata tests now run on every engine. Seven more cases run on Firebird 4 and 5. The baseline did not include Firebird 4 or 5.

- **#1** — Diagnostics now preserve literal percent signs. Before the change the server identifier `MISSING%%TABLE` became `MISSING%TABLE`. The regression failed on the original DLL and passed after the fix on the same 3.0.10 engine.
- **#6 and #7** — Native SQL entry points reject null connection handles. The wide path counts characters, respects explicit input lengths and reports full length and SQLSTATE 01004 on truncation. Other API entry points and Unix Unicode behavior still require review.
- **#9 and #38** — Bound application row descriptors retain the buffer octet length. The getter writes a full SQLLEN. Other descriptor fields and index validation remain open.
- **#54–#57** — Direct and prepared execution now cover LOG as the natural logarithm, LENGTH excluding trailing spaces, one-based DAYOFYEAR and the standard DATABASE() escape. Additional tests exercise nested calls and arithmetic precedence.

Use the [ODBC reference](https://learn.microsoft.com/en-us/sql/odbc/reference/) as the acceptance criterion. Use Microsoft ODBC Driver for SQL Server as a secondary comparison when the specification leaves a choice. No SQL Server comparison was run for this matrix.

## Reproduction and limits

The same Release x64 DLL was built with MSVC 19.52 and Firebird 5.0.2 headers. Each official ZIP was verified against its release digest. Each run used its matching isql and fbclient, a new UTF8 database with 8192-byte pages, and a temporary user DSN. The test queried ENGINE_VERSION via ODBC and compared it with isql. The installed 3.0.10 service was left intact.

Follow the [Windows runner instructions](../tests/README.md#running-the-tests). The table uses one GoogleTest process per engine. Use --auth-zip with the verified matching distribution to include the login check. The JSON includes the package and DLL hashes, names, original failures and replacements. CTest per case also passed on an earlier build with 492 tests per engine (334 passed and 158 skipped).

## UUID and newer Firebird types

[The first patch](https://github.com/jabrugger/firebird-odbc-driver/pull/64) had 340 passes and 157 skips per engine. Its [original results](audit/evidence/2026-12-20/data/firebird-matrix.json) preserve that checkpoint. Removing the unconditional Phase 8 skips exposed 4 failed assertions on 3 and 10 on each of 4 and 5. Several were feature requests. A generic 16-byte value need not be a UUID. [SQLGetTypeInfo](https://learn.microsoft.com/en-us/sql/odbc/reference/syntax/sqlgettypeinfo-function) allows an empty result for an unsupported type.

- The tests now check UUID generation, text round trips, binary retrieval and agreement between filtered and unfiltered type metadata. The driver does not advertise SQL_GUID. Requesting SQL_C_GUID for the tested OCTETS column produced SQL_SUCCESS_WITH_INFO with 07006 before the #39 fix. It now returns SQL_ERROR with 07006. This verifies error reporting. Native GUID conversion and the separate input binding problem (#60) remain open.
- Firebird 4 and 5 additionally exercised INT128 beyond BIGINT through a server cast, exact DECFLOAT arithmetic, DECFLOAT retrieval as double, positive and negative time zone offsets, BINARY(16) and VARBINARY with zero bytes. Server expressions verify SQL execution and result transport. They do not exercise native bindings for INT128 or zoned types.
- The inventory from SQLGetTypeInfo still omits INT128, DECFLOAT, TIME WITH TIME ZONE, TIMESTAMP WITH TIME ZONE, BINARY and VARBINARY by those names. The evidence includes the returned names. This metadata gap remains tracked separately.
- Remote hosts, Linux, 32-bit builds, sanitizers and a SQL Server comparison were outside this run.
