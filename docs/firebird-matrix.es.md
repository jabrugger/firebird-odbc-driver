[English](firebird-matrix.md) | **Español**

# Matriz de compatibilidad del driver ODBC

Resultados de [esta ejecución de la CI](https://github.com/jabrugger/firebird-odbc-driver/actions/runs/51657744504) con el código de 4.0.0-rc1. Las mismas pruebas corren en cada cambio.

| Sistema | Firebird | Pruebas | Aprobadas | Omitidas | Fallidas |
| --- | --- | ---: | ---: | ---: | ---: |
| Windows x64 | [3.0.14](https://github.com/FirebirdSQL/firebird/releases/tag/v3.0.14) | 911 | 892 | 19 | 0 |
| Windows x64 | [4.0.7](https://github.com/FirebirdSQL/firebird/releases/tag/v4.0.7) | 911 | 908 | 3 | 0 |
| Windows x64 | [5.0.4](https://github.com/FirebirdSQL/firebird/releases/tag/v5.0.4) | 911 | 908 | 3 | 0 |
| Windows x86 | [5.0.4](https://github.com/FirebirdSQL/firebird/releases/tag/v5.0.4) | 911 | 908 | 3 | 0 |
| Linux x64 | [5.0.4](https://github.com/FirebirdSQL/firebird/releases/tag/v5.0.4) | 901 | 893 | 8 | 0 |
| Linux ARM64 | [5.0.4](https://github.com/FirebirdSQL/firebird/releases/tag/v5.0.4) | 901 | 893 | 8 | 0 |

Un grupo de 197 de estas pruebas corre dos veces más, sobre una base con juego de caracteres ISO8859_1: 0 fallidas en todos los sistemas.

Las pruebas también corren en Linux x64 con AddressSanitizer, UndefinedBehaviorSanitizer y Valgrind, sin errores.

## Pruebas omitidas

- **Firebird 3** (16): usan tipos o funciones que existen desde Firebird 4.
- **Todos los sistemas** (3 en Windows, 2 en Linux): dos necesitan un servidor que controle las contraseñas, y una necesita una carpeta para una base nueva. [`run_isolated_audit.py`](../tests/README.es.md#ejecutar-las-pruebas) las ejecuta con `--auth-zip`.
- **Linux** (6): tres revisan rutas de Windows y tres dependen de cómo funciona unixODBC.

## Sin cubrir

- Windows ARM64 solo se compila: Firebird no tiene una versión oficial para ese sistema.
- En Linux solo se prueba Firebird 5.
- La CI usa el motor embebido. En Windows el driver también se probó contra un servidor 5.0.4 por red.
- Firebird 6 queda afuera hasta que tenga una versión candidata.
