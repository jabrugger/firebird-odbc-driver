**English** | [Español](README.es.md)

# Audit log

One entry per pass, newest first. Detailed reports are under `reports/`; raw results, logs and scripts under `evidence/`, both by date.

| Date | Pass | Result | Detail |
|---|---|---|---|
| 2026-12-21 | CI and Linux sanitizers, commit f6c6e4a | Windows x64: 543 passed and 7 skipped on Firebird 3.0.14, 550 passed on 4.0.7 and 5.0.4. Linux sanitizers still failing: the leak checker crashes at exit after passing tests. | [CI runs](https://github.com/jabrugger/firebird-odbc-driver/actions) |
| 2026-12-20 | Code audit of the driver | Memory, data-corruption and ODBC conformance defects; 309 passed, 158 skipped, 23 failed on Firebird 3.0.10 before fixes. Fix follow-ups reach 550 passed. | [Report](reports/2026-12-20/audit.md) · [Evidence](reports/2026-12-20/evidence-index.md) |
| 2026-12-20 | Community reports review | Findings from mailing lists and public reports. | [Report](reports/2026-12-20/community.md) |
| 2026-12-20 | GitHub issues index | 10 issues created and 16 updated. | [Report](reports/2026-12-20/github.md) |
