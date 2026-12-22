[English](README.md) | **Español**

# Registro de auditorías

Una entrada por pasada, la más nueva primero. Los informes detallados están en `reports/`; los resultados, logs y scripts en `evidence/`, ambos por fecha.

| Fecha | Pasada | Resultado | Detalle |
|---|---|---|---|
| 2026-12-21 | CI y sanitizadores en Linux, commit f6c6e4a | Windows x64: 543 aprobados y 7 omitidos en Firebird 3.0.14, 550 aprobados en 4.0.7 y 5.0.4. Los sanitizadores en Linux siguen fallando: el detector de fugas se cae al terminar pruebas que pasaron. | [Corridas de CI](https://github.com/jabrugger/firebird-odbc-driver/actions) |
| 2026-12-20 | Auditoría de código del driver | Defectos de memoria, corrupción de datos y cumplimiento ODBC; 309 aprobados, 158 omitidos y 23 fallos en Firebird 3.0.10 antes de corregir. El seguimiento llega a 550 aprobados. | [Informe](reports/2026-12-20/audit.es.md) · [Evidencia](reports/2026-12-20/evidence-index.es.md) |
| 2026-12-20 | Revisión de reportes de la comunidad | Hallazgos de listas de correo y reportes públicos. | [Informe](reports/2026-12-20/community.es.md) |
| 2026-12-20 | Índice de issues de GitHub | 10 issues creados y 16 actualizados. | [Informe](reports/2026-12-20/github.es.md) |
