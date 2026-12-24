**English** | [Español](firebird-matrix.es.md)

# Firebird ODBC compatibility matrix

Results of [this CI run](https://github.com/jabrugger/firebird-odbc-driver/actions/runs/51646790427) of the code of 4.0.0-rc1. The same tests run on every change.

| System | Firebird | Tests | Passed | Skipped | Failed |
| --- | --- | ---: | ---: | ---: | ---: |
| Windows x64 | [3.0.14](https://github.com/FirebirdSQL/firebird/releases/tag/v3.0.14) | 869 | 850 | 19 | 0 |
| Windows x64 | [4.0.7](https://github.com/FirebirdSQL/firebird/releases/tag/v4.0.7) | 869 | 866 | 3 | 0 |
| Windows x64 | [5.0.4](https://github.com/FirebirdSQL/firebird/releases/tag/v5.0.4) | 869 | 866 | 3 | 0 |
| Windows x86 | [5.0.4](https://github.com/FirebirdSQL/firebird/releases/tag/v5.0.4) | 869 | 866 | 3 | 0 |
| Linux x64 | [5.0.4](https://github.com/FirebirdSQL/firebird/releases/tag/v5.0.4) | 857 | 849 | 8 | 0 |
| Linux ARM64 | [5.0.4](https://github.com/FirebirdSQL/firebird/releases/tag/v5.0.4) | 857 | 849 | 8 | 0 |

A group of 197 of these tests runs twice more, on a database with an ISO8859_1 character set: 0 failed on every system.

The tests also run on Linux x64 with AddressSanitizer, UndefinedBehaviorSanitizer and Valgrind, with no errors.

## Skipped tests

- **Firebird 3** (16): they use types or functions that exist since Firebird 4.
- **Every system** (3 on Windows, 2 on Linux): two need a server that checks passwords, and one needs a folder for a new database. [`run_isolated_audit.py`](../tests/README.md#running-the-tests) runs them with `--auth-zip`.
- **Linux** (6): three check paths of Windows, and three depend on how unixODBC works.

## Not covered

- Windows ARM64 is only built: Firebird has no official version for it.
- On Linux, only Firebird 5 is tested.
- The CI uses the embedded engine. On Windows, the driver was also tested against a 5.0.4 server over the network.
- Firebird 6 is left out until it has a release candidate.
