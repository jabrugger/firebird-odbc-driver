[English](triage.md) | **Español**

# Clasificación de issues, 2026-12-22

Alcance: los 40 issues abiertos del fork, contrastados con el commit 9fb4a6c. El #63 es el de seguimiento y queda abierto.

| Resultado | Issues |
|---|---|
| Cerrados con evidencia | [#14](https://github.com/jabrugger/firebird-odbc-driver/issues/14), [#43](https://github.com/jabrugger/firebird-odbc-driver/issues/43) |
| Bloquean la v4.0.0-rc1 (`rc1-blocker`) | [#5](https://github.com/jabrugger/firebird-odbc-driver/issues/5), [#7](https://github.com/jabrugger/firebird-odbc-driver/issues/7), [#12](https://github.com/jabrugger/firebird-odbc-driver/issues/12), [#39](https://github.com/jabrugger/firebird-odbc-driver/issues/39), [#40](https://github.com/jabrugger/firebird-odbc-driver/issues/40) |
| No bloquean (`known-limitation`) | [#3](https://github.com/jabrugger/firebird-odbc-driver/issues/3), [#6](https://github.com/jabrugger/firebird-odbc-driver/issues/6), [#17](https://github.com/jabrugger/firebird-odbc-driver/issues/17), [#45](https://github.com/jabrugger/firebird-odbc-driver/issues/45) |
| Sin verificar todavía (`needs-verification`) | [#9](https://github.com/jabrugger/firebird-odbc-driver/issues/9), [#10](https://github.com/jabrugger/firebird-odbc-driver/issues/10), [#11](https://github.com/jabrugger/firebird-odbc-driver/issues/11), [#13](https://github.com/jabrugger/firebird-odbc-driver/issues/13), [#16](https://github.com/jabrugger/firebird-odbc-driver/issues/16), [#18](https://github.com/jabrugger/firebird-odbc-driver/issues/18), [#19](https://github.com/jabrugger/firebird-odbc-driver/issues/19), [#20](https://github.com/jabrugger/firebird-odbc-driver/issues/20), [#22](https://github.com/jabrugger/firebird-odbc-driver/issues/22), [#23](https://github.com/jabrugger/firebird-odbc-driver/issues/23), [#24](https://github.com/jabrugger/firebird-odbc-driver/issues/24), [#25](https://github.com/jabrugger/firebird-odbc-driver/issues/25), [#26](https://github.com/jabrugger/firebird-odbc-driver/issues/26), [#27](https://github.com/jabrugger/firebird-odbc-driver/issues/27), [#28](https://github.com/jabrugger/firebird-odbc-driver/issues/28), [#29](https://github.com/jabrugger/firebird-odbc-driver/issues/29), [#30](https://github.com/jabrugger/firebird-odbc-driver/issues/30), [#31](https://github.com/jabrugger/firebird-odbc-driver/issues/31), [#32](https://github.com/jabrugger/firebird-odbc-driver/issues/32), [#33](https://github.com/jabrugger/firebird-odbc-driver/issues/33), [#34](https://github.com/jabrugger/firebird-odbc-driver/issues/34), [#35](https://github.com/jabrugger/firebird-odbc-driver/issues/35), [#37](https://github.com/jabrugger/firebird-odbc-driver/issues/37), [#38](https://github.com/jabrugger/firebird-odbc-driver/issues/38), [#41](https://github.com/jabrugger/firebird-odbc-driver/issues/41), [#42](https://github.com/jabrugger/firebird-odbc-driver/issues/42), [#51](https://github.com/jabrugger/firebird-odbc-driver/issues/51), [#52](https://github.com/jabrugger/firebird-odbc-driver/issues/52) |

## Bloqueantes

| Issue | Qué falta |
|---|---|
| #5 | float/double a SQL_C_WCHAR desborda el buffer en Linux y no informa el truncamiento. |
| #7 | Las conversiones de fecha, hora y texto escriben wchar_t en buffers SQLWCHAR en Linux. |
| #12 | Un descriptor propiedad de la aplicación se destruye junto con la sentencia y se libera dos veces. |
| #39 | La conversión de texto a número acepta texto inválido: 12abc queda en 12. |
| #40 | El enlace por columnas con desplazamiento de filas sobrescribe la primera fila. |

## Método y límites

DeepSeek Flash contrastó cada issue con el código. Los cerrados, los bloqueantes y las limitaciones conocidas se revisaron después a mano, leyendo el código; los bloqueantes no se reprodujeron con una prueba. Los `needs-verification` no se revisaron a mano: alguno puede ser bloqueante, sobre todo los de buffers y BLOB (#13, #16, #18, #19) y los de hilos (#33, #34).
