**English** | [Español](README.es.md)

# Audit log

One entry per pass, newest first. Detailed reports are under `reports/`; raw results, logs and scripts under `evidence/`, both by date.

| Date | Pass | Result | Detail |
|---|---|---|---|
| 2026-12-22 | Fixes for the second set of rc1 blockers (#12, #16, #23, #27, #39) | Reproduced with tests first, then fixed. Windows x64: 671 passed on Firebird 3.0.14, 678 on 4.0.7 and 5.0.4. Reviewed by DeepSeek. | `tests/test_rc1_blockers_2.cpp` |
| 2026-12-22 | Second triage pass over the 32 unverified issues | Five rc1 blockers reproduced (#12, #16, #23, #27, #39); 18 known limitations; 9 still unverified. No code changes. | [report](reports/2026-12-22/second-pass.md) |
| 2026-12-22 | Fixes for the five rc1 blockers (#5, #7, #12, #39, #40) | Reproduced with tests first, then fixed. Windows x64: 659 passed on Firebird 3.0.14, 666 on 4.0.7 and 5.0.4. Reviewed by DeepSeek. | `tests/test_rc1_blockers.cpp` |
| 2026-12-22 | Triage of the 40 open issues | 2 closed, 5 block v4.0.0-rc1, 4 known limitations, 28 still to verify. | [Report](reports/2026-12-22/triage.md) |
| 2026-12-22 | Bounds of the native SQL parser | Six memory errors fixed: reads past unterminated input, TINYINT expansion, long or empty procedure names, spaces around CALL, a leading dot, and non-ASCII bytes. Windows x64: 643 passed on Firebird 3.0.14, 650 on 4.0.7 and 5.0.4. Reviewed by DeepSeek. | `tests/test_escape_sequences.cpp` |
| 2026-12-22 | Fixes for GUID and conversion output, password buffers, teardown, SQLSetPos, LOCKTIMEOUT and client library loading | CI green on master (1954738). Firebird 6 snapshot no longer tested. | [PR #74](https://github.com/jabrugger/firebird-odbc-driver/pull/74) to [#86](https://github.com/jabrugger/firebird-odbc-driver/pull/86) |
| 2026-12-22 | CI, Inno Setup installer and documentation | Linux and sanitizer failures of the previous pass fixed; installer upgrade tests pass. | [PR #71](https://github.com/jabrugger/firebird-odbc-driver/pull/71), [#72](https://github.com/jabrugger/firebird-odbc-driver/pull/72), [#73](https://github.com/jabrugger/firebird-odbc-driver/pull/73) |
| 2026-12-21 | CI and Linux sanitizers, commit f6c6e4a | Windows x64: 543 passed and 7 skipped on Firebird 3.0.14, 550 passed on 4.0.7 and 5.0.4. Linux sanitizers still failing: the leak checker crashes at exit after passing tests. | [CI runs](https://github.com/jabrugger/firebird-odbc-driver/actions) |
| 2026-12-20 | Code audit of the driver | Memory, data-corruption and ODBC conformance defects; 309 passed, 158 skipped, 23 failed on Firebird 3.0.10 before fixes. Fix follow-ups reach 550 passed. | [Report](reports/2026-12-20/audit.md) · [Evidence](reports/2026-12-20/evidence-index.md) |
| 2026-12-20 | Community reports review | Findings from mailing lists and public reports. | [Report](reports/2026-12-20/community.md) |
| 2026-12-20 | GitHub issues index | 10 issues created and 16 updated. | [Report](reports/2026-12-20/github.md) |
