**English** | [Español](audit.es.md)

# Firebird ODBC driver audit

**ODBC lists and metadata (#8 and #48).** The [550-case record](../../evidence/2026-12-20/data/firebird-matrix-typeinfo-lists.json) corresponds to ff626c1 on Windows x64. Firebird 3.0.14 passed 543 with seven 4+ exclusions. Firebird 4.0.7 and 5.0.4 passed all 550. All previous passes were retained. The five new cases check lists, transaction storage and SQLGetTypeInfo. The inactive clearResults block was removed and schema identifiers were simplified. [PR #323](https://github.com/FirebirdSQL/firebird-odbc-driver/pull/323) and [#324](https://github.com/FirebirdSQL/firebird-odbc-driver/pull/324) were tested separately with targeted cases on the three engines. Linux, sanitizers and simulated memory allocation failures are pending.

**Fork integration.** The [545-case result](../../evidence/2026-12-20/data/firebird-matrix-integration.json) combines master ada6f81 with the chain up to #70. Firebird 3.0.14 passed 538 and skipped seven 4+ only cases. Firebird 4.0.7 and 5.0.4 passed all 545. No failures. Reports confined to the 2.x driver are left out of active tracking. [Upstream PR #322](https://github.com/FirebirdSQL/firebird-odbc-driver/pull/322) fixes a savepoint problem reproduced on the parent project's current master on the three engines. The following sections keep the history.

**[PR #70](https://github.com/jabrugger/firebird-odbc-driver/pull/70) on Unicode text.** The [eight new tests](../../evidence/2026-12-20/data/firebird-matrix-statement-text.json) cover input lengths, converter limits and CHAR reads in UTF8. On the three engines SQLGetData returned 6 of the 10 expected bytes. After the fix, 520 of 527 cases passed on Firebird 3.0.14 and all 527 on 4.0.7 and 5.0.4, with no failures. The seven exclusions require 4+. Linux, sanitizers and the reverse conversion are pending.

**[PR #69](https://github.com/jabrugger/firebird-odbc-driver/pull/69) on ODBC diagnostics.** The [six new tests](../../evidence/2026-12-20/data/firebird-matrix-diagnostics.json) check byte and character lengths, optional outputs, repeated reads, SQLErrorW and a real UTF8 message. On Windows x64, 512 of 519 passed on Firebird 3.0.14 and 519 of 519 on 4.0.7 and 5.0.4. No failures. The seven exclusions require 4+. Linux, sanitizers and complete tracking of the header fields are pending.

**[PR #68](https://github.com/jabrugger/firebird-odbc-driver/pull/68) on catalogs and SQLPutData.** The [earlier matrix](../../evidence/2026-12-20/data/firebird-matrix-catalog-putdata.json) records 506 of 513 passed on Firebird 3.0.14 and 513 of 513 on 4.0.7 and 5.0.4. The seven skipped require Firebird 4+. No failures. The [13 new cases](../../evidence/2026-12-20/data/firebird-matrix-catalog-putdata.json) cover names with apostrophes, patterns, explicit lengths, creation through the engine API and sending data in fragments. The driver rejects deferred parameter arrays with HYC00 before writing rows. Profiles without administrative privileges, Linux and sanitizers are pending.

**Earlier result of [PR #67](https://github.com/jabrugger/firebird-odbc-driver/pull/67).** The [earlier matrix](../../evidence/2026-12-20/data/firebird-matrix-connection-safety.json) includes 500 cases on Windows x64. Firebird 3.0.14 passed 493 and skipped seven 4+ only cases. Firebird 4.0.7 and 5.0.4 passed all 500. No failures. The [13 new regressions](../../evidence/2026-12-20/data/firebird-matrix-connection-safety.json) cover connections, credentials, numeric conversions and per-row status. Applications that reuse the output string must supply the password again.

**Earlier follow-up in [PR #66](https://github.com/jabrugger/firebird-odbc-driver/pull/66).** The [earlier matrix](../../evidence/2026-12-20/data/firebird-matrix-restored.json) records 480 of 487 cases passed on Firebird 3.0.14 and 487 of 487 on 4.0.7 and 5.0.4, with no failures. The seven skipped require Firebird 4 or later. Of the [143 common skips](../../evidence/2026-12-20/data/firebird-matrix-restored.json), 118 passed under the same name, 22 were replaced or consolidated and three were removed. Embedded databases and a disposable local server per engine were used to test credentials. The 23 original failures passed on the three engines. The report below keeps the audit baseline.

Date: December 20, 2026. Checkout: `master`, commit `35fae3e58443396cb0093f725f4df2faf58776f6`.

Later publication: [draft PR #53](https://github.com/jabrugger/firebird-odbc-driver/pull/53) and [tracking #63](https://github.com/jabrugger/firebird-odbc-driver/issues/63). The [GitHub index](github.md) records the 10 issues created and 16 updated. The checkout cited above identifies the audited driver code; tests and documents were published on a separate branch.

The code has memory defects, silent data corruption and significant deviations from ODBC. I recommend first solving the buffer errors, recovery after batch failures and rowset handling. The current CI result does not prove the absence of these defects.

**Final validation:** embedded Firebird 3.0.10 was set up with an isolated UTF8 database. The original suite gave 222 passed/166 skipped/0 failed. After correcting test expectations and extending the ODBC regressions, the same DLL gave **309 passed/158 skipped/23 failed (490 cases)**. These later results and their six causes are detailed at the end; the 23 failures remain visible and no driver code was changed to obtain other results.

The **52 open issues of the fork** `jabrugger/firebird-odbc-driver` and the **22 of the official project** `FirebirdSQL/firebird-odbc-driver` were consulted. The capture of numbers, titles, URLs and dates is in [2026-12-20_issues.json](../../evidence/2026-12-20/data/issues.json). An open issue is not by itself considered evidence of a current defect: the findings below include inspection of the local checkout. No driver code was modified and no comments or issues were published.

The pre-existing file `AUDIT_REPORT.md` was kept. It contains conclusions that need correction, detailed further down. This audit is a targeted review of critical paths, not an exhaustive certification or a demonstration of remote exploitability.

## Prioritized findings

P0: fix before distributing another version. P1: fix before expanding production use. P2: complete interoperability and hardening. Priority reflects impact and reach; it is not a CVSS score. Unless stated otherwise, the evidence is static, not a local reproduction.

### 1. P0 — Overflows in the connection parser

**Evidence:** `OdbcConnection.cpp:518-550`. `SQLDriverConnect` uses `name[256]` and `value[256]`, with write increments that have no capacity limit. The read of `*p` when detecting a brace also does not check that `p < end` after skipping spaces. The initial negative length validation does not prevent these errors.

**Impact:** stack corruption or out-of-range input reads before a connection is established. The input comes from the ODBC application; exploitation from another origin requires showing how it reaches this API.

**Fix:** a parser with dynamic storage, explicit limits, validation of syntax and of every advance. Cover long values, explicit lengths, empty values, braces and premature end.

Related: [fork #2](https://github.com/jabrugger/firebird-odbc-driver/issues/2).

### 2. P0 — Dynamic text interpreted as a variadic format

**Evidence:** `IscDbc/SQLError.cpp:54-67` and `:179-194` call `vsnprintf` using `txt` as the format. `IscDbc/IscDbc.h:54-58`, `Attachment.cpp:180` and `IscConnection.cpp:1965` pass computed messages without the matching variadic arguments. A bounded destination buffer does not make the format safe.

**Impact:** undefined behavior, potential crash or memory disclosure when processing an error containing format specifiers. Whether writes are possible depends on the platform and control of the message; exploitation was not verified.

**Fix:** separate literal/preformatted text constructors from formatting ones; pass messages as data and complete `va_end`. Add compiler format checks where applicable.

Related: [fork #1](https://github.com/jabrugger/firebird-odbc-driver/issues/1).

### 3. P0 — String helpers without capacity, and negative sizes

**Evidence:** `OdbcObject.cpp:275-286` copies `length` bytes and a terminator with no destination capacity. `SQLTables` concatenates several entries into `temp[1024]` (`OdbcStatement.cpp:272-277`). `setString` decrements `targetSize` before checking it (`OdbcObject.cpp:142-159`). `SQLNativeSql` computes `bufferLength - 1` and passes it to `memcpy` with a non-null output even when capacity is zero (`OdbcConnection.cpp:1043-1053`).

**Impact:** stack overflow and out-of-buffer writes. A negative size ends up converted to a huge size in memory functions.

**Fix:** replace the helpers with operations taking explicit capacity, validate lengths before copying and correctly allow length queries with no output. Capacity must cover the sum of all entries, not only each one.

Related: [fork #36](https://github.com/jabrugger/firebird-odbc-driver/issues/36), [#14](https://github.com/jabrugger/firebird-odbc-driver/issues/14).

### 4. P0 — Catalog and creation SQL built without limits or escaping

**Evidence:** `IscDbc/IscMetaDataResultSet.cpp:120-145` copies patterns into `nameObj[256]` and interpolates them into SQL literals with `sprintf`. It does not escape quotes and does not know the capacity of the target SQL. `Attachment::createDatabase` accumulates name, user, password and options into `sql[1024]` with `sprintf` (`Attachment.cpp:130-169`).

**Impact:** overflows and alteration of the generated queries; legitimate patterns with quotes also fail. Execution of arbitrary statements or bypass of server permissions is not demonstrated here.

**Fix:** parameterize catalog values; use a SQL builder with dynamic capacity and validation of identifiers and options. For creation, use API parameters where supported and encode the remaining literals correctly.

Related: [fork #4](https://github.com/jabrugger/firebird-odbc-driver/issues/4).

### 5. P1 — An error in a batch leaves a dangling pointer and wrong counters

**Evidence:** `OdbcStatement.cpp:2993-3027` replaces `headBindOffsetPtr` with the address of `bindOffsetPtrTmp`, a local variable. It restores it on the normal return and on an `inputParam` error, but not if `statement->executeStatement()` throws. The processed counter is updated at the end and a server failure does not mark the matching set as an error.

**Impact:** reusing the statement can read expired stack memory, crash or insert wrong data. The [upstream #309 comment](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/309#issuecomment-5565514553) also reports silent corruption; it is external evidence, not a run of this audit.

**Fix:** RAII restoration on every exit, a per-attempted-set counter and consistent error/unprocessed statuses. Reproduce a mid-batch error and reuse the same handle.

Related: [upstream #309](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/309), [fork #35](https://github.com/jabrugger/firebird-odbc-driver/issues/35).

### 6. P1 — KEYSET_SIZE changes the size of the row buffers

**Evidence:** `OdbcStatement.cpp:3436-3438` groups `SQL_ATTR_KEYSET_SIZE` with `SQL_ROWSET_SIZE` and writes `applicationRowDescriptor->headArraySize`.

**Impact:** an application can request a keyset size and receive many more rows per fetch than it reserved in its buffers. It is a memory safety error as well as a compliance one.

**Fix:** keep the attributes independent and apply the supported cursor semantics; never change the rowset size through KEYSET_SIZE. Check that the setter does not alter `SQL_ATTR_ROW_ARRAY_SIZE`.

Related: [upstream #307](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/307), [fork #40](https://github.com/jabrugger/firebird-odbc-driver/issues/40). Reference: [SQLSetStmtAttr](https://learn.microsoft.com/en-us/sql/odbc/reference/syntax/sqlsetstmtattr-function).

### 7. P1 — Column-wise binding with an offset overwrites the same row

**Evidence:** `getSchemaFetchData()` (`OdbcStatement.h:137`) selects the row-wise binding path if an offset exists, even with `headBindType == 0`. In that path the offset advances by `rowBindType`, which is then zero (`OdbcStatement.cpp:778-793`). The static cursor version repeats the pattern.

**Impact:** the rows of the block end up at the same position and information is lost, although the counter advances.

**Fix:** decide the layout by binding type; apply the base offset in bytes and then the stride of each column and indicator. Cover variable offsets and both cursor types.

Related: [upstream #306](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/306). Reference: [SQLSetStmtAttr](https://learn.microsoft.com/en-us/sql/odbc/reference/syntax/sqlsetstmtattr-function).

### 8. P1 — Parameter arrays use BufferLength as the stride of fixed types

**Evidence:** `OdbcStatement.cpp:2324-2326` stores `bufferLength` as the element size. `inputParam` computes the displacement by multiplying by that size (`:2890-2896`). For fixed C types an application may pass zero in BufferLength; later elements then read the first one. The base offset is also combined with the index before multiplying, although the offset is expressed in bytes.

**Impact:** inserts of repeated data or reads from wrong addresses.

**Fix:** derive the stride from the C type for fixed data, keep the appropriate length for variable data and separate base offset from index. Check arrays with zero BufferLength and non-zero offsets.

Related: [upstream #299](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/299), [fork #24](https://github.com/jabrugger/firebird-odbc-driver/issues/24).

### 9. P1 — SQLPrepare erases the rowset result pointers

**Evidence:** `OdbcStatement.cpp:450` rebuilds the IRD. `OdbcDesc::setDefaultImplDesc` erases `headArrayStatusPtr` and `headRowsProcessedPtr` (`OdbcDesc.cpp:88-90`). These are the fields set by `SQL_ATTR_ROW_STATUS_PTR` and `SQL_ATTR_ROWS_FETCHED_PTR`.

**Impact:** the application does not know how many valid rows it received and may consume stale positions from the last block.

**Fix:** preserve the attributes across prepare/reprepare and test every setter/prepare/execute order. Upstream has a proposal with a regression; review its status and the actual change before merging it.

Related: [upstream #301](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/301), [comment with proposal #303](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/301#issuecomment-5562178686).

### 10. P1 — The Unicode layer mixes ABIs and writes over inputs

**Evidence:** `MainUnicode.cpp:88,129,138,166-209` uses `sizeof(wchar_t)` and `wchar_t*` conversions over `SQLWCHAR` buffers. With the usual unixODBC the two types have different widths. Also, with an explicit length it reads `wcString[length]` and temporarily modifies that element; the input need not include an extra terminator nor be writable. A `size_t(-1)` conversion error is also not handled before using the length.

**Impact:** corruption, reads past the input and wrong conversion. It is not exclusively a Linux problem: modifying the input with an explicit length is also wrong on Windows.

**Fix:** convert over ODBC types and lengths without modifying the source, check errors and verify terminators and byte/character units. Test non-ASCII Unicode and exact-size buffers on Windows and Linux.

Related: [fork #7](https://github.com/jabrugger/firebird-odbc-driver/issues/7). Issue [upstream #320](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/320) reports a Unicode failure of version 2.0.5; it is not claimed to have an identical cause in this checkout.

### 11. P1 — Null handles and negative indexes reach dereferences

**Evidence:** `Main.cpp:157-162` uses the handle without validating it; `SQLCancel` does the same (`:210-214`). The `GUARD_*` macros (`Main.h:42-61`) implement locking, not validation. `OdbcDesc::sqlGetDescField` only checks the upper limit (`OdbcDesc.cpp:341-358`), and `getDescRecord` indexes `records[number]` without rejecting negative values (`OdbcDesc.h:142-161`).

**Impact:** crashes and out-of-memory accesses. The Driver Manager may filter some inputs, but the driver exports remain unsafe.

**Fix:** validate handle and type before locking or casting; distinguish header, bookmark and record indexes per function, and return the matching result/SQLSTATE. Test exports directly and also through the Driver Manager.

Related: [fork #6](https://github.com/jabrugger/firebird-odbc-driver/issues/6), [#9](https://github.com/jabrugger/firebird-odbc-driver/issues/9).

### 12. P1 — Wrong descriptor ABI and metadata on 64 bits

**Evidence:** `OdbcDesc.cpp:535-540,600-603,639-642` writes DISPLAY_SIZE, LENGTH and OCTET_LENGTH through 32-bit types, although the fields require SQLLEN/SQLULEN. `Main.cpp:1011-1018` restricts the `SQLLEN*` signature of SQLColAttribute to `_WIN64`, leaving `SQLPOINTER` on Linux. This does not match the unixODBC declaration and may produce a C++ overload instead of the C symbol; upstream reports the mangled symbol, pending local verification on Linux.

The IRD is sized at `OdbcDesc.cpp:96-98`, but getters read records without first completing their metadata. The API may return the initial `DescRecord` values after prepare.

**Fix:** use exact ODBC types per field and correct per-platform signatures, verify ELF exports and fill records from metadata before reading them. Use sentinels in the upper half of 64-bit values.

Related: [upstream #316](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/316), [fork #38](https://github.com/jabrugger/firebird-odbc-driver/issues/38). Reference: [64-bit ODBC](https://learn.microsoft.com/en-us/sql/odbc/reference/odbc-64-bit-information).

### 13. P1 — Manual lifetime, and locking conditioned on mutable state

**Evidence:** `CServiceManager::release` reads `useCount` after `delete this` (`IscDbc/ServiceManager.cpp:868-873`). `SafeConnectThread` acquires the lock when connected, but its destructor only releases it if still connected (`OdbcConnection.h:170-183`). `sqlDisconnect` sets `connected` to false inside that operation (`OdbcConnection.cpp:1142-1145`).

**Impact:** use of freed memory and loss of lock/unlock balance on the normal disconnect path, without even needing a race between two threads.

**Fix:** return zero immediately after freeing and audit references; record in the guard whether it acquired the mutex and release it unconditionally according to that record. Also ensure the lifetime of the object holding the lock.

Related: [fork #47](https://github.com/jabrugger/firebird-odbc-driver/issues/47), [#34](https://github.com/jabrugger/firebird-odbc-driver/issues/34).

### 14. P1 — Credentials in debug logs

**Evidence:** `Main.cpp:244-256` logs `authentication`; `:499-509` logs complete connection strings. `CMakeLists.txt` enables DEBUG/LOGGING for Debug on Unix without sanitizers.

**Impact:** password exposure to whoever can access the logs. The risk depends on building or enabling those paths; it is not claimed that all Release builds log secrets.

**Fix:** remove passwords from logs and redact sensitive attributes. Respect explicit lengths when logging any ODBC string. Audit the W wrappers too.

Related: [fork #21](https://github.com/jabrugger/firebird-odbc-driver/issues/21). I do not consider returning attributes in the output string automatically a defect: its contract and exposure policy need separate evaluation.

### 15. P2 — Output lengths break the ODBC contract

**Evidence:** `returnStringInfo` always dereferences `returnLength` and replaces the full length with the truncated one (`OdbcObject.cpp:59-100`). `SQLGetConnectAttr` replaces the caller's pointer with the address of a local variable (`OdbcConnection.cpp:2175-2184`); the caller does not receive the length.

**Impact:** failures with optional pointers, and applications that cannot size or retry their buffers correctly.

**Fix:** preserve the total length without terminator, validate pointers per API and apply correct length query semantics. Review the helper's callers, not just one function.

Related: [fork #11](https://github.com/jabrugger/firebird-odbc-driver/issues/11), [#36](https://github.com/jabrugger/firebird-odbc-driver/issues/36), [upstream #188](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/188). References: [SQLGetInfo](https://learn.microsoft.com/en-us/sql/odbc/reference/syntax/sqlgetinfo-function), [SQLGetConnectAttr](https://learn.microsoft.com/en-us/sql/odbc/reference/syntax/sqlgetconnectattr-function).

### 16. P2 — Inconsistent versioning and capabilities

**Evidence:** `SQLSetEnvAttr` accepts any value for ODBC_VERSION (`OdbcEnv.cpp:225-227`), but its getter always returns SQL_OV_ODBC3 (`:178-180`). `TypesResultSet.cpp:145` only recognizes equality with 3. `InfoItems.h:33` advertises `SQL_AM_STATEMENT`, while `SQLCancel` is limited to a flag (`OdbcStatement.cpp:2388`) and several paths use the old SQLSTATE S1008.

**Impact:** an application chooses paths the driver does not honor; setting 380 is not the same as implementing ODBC 3.8. Async, cancellation and timeouts need to be distinguished and tested individually.

**Fix:** validate versions and declare only implemented capabilities; give explicit, consistent results for unsupported features. Validate capabilities with functional tests, not only getters.

Related: [fork #12](https://github.com/jabrugger/firebird-odbc-driver/issues/12), [#26](https://github.com/jabrugger/firebird-odbc-driver/issues/26), [#43](https://github.com/jabrugger/firebird-odbc-driver/issues/43).

### 17. P2 — SQLGetTypeInfo modifies global state and does not sort results

**Evidence:** `IscDbc/TypesResultSet.cpp:107-130` defines a mutable table not sorted by DATA_TYPE. The constructor modifies the date rows globally according to the connection's version (`:145-185`), so queries from another connection can change the observed information. `nextFetch` and `findType` have an additional zero/one index inconsistency that needs a dedicated regression (`:226-245,292-298`).

**Fix:** an immutable table and a per-result-set view, correct order and filters tested for every code. Do not assume two rows with the same name are invalid: different ODBC types can map to the same server SQL type.

Related: [fork #48](https://github.com/jabrugger/firebird-odbc-driver/issues/48). Reference: [SQLGetTypeInfo](https://learn.microsoft.com/en-us/sql/odbc/reference/syntax/sqlgettypeinfo-function).

### 18. P2 — Unimplemented conversions and stale counters

**Evidence:** `SqlTime::convert` (`IscDbc/SqlTime.cpp:31-35`) and `TimeStamp::convert` (`TimeStamp.cpp:50-55`) discard the input and return zeros. There are callers at `Value.cpp:839,1038`; it is not presumed that all ODBC conversions use these paths. `Parameters::clear` empties the list without resetting `count` (`Parameters.cpp:111-118`).

**Impact:** wrong internal conversions without any signal, and getters that walk an empty list based on an old count.

**Fix:** implement or explicitly reject the conversions, locate consumers and test the full path. Reset count and test add/clear/reuse.

Related: [fork #45](https://github.com/jabrugger/firebird-odbc-driver/issues/45), [#46](https://github.com/jabrugger/firebird-odbc-driver/issues/46).

## Quality, tests and build

- The tree contains **457 TEST/TEST_F/TEST_P declarations** and **221 GTEST_SKIP sites in .cpp files**. The 30 files included in the CMake executable contain **414 declarations and 178 GTEST_SKIP sites**. These are static counts: conditionals, fixtures and macros prevent reading them as an exact percentage of tests run or skipped.
- `test_phase7_crusher_fixes.cpp` and `test_phase11_typeinfo_timeout_pool.cpp` are explicitly excluded from CMake. Their declarations do not count as additional executable coverage. `tests/README.md` describes categories and approximate figures that do not fully match that selection.
- `test_null_handles.cpp` and `test_odbc38_compliance.cpp` skip their cases' checks early. Direct handle tests also depend on Windows.
- `.github/workflows/build-and-test.yml` has the ASan configuration commented out because of a known overflow. There is a Valgrind job: it must not be claimed that no memory check exists.
- `tests/test_main.cpp:9-15` uses `_Exit` on Linux to avoid static destructors because of a known crash. This hides precisely the teardown path that needs a separate test. The exact cause of the double free was not reproduced in this audit.
- Firebird headers and Google Test are downloaded by tag URL, without URL_HASH (`cmake/FetchFirebirdHeaders.cmake:36-46`, `tests/CMakeLists.txt:30-34`). Add hashes to verify content and reproducibility; downloads use HTTPS, so the missing hash does not by itself prove a compromise.
- CMake suppresses relevant CRT warnings. Recovering them gradually and concentrating wrappers, validation and copies into common helpers would reduce repeated errors. The local build did emit seven C4312 warnings at `OdbcJdbcSetup/Setup.cpp:590,665,669,676,683,697,698`: conversions from HFILE to a wider HANDLE. Those file operations should move to a consistent API, verifying close and error handling; silencing the casts is not enough.

Related issues: [fork #32](https://github.com/jabrugger/firebird-odbc-driver/issues/32), [#33](https://github.com/jabrugger/firebird-odbc-driver/issues/33), [#30](https://github.com/jabrugger/firebird-odbc-driver/issues/30), [#31](https://github.com/jabrugger/firebird-odbc-driver/issues/31).

## Corrections to the earlier report and the backlog

1. **Do not change SQL_NO_DATA to SQL_SUCCESS across the board.** For an ODBC 3.x driver, a searched UPDATE/DELETE with no rows may return SQL_NO_DATA. Claim A-8 of the earlier report is wrong. The strict equality with SQL_OV_ODBC3 should indeed be reviewed for the 3.8 variant. Reference: [SQLExecute](https://learn.microsoft.com/en-us/sql/odbc/reference/syntax/sqlexecute-function).
2. **SQLGetStmtAttr does not always require writing 4 bytes.** The documentation prescribes SQLULEN buffers for ordinary numeric values. Writing through intptr_t does not by itself prove the overflow claimed by A-1. Evaluate each attribute and its type. Reference: [SQLGetStmtAttr](https://learn.microsoft.com/en-us/sql/odbc/reference/syntax/sqlgetstmtattr-function).
3. **The SQLGetTypeInfo filter does not limit SQL_ALL_TYPES to one row.** The restrictive branch runs when dataTypes != 0; SQL_ALL_TYPES is zero. The order, global state and index problems remain. Two SMALLINT names also do not prove undue duplication if they represent different ODBC types.
4. **Parameters::clear does leave parameters null.** The loop advances the member up to NULL; what it does not reset is count. Do not describe both fields as dangling.
5. **Do not equate the number of skip sites with a percentage run.** Excluded files and macros make it wrong to infer real coverage from the global count.
6. Issues group shared causes. #2, #36 and #4 should be coordinated as parser/copy/builder work; #9/#12/#38 and upstream #316 share ABI/descriptor work; #24/#40 and upstream #299/#301/#306/#307/#309 share binding and lifecycle. Keep separate tests even when the fix shares helpers.

Automatically closing any of the remaining issues based on this review is not recommended. The problems with arrays, blobs, library loading, setup, DTC and response parsers require extending reproductions and lifetime analysis on their platforms.

## Proposed remediation sequence

1. Fix error formatting and memory primitives; add regressions for exact lengths and inputs. Validate under sanitizers before continuing.
2. Solve KEYSET_SIZE, offsets/strides and restoration after exceptions. Check stored data and returned rows, besides the return code.
3. Complete handles, descriptors and ABI signatures. Test Windows x64/x86 and Linux with symbol verification and 64-bit sentinels.
4. Rewrite the W conversion and re-enable ASan; add a normal exit test on Linux without `_Exit`.
5. Align diagnostics, versions and capabilities; enable the relevant regressions in the same change that fixes them. Require new skips to be explicitly reviewed.

## Local verification

The presence of Visual Studio Community 2026 was verified with vswhere. CMake is at `C:/Program Files/Microsoft Visual Studio/18/Community/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin`; MSVC is at `VC/Tools/MSVC/14.52.37025/bin/Hostx64/x64`. The initial check based only on PATH was insufficient.

A separate configuration was started in `build-audit` with the Visual Studio 18 2026 generator and x64 architecture. It detected MSVC 19.52 and Windows SDK 10.0.26100. CMake warns that `x64` does not match the AMD64/x86_64 variants its detection recognizes and defines a generic architecture: the name produced by the generator needs handling. Versioning also hit the local Git ownership restriction; that belongs to the environment and does not prove a driver security defect.

The first configuration failed to resolve github.com inside the restricted environment. Retrying with network access, it downloaded the dependencies and finished correctly. The Git ownership block was solved for the process with GIT_CONFIG_COUNT, without changing the global configuration. This clone has no tags and versioning used the 0.0.0.0 fallback.

**Build:** `cmake --build build-audit --config Release --parallel 4` finished with code 0. `build-audit/Release/FirebirdODBC.dll` and `build-audit/tests/Release/firebird_odbc_tests.exe` were generated. The record is in [build-audit/build.log](../../evidence/2026-12-20/logs/build.log). No code was changed to get the build.

**Existing suite:** the executable found 388 cases, zero failures and **388 skipped**. FIREBIRD_ODBC_CONNECTION was not defined; this result proves neither compliance nor operation against Firebird. The difference from the 414 static declarations corresponds to 26 OdbcString cases excluded by the preprocessor. Records: [tests.log](../../evidence/2026-12-20/logs/initial-no-connection-tests.log) and [gtest-results.json](../../evidence/2026-12-20/data/initial-no-connection-gtest-results.json).

**Direct check of the freshly built DLL:** [audit_smoke.py](../../evidence/2026-12-20/scripts/audit_smoke.py) was run with ctypes, without Driver Manager or external connection. Result in [smoke-results.json](../../evidence/2026-12-20/data/smoke-results.json):

| Check | Observed result |
|---|---|
| Set ODBC_VERSION=3 and read | SQL_SUCCESS; returns 3 |
| Set ODBC_VERSION=380 and read | SQL_SUCCESS; returns 3, not 380 |
| Set ODBC_VERSION=999 and read | SQL_SUCCESS; accepts an invalid value and returns 3 |
| GetConnectAttr(CURRENT_CATALOG), 32-byte buffer, initial length 777 | SQL_SUCCESS; returns an empty string but leaves the length at 777 |

This locally reproduces findings 15 and 16. The other findings remain conclusions of static review with the external references stated. Memory corruption paths were not deliberately run and Linux behavior was not verified. The `build-audit` artifacts stay in a Git-ignored directory; the report and issue capture are new files, not committed.

## Integration run with the installed Firebird

A new, exclusive database was created at `C:/Proyectos/firebird-odbc-driver/build-audit/integration/audit-utf8.fdb`, with UTF8 charset and 8192-byte pages. The embedded engine and client of **Firebird 3.0.10.33601 x64** installed in `C:/Program Files/Firebird/Firebird_3_0` were used. No existing databases were modified and no services stopped. The embedded connection avoids depending on credentials or configuration of an existing server.

Only the user DSN **Firebird ODBC Audit 35fae3e** was configured, in `HKCU/Software/ODBC/ODBC.INI`, with Driver pointing to `build-audit/Release/FirebirdODBC.dll`. No installed driver registration was replaced and no system DSN was created. The test password is not stored in the DSN. The DSN and database are kept to repeat the tests.

The verification connection through the ODBC administrator returned SQL_SUCCESS, SQL_DRIVER_NAME=FirebirdODBC and SQL_DBMS_VER=`03.00.33601 WI-V Firebird 3.0`. SQL_DRIVER_VER returned `00.00.000`, consistent with the version fallback of this clone without tags. SHA256 of the tested DLL: `70F709CE605610A64DF582192682043C6D3D6A12115983A30995D223C1181DB3`.

| Run | Discovered | Passed | Skipped | Failed | Duration |
|---|---:|---:|---:|---:|---:|
| CTest, one process per case, 30 s timeout | 388 | 222 | 166 | 0 | 32.74 s |
| Google Test, full suite in one process | 388 | 222 | 166 | 0 | 10.937 s |

Both runs finished with code 0. There were no timeouts or crashes. The second also checks that the tests coexist in one process; it does not replace a concurrency or long-duration trial. The freshly built Release driver was run, with no code changes and no skips removed.

The **166 skipped (42.8%)** include null handle validation (65), ODBC 3.8 (12), GUID/FB4+ types (14), arrays, descriptors, timeouts, pooling and savepoints. The invalid password case is skipped because embedded mode does not check that password. Therefore zero failures proves neither security, full compatibility nor remote authentication; nor does it validate Firebird 4/5 or Linux.

Breakdown of the observed skips, grouped by the suites and messages of this run:

| Reason/area | Skipped |
|---|---:|
| Null handles: crash prevention fixes not yet merged | 65 |
| GUID and FB4+ types | 14 |
| ODBC 3.8 | 12 |
| Parameter arrays: 11 for a known crash, 1 for operation pointer | 12 |
| Descriptors: record copy/assignment and one deadlock skip | 8 |
| Timeouts, async, cancellation and connection reset | 23 |
| Diagnostics and truncation/cursor name lengths | 8 |
| TypeInfo and server version detection | 5 |
| Scrollable cursors | 4 |
| Savepoints | 4 |
| ConnSettings | 3 |
| Wide conversion | 1 |
| Divergent expectations on escapes/capabilities | 6 |
| Invalid password not checkable in embedded mode | 1 |
| **Total** | **166** |

The database connection works: no skip in this run indicates a missing FIREBIRD_ODBC_CONNECTION. The exact messages per case are in [skip-reasons.json](../../evidence/2026-12-20/data/skip-reasons.json). **They should not all be read as unimplemented features:** six escape cases are skipped because they expect no functions or passthrough, while the driver advertises and processes escapes. Their expectations need review against ODBC before enabling them or using them as a requirement for a fix. Also, one wide skip and one descriptor skip mention Linux failures although they were skipped on Windows too; the platform conditions need review. The wide skip text inverts the usual width of SQLWCHAR/wchar_t in unixODBC and is not a reliable technical description.

Evidence: [summary kept outside the build](../../evidence/2026-12-20/data/test_results.json), [CTest JUnit](../../evidence/2026-12-20/logs/ctest-utf8.xml), [CTest log](../../evidence/2026-12-20/logs/ctest-utf8.log), [Google Test result](../../evidence/2026-12-20/data/gtest-utf8.json), [Google Test log](../../evidence/2026-12-20/logs/gtest-utf8.log), [connection check](../../evidence/2026-12-20/data/probe-results.json) and [properties verified with isql](../../evidence/2026-12-20/logs/database-properties.log).

To repeat CTest from the root, run `./build-audit/integration/run-suite.ps1` in a session that can access the installed engine and the user DSN. The FIREBIRD_ODBC_CONNECTION variable is set only for that run and restored afterwards. The configuration and helper tools are in `build-audit/integration`; no databases or binaries were added to Git.

## Tracker and community proposals

The comparison of historical reports, fork issues and the 16 open PRs is in [community.md](community.md). The capture of exact revisions and CI status is kept in [community.json](../../evidence/2026-12-20/data/community.json). No PR was merged during this audit.

## Correcting and extending the ODBC tests

Following the agreed criterion, the ODBC documentation is the primary reference; the SQL Server ODBC driver remains a secondary interoperability reference if the contract does not resolve an ambiguity. SQL Server was not run, and no extensions specific to that engine were copied as Firebird requirements.

`tests/test_escape_sequences.cpp`, `tests/test_descriptor.cpp`, `tests/test_wchar.cpp` and the test documentation were modified. **The DLL keeps exactly the previous SHA256.** The six skips with passthrough/zero capability expectations were replaced by contract tests; the two platform skips are now limited to non-Windows. The other 158 skips remain as explicit coverage limits.

The escape tests include:

- SQLNativeSql/SQLNativeSqlW with SQL_NTS and explicit length without terminator, input preservation, length parity and correct character count. The result is run with NOSCAN_ON, so a second translation cannot hide an untranslated output.
- 53 function and edge case samples, in 106 independent cases for SQLExecDirect and SQLPrepare/SQLExecute. They cover every scalar function bit currently advertised, plus NULL/empty, trailing spaces, nesting and leap year limits. Capabilities are queried: an unadvertised optional function may be skipped, an advertised one that fails must fail the test.
- Checks of values, length/non-NULL indicators and end of result set. Coverage is by samples and edge cases; it is not an exhaustive test of all possible arguments.
- ARD copy: types, data/indicator pointers, full-width lengths and no changes in the copy after rebinding the source. The previous test only checked the counter and therefore passed without detecting the length problem.

The corrected executable compiled successfully. **Final CTest: 490 discovered, 309 passed, 158 skipped, 23 failed; 46.22 seconds.** There were no timeouts or crashes. It is a suite result failed by active assertions, not a green run. The persistent summary is in [2026-12-20_corrected_test_results.json](../../evidence/2026-12-20/data/corrected_test_results.json); logs and JUnit in [ctest-corrected-final.log](../../evidence/2026-12-20/logs/ctest-corrected-final.log) and [ctest-corrected-final.xml](../../evidence/2026-12-20/logs/ctest-corrected-final.xml).

The 23 failed cases correspond to six problems, not 23 independent defects:

| Reproduced problem | Failed cases | Observation and contract |
|---|---:|---|
| SQLNativeSql/W length | 2 | For a 39-character output, the W path reports 78 when the input has even length. Reproduced by calling the DLL's SQLNativeSqlW directly; the direct ANSI export correctly reports 39. The wrapper decides units by parity (`MainUnicode.cpp:754-760`) and the Driver Manager exposes the problem to the integration ANSI call too. Do not attribute the failure to the direct ANSI export. |
| SQL_DESC_OCTET_LENGTH | 1 | With SQLLEN initialized to -1, the getter returns -4294967296 instead of 4/50 after bind/copy. It still writes only 32 bits, and the lower lengths do not match the buffers either. Confirms part of finding 12; it does not by itself prove the cause is exclusively in the copy. |
| Scalar function LOG | 2 | The capability is advertised, but `{fn LOG(2)}` produces a function error. The contract requires natural logarithm; the native reference LN(2) works. |
| Scalar function LENGTH | 8 | Advertised, but fails with a syntax error for normal text, trailing spaces, empty and NULL, on both execution paths. The ODBC reference counts characters excluding trailing spaces. |
| Scalar function DAYOFYEAR | 8 | Returns one less: for 2024-02-29 it returns 59 instead of 60; first and last day of common and leap years also fail. The ODBC range starts at 1, not 0. |
| Scalar function DATABASE | 2 | SQL_FN_SYS_DBNAME is advertised, but the ODBC syntax `{fn DATABASE()}` errors. The local translator registers DBNAME instead of the ODBC name DATABASE. |

The length attribution was verified with a check process that calls both exports directly, avoiding the Driver Manager: [probe-direct-results.json](../../evidence/2026-12-20/data/probe-direct-results.json). Input parity was not used to adjust expectations: the same correct unit is required in both cases.

Contract references: [SQLNativeSql and its units](https://learn.microsoft.com/en-us/sql/odbc/reference/syntax/sqlnativesql-function), [numeric functions](https://learn.microsoft.com/en-us/sql/odbc/reference/appendixes/numeric-functions), [string functions](https://learn.microsoft.com/en-us/sql/odbc/reference/appendixes/string-functions), [date/time functions](https://learn.microsoft.com/en-us/sql/odbc/reference/appendixes/time-date-and-interval-functions) and [system functions](https://learn.microsoft.com/en-us/sql/odbc/reference/appendixes/system-functions).

These results replace the impression of compliance the original suite's zero failures could give. The new cases were not disabled and their expectations were not relaxed to fit the driver. The driver code fix is identified by these reproducible regressions and was not mixed with the test change.

## Evidence prepared for publication

The result links point to text copies kept in [audit/2026-12-20](evidence-index.md), so they can be reviewed from GitHub. Databases and binaries stay local. The publishable runner [tests/run_isolated_audit.py](../../../../tests/run_isolated_audit.py) creates another database and a temporary DSN with a valid name, and cleans up only that DSN. It was validated from scratch on a second database: 490 cases, 309 passed, 158 skipped and 23 failed, CTest code 8. The run matches the previous results.

The earlier statements about nothing having been published describe the analysis phase. The [publication record](github.md) keeps the links to later issues and PRs.
