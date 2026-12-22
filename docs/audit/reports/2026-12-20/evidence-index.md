**English** | [Español](evidence-index.es.md)

# Audit evidence, 2026-12-20

Text evidence for the [audit](audit.es.md) and
[community review](community.es.md). No database, DLL, external
server credential or generated build tree is included.

The original suite passed 222 cases and skipped 166. The corrected suite passed
309, skipped 158 and failed 23 cases representing six ODBC contract defects,
using the same Release DLL and an isolated Firebird 3.0.10 UTF8 embedded database.

## Reproduce on Windows

Build the driver and tests, then run:

```powershell
python tests/run_isolated_audit.py `
  --firebird-home 'C:\Program Files\Firebird\Firebird_3_0' `
  --build-dir build-audit `
  --ctest 'C:\path\to\ctest.exe'
```

The runner creates a fresh database under the build directory and a temporary
per-user DSN pointing to the built DLL. It does not replace an existing DSN or
installed driver or stop a Firebird service. The DSN is removed on exit; the
database, JUnit, log and summary remain in a unique audit-runs directory. The
embedded-only sample password is not a credential for an external server.
CTest returns 8 while the active regressions fail. The runner was validated on
a second fresh database and reproduced the same 309/158/23 result.

`ctest-corrected-final.*` retains the corrected suite. `ctest-utf8.*` and
`gtest-utf8.*` retain the baseline. `skip-reasons.json` explains the original
166 skips. `initial-no-connection-*` records the earlier run without a database,
which is not integration validation. `runner-validation.json` records the
independent fresh-database validation of the published runner.

`audit_smoke.py --driver C:\path\to\FirebirdODBC.dll` checks attributes without
connecting. `probe.py --build-dir build-audit --database C:\path\to\audit.fdb
--dsn <name>` checks an existing audit DSN. Use --firebird-home to select the
client and AUDIT_DIRECT_DRIVER=1 to bypass the Driver Manager. The archived
probe results distinguish direct ANSI and Unicode character counts.

The root JSON manifests preserve SHA256, test names and community PR head/check
revisions. Dated files are historical snapshots, not current upstream CI status.
