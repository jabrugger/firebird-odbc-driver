[English](github.md) | **Español**

# Publicación de la auditoría en GitHub

Fecha: 20/12/2026. Repositorio: [jabrugger/firebird-odbc-driver](https://github.com/jabrugger/firebird-odbc-driver).

- [PR borrador #53](https://github.com/jabrugger/firebird-odbc-driver/pull/53), rama `codex/odbc-audit-2026-12-20`.
- [Plan de corrección y adopción #63](https://github.com/jabrugger/firebird-odbc-driver/issues/63).
- Commit de evidencia y tests: [67f8da3](https://github.com/jabrugger/firebird-odbc-driver/commit/67f8da3c1d8731b8e66782d2052f362841fb36c6).
- Se crearon **10 issues** y se actualizaron **16 existentes**, manteniendo abiertos los defectos pendientes.
- No se fusionó código en master ni se modificaron issues/PRs de FirebirdSQL. No se adoptó ningún PR comunitario.

## Issues nuevos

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

Los cuatro reportes #54–#57 son reproducciones locales de contratos escalares. #58–#62 separan escenarios de entrada, GUID, savepoints y lock timeout, con referencias upstream y el nivel de validación indicado. #63 centraliza prioridades, dependencias y tareas de interoperabilidad que todavía necesitan reproducción.

## Issues actualizados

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

Las actualizaciones agregan evidencia local, rutas concretas pendientes y vínculos a los PRs comunitarios. También corrigen los falsos positivos del informe anterior: escritura de SQLULEN en SQLGetStmtAttr, SQL_NO_DATA en DML sin filas, filtro SQL_ALL_TYPES, nombres de tipos repetidos y lista vaciada con count obsoleto.

## Estado verificable

La suite original dio **222 aprobados / 166 omitidos / 0 fallos**. La corregida dio **309 aprobados / 158 omitidos / 23 fallos**, sobre 490 casos y la misma DLL. El runner publicable repitió ese resultado desde otra base nueva y devolvió CTest 8, limpiando su DSN temporal.

Los fallos no están resueltos: se publican como regresiones activas. El PR queda en borrador y no debe confundirse con una entrega validada para producción. Los 158 skips siguen siendo límites de cobertura explícitos.

Los informes, manifiestos y evidencia textual están versionados. Las bases FDB y los binarios permanecen fuera de Git. El archivo local preexistente AUDIT_REPORT.md no se incluyó en el commit; su contenido fue contrastado y corregido en la nueva auditoría.

Ver [auditoría](audit.es.md), [revisión comunitaria](community.es.md), [evidencia](evidence-index.md) y [registro estructurado](../../evidence/2026-12-20/data/github.json).
