[English](README.md) | **Español**

# Registro de auditorías

Una entrada por pasada, la más nueva primero. Los informes detallados están en `reports/`; los resultados, logs y scripts en `evidence/`, ambos por fecha.

| Fecha | Pasada | Resultado | Detalle |
|---|---|---|---|
| 2026-12-22 | Correcciones del segundo grupo de bloqueantes de la rc1 (#12, #16, #23, #27, #39) | Reproducidos con pruebas y después corregidos. Windows x64: 671 aprobados en Firebird 3.0.14, 678 en 4.0.7 y 5.0.4. Revisado por DeepSeek. | `tests/test_rc1_blockers_2.cpp` |
| 2026-12-22 | Segunda pasada sobre los 32 issues sin verificar | Cinco bloqueantes de la rc1 reproducidos (#12, #16, #23, #27, #39); 18 limitaciones conocidas; 9 sin verificar. Sin cambios de código. | [informe](reports/2026-12-22/second-pass.es.md) |
| 2026-12-22 | Correcciones de los cinco bloqueantes de la rc1 (#5, #7, #12, #39, #40) | Reproducidos con pruebas y después corregidos. Windows x64: 659 aprobados en Firebird 3.0.14, 666 en 4.0.7 y 5.0.4. Revisado por DeepSeek. | `tests/test_rc1_blockers.cpp` |
| 2026-12-22 | Clasificación de los 40 issues abiertos | 2 cerrados, 5 bloquean la v4.0.0-rc1, 4 limitaciones conocidas, 28 sin verificar. | [Informe](reports/2026-12-22/triage.es.md) |
| 2026-12-22 | Límites del parser de SQL nativo | Seis errores de memoria corregidos: lectura más allá de una entrada sin terminador, expansión de TINYINT, nombres de procedimiento largos o vacíos, espacios alrededor de CALL, un punto inicial y bytes no ASCII. Windows x64: 643 aprobados en Firebird 3.0.14, 650 en 4.0.7 y 5.0.4. Revisado por DeepSeek. | `tests/test_escape_sequences.cpp` |
| 2026-12-22 | Correcciones en salida de GUID y conversiones, buffers de contraseña, cierre, SQLSetPos, LOCKTIMEOUT y carga de la biblioteca cliente | CI en verde en master (1954738). Se dejó de probar el snapshot de Firebird 6. | [PR #74](https://github.com/jabrugger/firebird-odbc-driver/pull/74) a [#86](https://github.com/jabrugger/firebird-odbc-driver/pull/86) |
| 2026-12-22 | CI, instalador InnoSetup y documentación | Corregidas las fallas de Linux y sanitizadores de la pasada anterior; pasan las pruebas de actualización del instalador. | [PR #71](https://github.com/jabrugger/firebird-odbc-driver/pull/71), [#72](https://github.com/jabrugger/firebird-odbc-driver/pull/72), [#73](https://github.com/jabrugger/firebird-odbc-driver/pull/73) |
| 2026-12-21 | CI y sanitizadores en Linux, commit f6c6e4a | Windows x64: 543 aprobados y 7 omitidos en Firebird 3.0.14, 550 aprobados en 4.0.7 y 5.0.4. Los sanitizadores en Linux siguen fallando: el detector de fugas se cae al terminar pruebas que pasaron. | [Corridas de CI](https://github.com/jabrugger/firebird-odbc-driver/actions) |
| 2026-12-20 | Auditoría de código del driver | Defectos de memoria, corrupción de datos y cumplimiento ODBC; 309 aprobados, 158 omitidos y 23 fallos en Firebird 3.0.10 antes de corregir. El seguimiento llega a 550 aprobados. | [Informe](reports/2026-12-20/audit.es.md) · [Evidencia](reports/2026-12-20/evidence-index.es.md) |
| 2026-12-20 | Revisión de reportes de la comunidad | Hallazgos de listas de correo y reportes públicos. | [Informe](reports/2026-12-20/community.es.md) |
| 2026-12-20 | Índice de issues de GitHub | 10 issues creados y 16 actualizados. | [Informe](reports/2026-12-20/github.es.md) |
