[English](second-pass.md) | **Español**

# Segunda pasada de clasificación, 2026-12-22

Alcance: los 32 issues que quedaron sin verificar en la [primera pasada](triage.es.md), sobre 4ee928a, Windows x64, Firebird 5.0.4. No se modificó código.

| Resultado | Issues |
|---|---|
| Bloquean la v4.0.0-rc1 (`rc1-blocker`) | [#12](https://github.com/jabrugger/firebird-odbc-driver/issues/12), [#16](https://github.com/jabrugger/firebird-odbc-driver/issues/16), [#23](https://github.com/jabrugger/firebird-odbc-driver/issues/23), [#27](https://github.com/jabrugger/firebird-odbc-driver/issues/27), [#39](https://github.com/jabrugger/firebird-odbc-driver/issues/39) |
| No bloquean (`known-limitation`) | [#9](https://github.com/jabrugger/firebird-odbc-driver/issues/9), [#11](https://github.com/jabrugger/firebird-odbc-driver/issues/11), [#13](https://github.com/jabrugger/firebird-odbc-driver/issues/13), [#18](https://github.com/jabrugger/firebird-odbc-driver/issues/18), [#19](https://github.com/jabrugger/firebird-odbc-driver/issues/19), [#20](https://github.com/jabrugger/firebird-odbc-driver/issues/20), [#22](https://github.com/jabrugger/firebird-odbc-driver/issues/22), [#24](https://github.com/jabrugger/firebird-odbc-driver/issues/24), [#25](https://github.com/jabrugger/firebird-odbc-driver/issues/25), [#26](https://github.com/jabrugger/firebird-odbc-driver/issues/26), [#30](https://github.com/jabrugger/firebird-odbc-driver/issues/30), [#31](https://github.com/jabrugger/firebird-odbc-driver/issues/31), [#32](https://github.com/jabrugger/firebird-odbc-driver/issues/32), [#37](https://github.com/jabrugger/firebird-odbc-driver/issues/37), [#40](https://github.com/jabrugger/firebird-odbc-driver/issues/40), [#41](https://github.com/jabrugger/firebird-odbc-driver/issues/41), [#42](https://github.com/jabrugger/firebird-odbc-driver/issues/42), [#51](https://github.com/jabrugger/firebird-odbc-driver/issues/51) |
| Sin verificar todavía (`needs-verification`) | [#7](https://github.com/jabrugger/firebird-odbc-driver/issues/7), [#10](https://github.com/jabrugger/firebird-odbc-driver/issues/10), [#28](https://github.com/jabrugger/firebird-odbc-driver/issues/28), [#29](https://github.com/jabrugger/firebird-odbc-driver/issues/29), [#33](https://github.com/jabrugger/firebird-odbc-driver/issues/33), [#34](https://github.com/jabrugger/firebird-odbc-driver/issues/34), [#35](https://github.com/jabrugger/firebird-odbc-driver/issues/35), [#38](https://github.com/jabrugger/firebird-odbc-driver/issues/38), [#52](https://github.com/jabrugger/firebird-odbc-driver/issues/52) |

## Bloqueantes reproducidos

| Issue | Qué pasa |
|---|---|
| #12 | `SQL_ATTR_KEYSET_SIZE` cambia el tamaño del arreglo de filas; un solo fetch sobrescribe memoria de la aplicación. |
| #16 | Leer una columna de arreglo `CHAR(1000)[100]` termina el proceso. |
| #23 | El atributo de conexión 4000 (conexión compartida) seguido de una sentencia produce una violación de acceso. |
| #27 | Un commit que falla al activar autocommit deja llegar una excepción de C++ a la aplicación. |
| #39 | La reducción de tipos numéricos devuelve valores incorrectos con `SQL_SUCCESS` en lugar de 22003. |

## Método y límites

Los bloqueantes se reprodujeron con pruebas temporales, sin commitear: cada arreglo necesita su propia prueba de regresión. Los demás se revisaron sondeando afirmaciones puntuales, leyendo código o, en los de conformidad y endurecimiento, con una revisión de DeepSeek Flash. `known-limitation` significa que en lo revisado no se encontró un cierre abrupto ni un cambio silencioso de datos, no que el issue esté resuelto. Los no verificados necesitan Linux, el diálogo de configuración, la API de servicios o MSDTC, o no se sondearon.
