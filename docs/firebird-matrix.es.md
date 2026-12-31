[English](firebird-matrix.md) | **Español**

# Matriz de compatibilidad del driver ODBC

Resultados de [la CI](https://github.com/jabrugger/firebird-odbc-driver/actions/workflows/build-and-test.yml) con el código de 4.0.0-rc1 y la última versión de cada rama mayor de Firebird. Las mismas pruebas corren en cada cambio.

| Sistema | Firebird | Motor | Pruebas | Aprobadas | Omitidas | Fallidas |
| --- | --- | --- | ---: | ---: | ---: | ---: |
| Windows x64 | [3.0.15](https://github.com/FirebirdSQL/firebird/releases/tag/v3.0.15) | embebido | 1316 | 1245 | 71 | 0 |
| Windows x64 | [4.0.8](https://github.com/FirebirdSQL/firebird/releases/tag/v4.0.8) | embebido | 1316 | 1278 | 38 | 0 |
| Windows x64 | [5.0.5](https://github.com/FirebirdSQL/firebird/releases/tag/v5.0.5) | embebido | 1316 | 1278 | 38 | 0 |
| Windows x64 | [5.0.5](https://github.com/FirebirdSQL/firebird/releases/tag/v5.0.5) | TCP | 1316 | 1291 | 25 | 0 |
| Windows x86 | [5.0.5](https://github.com/FirebirdSQL/firebird/releases/tag/v5.0.5) | embebido | 1316 | 1278 | 38 | 0 |
| Windows ARM64 | rama 5.0 | embebido | 1316 | 1272 | 44 | 0 |
| Linux x64 | [3.0.15](https://github.com/FirebirdSQL/firebird/releases/tag/v3.0.15) | embebido | 1309 | 1253 | 56 | 0 |
| Linux x64 | [3.0.15](https://github.com/FirebirdSQL/firebird/releases/tag/v3.0.15) | TCP | 1309 | 1266 | 43 | 0 |
| Linux x64 | [4.0.8](https://github.com/FirebirdSQL/firebird/releases/tag/v4.0.8) | embebido | 1309 | 1291 | 18 | 0 |
| Linux x64 | [5.0.5](https://github.com/FirebirdSQL/firebird/releases/tag/v5.0.5) | embebido | 1309 | 1291 | 18 | 0 |
| Linux x64 | [5.0.5](https://github.com/FirebirdSQL/firebird/releases/tag/v5.0.5) | TCP | 1309 | 1304 | 5 | 0 |
| Linux ARM64 | [5.0.5](https://github.com/FirebirdSQL/firebird/releases/tag/v5.0.5) | embebido | 1309 | 1291 | 18 | 0 |

Son los resultados con UTF8. Los mismos trabajos repiten casi todas las pruebas sobre bases con WIN1252, ISO8859_1 y NONE, y 220 de ellas sobre una más: 0 fallidas.

Las pruebas también corren en Linux x64 con AddressSanitizer, UndefinedBehaviorSanitizer y Valgrind, y las de varios hilos con ThreadSanitizer, sin errores.

## Pruebas omitidas

- **Motor embebido** (14): 13 necesitan un servidor en la red y una, un servidor que controle las contraseñas. Las filas con TCP las ejecutan y omiten una que necesita el motor embebido.
- **Firebird 3** (38 en Linux; en Windows, 33 más que con las otras versiones): usan tipos o funciones que existen desde Firebird 4.
- **Windows** (24): la mayoría reinicia una conexión del pool como lo hace unixODBC. El administrador de drivers de Windows no deja que un programa lo pida; otras pruebas revisan su propio pool.
- **Linux** (4): tres revisan rutas de Windows y una depende de cómo funciona unixODBC.
- **Windows ARM64** (6 más): cinco necesitan transacciones distribuidas (MSDTC), que ese sistema no ofrece a las pruebas en la CI, y una, una biblioteca de ejemplo que su compilación de Firebird no trae.

## Sin cubrir

- Firebird no tiene una versión oficial para Windows ARM64. Las pruebas usan una compilación de su rama 5.0.
- macOS (Apple silicon) tiene su propio trabajo en la CI con Firebird 5.0.5, pero su máquina muchas veces no está disponible. La última vez que corrió, pasaron todas sus pruebas.
- Firebird 6 queda afuera hasta que tenga una versión candidata.
