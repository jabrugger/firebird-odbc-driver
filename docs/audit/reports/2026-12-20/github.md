**English** | [Español](github.es.md)

# Publishing the audit on GitHub

Date: 2026-12-20. Repository: [jabrugger/firebird-odbc-driver](https://github.com/jabrugger/firebird-odbc-driver).

- [Draft PR #53](https://github.com/jabrugger/firebird-odbc-driver/pull/53), branch `codex/odbc-audit-2026-12-20`.
- [Remediation and adoption plan #63](https://github.com/jabrugger/firebird-odbc-driver/issues/63).
- Evidence and tests commit: [67f8da3](https://github.com/jabrugger/firebird-odbc-driver/commit/67f8da3c1d8731b8e66782d2052f362841fb36c6).
- **10 issues** were created and **16 existing ones** updated, keeping unresolved defects open.
- No code was merged into master and no FirebirdSQL issues or PRs were modified. No community PR was adopted.

## New issues

- [#54](https://github.com/jabrugger/firebird-odbc-driver/issues/54): [ODBC][Medium] Advertised LOG escape fails instead of computing the natural logarithm
- [#55](https://github.com/jabrugger/firebird-odbc-driver/issues/55): [ODBC][Medium] Advertised LENGTH escape generates invalid SQL; cover blanks, empty and NULL strings
- [#56](https://github.com/jabrugger/firebird-odbc-driver/issues/56): [ODBC][Medium] DAYOFYEAR escape is zero-based instead of the required 1–366 range
- [#57](https://github.com/jabrugger/firebird-odbc-driver/issues/57): [ODBC][Medium] SQL_FN_SYS_DBNAME is advertised but the standard DATABASE() escape fails
- [#58](https://github.com/jabrugger/firebird-odbc-driver/issues/58): [ODBC][High] Track upstream #300: character-typed NULL poisons later numeric parameter rebinds
- [#59](https://github.com/jabrugger/firebird-odbc-driver/issues/59): [ODBC][High] Validate repeated numeric/date/time binds to text parameters before adopting upstream #292
- [#60](https://github.com/jabrugger/firebird-odbc-driver/issues/60): [ODBC][High] Track upstream #295: SQL_C_GUID input binding sends incorrect text/binary payloads
- [#61](https://github.com/jabrugger/firebird-odbc-driver/issues/61): [ODBC][High] ROLLBACK TO is intercepted as a full rollback; add transactional savepoint regressions
- [#62](https://github.com/jabrugger/firebird-odbc-driver/issues/62): [ODBC][Medium] LOCKTIMEOUT is gated on Firebird major version 2 although this driver requires 3+
- [#63](https://github.com/jabrugger/firebird-odbc-driver/issues/63): [Audit] Track ODBC remediation, test coverage and community PR adoption

The four reports #54–#57 are local reproductions of scalar contracts. #58–#62 separate input, GUID, savepoint and lock timeout scenarios, with upstream references and the stated validation level. #63 centralizes priorities, dependencies and interoperability tasks that still need reproduction.

## Updated issues

- [#7](https://github.com/jabrugger/firebird-odbc-driver/issues/7): [Security][Critical] Unicode/W layer: SQLWCHAR/wchar_t corruption, SQL_NTS negative indexing, and disabled ASan
- [#9](https://github.com/jabrugger/firebird-odbc-driver/issues/9): [ODBC][High] Descriptor APIs: negative/OOB indices, incomplete SQLCopyDesc, SQL_DESC_COUNT inconsistency, and 64-bit field truncation
- [#11](https://github.com/jabrugger/firebird-odbc-driver/issues/11): [ODBC][High] SQLGetConnectAttr overwrites caller length pointer; connection attributes lack validation and exception safety
- [#12](https://github.com/jabrugger/firebird-odbc-driver/issues/12): [ODBC][High] Environment and statement attributes are non-compliant (ODBC version, envShare crash, APP_*_DESC, sizes)
- [#24](https://github.com/jabrugger/firebird-odbc-driver/issues/24): [ODBC][High] Binding/fetch/execute APIs lack validations and state checks; SQLSetPos silently succeeds on UPDATE/DELETE
- [#25](https://github.com/jabrugger/firebird-odbc-driver/issues/25): [ODBC][Medium] SQLGetFunctions / SQLGetInfo advertise unsupported capabilities and have OOB/null/format issues
- [#31](https://github.com/jabrugger/firebird-odbc-driver/issues/31): [Quality][Medium] Compiler warnings/hardening disabled and CRT/architecture flags risky
- [#32](https://github.com/jabrugger/firebird-odbc-driver/issues/32): [Tests/CI][High] Skipped regressions and disabled ASan hide ODBC contract failures
- [#34](https://github.com/jabrugger/firebird-odbc-driver/issues/34): [Quality][High] Thread-safety: inconsistent locks, deadlock in SafeConnectThread, unsafe globals and setlocale in DllMain
- [#35](https://github.com/jabrugger/firebird-odbc-driver/issues/35): [Quality][Medium] IscResultSet/Sqlda/IscOdbcStatement memory safety and leak bugs
- [#38](https://github.com/jabrugger/firebird-odbc-driver/issues/38): [ODBC][High] 64-bit pointer/length truncation and incorrect ODBC version/handle metadata in SQLGetInfo/SQLColAttribute/SQLGetConnectAttr
- [#39](https://github.com/jabrugger/firebird-odbc-driver/issues/39): [ODBC][High] Data conversion semantics: SQLGetData turns errors into warnings, ignores SQL_ARD_TYPE, and misses range/truncation SQLSTATEs
- [#40](https://github.com/jabrugger/firebird-odbc-driver/issues/40): [ODBC][High] Cursor/rowset capabilities advertised but incomplete; SQLSetPos/row status/bulk semantics unsafe
- [#42](https://github.com/jabrugger/firebird-odbc-driver/issues/42): [ODBC][Medium] SQLGetInfo/InfoItems correctness, pre-connect info, TypeInfo global mutation, and SQLGetInfoW string coverage
- [#46](https://github.com/jabrugger/firebird-odbc-driver/issues/46): [Quality][Medium] Parameters/ParametersEvents::clear() does not reset count, causing stale iteration and null dereference
- [#48](https://github.com/jabrugger/firebird-odbc-driver/issues/48): [ODBC][Medium] SQLGetTypeInfo mutates global type metadata and returns unsorted rows

The updates add local evidence, specific pending paths and links to the community PRs. They also correct the false positives of the earlier report: the SQLULEN write in SQLGetStmtAttr, SQL_NO_DATA on DML with no rows, the SQL_ALL_TYPES filter, repeated type names, and the emptied list with a stale count.

## Verifiable state

The original suite gave **222 passed / 166 skipped / 0 failed**. The corrected one gave **309 passed / 158 skipped / 23 failed**, over 490 cases and the same DLL. The publishable runner repeated that result from another new database, returned CTest 8 and removed its temporary DSN.

The failures are not fixed: they are published as active regressions. The PR stays as a draft and must not be mistaken for a delivery validated for production. The 158 skips remain explicit coverage limits.

Reports, manifests and text evidence are versioned. FDB databases and binaries stay out of Git. The pre-existing local file AUDIT_REPORT.md was not included in the commit; its content was checked and corrected in the new audit.

See the [audit](audit.md), [community review](community.md), [evidence](evidence-index.md) and [structured record](../../evidence/2026-12-20/data/github.json).
