[English](README.md) | **Español**

# Driver ODBC de Firebird: suite de pruebas

Suite basada en Google Test para el driver ODBC de Firebird. Prueba el driver a través de la **API ODBC estándar**, mediante el Driver Manager, contra una base Firebird real.

## Requisitos

1. **Servidor Firebird**: una instancia 3.0+ en ejecución con una base de prueba
2. **Driver ODBC de Firebird**: compilado y registrado como origen de datos ODBC (o referenciado con una cadena `Driver=`)
3. **CMake** ≥ 3.14
4. **Compilador C++17** (MSVC 2022, GCC 9+, Clang 10+)
5. **Google Test**: instalado, o descargado por FetchContent de CMake

### Específico de Windows

- Para ejecuciones manuales sin el runner aislado, registrar la DLL del driver con `Invoke-Build install` o manualmente con `odbcconf`.
- Google Test se puede instalar con [vcpkg](https://vcpkg.io/): `vcpkg install gtest:x64-windows`, y pasar `-DCMAKE_TOOLCHAIN_FILE=.../vcpkg/scripts/buildsystems/vcpkg.cmake` a CMake. O compilarlo desde el código y pasar `-DCMAKE_PREFIX_PATH=<directorio-de-gtest>`.

### Específico de Linux

- Cabeceras de desarrollo de `unixODBC` (`unixodbc-dev` / `unixODBC-devel`)
- El `.so` del driver debe estar registrado en `/etc/odbcinst.ini`
- Google Test se puede instalar con el gestor de paquetes: `apt install libgtest-dev` / `dnf install gtest-devel`

## Compilar las pruebas

Para el runner aislado, compilar el proyecto raíz con BUILD_TESTING=ON. Para compilar solo las pruebas contra un driver existente, usar el proyecto independiente.

```bash
# Desde la raíz del repositorio:
cmake -B build-tests -S tests
cmake --build build-tests --config Release
```

## Ejecutar las pruebas

En Windows, un driver ya compilado y un Firebird 3+ instalado se pueden probar en
aislamiento, sin registrar el driver de forma permanente:

```powershell
python tests/run_isolated_audit.py --firebird-home 'C:\Program Files\Firebird\Firebird_3_0' --build-dir build-audit --ctest 'C:\path\to\ctest.exe'
```

El runner crea una base embebida UTF8 nueva y un DSN de usuario temporal, ejecuta
CTest con timeout por prueba y al salir elimina solamente su propio DSN.
La base, los logs, el JUnit y el resumen quedan en build-audit/audit-runs.
Propaga el código de salida de CTest, incluido el 8 cuando fallan pruebas de contrato.
Ver [la evidencia de auditoría conservada](../docs/audit/reports/2026-12-20/evidence-index.es.md).

Para la [matriz de versiones de Firebird soportadas](../docs/firebird-matrix.es.md), extraer
cada ZIP x64 oficial en su propio directorio y verificar antes el digest del release.
Conservar el archivo correspondiente en build-audit. La opción --auth-zip ejecuta
el servidor e isql desde una extracción temporal, con una base de seguridad separada,
una contraseña aleatoria de 48 caracteres y un puerto en loopback. El runner detiene ese servidor al salir.
Usar el `isql.exe` y el `fbclient.dll` de cada paquete, y la misma DLL compilada contra todos los motores.

```powershell
foreach ($version in '3.0.14', '4.0.7', '5.0.4') {
    $archive = (Get-Item "build-audit/Firebird-$version.*x64.zip").FullName
    python tests/run_isolated_audit.py --build-dir build-audit --firebird-home "build-audit/v$version" --auth-zip $archive --single-process
    if ($LASTEXITCODE) { throw "Firebird $version validation failed" }
}
```

Para el Firewall de Windows, el servidor descartable usa una ruta repetible:
`<build-dir>/audit-runs/login-fb<major>/firebird.exe`. Escucha solo en
`127.0.0.1`. Se puede crear una regla local de bloqueo de entrada para cada ruta
exacta; conservar el mismo directorio de compilación permite reutilizarlas.
El runner borra la extracción al salir y se niega a reutilizar un directorio
existente. Ejecutar de a una prueba de login por versión mayor y por directorio.

`--single-process` ejecuta GoogleTest directamente con un límite de cinco minutos y
escribe `gtest.xml` y `gtest.log`. Sin esa opción, CTest aísla cada prueba. Ambos modos
registran en `summary.json` el motor informado por isql. La suite completa verifica
ese valor por ODBC en `ServerVersionTest.EngineVersionFromSQL`. El runner
define `FIREBIRD_ODBC_TEST_DLL` para que las pruebas de exports directos carguen la DLL compilada.
Antes de aceptar una ejecución, investigar si falta el XML, hay cero pruebas aprobadas
o aparece una omisión inesperada.

Definir la variable de entorno `FIREBIRD_ODBC_CONNECTION` con una cadena de conexión ODBC válida y ejecutar con CTest:

### Windows (PowerShell)

```powershell
$env:FIREBIRD_ODBC_CONNECTION = "Driver={Firebird ODBC Driver};Dbname=localhost:C:\path\to\test.fdb;Uid=SYSDBA;Pwd=masterkey;"
ctest --test-dir build-tests --output-on-failure -C Release
```

### Windows (cmd.exe)

```cmd
set FIREBIRD_ODBC_CONNECTION=Driver={Firebird ODBC Driver};Dbname=localhost:C:\path\to\test.fdb;Uid=SYSDBA;Pwd=masterkey;
ctest --test-dir build-tests --output-on-failure -C Release
```

### Linux

```bash
export FIREBIRD_ODBC_CONNECTION="Driver=Firebird;Dbname=localhost:/path/to/test.fdb;Uid=SYSDBA;Pwd=masterkey;"
ctest --test-dir build-tests --output-on-failure
```

### Ejecutar el binario de pruebas directamente

```bash
./build-tests/firebird_odbc_tests --gtest_output=xml:test-results.xml
```

## Contrato e interpretación de resultados

Las pruebas toman el contrato ODBC documentado como referencia principal para tipos,
longitudes, diagnósticos, transiciones de estado y escapes. Si el contrato deja una
ambigüedad, el driver ODBC de Microsoft para SQL Server es una referencia útil de
interoperabilidad; sus extensiones y su comportamiento propio del motor no son requisitos
para Firebird. Hay que distinguir el comportamiento del Driver Manager del comportamiento del driver.

Referencias:

- [SQLNativeSql](https://learn.microsoft.com/en-us/sql/odbc/reference/syntax/sqlnativesql-function)
- [Secuencias de escape](https://learn.microsoft.com/en-us/sql/odbc/reference/develop-app/escape-sequences-in-odbc)
- [Bits de capacidades de SQLGetInfo](https://learn.microsoft.com/en-us/sql/odbc/reference/syntax/sqlgetinfo-function)
- [Funciones escalares de cadenas](https://learn.microsoft.com/en-us/sql/odbc/reference/appendixes/string-functions)
- [Funciones escalares de fecha y hora](https://learn.microsoft.com/en-us/sql/odbc/reference/appendixes/time-date-and-interval-functions)
- [Funciones escalares numéricas](https://learn.microsoft.com/en-us/sql/odbc/reference/appendixes/numeric-functions)

Las pruebas de escapes escalares ejercitan SQLExecDirect y SQLPrepare/SQLExecute como
casos independientes, comparan los valores con expresiones nativas de referencia, verifican
longitudes e indicadores de NULL y agotan el result set. Las muestras cubren cada bit de
función escalar anunciado en InfoItems.h, con casos extra para escapes anidados, cadenas
vacías o NULL, espacios finales y límites de años bisiestos. No es una prueba exhaustiva de
todas las combinaciones de argumentos ni de todas las funciones opcionales de ODBC. Una función
opcional se omite solo si falta su bit en SQLGetInfo; una función anunciada que falla hace fallar la prueba.

SQLNativeSql y SQLNativeSqlW se prueban con SQL_NTS, con entradas de longitud explícita sin
terminador y con longitudes pares e impares. El SQL devuelto se ejecuta con
SQL_ATTR_NOSCAN=SQL_NOSCAN_ON para que una segunda traducción no oculte una primera incompleta.
Se verifica que la entrada se preserve y que longitud y terminador sean correctos, sin asumir
una forma particular del SQL nativo.

Los casos de parámetros WCHAR y de copia de descriptores poblados ya se ejecutan en Windows.
Sus omisiones en otras plataformas permanecen hasta resolver los problemas de conversión y bloqueo.
La prueba de copia de descriptores verifica tipos, punteros de datos e indicadores, longitudes
de ancho completo e independencia tras volver a enlazar el origen, no solo la cantidad de registros.

## CI de sanitizadores en Linux

[Linux sanitizers](https://github.com/jabrugger/firebird-odbc-driver/actions/workflows/linux-sanitizers.yml)
se ejecuta al subir una rama, en los pull requests y a mano. Para repetir una
corrida, elegí **Run workflow** o ejecutá `gh workflow run linux-sanitizers.yml --ref master`
en el fork. **Build and Test** se puede lanzar por separado.

Cada job de Ubuntu x64 compila el driver y el ejecutable de pruebas con
AddressSanitizer y UndefinedBehaviorSanitizer. Verifica el SHA-256 del archivo
descargado, extrae Firebird 3.0.14, 4.0.7 o 5.0.4 en el directorio temporal del
runner y crea una base UTF8 embebida nueva. unixODBC carga la compilación local.
La prueba de versión compara la del motor con la de la matriz. Las corridas
embebidas excluyen las verificaciones de login remoto.

CTest ejecuta los casos en serie, en procesos separados. Las compilaciones con
sanitizadores retornan normalmente desde main para que corran los destructores
estáticos y la detección de fugas. Un reporte de sanitizador, una prueba fallida o
un descubrimiento vacío hacen fallar el job. Descargá el artefacto
`linux-sanitizers-<versión>` para ver los resultados JUnit y los logs de CTest
cuando existan. Los reportes vencen a los 14 días. Si falla antes, en la
preparación o la compilación, mirá el paso fallido en el log de Actions.

## Leer los resultados

Ver la [matriz](../docs/firebird-matrix.es.md) y los [resultados individuales](../docs/audit/evidence/2026-12-20/data/firebird-matrix-typeinfo-lists.json).
La ejecución en Windows incluye 550 casos. Cinco casos agregados tras la integración de 545 cubren listas de binding, buffers de transacciones y SQLGetTypeInfo en distintas versiones de ODBC. Ocho regresiones cubren entrada Unicode, codificación y lectura de CHAR fijo. Seis regresiones directas de diagnósticos cubren registros, campos, lecturas legacy y mensajes UTF8 del motor. El runner entrega una ruta única a
DirectDriverTest.CreateDatabaseWithQuotedPath mediante FIREBIRD_ODBC_CREATE_TEST.
La base UTF8 adicional queda junto a la principal, bajo el UUID de la ejecución.
Fuera de este arnés, el caso de creación se omite si falta esa variable.
La prueba usa la DLL directamente y no necesita un driver registrado.
DirectDriverTest crea un file DSN temporal, verifica que se quiten las credenciales
ficticias y luego borra el archivo. Las cadenas completadas omiten las contraseñas.
Para reconectar hay que aportar la credencial por separado.
En la matriz completa de Windows solo deben omitirse los siete casos Fb4PlusTest en Firebird 3.
Sin --auth-zip, el runner embebido también omite BadPasswordReturnsValidDiagRec.
Primero un login válido demuestra que la base y las credenciales funcionan. Después la prueba
cambia solo la contraseña y exige SQL_ERROR y SQLSTATE 28000.
Fuera del runner, usar una base con autenticación por contraseña y PWD, o definir explícitamente
FIREBIRD_ODBC_EMBEDDED=1 para conexiones embebidas. Definir FIREBIRD_ODBC_TEST_DLL
con la ruta absoluta de la DLL para las pruebas directas en Windows.

## Formato de la cadena de conexión

La variable `FIREBIRD_ODBC_CONNECTION` debe contener una cadena de conexión ODBC estándar. Parámetros habituales:

| Parámetro | Ejemplo | Descripción |
|-----------|---------|-------------|
| `Driver` | `{Firebird ODBC Driver}` | Nombre del driver registrado |
| `Dbname` | `localhost:C:\data\test.fdb` | Servidor:ruta de la base |
| `Uid` | `SYSDBA` | Usuario |
| `Pwd` | `masterkey` | Contraseña |
| `Role` | `RDB$ADMIN` | Rol (opcional) |
| `CharacterSet` | `UTF8` | Juego de caracteres (opcional) |

## Arquitectura

- Las pruebas se enlazan contra el **Driver Manager de ODBC** (`odbc32`/`odbccp32` en Windows, `libodbc` en Linux) con `find_package(ODBC REQUIRED)`
- **No** se enlazan directamente contra la DLL del driver (salvo `test_null_handles.cpp`, que usa `LoadLibrary`)
- El runner aislado de Windows crea su propio DSN temporal apuntando a la DLL compilada
- Google Test se localiza con `find_package` o se descarga con FetchContent
